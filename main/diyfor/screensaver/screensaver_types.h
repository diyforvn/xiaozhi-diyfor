#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "screensaver_defaults.h"

namespace diyfor::screensaver {

enum class ScreensaverBranch {
    kLcd,
    kOled,
};

enum class InteractionAction {
    kFeed,
    kTease,
    kAddEntity,
    kRemoveEntity,
};

struct ScreensaverInfo {
    const char* id;
    const char* display_name;
    const char* description;
    ScreensaverBranch branch;
};

struct SpeciesInfo {
    const char* id;
    const char* label;         // ASCII label safe for LVGL default font
    const char* display_name;  // Full display name
    uint32_t preview_color;
};

std::vector<SpeciesInfo> GetSceneSpeciesCatalog(const std::string& scene_id);
bool IsValidSpeciesForScene(const std::string& scene_id, const std::string& species_id);
std::vector<std::string> ParseCsvList(const std::string& csv);

// Normalises a user supplied mDNS host name: lower-case [a-z0-9-], no ".local" suffix,
// 1..32 chars. Falls back to DIYFOR_SS_DEFAULT_MDNS_HOSTNAME when nothing valid remains.
std::string SanitizeMdnsHostname(const std::string& raw);
// Trims control characters and limits the board display name to 24 bytes.
std::string SanitizeBoardName(const std::string& raw);

struct ScreensaverConfig {
    bool enabled = DIYFOR_SS_DEFAULT_ENABLED;
    std::string lcd_scene =
        DIYFOR_SS_DEFAULT_LCD_SCENE;  // "aquarium", "farm", "zoo", "sky", "none"
    std::string oled_scene = DIYFOR_SS_DEFAULT_OLED_SCENE;      // reserved for OLED branch
    int idle_timeout_sec = DIYFOR_SS_DEFAULT_IDLE_TIMEOUT_SEC;  // 0..600 (0 = immediate)
    int fps = DIYFOR_SS_DEFAULT_FPS;                            // 10..30
    bool show_clock = DIYFOR_SS_DEFAULT_SHOW_CLOCK;
    bool show_hud = DIYFOR_SS_DEFAULT_SHOW_HUD;
    bool touch_to_wake = DIYFOR_SS_DEFAULT_TOUCH_TO_WAKE;

    // Network identity (Step 2). Change mdns_hostname to e.g. "xiaozhi-1" / "xiaozhi-2" so two
    // boards on the same LAN are reachable as xiaozhi-1.local and xiaozhi-2.local.
    std::string mdns_hostname = DIYFOR_SS_DEFAULT_MDNS_HOSTNAME;
    std::string board_name = DIYFOR_SS_DEFAULT_BOARD_NAME;

    // Aquarium parameters
    std::string aq_wallpaper =
        DIYFOR_SS_DEFAULT_AQ_WALLPAPER;  // tropical_reef, sunset_lagoon, deep_ocean, emerald_pond
    int aq_fish_count = DIYFOR_SS_DEFAULT_AQ_FISH_COUNT;        // 1..16 (synced with aq_species)
    int aq_fish_speed = DIYFOR_SS_DEFAULT_AQ_FISH_SPEED;        // 40..200 (%)
    int aq_seaweed_count = DIYFOR_SS_DEFAULT_AQ_SEAWEED_COUNT;  // 1..14
    bool aq_bubbles = DIYFOR_SS_DEFAULT_AQ_BUBBLES;
    bool aq_light_rays = DIYFOR_SS_DEFAULT_AQ_LIGHT_RAYS;
    std::vector<std::string> aq_species = ParseCsvList(DIYFOR_SS_DEFAULT_AQ_SPECIES);

    // Farm parameters
    std::string farm_wallpaper = DIYFOR_SS_DEFAULT_FARM_WALLPAPER;  // sunny_meadow, golden_sunset,
                                                                    // starry_night, spring_blossom
    int farm_chicken_count = DIYFOR_SS_DEFAULT_FARM_CHICKEN_COUNT;  // synced from farm_species
    int farm_duck_count = DIYFOR_SS_DEFAULT_FARM_DUCK_COUNT;        // synced from farm_species
    int farm_speed = DIYFOR_SS_DEFAULT_FARM_SPEED;                  // 40..200 (%)
    bool farm_show_pond = DIYFOR_SS_DEFAULT_FARM_SHOW_POND;
    std::string farm_weather = DIYFOR_SS_DEFAULT_FARM_WEATHER;  // clear, breeze, petals, fireflies
    std::vector<std::string> farm_species = ParseCsvList(DIYFOR_SS_DEFAULT_FARM_SPECIES);

    // Zoo parameters
    std::string zoo_wallpaper = DIYFOR_SS_DEFAULT_ZOO_WALLPAPER;  // safari_savanna, bamboo_forest,
                                                                  // tropical_jungle, moonlit_safari
    int zoo_speed = DIYFOR_SS_DEFAULT_ZOO_SPEED;                  // 40..200 (%)
    bool zoo_show_trees = DIYFOR_SS_DEFAULT_ZOO_SHOW_TREES;
    std::string zoo_weather = DIYFOR_SS_DEFAULT_ZOO_WEATHER;  // clear, breeze, petals, fireflies
    std::vector<std::string> zoo_species = ParseCsvList(DIYFOR_SS_DEFAULT_ZOO_SPECIES);

    // Sky parameters
    std::string sky_wallpaper =
        DIYFOR_SS_DEFAULT_SKY_WALLPAPER;  // blue_sky, golden_dusk, aurora_night, rainbow_morning
    int sky_speed = DIYFOR_SS_DEFAULT_SKY_SPEED;  // 40..200 (%)
    bool sky_show_clouds = DIYFOR_SS_DEFAULT_SKY_SHOW_CLOUDS;
    std::string sky_weather = DIYFOR_SS_DEFAULT_SKY_WEATHER;  // clear, breeze, sparkles, rain
    std::vector<std::string> sky_species = ParseCsvList(DIYFOR_SS_DEFAULT_SKY_SPECIES);

    void Clamp();
};

std::string ConfigToJson(const ScreensaverConfig& cfg);
bool ApplyJsonToConfig(const std::string& json_str, ScreensaverConfig& cfg,
                       std::string* error = nullptr);

}  // namespace diyfor::screensaver