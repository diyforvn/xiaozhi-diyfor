#include "dual_screen.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <string>

#include <driver/gpio.h>
#include <driver/i2c_master.h>
#include <driver/spi_master.h>
#include <esp_err.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
#include <esp_log.h>
#include <esp_lvgl_port.h>
#include <esp_netif.h>
#include <lvgl.h>

#if CONFIG_DIYFOR_DUAL_SECONDARY_OLED
#include <esp_lcd_panel_ssd1306.h>
#if CONFIG_DIYFOR_DUAL_OLED_SH1106_128X64
#include <esp_lcd_panel_sh1106.h>
#endif
#endif
#if CONFIG_DIYFOR_DUAL_SECONDARY_LCD && CONFIG_DIYFOR_DUAL_LCD_ILI9341
#include <esp_lcd_ili9341.h>
#endif
#if CONFIG_DIYFOR_DUAL_SECONDARY_LCD && CONFIG_DIYFOR_DUAL_LCD_GC9A01
#include <esp_lcd_gc9a01.h>
#endif

#include "assets/lang_config.h"
#include "board.h"
#include "display.h"
#include "lvgl_font.h"
#include "lvgl_theme.h"

#define TAG "DualScreen"

// sdkconfig.h only defines a bool when it is enabled. These are used as plain values below, so
// give every one of them an explicit 0 when it is off.
#ifndef CONFIG_DIYFOR_DUAL_OLED_MIRROR_X
#define CONFIG_DIYFOR_DUAL_OLED_MIRROR_X 0
#endif
#ifndef CONFIG_DIYFOR_DUAL_OLED_MIRROR_Y
#define CONFIG_DIYFOR_DUAL_OLED_MIRROR_Y 0
#endif
#ifndef CONFIG_DIYFOR_DUAL_OLED_INVERT
#define CONFIG_DIYFOR_DUAL_OLED_INVERT 0
#endif
#ifndef CONFIG_DIYFOR_DUAL_LCD_SWAP_XY
#define CONFIG_DIYFOR_DUAL_LCD_SWAP_XY 0
#endif
#ifndef CONFIG_DIYFOR_DUAL_LCD_MIRROR_X
#define CONFIG_DIYFOR_DUAL_LCD_MIRROR_X 0
#endif
#ifndef CONFIG_DIYFOR_DUAL_LCD_MIRROR_Y
#define CONFIG_DIYFOR_DUAL_LCD_MIRROR_Y 0
#endif
#ifndef CONFIG_DIYFOR_DUAL_LCD_INVERT
#define CONFIG_DIYFOR_DUAL_LCD_INVERT 0
#endif
#ifndef CONFIG_DIYFOR_DUAL_LCD_BL_ACTIVE_HIGH
#define CONFIG_DIYFOR_DUAL_LCD_BL_ACTIVE_HIGH 0
#endif

LV_FONT_DECLARE(BUILTIN_TEXT_FONT);

