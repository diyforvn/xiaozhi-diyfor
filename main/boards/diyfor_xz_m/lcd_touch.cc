#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "lcd_touch.h"
#include "sdkconfig.h"

#if defined(CONFIG_DIYFOR_XZ_M_DISPLAY_LCD) && !defined(CONFIG_DIYFOR_LCD_TOUCH_NONE)

#include <algorithm>
#include <array>

#include <driver/gpio.h>
#include <driver/i2c_master.h>
#include <driver/spi_master.h>
#include <esp_lcd_panel_io.h>
#include <esp_log.h>
#include <esp_lvgl_port.h>
#include <lvgl.h>

#if defined(CONFIG_DIYFOR_LCD_TOUCH_FT5X06)
#include <esp_lcd_touch_ft5x06.h>
#elif defined(CONFIG_DIYFOR_LCD_TOUCH_CST816S)
#include <esp_lcd_touch_cst816s.h>
#elif defined(CONFIG_DIYFOR_LCD_TOUCH_GT911)
#include <esp_lcd_touch_gt911.h>
#endif

static const char* TAG = "LcdTouch";

namespace diyfor_board {

#if defined(CONFIG_DIYFOR_LCD_TOUCH_XPT2046)

struct Xpt2046Ctx {
    spi_device_handle_t spi = nullptr;
    int irq_gpio = -1;
    int width = 320;
    int height = 240;
    bool swap_xy = false;
    bool mirror_x = false;
    bool mirror_y = false;
    int last_x = 0;
    int last_y = 0;
};

static uint16_t XptReadChannel(spi_device_handle_t spi, uint8_t cmd) {
    uint8_t tx[3] = {cmd, 0x00, 0x00};
    uint8_t rx[3] = {0, 0, 0};
    spi_transaction_t t = {};
    t.length = 24;
    t.tx_buffer = tx;
    t.rx_buffer = rx;
    if (spi_device_transmit(spi, &t) != ESP_OK) {
        return 0;
    }
    return static_cast<uint16_t>(((rx[1] << 8) | rx[2]) >> 3) & 0x0FFF;
}

static uint16_t XptMedian3(uint16_t a, uint16_t b, uint16_t c) {
    if (a > b) std::swap(a, b);
    if (b > c) std::swap(b, c);
    if (a > b) std::swap(a, b);
    return b;
}

static void XptReadCb(lv_indev_t* indev, lv_indev_data_t* data) {
    auto* ctx = static_cast<Xpt2046Ctx*>(lv_indev_get_user_data(indev));
    if (!ctx || !ctx->spi) {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }

    if (ctx->irq_gpio >= 0 && gpio_get_level(static_cast<gpio_num_t>(ctx->irq_gpio)) != 0) {
        data->point.x = ctx->last_x;
        data->point.y = ctx->last_y;
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }

    // Z1 / Z2 pressure check (works even when IRQ is disabled)
    uint16_t z1 = XptReadChannel(ctx->spi, 0xB0);
    uint16_t z2 = XptReadChannel(ctx->spi, 0xC0);
    int pressure = static_cast<int>(z1) + 4095 - static_cast<int>(z2);
    if (z1 < 60 || pressure < 150) {
        data->point.x = ctx->last_x;
        data->point.y = ctx->last_y;
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }

    uint16_t rx1 = XptReadChannel(ctx->spi, 0xD0);
    uint16_t rx2 = XptReadChannel(ctx->spi, 0xD0);
    uint16_t rx3 = XptReadChannel(ctx->spi, 0xD0);
    uint16_t ry1 = XptReadChannel(ctx->spi, 0x90);
    uint16_t ry2 = XptReadChannel(ctx->spi, 0x90);
    uint16_t ry3 = XptReadChannel(ctx->spi, 0x90);

    int raw_x = XptMedian3(rx1, rx2, rx3);
    int raw_y = XptMedian3(ry1, ry2, ry3);

    auto map_range = [](int v, int in_min, int in_max, int out_max) -> int {
        if (in_max == in_min) return 0;
        int res = (v - in_min) * (out_max - 1) / (in_max - in_min);
        return std::clamp(res, 0, out_max - 1);
    };

    int px;
    int py;
    if (ctx->swap_xy) {
        px = map_range(raw_y, CONFIG_DIYFOR_TOUCH_XPT2046_Y_MIN,
                       CONFIG_DIYFOR_TOUCH_XPT2046_Y_MAX, ctx->width);
        py = map_range(raw_x, CONFIG_DIYFOR_TOUCH_XPT2046_X_MIN,
                       CONFIG_DIYFOR_TOUCH_XPT2046_X_MAX, ctx->height);
    } else {
        px = map_range(raw_x, CONFIG_DIYFOR_TOUCH_XPT2046_X_MIN,
                       CONFIG_DIYFOR_TOUCH_XPT2046_X_MAX, ctx->width);
        py = map_range(raw_y, CONFIG_DIYFOR_TOUCH_XPT2046_Y_MIN,
                       CONFIG_DIYFOR_TOUCH_XPT2046_Y_MAX,
                       ctx->height);
    }

    if (ctx->mirror_x) px = (ctx->width - 1) - px;
    if (ctx->mirror_y) py = (ctx->height - 1) - py;

    ESP_LOGI(TAG, "raw=(%d,%d) -> px=(%d,%d)", raw_x, raw_y, px, py);
    
    ctx->last_x = px;
    ctx->last_y = py;
    data->point.x = px;
    data->point.y = py;
    data->state = LV_INDEV_STATE_PRESSED;

    
}

static void InitXpt2046(int width, int height, bool swap_xy, bool mirror_x, bool mirror_y) {
    lv_display_t* disp = lv_display_get_default();
    if (!disp) {
        ESP_LOGW(TAG, "No default LVGL display; skipping XPT2046 touch");
        return;
    }

#if CONFIG_DIYFOR_TOUCH_XPT2046_SHARE_LCD_SPI
    const spi_host_device_t host = SPI3_HOST;
#else
    const spi_host_device_t host = SPI2_HOST;
    spi_bus_config_t bus_cfg = {};
    bus_cfg.mosi_io_num = CONFIG_DIYFOR_TOUCH_SPI_MOSI;
    bus_cfg.miso_io_num = CONFIG_DIYFOR_TOUCH_SPI_MISO;
    bus_cfg.sclk_io_num = CONFIG_DIYFOR_TOUCH_SPI_CLK;
    bus_cfg.quadwp_io_num = -1;
    bus_cfg.quadhd_io_num = -1;
    bus_cfg.max_transfer_sz = 64;
    esp_err_t bus_err = spi_bus_initialize(host, &bus_cfg, SPI_DMA_CH_AUTO);
    if (bus_err != ESP_OK && bus_err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "Failed to init touch SPI2 bus: %s", esp_err_to_name(bus_err));
        return;
    }
#endif

