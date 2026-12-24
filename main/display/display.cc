#include "display.h"
#include <esp_err.h>
#include <esp_log.h>
#include <cstdlib>
#include <cstring>
#include <string>
#include "application.h"
#include "assets/lang_config.h"
#include "audio_codec.h"
#include "board.h"
#include "lvgl_display/lvgl_image.h"
#include "settings.h"

#ifdef CONFIG_DIYFOR_DUAL_SCREEN_ENABLE
#include "diyfor/dual_screen/dual_screen.h"
#endif

#define TAG "Display"

Display::Display() {}

Display::~Display() {}

void Display::SetPreviewImage(std::unique_ptr<LvglImage> image) {}

void Display::SetStatus(const char* status) {
#ifdef CONFIG_DIYFOR_DUAL_SCREEN_ENABLE
    dual_screen::SetStatus(status);
#endif
    ESP_LOGW(TAG, "SetStatus: %s", status);
}

void Display::ShowNotification(const std::string& notification, int duration_ms) {
    ShowNotification(notification.c_str(), duration_ms);
}

void Display::ShowNotification(const char* notification, int duration_ms) {
#ifdef CONFIG_DIYFOR_DUAL_SCREEN_ENABLE
    dual_screen::ShowNotification(notification, duration_ms);
#endif
    ESP_LOGW(TAG, "ShowNotification: %s", notification);
}

void Display::UpdateStatusBar(bool update_all) {}

bool Display::SetEmotion(const char* emotion) {
    // The base class has nothing to render with, so the emotion was never set.
    ESP_LOGW(TAG, "SetEmotion: %s", emotion);
    return false;
}

void Display::SetChatMessage(const char* role, const char* content) {
#ifdef CONFIG_DIYFOR_DUAL_SCREEN_ENABLE
    dual_screen::SetChatMessage(role, content);
#endif
    ESP_LOGW(TAG, "Role:%s", role);
    ESP_LOGW(TAG, "     %s", content);
}

void Display::ClearChatMessages() {
#ifdef CONFIG_DIYFOR_DUAL_SCREEN_ENABLE
    dual_screen::ClearChatMessages();
#endif
    // Default empty implementation, override in subclasses if needed
}

void Display::SetTheme(Theme* theme) {
    current_theme_ = theme;
    Settings settings("display", true);
    settings.SetString("theme", theme->name());
}

void Display::SetPowerSaveMode(bool on) { ESP_LOGW(TAG, "SetPowerSaveMode: %d", on); }