namespace dual_screen {
namespace {

constexpr size_t kMaxMessageChars = 700;
constexpr uint32_t kLockTimeoutMs = 1000;
constexpr uint32_t kIpRefreshMs = 3000;
constexpr int kCompactHeightPx = 48;  // below this the screen shows a single marquee line
constexpr int kWideWidthPx = 200;     // from this width the IP lives in the header

#if CONFIG_DIYFOR_DUAL_SECONDARY_OLED
constexpr bool kIsMono = true;
#else
constexpr bool kIsMono = false;
#endif

#if CONFIG_DIYFOR_DUAL_SECONDARY_LCD && CONFIG_DIYFOR_DUAL_LCD_GC9A01
constexpr int kEdgePadX = 22;  // round panel: keep text away from the clipped edges
constexpr int kEdgePadY = 14;
#elif CONFIG_DIYFOR_DUAL_SECONDARY_OLED
constexpr int kEdgePadX = 2;
constexpr int kEdgePadY = 2;
#else
constexpr int kEdgePadX = 2;
constexpr int kEdgePadY = 0;
#endif

// RAII wrapper around the global esp_lvgl_port mutex. It is recursive and shared by every
// LVGL display, so calling it while the primary display holds it (hooks run inside the
// primary's methods) is safe.
class LvglLock {
public:
    explicit LvglLock(uint32_t timeout_ms = kLockTimeoutMs) : locked_(lvgl_port_lock(timeout_ms)) {}
    ~LvglLock() {
        if (locked_) {
            lvgl_port_unlock();
        }
    }
    LvglLock(const LvglLock&) = delete;
    LvglLock& operator=(const LvglLock&) = delete;
    explicit operator bool() const { return locked_; }

private:
    bool locked_;
};

std::string QueryIp() {
    esp_netif_t* netif = esp_netif_get_default_netif();
    if (netif == nullptr) {
        return "";
    }
    esp_netif_ip_info_t info = {};
    if (esp_netif_get_ip_info(netif, &info) != ESP_OK || info.ip.addr == 0) {
        return "";
    }
    char buf[16] = {};
    esp_ip4addr_ntoa(&info.ip, buf, sizeof(buf));
    return buf;
}

// Drop bytes from the front so that at most `max_chars` remain, never cutting a UTF-8 sequence.
void TrimFront(std::string& text, size_t max_chars) {
    if (text.size() <= max_chars) {
        return;
    }
    size_t cut = text.size() - max_chars;
    while (cut < text.size() && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) {
        ++cut;
    }
    text.erase(0, cut);
}

std::string Sanitize(const char* content) {
    std::string text = content != nullptr ? content : "";
    std::replace(text.begin(), text.end(), '\r', ' ');
    return text;
}

void PlainContainer(lv_obj_t* obj) {
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_outline_width(obj, 0, 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_pad_row(obj, 0, 0);
    lv_obj_set_style_pad_column(obj, 0, 0);
    lv_obj_set_scrollbar_mode(obj, LV_SCROLLBAR_MODE_OFF);
}

class SecondaryScreen {
public:
    bool Init();
    void SetStatus(const char* status);
    void ShowNotification(const char* notification, int duration_ms);
    void SetChatMessage(const char* role, const char* content);
    void RemoveChatMessage(const char* role, const char* content);
    void ClearChatMessages();

private:
    struct Message {
        std::string role;
        std::string text;
    };

    // Hardware
    bool InitHardware();
#if CONFIG_DIYFOR_DUAL_SECONDARY_OLED
    bool InitOled();
#else
    bool InitLcd();
#endif
    bool AddLvglDisplay();
    void Abort();

    // UI (all of these require the LVGL lock)
    void BuildUi();
    void ApplyFont();
    void Rebuild();
    void ScrollToBottom();
    void RefreshStatus();
    void RefreshIp();
    std::string CompactText() const;

    static void IpTimerCb(lv_timer_t* timer);
    static void NotificationTimerCb(lv_timer_t* timer);

    // Panel
    int width_ = 0;
    int height_ = 0;
    bool compact_ = false;
    bool wide_ = false;
    esp_lcd_panel_io_handle_t io_ = nullptr;
    esp_lcd_panel_handle_t panel_ = nullptr;
    lv_display_t* disp_ = nullptr;

    // Widgets
    lv_obj_t* root_ = nullptr;
    lv_obj_t* header_ = nullptr;
    lv_obj_t* status_label_ = nullptr;
    lv_obj_t* ip_label_ = nullptr;
    lv_obj_t* body_ = nullptr;
    lv_timer_t* ip_timer_ = nullptr;
    lv_timer_t* notification_timer_ = nullptr;
    std::shared_ptr<LvglFont> font_keepalive_;

    // State (guarded by the LVGL lock)
    std::deque<Message> messages_;
    std::string system_text_;
    std::string status_text_;
    std::string notification_text_;
    std::string ip_text_;
    bool notification_active_ = false;
    bool chat_stale_ = false;
};

// ------------------------------------------------------------------------------------------
// Hardware
// ------------------------------------------------------------------------------------------

#if CONFIG_DIYFOR_DUAL_SECONDARY_OLED

bool SecondaryScreen::InitOled() {
#if CONFIG_DIYFOR_DUAL_OLED_SSD1306_128X32
    width_ = 128;
    height_ = 32;
#else
    width_ = 128;
    height_ = 64;
#endif

    const i2c_port_num_t port = static_cast<i2c_port_num_t>(CONFIG_DIYFOR_DUAL_OLED_I2C_PORT);
    i2c_master_bus_handle_t bus = nullptr;
    if (i2c_master_get_bus_handle(port, &bus) == ESP_OK && bus != nullptr) {
        ESP_LOGI(TAG, "Reusing the already initialised I2C bus on port %d", static_cast<int>(port));
    } else {
        bus = nullptr;
        if (CONFIG_DIYFOR_DUAL_OLED_I2C_SDA < 0 || CONFIG_DIYFOR_DUAL_OLED_I2C_SCL < 0) {
            ESP_LOGE(TAG, "I2C port %d is not initialised and SDA/SCL GPIO are not set",
                     static_cast<int>(port));
            return false;
        }
        i2c_master_bus_config_t bus_config = {};
        bus_config.i2c_port = port;
        bus_config.sda_io_num = static_cast<gpio_num_t>(CONFIG_DIYFOR_DUAL_OLED_I2C_SDA);
        bus_config.scl_io_num = static_cast<gpio_num_t>(CONFIG_DIYFOR_DUAL_OLED_I2C_SCL);
        bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
        bus_config.glitch_ignore_cnt = 7;
        bus_config.flags.enable_internal_pullup = 1;
        esp_err_t err = i2c_new_master_bus(&bus_config, &bus);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "i2c_new_master_bus failed: %s", esp_err_to_name(err));
            return false;
        }
    }