    spi_device_interface_config_t dev_cfg = {};
    dev_cfg.clock_speed_hz = 2 * 1000 * 1000;
    dev_cfg.mode = 0;
    dev_cfg.spics_io_num = CONFIG_DIYFOR_TOUCH_SPI_CS;
    dev_cfg.queue_size = 1;

    static Xpt2046Ctx ctx;
    ctx.width = width;
    ctx.height = height;
    ctx.swap_xy = swap_xy;
    ctx.mirror_x = mirror_x;
    ctx.mirror_y = mirror_y;
    ctx.irq_gpio = CONFIG_DIYFOR_TOUCH_IRQ;

    esp_err_t err = spi_bus_add_device(host, &dev_cfg, &ctx.spi);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to add XPT2046 SPI device: %s", esp_err_to_name(err));
        return;
    }

    if (ctx.irq_gpio >= 0) {
        gpio_config_t io_cfg = {};
        io_cfg.pin_bit_mask = 1ULL << ctx.irq_gpio;
        io_cfg.mode = GPIO_MODE_INPUT;
        io_cfg.pull_up_en = GPIO_PULLUP_ENABLE;
        gpio_config(&io_cfg);
    }

    // Mồi XPT2046 sau khi cấp nguồn để PENIRQ hoạt động
    vTaskDelay(pdMS_TO_TICKS(50));
    for (int i = 0; i < 3; ++i) {
        XptReadChannel(ctx.spi, 0x90);
    }
    // =========================


    if (lvgl_port_lock(1000)) {
        lv_indev_t* indev = lv_indev_create();
        lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(indev, XptReadCb);
        lv_indev_set_user_data(indev, &ctx);
        lv_indev_set_display(indev, disp);
        lvgl_port_unlock();
        ESP_LOGI(TAG, "XPT2046 initialized (CS=%d, IRQ=%d, swap=%d, mirror_x=%d, mirror_y=%d)",
                 CONFIG_DIYFOR_TOUCH_SPI_CS, ctx.irq_gpio, ctx.swap_xy, ctx.mirror_x, ctx.mirror_y);
    }
}

#else  // I2C capacitive touch (FT5x06 / CST816S / GT911)

static void InitI2cTouch(int width, int height, bool swap_xy, bool mirror_x, bool mirror_y) {
    lv_display_t* disp = lv_display_get_default();
    if (!disp) {
        ESP_LOGW(TAG, "No default LVGL display; skipping I2C touch");
        return;
    }

    i2c_master_bus_handle_t i2c_bus = nullptr;
    i2c_master_bus_config_t bus_cfg = {};
    bus_cfg.i2c_port = I2C_NUM_1;
    bus_cfg.sda_io_num = static_cast<gpio_num_t>(CONFIG_DIYFOR_TOUCH_I2C_SDA);
    bus_cfg.scl_io_num = static_cast<gpio_num_t>(CONFIG_DIYFOR_TOUCH_I2C_SCL);
    bus_cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_cfg.glitch_ignore_cnt = 7;
    bus_cfg.flags.enable_internal_pullup = 1;

    esp_err_t err = i2c_new_master_bus(&bus_cfg, &i2c_bus);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Touch I2C bus init failed: %s", esp_err_to_name(err));
        return;
    }

    esp_lcd_touch_config_t tp_cfg = {};
    tp_cfg.x_max = static_cast<uint16_t>(width);
    tp_cfg.y_max = static_cast<uint16_t>(height);
    tp_cfg.rst_gpio_num = static_cast<gpio_num_t>(CONFIG_DIYFOR_TOUCH_I2C_RST);
    tp_cfg.int_gpio_num = static_cast<gpio_num_t>(CONFIG_DIYFOR_TOUCH_I2C_INT);
    tp_cfg.levels.reset = 0;
    tp_cfg.levels.interrupt = 0;
    tp_cfg.flags.swap_xy = swap_xy;
    tp_cfg.flags.mirror_x = mirror_x;
    tp_cfg.flags.mirror_y = mirror_y;

    esp_lcd_panel_io_handle_t tp_io = nullptr;
    esp_lcd_touch_handle_t tp = nullptr;

