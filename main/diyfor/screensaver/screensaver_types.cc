#include "screensaver_types.h"

#include <cJSON.h>
#include <algorithm>

namespace diyfor::screensaver {

namespace {

bool IsFarmWaterfowl(const std::string& id) {
    return id == "duck" || id == "mallard" || id == "goose";
}

void ClampSpeciesList(const std::string& scene_id, std::vector<std::string>& list,
                      const char* default_csv, size_t max_items) {
    auto catalog = GetSceneSpeciesCatalog(scene_id);
    if (catalog.empty()) {
        return;
    }
    std::vector<std::string> filtered;
    filtered.reserve(std::min(list.size(), max_items));
    for (const auto& item : list) {
        if (IsValidSpeciesForScene(scene_id, item)) {
            filtered.push_back(item);
            if (filtered.size() >= max_items) {
                break;
            }
        }
    }
    if (filtered.empty()) {
        for (const auto& item : ParseCsvList(default_csv)) {
            if (IsValidSpeciesForScene(scene_id, item)) {
                filtered.push_back(item);
                if (filtered.size() >= max_items) {
                    break;
                }
            }
        }
    }
    if (filtered.empty()) {
        filtered.push_back(catalog.front().id);
    }
    list = std::move(filtered);
}

void SyncFarmCountsFromRoster(ScreensaverConfig& cfg) {
    int c = 0;
    int d = 0;
    for (const auto& id : cfg.farm_species) {
        if (IsFarmWaterfowl(id)) {
            ++d;
        } else {
            ++c;
        }
    }
    cfg.farm_chicken_count = c;
    cfg.farm_duck_count = d;
}

void RebuildFarmRosterFromCounts(ScreensaverConfig& cfg, int land_target, int water_target) {
    land_target = std::clamp(land_target, 0, 12);
    water_target = std::clamp(water_target, 0, 12);
    if (land_target + water_target == 0) {
        land_target = 1;
    }

    static constexpr const char* kLandCycle[] = {"chicken", "rooster", "chick", "turkey"};
    static constexpr const char* kWaterCycle[] = {"duck", "mallard", "goose"};

    std::vector<std::string> land_existing;
    std::vector<std::string> water_existing;
    for (const auto& id : cfg.farm_species) {
        if (IsFarmWaterfowl(id)) {
            water_existing.push_back(id);
        } else {
            land_existing.push_back(id);
        }
    }

    std::vector<std::string> rebuilt;
    rebuilt.reserve(static_cast<size_t>(land_target + water_target));
    for (int i = 0; i < land_target; ++i) {
        if (i < static_cast<int>(land_existing.size())) {
            rebuilt.push_back(land_existing[i]);
        } else {
            rebuilt.push_back(kLandCycle[i % 4]);
        }
    }
    for (int i = 0; i < water_target; ++i) {
        if (i < static_cast<int>(water_existing.size())) {
            rebuilt.push_back(water_existing[i]);
        } else {
            rebuilt.push_back(kWaterCycle[i % 3]);
        }
    }
    cfg.farm_species = std::move(rebuilt);
}

void AddStringArray(cJSON* parent, const char* key, const std::vector<std::string>& items) {
    cJSON* arr = cJSON_AddArrayToObject(parent, key);
    if (!arr)
        return;
    for (const auto& item : items) {
        cJSON_AddItemToArray(arr, cJSON_CreateString(item.c_str()));
    }
}

bool ReadStringArray(cJSON* root, const char* key, std::vector<std::string>& dst) {
    cJSON* arr = cJSON_GetObjectItem(root, key);
    if (!cJSON_IsArray(arr)) {
        return false;
    }
    std::vector<std::string> next;
    cJSON* item = nullptr;
    cJSON_ArrayForEach (item, arr) {
        if (cJSON_IsString(item) && item->valuestring && item->valuestring[0] != '\0') {
            next.emplace_back(item->valuestring);
        }
    }
    if (!next.empty()) {
        dst = std::move(next);
    }
    return true;
}

}  // namespace

std::vector<SpeciesInfo> GetSceneSpeciesCatalog(const std::string& scene_id) {
    if (scene_id == "aquarium") {
        return {
            {"clownfish", "Ca he", "Ca he (Clownfish)", 0xFF6B2B},
            {"blue_tang", "Ca xanh", "Ca xanh (Blue Tang)", 0x1E88E5},
            {"goldfish", "Ca vang", "Ca vang (Goldfish)", 0xFFB300},
            {"neon", "Ca neon", "Ca neon (Reef Neon)", 0x00BFA5},
            {"koi", "Ca Koi", "Ca Koi (Coral Koi)", 0xEF5350},
            {"angelfish", "Than tien", "Ca than tien (Angelfish)", 0xAB47BC},
            {"puffer", "Ca noc", "Ca noc (Pufferfish)", 0xD4A017},
            {"shark", "Ca map", "Ca map mini (Mini Shark)", 0x607D8B},
        };
    }
    if (scene_id == "farm") {
        return {
            {"chicken", "Ga mai", "Ga mai (Hen)", 0xFFE082},
            {"rooster", "Ga trong", "Ga trong (Rooster)", 0xE65100},
            {"chick", "Ga con", "Ga con (Chick)", 0xFFEE58},
            {"duck", "Vit trang", "Vit trang (White Duck)", 0xECEFF1},
            {"mallard", "Vit troi", "Vit troi (Mallard)", 0x2E7D32},
            {"goose", "Ngong", "Ngong trang (Goose)", 0xB0BEC5},
            {"turkey", "Ga tay", "Ga tay (Turkey)", 0x8D6E63},
        };
    }
    if (scene_id == "zoo") {
        return {
            {"lion", "Su tu", "Su tu (Lion)", 0xF59E0B},
            {"tiger", "Ho", "Ho van (Tiger)", 0xEA580C},
            {"elephant", "Voi", "Voi (Elephant)", 0x78909C},
            {"giraffe", "Huou co", "Huou cao co (Giraffe)", 0xFBBF24},
            {"panda", "Gau truc", "Gau truc (Panda)", 0xE2E8F0},
            {"monkey", "Khi", "Khi (Monkey)", 0xA16207},
            {"zebra", "Ngua van", "Ngua van (Zebra)", 0xCBD5E1},
        };
    }
    if (scene_id == "sky") {
        return {
            {"eagle", "Dai bang", "Dai bang (Eagle)", 0x795548},
            {"parrot", "Vet", "Vet nhiet doi (Parrot)", 0xEF4444},
            {"swallow", "Chim en", "Chim en (Swallow)", 0x1E3A8A},
            {"dove", "Bo cau", "Bo cau (Dove)", 0xF8FAFC},
            {"owl", "Cu meo", "Cu meo (Owl)", 0x8D6E63},
            {"flamingo", "Hong hac", "Hong hac (Flamingo)", 0xF472B6},
        };
    }
    return {};
}

bool IsValidSpeciesForScene(const std::string& scene_id, const std::string& species_id) {
    for (const auto& s : GetSceneSpeciesCatalog(scene_id)) {
        if (species_id == s.id) {
            return true;
        }
    }
    return false;
}

std::vector<std::string> ParseCsvList(const std::string& csv) {
    std::vector<std::string> result;
    size_t start = 0;
    while (start < csv.size()) {
        size_t comma = csv.find(',', start);
        if (comma == std::string::npos) {
            comma = csv.size();
        }
        std::string token = csv.substr(start, comma - start);
        while (!token.empty() && token.front() == ' ')
            token.erase(token.begin());
        while (!token.empty() && token.back() == ' ')
            token.pop_back();
        if (!token.empty()) {
            result.push_back(std::move(token));
        }
        start = comma + 1;
    }
    return result;
}

std::string SanitizeMdnsHostname(const std::string& raw) {
    std::string s;
    s.reserve(raw.size());
    for (char c : raw) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-') {
            s.push_back(c);
        } else if (c == '.' || c == '_' || c == ' ') {
            // "xiaozhi-1.local" -> stop at the first dot; '_' and ' ' become '-'
            if (c == '.') {
                break;
            }
            s.push_back('-');
        }
    }
    while (!s.empty() && s.front() == '-') {
        s.erase(s.begin());
    }
    while (!s.empty() && s.back() == '-') {
        s.pop_back();
    }
    if (s.size() > 32) {
        s.resize(32);
        while (!s.empty() && s.back() == '-') {
            s.pop_back();
        }
    }
    return s.empty() ? std::string(DIYFOR_SS_DEFAULT_MDNS_HOSTNAME) : s;
}