    esp_lcd_panel_io_i2c_config_t io_config = {};
    io_config.dev_addr = CONFIG_DIYFOR_DUAL_OLED_I2C_ADDR;
    io_config.scl_speed_hz = 400 * 1000;
    io_config.control_phase_bytes = 1;
    io_config.dc_bit_offset = 6;
    io_config.lcd_cmd_bits = 8;
    io_config.lcd_param_bits = 8;
    esp_err_t err = esp_lcd_new_panel_io_i2c(bus, &io_config, &io_);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "OLED panel io (addr 0x%02x) failed: %s. Is the address already used by "
                      "the primary display?",
                 CONFIG_DIYFOR_DUAL_OLED_I2C_ADDR, esp_err_to_name(err));
        io_ = nullptr;
        return false;
    }

    esp_lcd_panel_dev_config_t panel_config = {};
    panel_config.reset_gpio_num = GPIO_NUM_NC;
    panel_config.bits_per_pixel = 1;
    esp_lcd_panel_ssd1306_config_t oled_config = {};
    oled_config.height = static_cast<uint8_t>(height_);
    panel_config.vendor_config = &oled_config;
#if CONFIG_DIYFOR_DUAL_OLED_SH1106_128X64
    err = esp_lcd_new_panel_sh1106(io_, &panel_config, &panel_);
#else
    err = esp_lcd_new_panel_ssd1306(io_, &panel_config, &panel_);
#endif
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "OLED panel create failed: %s", esp_err_to_name(err));
        panel_ = nullptr;
        return false;
    }

    esp_lcd_panel_reset(panel_);
    err = esp_lcd_panel_init(panel_);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "OLED init failed (wiring / address?): %s", esp_err_to_name(err));
        return false;
    }
    esp_lcd_panel_invert_color(panel_, CONFIG_DIYFOR_DUAL_OLED_INVERT);
    esp_lcd_panel_disp_on_off(panel_, true);
    return true;
}

#else  // LCD

bool SecondaryScreen::InitLcd() {
    width_ = CONFIG_DIYFOR_DUAL_LCD_WIDTH;
    height_ = CONFIG_DIYFOR_DUAL_LCD_HEIGHT;

    if (CONFIG_DIYFOR_DUAL_LCD_PIN_MOSI < 0 || CONFIG_DIYFOR_DUAL_LCD_PIN_CLK < 0 ||
        CONFIG_DIYFOR_DUAL_LCD_PIN_CS < 0 || CONFIG_DIYFOR_DUAL_LCD_PIN_DC < 0) {
        ESP_LOGE(TAG, "Secondary LCD pins (MOSI/SCLK/CS/DC) are not configured in menuconfig");
        return false;
    }

    const spi_host_device_t host = static_cast<spi_host_device_t>(CONFIG_DIYFOR_DUAL_LCD_SPI_HOST);
    spi_bus_config_t bus_config = {};
    bus_config.mosi_io_num = CONFIG_DIYFOR_DUAL_LCD_PIN_MOSI;
    bus_config.miso_io_num = GPIO_NUM_NC;
    bus_config.sclk_io_num = CONFIG_DIYFOR_DUAL_LCD_PIN_CLK;
    bus_config.quadwp_io_num = GPIO_NUM_NC;
    bus_config.quadhd_io_num = GPIO_NUM_NC;
    bus_config.max_transfer_sz = width_ * height_ * sizeof(uint16_t);
    esp_err_t err = spi_bus_initialize(host, &bus_config, SPI_DMA_CH_AUTO);
    if (err == ESP_ERR_INVALID_STATE) {
        ESP_LOGI(TAG, "SPI host %d already initialised, sharing the bus with the primary LCD",
                 static_cast<int>(host));
    } else if (err != ESP_OK) {
        ESP_LOGE(TAG, "spi_bus_initialize failed: %s", esp_err_to_name(err));
        return false;
    }

    esp_lcd_panel_io_spi_config_t io_config = {};
    io_config.cs_gpio_num = CONFIG_DIYFOR_DUAL_LCD_PIN_CS;
    io_config.dc_gpio_num = CONFIG_DIYFOR_DUAL_LCD_PIN_DC;
    io_config.spi_mode = CONFIG_DIYFOR_DUAL_LCD_SPI_MODE;
    io_config.pclk_hz = CONFIG_DIYFOR_DUAL_LCD_SPI_MHZ * 1000 * 1000;
    io_config.trans_queue_depth = 10;
    io_config.lcd_cmd_bits = 8;
    io_config.lcd_param_bits = 8;
    err = esp_lcd_new_panel_io_spi(static_cast<esp_lcd_spi_bus_handle_t>(host), &io_config, &io_);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LCD panel io failed: %s", esp_err_to_name(err));
        io_ = nullptr;
        return false;
    }

    esp_lcd_panel_dev_config_t panel_config = {};
    panel_config.reset_gpio_num = static_cast<gpio_num_t>(CONFIG_DIYFOR_DUAL_LCD_PIN_RST);