#if defined(CONFIG_DIYFOR_LCD_TOUCH_FT5X06)
    esp_lcd_panel_io_i2c_config_t tp_io_cfg = {};
    tp_io_cfg.dev_addr = ESP_LCD_TOUCH_IO_I2C_FT5x06_ADDRESS;
    tp_io_cfg.scl_speed_hz = 400000;
    tp_io_cfg.control_phase_bytes = 1;
    tp_io_cfg.lcd_cmd_bits = 8;
    tp_io_cfg.flags.disable_control_phase = 1;
    err = esp_lcd_new_panel_io_i2c(i2c_bus, &tp_io_cfg, &tp_io);
    if (err == ESP_OK) {
        err = esp_lcd_touch_new_i2c_ft5x06(tp_io, &tp_cfg, &tp);
    }
#elif defined(CONFIG_DIYFOR_LCD_TOUCH_CST816S)
    esp_lcd_panel_io_i2c_config_t tp_io_cfg = ESP_LCD_TOUCH_IO_I2C_CST816S_CONFIG();
    tp_io_cfg.scl_speed_hz = 400000;
    err = esp_lcd_new_panel_io_i2c(i2c_bus, &tp_io_cfg, &tp_io);
    if (err == ESP_OK) {
        err = esp_lcd_touch_new_i2c_cst816s(tp_io, &tp_cfg, &tp);
    }
#elif defined(CONFIG_DIYFOR_LCD_TOUCH_GT911)
    esp_lcd_panel_io_i2c_config_t tp_io_cfg = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
    tp_io_cfg.scl_speed_hz = 400000;
    if (i2c_master_probe(i2c_bus, ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS, 50) != ESP_OK &&
        i2c_master_probe(i2c_bus, ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP, 50) == ESP_OK) {
        tp_io_cfg.dev_addr = ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP;
    }
    err = esp_lcd_new_panel_io_i2c(i2c_bus, &tp_io_cfg, &tp_io);
    if (err == ESP_OK) {
        err = esp_lcd_touch_new_i2c_gt911(tp_io, &tp_cfg, &tp);
    }
#endif

    if (err != ESP_OK || tp == nullptr) {
        ESP_LOGW(TAG, "Touch controller probe/init failed: %s", esp_err_to_name(err));
        return;
    }

    const lvgl_port_touch_cfg_t lv_touch_cfg = {
        .disp = disp,
        .handle = tp,
        .scale = {.x = 1.0f, .y = 1.0f},
    };
    if (lvgl_port_add_touch(&lv_touch_cfg) != nullptr) {
        ESP_LOGI(TAG, "I2C LCD touch initialized (SDA=%d, SCL=%d)", CONFIG_DIYFOR_TOUCH_I2C_SDA,
                 CONFIG_DIYFOR_TOUCH_I2C_SCL);
    } else {
        ESP_LOGW(TAG, "lvgl_port_add_touch failed");
    }
}

#endif

void InitializeLcdTouch(int width, int height, bool swap_xy, bool mirror_x, bool mirror_y) {
#if defined(CONFIG_LCD_ILI9341_240X320)
    // The XZ M touch panel is mounted reversed relative to this landscape LCD profile.
    mirror_x = !mirror_x;
    mirror_y = !mirror_y;
#endif
#if defined(CONFIG_DIYFOR_TOUCH_SWAP_XY)
    swap_xy = swap_xy != static_cast<bool>(CONFIG_DIYFOR_TOUCH_SWAP_XY);
#endif
#if defined(CONFIG_DIYFOR_TOUCH_MIRROR_X)
    mirror_x = mirror_x != static_cast<bool>(CONFIG_DIYFOR_TOUCH_MIRROR_X);
#endif
#if defined(CONFIG_DIYFOR_TOUCH_MIRROR_Y)
    mirror_y = mirror_y != static_cast<bool>(CONFIG_DIYFOR_TOUCH_MIRROR_Y);
#endif
#if defined(CONFIG_DIYFOR_LCD_TOUCH_XPT2046)
    InitXpt2046(width, height, swap_xy, mirror_x, mirror_y);
#else
    InitI2cTouch(width, height, swap_xy, mirror_x, mirror_y);
#endif
}

}  // namespace diyfor_board

#else

namespace diyfor_board {
void InitializeLcdTouch(int, int, bool, bool, bool) {}
}  // namespace diyfor_board

#endif