std::string SanitizeBoardName(const std::string& raw) {
    std::string s;
    for (char c : raw) {
        if (static_cast<unsigned char>(c) >= 0x20 && c != 0x7F && c != '"' && c != '\\') {
            s.push_back(c);
        }
    }
    while (!s.empty() && s.front() == ' ') {
        s.erase(s.begin());
    }
    while (!s.empty() && s.back() == ' ') {
        s.pop_back();
    }
    if (s.size() > 24) {
        s.resize(24);
        // do not cut a UTF-8 sequence in half
        while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) {
            s.pop_back();
        }
        if (!s.empty() && (static_cast<unsigned char>(s.back()) & 0x80)) {
            s.pop_back();
        }
    }
    return s.empty() ? std::string(DIYFOR_SS_DEFAULT_BOARD_NAME) : s;
}

void ScreensaverConfig::Clamp() {
    mdns_hostname = SanitizeMdnsHostname(mdns_hostname);
    board_name = SanitizeBoardName(board_name);
    idle_timeout_sec = std::clamp(idle_timeout_sec, 0, 600);
    fps = std::clamp(fps, 10, 30);

    aq_fish_speed = std::clamp(aq_fish_speed, 40, 200);
    aq_seaweed_count = std::clamp(aq_seaweed_count, 1, 14);
    ClampSpeciesList("aquarium", aq_species, DIYFOR_SS_DEFAULT_AQ_SPECIES, 16);
    aq_fish_count = static_cast<int>(aq_species.size());

    farm_speed = std::clamp(farm_speed, 40, 200);
    ClampSpeciesList("farm", farm_species, DIYFOR_SS_DEFAULT_FARM_SPECIES, 16);
    SyncFarmCountsFromRoster(*this);

    zoo_speed = std::clamp(zoo_speed, 40, 200);
    ClampSpeciesList("zoo", zoo_species, DIYFOR_SS_DEFAULT_ZOO_SPECIES, 14);

    sky_speed = std::clamp(sky_speed, 40, 200);
    ClampSpeciesList("sky", sky_species, DIYFOR_SS_DEFAULT_SKY_SPECIES, 14);

    if (lcd_scene != "aquarium" && lcd_scene != "farm" && lcd_scene != "zoo" &&
        lcd_scene != "sky" && lcd_scene != "none") {
        lcd_scene = "aquarium";
    }
    if (aq_wallpaper != "tropical_reef" && aq_wallpaper != "sunset_lagoon" &&
        aq_wallpaper != "deep_ocean" && aq_wallpaper != "emerald_pond") {
        aq_wallpaper = "tropical_reef";
    }
    if (farm_wallpaper != "sunny_meadow" && farm_wallpaper != "golden_sunset" &&
        farm_wallpaper != "starry_night" && farm_wallpaper != "spring_blossom") {
        farm_wallpaper = "sunny_meadow";
    }
    if (farm_weather != "clear" && farm_weather != "breeze" && farm_weather != "petals" &&
        farm_weather != "fireflies") {
        farm_weather = "breeze";
    }
    if (zoo_wallpaper != "safari_savanna" && zoo_wallpaper != "bamboo_forest" &&
        zoo_wallpaper != "tropical_jungle" && zoo_wallpaper != "moonlit_safari") {
        zoo_wallpaper = "safari_savanna";
    }
    if (zoo_weather != "clear" && zoo_weather != "breeze" && zoo_weather != "petals" &&
        zoo_weather != "fireflies") {
        zoo_weather = "breeze";
    }
    if (sky_wallpaper != "blue_sky" && sky_wallpaper != "golden_dusk" &&
        sky_wallpaper != "aurora_night" && sky_wallpaper != "rainbow_morning") {
        sky_wallpaper = "blue_sky";
    }
    if (sky_weather != "clear" && sky_weather != "breeze" && sky_weather != "sparkles" &&
        sky_weather != "rain") {
        sky_weather = "breeze";
    }
}