#if CONFIG_DIYFOR_DUAL_LCD_BGR
    panel_config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR;
#else
    panel_config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
#endif
    panel_config.bits_per_pixel = 16;
#if CONFIG_DIYFOR_DUAL_LCD_ILI9341
    err = esp_lcd_new_panel_ili9341(io_, &panel_config, &panel_);
#elif CONFIG_DIYFOR_DUAL_LCD_GC9A01
    err = esp_lcd_new_panel_gc9a01(io_, &panel_config, &panel_);
#else
    err = esp_lcd_new_panel_st7789(io_, &panel_config, &panel_);
#endif
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LCD panel create failed: %s", esp_err_to_name(err));
        panel_ = nullptr;
        return false;
    }

    esp_lcd_panel_reset(panel_);
    err = esp_lcd_panel_init(panel_);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LCD init failed: %s", esp_err_to_name(err));
        return false;
    }
    esp_lcd_panel_invert_color(panel_, CONFIG_DIYFOR_DUAL_LCD_INVERT);
    esp_lcd_panel_swap_xy(panel_, CONFIG_DIYFOR_DUAL_LCD_SWAP_XY);
    esp_lcd_panel_mirror(panel_, CONFIG_DIYFOR_DUAL_LCD_MIRROR_X, CONFIG_DIYFOR_DUAL_LCD_MIRROR_Y);
    esp_lcd_panel_disp_on_off(panel_, true);

#if CONFIG_DIYFOR_DUAL_LCD_PIN_BL >= 0
    {
        gpio_config_t bl_config = {};
        bl_config.pin_bit_mask = 1ULL << CONFIG_DIYFOR_DUAL_LCD_PIN_BL;
        bl_config.mode = GPIO_MODE_OUTPUT;
        gpio_config(&bl_config);
        gpio_set_level(static_cast<gpio_num_t>(CONFIG_DIYFOR_DUAL_LCD_PIN_BL),
                       CONFIG_DIYFOR_DUAL_LCD_BL_ACTIVE_HIGH ? 1 : 0);
    }
#endif
    return true;
}

#endif  // OLED / LCD

bool SecondaryScreen::InitHardware() {
#if CONFIG_DIYFOR_DUAL_SECONDARY_OLED
    return InitOled();
#else
    return InitLcd();
#endif
}