std::string ConfigToJson(const ScreensaverConfig& cfg) {
    cJSON* root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "enabled", cfg.enabled);
    cJSON_AddStringToObject(root, "lcd_scene", cfg.lcd_scene.c_str());
    cJSON_AddStringToObject(root, "oled_scene", cfg.oled_scene.c_str());
    cJSON_AddNumberToObject(root, "idle_timeout_sec", cfg.idle_timeout_sec);
    cJSON_AddNumberToObject(root, "fps", cfg.fps);
    cJSON_AddBoolToObject(root, "show_clock", cfg.show_clock);
    cJSON_AddBoolToObject(root, "show_hud", cfg.show_hud);
    cJSON_AddBoolToObject(root, "touch_to_wake", cfg.touch_to_wake);
    cJSON_AddStringToObject(root, "mdns_hostname", cfg.mdns_hostname.c_str());
    cJSON_AddStringToObject(root, "board_name", cfg.board_name.c_str());

    cJSON_AddStringToObject(root, "aq_wallpaper", cfg.aq_wallpaper.c_str());
    cJSON_AddNumberToObject(root, "aq_fish_count", cfg.aq_fish_count);
    cJSON_AddNumberToObject(root, "aq_fish_speed", cfg.aq_fish_speed);
    cJSON_AddNumberToObject(root, "aq_seaweed_count", cfg.aq_seaweed_count);
    cJSON_AddBoolToObject(root, "aq_bubbles", cfg.aq_bubbles);
    cJSON_AddBoolToObject(root, "aq_light_rays", cfg.aq_light_rays);
    AddStringArray(root, "aq_species", cfg.aq_species);

    cJSON_AddStringToObject(root, "farm_wallpaper", cfg.farm_wallpaper.c_str());
    cJSON_AddNumberToObject(root, "farm_chicken_count", cfg.farm_chicken_count);
    cJSON_AddNumberToObject(root, "farm_duck_count", cfg.farm_duck_count);
    cJSON_AddNumberToObject(root, "farm_speed", cfg.farm_speed);
    cJSON_AddBoolToObject(root, "farm_show_pond", cfg.farm_show_pond);
    cJSON_AddStringToObject(root, "farm_weather", cfg.farm_weather.c_str());
    AddStringArray(root, "farm_species", cfg.farm_species);

    cJSON_AddStringToObject(root, "zoo_wallpaper", cfg.zoo_wallpaper.c_str());
    cJSON_AddNumberToObject(root, "zoo_speed", cfg.zoo_speed);
    cJSON_AddBoolToObject(root, "zoo_show_trees", cfg.zoo_show_trees);
    cJSON_AddStringToObject(root, "zoo_weather", cfg.zoo_weather.c_str());
    AddStringArray(root, "zoo_species", cfg.zoo_species);

    cJSON_AddStringToObject(root, "sky_wallpaper", cfg.sky_wallpaper.c_str());
    cJSON_AddNumberToObject(root, "sky_speed", cfg.sky_speed);
    cJSON_AddBoolToObject(root, "sky_show_clouds", cfg.sky_show_clouds);
    cJSON_AddStringToObject(root, "sky_weather", cfg.sky_weather.c_str());
    AddStringArray(root, "sky_species", cfg.sky_species);

    char* printed = cJSON_PrintUnformatted(root);
    std::string out = printed ? printed : "{}";
    if (printed)
        cJSON_free(printed);
    cJSON_Delete(root);
    return out;
}

bool ApplyJsonToConfig(const std::string& json_str, ScreensaverConfig& cfg, std::string* error) {
    cJSON* root = cJSON_Parse(json_str.c_str());
    if (!root || !cJSON_IsObject(root)) {
        if (root)
            cJSON_Delete(root);
        if (error)
            *error = "Invalid JSON object";
        return false;
    }

    auto read_bool = [&](const char* key, bool& dst) {
        cJSON* v = cJSON_GetObjectItem(root, key);
        if (cJSON_IsBool(v))
            dst = cJSON_IsTrue(v);
    };
    auto read_int = [&](const char* key, int& dst) {
        cJSON* v = cJSON_GetObjectItem(root, key);
        if (cJSON_IsNumber(v))
            dst = v->valueint;
    };
    auto read_str = [&](const char* key, std::string& dst) {
        cJSON* v = cJSON_GetObjectItem(root, key);
        if (cJSON_IsString(v) && v->valuestring)
            dst = v->valuestring;
    };

    read_bool("enabled", cfg.enabled);
    read_str("lcd_scene", cfg.lcd_scene);
    // Convenience alias "scene" sets lcd_scene
    read_str("scene", cfg.lcd_scene);
    read_str("oled_scene", cfg.oled_scene);
    read_int("idle_timeout_sec", cfg.idle_timeout_sec);
    read_int("fps", cfg.fps);
    read_bool("show_clock", cfg.show_clock);
    read_bool("show_hud", cfg.show_hud);
    read_bool("touch_to_wake", cfg.touch_to_wake);
    read_str("mdns_hostname", cfg.mdns_hostname);
    read_str("board_name", cfg.board_name);

    read_str("aq_wallpaper", cfg.aq_wallpaper);
    read_int("aq_fish_speed", cfg.aq_fish_speed);
    read_int("aq_seaweed_count", cfg.aq_seaweed_count);
    read_bool("aq_bubbles", cfg.aq_bubbles);
    read_bool("aq_light_rays", cfg.aq_light_rays);
    const bool has_aq_species = ReadStringArray(root, "aq_species", cfg.aq_species);
    if (!has_aq_species) {
        cJSON* fc = cJSON_GetObjectItem(root, "aq_fish_count");
        if (cJSON_IsNumber(fc)) {
            int target = std::clamp(fc->valueint, 1, 16);
            auto catalog = GetSceneSpeciesCatalog("aquarium");
            while (static_cast<int>(cfg.aq_species.size()) < target && !catalog.empty()) {
                cfg.aq_species.push_back(catalog[cfg.aq_species.size() % catalog.size()].id);
            }
            if (static_cast<int>(cfg.aq_species.size()) > target) {
                cfg.aq_species.resize(static_cast<size_t>(target));
            }
        }
    }

    read_str("farm_wallpaper", cfg.farm_wallpaper);
    read_int("farm_speed", cfg.farm_speed);
    read_bool("farm_show_pond", cfg.farm_show_pond);
    read_str("farm_weather", cfg.farm_weather);
    const bool has_farm_species = ReadStringArray(root, "farm_species", cfg.farm_species);
    if (!has_farm_species) {
        cJSON* cc = cJSON_GetObjectItem(root, "farm_chicken_count");
        cJSON* dc = cJSON_GetObjectItem(root, "farm_duck_count");
        if (cJSON_IsNumber(cc) || cJSON_IsNumber(dc)) {
            SyncFarmCountsFromRoster(cfg);
            int land_target = cJSON_IsNumber(cc) ? cc->valueint : cfg.farm_chicken_count;
            int water_target = cJSON_IsNumber(dc) ? dc->valueint : cfg.farm_duck_count;
            RebuildFarmRosterFromCounts(cfg, land_target, water_target);
        }
    }

    read_str("zoo_wallpaper", cfg.zoo_wallpaper);
    read_int("zoo_speed", cfg.zoo_speed);
    read_bool("zoo_show_trees", cfg.zoo_show_trees);
    read_str("zoo_weather", cfg.zoo_weather);
    ReadStringArray(root, "zoo_species", cfg.zoo_species);

    read_str("sky_wallpaper", cfg.sky_wallpaper);
    read_int("sky_speed", cfg.sky_speed);
    read_bool("sky_show_clouds", cfg.sky_show_clouds);
    read_str("sky_weather", cfg.sky_weather);
    ReadStringArray(root, "sky_species", cfg.sky_species);

    cfg.Clamp();
    cJSON_Delete(root);
    return true;
}

}  // namespace diyfor::screensaver