bool SecondaryScreen::AddLvglDisplay() {
    // The primary display normally initialised the LVGL port already. lvgl_port_init() wipes
    // its context when called twice, so it is only called when LVGL is not up yet (primary
    // is not an LVGL display).
    if (!lv_is_initialized()) {
        ESP_LOGI(TAG, "LVGL not initialised by the primary display, initialising the port");
        lvgl_port_cfg_t port_cfg = ESP_LVGL_PORT_INIT_CONFIG();
        port_cfg.task_priority = 1;
#if CONFIG_SOC_CPU_CORES_NUM > 1
        port_cfg.task_affinity = 1;
#endif
        if (lvgl_port_init(&port_cfg) != ESP_OK) {
            ESP_LOGE(TAG, "lvgl_port_init failed");
            return false;
        }
    }

#if CONFIG_DIYFOR_DUAL_SECONDARY_OLED
    const lvgl_port_display_cfg_t display_cfg = {
        .io_handle = io_,
        .panel_handle = panel_,
        .control_handle = nullptr,
        .buffer_size = static_cast<uint32_t>(width_ * height_),
        .double_buffer = false,
        .trans_size = 0,
        .hres = static_cast<uint32_t>(width_),
        .vres = static_cast<uint32_t>(height_),
        .monochrome = true,
        .rotation =
            {
                .swap_xy = false,
                .mirror_x = CONFIG_DIYFOR_DUAL_OLED_MIRROR_X,
                .mirror_y = CONFIG_DIYFOR_DUAL_OLED_MIRROR_Y,
            },
        .flags =
            {
                .buff_dma = 1,
                .buff_spiram = 0,
                .sw_rotate = 0,
                .full_refresh = 0,
                .direct_mode = 0,
            },
    };
#else
    const lvgl_port_display_cfg_t display_cfg = {
        .io_handle = io_,
        .panel_handle = panel_,
        .control_handle = nullptr,
        .buffer_size = static_cast<uint32_t>(width_ * 20),
        .double_buffer = false,
        .trans_size = 0,
        .hres = static_cast<uint32_t>(width_),
        .vres = static_cast<uint32_t>(height_),
        .monochrome = false,
        .rotation =
            {
                .swap_xy = CONFIG_DIYFOR_DUAL_LCD_SWAP_XY,
                .mirror_x = CONFIG_DIYFOR_DUAL_LCD_MIRROR_X,
                .mirror_y = CONFIG_DIYFOR_DUAL_LCD_MIRROR_Y,
            },
        .color_format = LV_COLOR_FORMAT_RGB565,
        .flags =
            {
                .buff_dma = 1,
                .buff_spiram = 0,
                .sw_rotate = 0,
                .swap_bytes = 1,
                .full_refresh = 0,
                .direct_mode = 0,
            },
    };
#endif

    // lvgl_port_add_disp() does not change LVGL's default display, so the primary display
    // stays the default one and every lv_screen_active() in the existing code keeps pointing
    // at the primary screen.
    disp_ = lvgl_port_add_disp(&display_cfg);
    if (disp_ == nullptr) {
        ESP_LOGE(TAG, "lvgl_port_add_disp failed");
        return false;
    }
#if CONFIG_DIYFOR_DUAL_SECONDARY_LCD
    if (CONFIG_DIYFOR_DUAL_LCD_OFFSET_X != 0 || CONFIG_DIYFOR_DUAL_LCD_OFFSET_Y != 0) {
        lv_display_set_offset(disp_, CONFIG_DIYFOR_DUAL_LCD_OFFSET_X, CONFIG_DIYFOR_DUAL_LCD_OFFSET_Y);
    }
#endif
    return true;
}

void SecondaryScreen::Abort() {
    if (panel_ != nullptr) {
        esp_lcd_panel_del(panel_);
        panel_ = nullptr;
    }
    if (io_ != nullptr) {
        esp_lcd_panel_io_del(io_);
        io_ = nullptr;
    }
}

bool SecondaryScreen::Init() {
    if (!InitHardware()) {
        Abort();
        return false;
    }
    compact_ = height_ < kCompactHeightPx;
    wide_ = width_ >= kWideWidthPx;

    if (!AddLvglDisplay()) {
        Abort();
        return false;
    }

    LvglLock lock;
    if (!lock) {
        ESP_LOGE(TAG, "Cannot take the LVGL lock to build the UI");
        return false;  // display stays registered; caller leaves the feature disabled
    }
    status_text_ = Lang::Strings::INITIALIZING;
    ip_text_ = QueryIp();
    BuildUi();
    Rebuild();
    RefreshStatus();
    RefreshIp();
    ESP_LOGI(TAG, "Secondary %s screen ready: %dx%d%s", kIsMono ? "OLED" : "LCD", width_, height_,
             compact_ ? " (compact)" : "");
    return true;
}

// ------------------------------------------------------------------------------------------
// UI
// ------------------------------------------------------------------------------------------

void SecondaryScreen::ApplyFont() {
    const lv_font_t* font = &BUILTIN_TEXT_FONT;
#if CONFIG_DIYFOR_DUAL_SECONDARY_LCD && CONFIG_DIYFOR_DUAL_LCD_USE_PRIMARY_FONT
    Display* primary = Board::GetInstance().GetDisplay();
    auto* theme = primary != nullptr ? dynamic_cast<LvglTheme*>(primary->GetTheme()) : nullptr;
    if (theme != nullptr && theme->text_font() != nullptr && theme->text_font()->font() != nullptr) {
        // Hold a reference: the primary may swap its font later (assets) and free the old one.
        font_keepalive_ = theme->text_font();
        font = font_keepalive_->font();
    }
#endif
    lv_obj_set_style_text_font(lv_display_get_screen_active(disp_), font, 0);
}

void SecondaryScreen::BuildUi() {
    lv_obj_t* screen = lv_display_get_screen_active(disp_);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    if (kIsMono) {
        // Same convention as the primary OledDisplay: black text, the port maps it to lit pixels.
        lv_obj_set_style_bg_color(screen, lv_color_white(), 0);
        lv_obj_set_style_text_color(screen, lv_color_black(), 0);
    } else {
        lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
        lv_obj_set_style_text_color(screen, lv_color_white(), 0);
    }
    ApplyFont();

    root_ = lv_obj_create(screen);
    PlainContainer(root_);
    lv_obj_set_size(root_, width_, height_);
    lv_obj_set_pos(root_, 0, 0);
    lv_obj_set_style_pad_hor(root_, kEdgePadX, 0);
    lv_obj_set_style_pad_ver(root_, kEdgePadY, 0);
    lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_COLUMN);

    if (!compact_) {
        header_ = lv_obj_create(root_);
        PlainContainer(header_);
        lv_obj_set_width(header_, lv_pct(100));
        lv_obj_set_height(header_, LV_SIZE_CONTENT);
        lv_obj_set_style_pad_ver(header_, 2, 0);
        lv_obj_set_flex_flow(header_, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(header_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        status_label_ = lv_label_create(header_);
        lv_label_set_long_mode(status_label_, LV_LABEL_LONG_SCROLL_CIRCULAR);
        lv_label_set_text(status_label_, "");
        if (wide_) {
            lv_obj_set_flex_grow(status_label_, 1);
        } else {
            lv_obj_set_width(status_label_, lv_pct(100));
            lv_obj_set_style_text_align(status_label_, LV_TEXT_ALIGN_CENTER, 0);
        }

        if (wide_) {
            ip_label_ = lv_label_create(header_);
            lv_label_set_text(ip_label_, "");
            lv_obj_set_style_text_align(ip_label_, LV_TEXT_ALIGN_RIGHT, 0);
            if (!kIsMono) {
                lv_obj_set_style_text_color(ip_label_, lv_color_hex(0x9E9E9E), 0);
            }
            lv_obj_set_style_pad_left(ip_label_, 8, 0);
        }

        if (!kIsMono) {
            lv_obj_t* line = lv_obj_create(root_);
            PlainContainer(line);
            lv_obj_set_size(line, lv_pct(100), 1);
            lv_obj_set_style_bg_color(line, lv_color_hex(0x3A3A3A), 0);
            lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
        }
    }

    body_ = lv_obj_create(root_);
    PlainContainer(body_);
    lv_obj_set_width(body_, lv_pct(100));
    lv_obj_set_flex_grow(body_, 1);
    lv_obj_set_flex_flow(body_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(body_, 3, 0);
    // Leave a clear pixel row below the OLED status header. Without this, the first
    // scrolled chat line can touch the header and appear clipped at the top edge.
    if (kIsMono) {
        lv_obj_set_style_pad_top(body_, 2, 0);
    }
    lv_obj_set_scroll_dir(body_, LV_DIR_VER);
    lv_obj_remove_flag(body_, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_remove_flag(body_, LV_OBJ_FLAG_SCROLL_MOMENTUM);

    ip_timer_ = lv_timer_create(IpTimerCb, kIpRefreshMs, this);
    notification_timer_ = lv_timer_create(NotificationTimerCb, 1000, this);
    lv_timer_pause(notification_timer_);
}

std::string SecondaryScreen::CompactText() const {
    if (notification_active_) {
        return notification_text_;
    }
    for (auto it = messages_.rbegin(); it != messages_.rend(); ++it) {
        if (!it->text.empty()) {
            return it->text;
        }
    }
    if (!system_text_.empty()) {
        return system_text_;
    }
    std::string text = status_text_;
    if (!ip_text_.empty()) {
        text += text.empty() ? "" : "  ";
        text += ip_text_;
    }
    return text;
}

void SecondaryScreen::Rebuild() {
    if (body_ == nullptr) {
        return;
    }
    ApplyFont();
    lv_obj_scroll_to_y(body_, 0, LV_ANIM_OFF);
    lv_obj_clean(body_);

    const lv_color_t user_color = kIsMono ? lv_color_black() : lv_color_hex(0x4CAF50);
    const lv_color_t assistant_color = kIsMono ? lv_color_black() : lv_color_white();
    const lv_color_t system_color = kIsMono ? lv_color_black() : lv_color_hex(0x9E9E9E);

    auto add_label = [this](const std::string& text, lv_color_t color, bool wrap) {
        lv_obj_t* label = lv_label_create(body_);
        lv_label_set_long_mode(label, wrap ? LV_LABEL_LONG_WRAP : LV_LABEL_LONG_SCROLL_CIRCULAR);
        lv_obj_set_width(label, lv_pct(100));
        lv_label_set_text(label, text.c_str());
        lv_obj_set_style_text_color(label, color, 0);
    };

    if (compact_) {
        std::string text = CompactText();
        std::replace(text.begin(), text.end(), '\n', ' ');
        add_label(text, assistant_color, false);
        return;
    }

    // The built-in font is too tall for two chat rows on a 64 px OLED once the
    // status header is present. Show only the newest conversation item and let
    // LVGL scroll it horizontally instead of wrapping it into a clipped row.
    if (kIsMono) {
        std::string text;
        for (auto it = messages_.rbegin(); it != messages_.rend(); ++it) {
            if (!it->text.empty()) {
                text = it->role == "user" ? "> " + it->text : it->text;
                break;
            }
        }
        if (text.empty()) {
            text = !system_text_.empty()
                       ? system_text_
                       : (ip_text_.empty() ? std::string("IP: ...") : "IP: " + ip_text_);
        }
        std::replace(text.begin(), text.end(), '\n', ' ');
        add_label(text, assistant_color, false);
        return;
    }

    for (const auto& message : messages_) {
        if (message.role == "user") {
            add_label(kIsMono ? "> " + message.text : message.text, user_color, true);
        } else {
            add_label(message.text, assistant_color, true);
        }
    }
    if (!system_text_.empty()) {
        add_label(system_text_, system_color, true);
    }
    if (messages_.empty() && system_text_.empty() && !wide_) {
        add_label(ip_text_.empty() ? std::string("IP: ...") : "IP: " + ip_text_, system_color, false);
    }
    ScrollToBottom();
}

void SecondaryScreen::ScrollToBottom() {
    lv_obj_update_layout(body_);
    const int32_t bottom = lv_obj_get_scroll_bottom(body_);
    if (bottom > 0) {
        lv_obj_scroll_by(body_, 0, -bottom, LV_ANIM_OFF);
    }
}

void SecondaryScreen::RefreshStatus() {
    if (compact_) {
        Rebuild();
        return;
    }
    if (status_label_ != nullptr) {
        const std::string& text = notification_active_ ? notification_text_ : status_text_;
        lv_label_set_text(status_label_, text.c_str());
    }
}

void SecondaryScreen::RefreshIp() {
    const std::string ip = QueryIp();
    if (ip == ip_text_) {
        return;
    }
    ip_text_ = ip;
    if (ip_label_ != nullptr) {
        lv_label_set_text(ip_label_, ip_text_.c_str());
    }
    if (compact_ || (!wide_ && messages_.empty() && system_text_.empty())) {
        Rebuild();  // IP is part of the idle / compact text
    }
}

void SecondaryScreen::IpTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<SecondaryScreen*>(lv_timer_get_user_data(timer));
    if (self != nullptr) {
        self->RefreshIp();  // runs inside the LVGL task, lock already held
    }
}

void SecondaryScreen::NotificationTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<SecondaryScreen*>(lv_timer_get_user_data(timer));
    if (self == nullptr) {
        return;
    }
    lv_timer_pause(timer);
    self->notification_active_ = false;
    self->RefreshStatus();
}

// ------------------------------------------------------------------------------------------
// Text events
// ------------------------------------------------------------------------------------------

void SecondaryScreen::SetStatus(const char* status) {
    LvglLock lock;
    if (!lock) {
        return;
    }
    status_text_ = Sanitize(status);
    // Same behaviour as LvglDisplay::SetStatus: a new status replaces a pending notification.
    notification_active_ = false;
    if (notification_timer_ != nullptr) {
        lv_timer_pause(notification_timer_);
    }
    RefreshStatus();
}

void SecondaryScreen::ShowNotification(const char* notification, int duration_ms) {
    LvglLock lock;
    if (!lock) {
        return;
    }
    notification_text_ = Sanitize(notification);
    notification_active_ = !notification_text_.empty();
    if (notification_timer_ != nullptr) {
        if (notification_active_) {
            lv_timer_set_period(notification_timer_, static_cast<uint32_t>(std::max(duration_ms, 500)));
            lv_timer_reset(notification_timer_);
            lv_timer_resume(notification_timer_);
        } else {
            lv_timer_pause(notification_timer_);
        }
    }
    RefreshStatus();
}

void SecondaryScreen::SetChatMessage(const char* role, const char* content) {
    LvglLock lock;
    if (!lock) {
        return;
    }
    const std::string role_str = role != nullptr ? role : "";
    std::string text = Sanitize(content);
    if (!compact_) {
        // Wrapped labels keep explicit line breaks; collapse them to keep the list compact.
        std::replace(text.begin(), text.end(), '\n', ' ');
    }

    if (role_str == "system") {
        system_text_ = text;
        Rebuild();
        return;
    }

    if (text.empty()) {
        // Empty content clears the slot of that role (last message only).
        for (auto it = messages_.rbegin(); it != messages_.rend(); ++it) {
            if (it->role == role_str) {
                messages_.erase(std::next(it).base());
                break;
            }
        }
        Rebuild();
        return;
    }

    if (chat_stale_) {
        // A conversation was "cleared" earlier; keep it on screen until a new one starts.
        messages_.clear();
        chat_stale_ = false;
    }

    if (role_str == "assistant" && !messages_.empty() && messages_.back().role == "assistant") {
        // TTS delivers the answer sentence by sentence: grow one bubble instead of N bubbles.
        messages_.back().text += " ";
        messages_.back().text += text;
        TrimFront(messages_.back().text, kMaxMessageChars);
    } else {
        Message message{role_str, text};
        TrimFront(message.text, kMaxMessageChars);
        messages_.push_back(std::move(message));
    }
    while (messages_.size() > static_cast<size_t>(CONFIG_DIYFOR_DUAL_MAX_MESSAGES)) {
        messages_.pop_front();
    }
    Rebuild();
}

void SecondaryScreen::RemoveChatMessage(const char* role, const char* content) {
    if (content == nullptr) {
        return;
    }
    LvglLock lock;
    if (!lock) {
        return;
    }
    const std::string role_str = role != nullptr ? role : "";
    std::string text = Sanitize(content);
    std::replace(text.begin(), text.end(), '\n', ' ');

    if (role_str == "system") {
        if (system_text_ == text) {
            system_text_.clear();
            Rebuild();
        }
        return;
    }
    for (auto it = messages_.rbegin(); it != messages_.rend(); ++it) {
        if (it->role == role_str && it->text == text) {
            messages_.erase(std::next(it).base());
            Rebuild();
            return;
        }
    }
}

void SecondaryScreen::ClearChatMessages() {
    LvglLock lock;
    if (!lock) {
        return;
    }
#if CONFIG_DIYFOR_DUAL_KEEP_CHAT_ON_CLEAR
    chat_stale_ = !messages_.empty();
    if (!system_text_.empty()) {
        system_text_.clear();
        Rebuild();
    }
#else
    messages_.clear();
    system_text_.clear();
    Rebuild();
#endif
}

std::atomic<SecondaryScreen*> g_screen{nullptr};

}  // namespace

// ------------------------------------------------------------------------------------------
// Public API
// ------------------------------------------------------------------------------------------

void Init() {
    if (g_screen.load() != nullptr) {
        return;
    }
    auto* screen = new SecondaryScreen();
    if (!screen->Init()) {
        ESP_LOGE(TAG, "Secondary screen disabled, continuing with the primary screen only");
        delete screen;
        return;
    }
    g_screen.store(screen);

#if CONFIG_DIYFOR_DUAL_HIDE_PRIMARY_CHAT
    // LcdDisplay hides its subtitle bar; OledDisplay checks PrimaryChatHidden() itself.
    Display* primary = Board::GetInstance().GetDisplay();
    if (primary != nullptr) {
        primary->SetHideSubtitle(true);
    }
#endif
}

bool IsActive() { return g_screen.load() != nullptr; }

bool PrimaryChatHidden() {
#if CONFIG_DIYFOR_DUAL_HIDE_PRIMARY_CHAT
    return g_screen.load() != nullptr;
#else
    return false;
#endif
}

void SetStatus(const char* status) {
    if (auto* screen = g_screen.load()) {
        screen->SetStatus(status);
    }
}

void ShowNotification(const char* notification, int duration_ms) {
    if (auto* screen = g_screen.load()) {
        screen->ShowNotification(notification, duration_ms);
    }
}

void SetChatMessage(const char* role, const char* content) {
    if (auto* screen = g_screen.load()) {
        screen->SetChatMessage(role, content);
    }
}

void RemoveChatMessage(const char* role, const char* content) {
    if (auto* screen = g_screen.load()) {
        screen->RemoveChatMessage(role, content);
    }
}

void ClearChatMessages() {
    if (auto* screen = g_screen.load()) {
        screen->ClearChatMessages();
    }
}

}  // namespace dual_screen
