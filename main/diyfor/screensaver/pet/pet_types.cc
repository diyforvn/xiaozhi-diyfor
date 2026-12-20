#include "pet_types.h"

#include <cJSON.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#include "../screensaver_types.h"

namespace diyfor::screensaver::pet {

namespace {

struct SkillDef {
    const char* id;
    const char* name;
    int power;
    int cooldown;
    const char* effect;
    int unlock;
};

// ---- species specific skills (names follow the Step 2 roadmap) -------------------------------
constexpr SkillDef kShark[] = {
    {"bite", "Cắn Xé", 28, 0, "damage", 1},
    {"frenzy", "Cuồng Nộ Biển Sâu", 25, 3, "buff_atk", 3},
    {"tsunami", "Sóng Thần", 60, 3, "damage", 5},
};
constexpr SkillDef kPuffer[] = {
    {"spike_puff", "Phồng Gai", 30, 2, "reflect", 1},
    {"toxic_bubble", "Bong Bóng Độc", 25, 3, "debuff_atk", 3},
    {"inflate_burst", "Nổ Phồng", 50, 3, "damage", 5},
};
constexpr SkillDef kRooster[] = {
    {"crow", "Gáy Vang", 25, 3, "buff_atk", 1},
    {"flurry_peck", "Mổ Liên Hoàn", 35, 1, "damage", 3},
    {"steel_spur", "Cựa Thép", 55, 3, "crit", 5},
};
constexpr SkillDef kGoose[] = {
    {"thunder_wing", "Cánh Vỗ Sấm", 30, 0, "damage", 1},
    {"chase", "Rượt Đuổi", 22, 3, "stun", 3},
    {"wing_gale", "Bão Lông", 50, 3, "damage", 5},
};
constexpr SkillDef kTurkey[] = {
    {"tail_fan", "Xòe Đuôi Hù Dọa", 20, 3, "debuff_def", 1},
    {"gobble_charge", "Húc Đầu", 32, 0, "damage", 3},
    {"feather_guard", "Giáp Lông Vũ", 35, 3, "shield", 5},
};
constexpr SkillDef kLion[] = {
    {"roar", "Gầm Vang Thảo Nguyên", 25, 3, "debuff_atk", 1},
    {"pounce", "Vồ Mồi", 45, 2, "damage", 3},
    {"king_charge", "Vua Thảo Nguyên", 60, 3, "damage", 5},
};
constexpr SkillDef kElephant[] = {
    {"stomp", "Giẫm Đạp", 38, 1, "damage", 1},
    {"water_spray", "Vòi Nước", 22, 3, "stun", 3},
    {"thick_hide", "Da Dày", 40, 3, "shield", 5},
};
constexpr SkillDef kMonkey[] = {
    {"fruit_throw", "Ném Trái Cây", 24, 0, "damage", 1},
    {"dodge_leap", "Nhảy Né", 0, 3, "evade", 3},
    {"banana_barrage", "Mưa Chuối", 45, 3, "damage", 5},
};
constexpr SkillDef kEagle[] = {
    {"dive", "Bổ Nhào", 35, 1, "crit", 1},
    {"wing_storm", "Bão Cánh", 48, 2, "damage", 3},
    {"sky_hunt", "Săn Từ Trên Cao", 58, 3, "pierce", 5},
};
constexpr SkillDef kOwl[] = {
    {"night_sight", "Nhìn Xuyên Đêm", 28, 1, "pierce", 1},
    {"silent_claw", "Móng Vuốt Im Lặng", 42, 2, "crit", 3},
    {"moon_gaze", "Ánh Trăng", 30, 3, "stun", 5},
};

// ---- generic skills for species that have no dedicated set ----------------------------------
constexpr SkillDef kAquaGeneric[] = {
    {"tail_whirl", "Đuôi Xoáy", 26, 0, "damage", 1},
    {"coral_dance", "Vũ Điệu San Hô", 30, 3, "heal", 3},
    {"reef_pulse", "Xung San Hô", 45, 3, "damage", 5},
};
constexpr SkillDef kFarmGeneric[] = {
    {"peck_strike", "Mổ Mạnh", 26, 0, "damage", 1},
    {"flock_call", "Gọi Bầy", 30, 3, "shield", 3},
    {"feather_guard", "Giáp Lông Vũ", 35, 3, "shield", 5},
};
constexpr SkillDef kZooGeneric[] = {
    {"claw_swipe", "Vuốt Chộp", 26, 0, "damage", 1},
    {"wild_charge", "Húc Hoang Dã", 40, 2, "damage", 3},
    {"stand_guard", "Thế Thủ", 35, 3, "shield", 5},
};
constexpr SkillDef kSkyGeneric[] = {
    {"air_slash", "Cắt Gió", 26, 0, "damage", 1},
    {"gust_guard", "Gió Chắn", 30, 3, "shield", 3},
    {"cloud_dive", "Lao Mây", 45, 3, "crit", 5},
};

// ---- one ultimate per biome, shared by every species, unlocked at Lv8 -----------------------
constexpr SkillDef kAquaUltimate = {"maelstrom", "Xoáy Nước Thần", 80, 4, "damage", 8};
constexpr SkillDef kFarmUltimate = {"dawn_fury", "Bình Minh Rực Lửa", 75, 4, "damage", 8};
constexpr SkillDef kZooUltimate = {"wild_king", "Chúa Tể Muôn Loài", 80, 4, "damage", 8};
constexpr SkillDef kSkyUltimate = {"tempest_dive", "Bão Trời", 78, 4, "damage", 8};

struct SpeciesRow {
    const char* scene;
    const char* species;
    BaseStats base;
};

constexpr SpeciesRow kSpecies[] = {
    {"aquarium", "clownfish", {95, 14, 9, 15}},
    {"aquarium", "blue_tang", {95, 13, 10, 16}},
    {"aquarium", "goldfish", {100, 12, 11, 12}},
    {"aquarium", "neon", {85, 13, 8, 18}},
    {"aquarium", "koi", {105, 14, 11, 12}},
    {"aquarium", "angelfish", {95, 15, 9, 15}},
    {"aquarium", "puffer", {105, 12, 16, 9}},
    {"aquarium", "shark", {110, 18, 10, 14}},
    {"farm", "chicken", {100, 13, 11, 12}},
    {"farm", "rooster", {100, 16, 11, 13}},
    {"farm", "chick", {80, 11, 8, 16}},
    {"farm", "duck", {100, 13, 11, 12}},
    {"farm", "mallard", {98, 14, 10, 14}},
    {"farm", "goose", {108, 15, 12, 11}},
    {"farm", "turkey", {112, 15, 13, 10}},
    {"zoo", "lion", {115, 18, 12, 12}},
    {"zoo", "tiger", {112, 19, 11, 14}},
    {"zoo", "elephant", {135, 16, 17, 7}},
    {"zoo", "giraffe", {120, 14, 12, 12}},
    {"zoo", "panda", {125, 15, 15, 9}},
    {"zoo", "monkey", {100, 14, 9, 17}},
    {"zoo", "zebra", {108, 14, 11, 16}},
    {"sky", "eagle", {95, 17, 9, 19}},
    {"sky", "parrot", {90, 14, 9, 17}},
    {"sky", "swallow", {82, 12, 8, 21}},
    {"sky", "dove", {90, 11, 10, 17}},
    {"sky", "owl", {95, 16, 10, 16}},
    {"sky", "flamingo", {100, 13, 11, 14}},
};

template <size_t N>
void Append(std::vector<const SkillDef*>& out, const SkillDef (&arr)[N]) {
    for (const auto& d : arr) {
        out.push_back(&d);
    }
}

std::vector<const SkillDef*> SkillDefsFor(const std::string& scene, const std::string& species) {
    std::vector<const SkillDef*> out;
    if (scene == "aquarium") {
        if (species == "shark") {
            Append(out, kShark);
        } else if (species == "puffer") {
            Append(out, kPuffer);
        } else {
            Append(out, kAquaGeneric);
        }
        out.push_back(&kAquaUltimate);
    } else if (scene == "farm") {
        if (species == "rooster") {
            Append(out, kRooster);
        } else if (species == "goose") {
            Append(out, kGoose);
        } else if (species == "turkey") {
            Append(out, kTurkey);
        } else {
            Append(out, kFarmGeneric);
        }
        out.push_back(&kFarmUltimate);
    } else if (scene == "zoo") {
        if (species == "lion") {
            Append(out, kLion);
        } else if (species == "elephant") {
            Append(out, kElephant);
        } else if (species == "monkey") {
            Append(out, kMonkey);
        } else {
            Append(out, kZooGeneric);
        }
        out.push_back(&kZooUltimate);
    } else if (scene == "sky") {
        if (species == "eagle") {
            Append(out, kEagle);
        } else if (species == "owl") {
            Append(out, kOwl);
        } else {
            Append(out, kSkyGeneric);
        }
        out.push_back(&kSkyUltimate);
    }
    return out;
}

PetSkill ToSkill(const SkillDef& d) {
    PetSkill s;
    s.id = d.id;
    s.name = d.name;
    s.power = d.power;
    s.cooldown_turns = d.cooldown;
    s.effect = d.effect;
    s.unlock_level = d.unlock;
    return s;
}

int SceneIndex(const std::string& scene) {
    if (scene == "aquarium") return 0;
    if (scene == "farm") return 1;
    if (scene == "zoo") return 2;
    if (scene == "sky") return 3;
    return -1;
}

}  // namespace

std::vector<PetSkill> GetSpeciesSkills(const std::string& scene_id, const std::string& species_id) {
    std::vector<PetSkill> out;
    for (const SkillDef* d : SkillDefsFor(scene_id, species_id)) {
        out.push_back(ToSkill(*d));
    }
    std::stable_sort(out.begin(), out.end(), [](const PetSkill& a, const PetSkill& b) {
        return a.unlock_level < b.unlock_level;
    });
    return out;
}

std::vector<std::string> GetUnlockedSkillIds(const std::string& scene_id,
                                             const std::string& species_id, int level) {
    std::vector<std::string> ids;
    for (const auto& s : GetSpeciesSkills(scene_id, species_id)) {
        if (s.unlock_level <= level) {
            ids.push_back(s.id);
        }
    }
    return ids;
}

bool FindSkill(const std::string& scene_id, const std::string& species_id,
               const std::string& skill_id, PetSkill* out) {
    for (const auto& s : GetSpeciesSkills(scene_id, species_id)) {
        if (s.id == skill_id) {
            if (out) {
                *out = s;
            }
            return true;
        }
    }
    return false;
}

BaseStats GetBaseStats(const std::string& scene_id, const std::string& species_id) {
    for (const auto& row : kSpecies) {
        if (scene_id == row.scene && species_id == row.species) {
            return row.base;
        }
    }
    return {100, 15, 10, 12};
}

int XpToNextLevel(int level) { return std::max(1, level) * 100; }

PetProfile MakeNewPet(const std::string& uid, const std::string& scene_id,
                      const std::string& species_id) {
    PetProfile p;
    p.uid = uid;
    p.scene_id = scene_id;
    p.species_id = species_id;
    p.nickname = SpeciesLabel(scene_id, species_id);
    BaseStats b = GetBaseStats(scene_id, species_id);
    p.hp_max = b.hp;
    p.atk = b.atk;
    p.def = b.def;
    p.spd = b.spd;
    RefreshUnlockedSkills(p);
    return p;
}

void RefreshUnlockedSkills(PetProfile& pet) {
    pet.unlocked_skills = GetUnlockedSkillIds(pet.scene_id, pet.species_id, pet.level);
}

void ClampPet(PetProfile& pet) {
    pet.level = std::clamp(pet.level, 1, kMaxLevel);
    pet.xp = std::max(0, pet.xp);
    pet.hp_max = std::clamp(pet.hp_max, 1, 9999);
    pet.atk = std::clamp(pet.atk, 1, 999);
    pet.def = std::clamp(pet.def, 1, 999);
    pet.spd = std::clamp(pet.spd, 1, 999);
    pet.energy = std::clamp(pet.energy, 0, 100);
    pet.mood = std::clamp(pet.mood, 0, 100);
    pet.wins = std::max(0, pet.wins);
    pet.losses = std::max(0, pet.losses);
    if (pet.nickname.size() > 24) {
        pet.nickname.resize(24);
        while (!pet.nickname.empty() &&
               (static_cast<unsigned char>(pet.nickname.back()) & 0xC0) == 0x80) {
            pet.nickname.pop_back();
        }
        if (!pet.nickname.empty() && (static_cast<unsigned char>(pet.nickname.back()) & 0x80)) {
            pet.nickname.pop_back();
        }
    }
}

LevelUpInfo AddXp(PetProfile& pet, int xp) {
    LevelUpInfo info;
    if (xp <= 0 || pet.level >= kMaxLevel) {
        return info;
    }
    const std::vector<std::string> before = pet.unlocked_skills;
    pet.xp += xp;
    while (pet.level < kMaxLevel && pet.xp >= XpToNextLevel(pet.level)) {
        pet.xp -= XpToNextLevel(pet.level);
        ++pet.level;
        ++info.levels_gained;
        pet.hp_max += kGrowthHp;
        pet.atk += kGrowthAtk;
        pet.def += kGrowthDef;
        pet.spd += kGrowthSpd;
    }
    if (pet.level >= kMaxLevel) {
        pet.xp = 0;
    }
    if (info.levels_gained > 0) {
        ClampPet(pet);
        RefreshUnlockedSkills(pet);
        for (const auto& id : pet.unlocked_skills) {
            if (std::find(before.begin(), before.end(), id) == before.end()) {
                info.new_skills.push_back(id);
            }
        }
    }
    return info;
}

std::string SkillAsciiName(const std::string& skill_id) {
    if (skill_id == "tackle") {
        return "Tackle";
    }
    std::string out;
    bool up = true;
    for (char c : skill_id) {
        if (c == '_') {
            out.push_back(' ');
            up = true;
        } else {
            out.push_back(up ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c);
            up = false;
        }
    }
    return out;
}

std::string ToAscii(const std::string& s, size_t max_len) {
    std::string out;
    for (char c : s) {
        unsigned char u = static_cast<unsigned char>(c);
        if (u >= 0x20 && u < 0x7F) {
            out.push_back(c);
        }
        if (out.size() >= max_len) {
            break;
        }
    }
    return out;
}

std::string SpeciesLabel(const std::string& scene_id, const std::string& species_id) {
    for (const auto& sp : GetSceneSpeciesCatalog(scene_id)) {
        if (species_id == sp.id) {
            return sp.label;
        }
    }
    return species_id;
}

uint32_t SpeciesColor(const std::string& scene_id, const std::string& species_id) {
    for (const auto& sp : GetSceneSpeciesCatalog(scene_id)) {
        if (species_id == sp.id) {
            return sp.preview_color;
        }
    }
    return 0xFFFFFF;
}

double BiomeMultiplier(const std::string& attacker_scene, const std::string& defender_scene) {
    int a = SceneIndex(attacker_scene);
    int d = SceneIndex(defender_scene);
    if (a < 0 || d < 0) {
        return 1.0;
    }
    return ((a + 1) % 4 == d) ? 1.15 : 1.0;
}

std::string PetToStorageJson(const PetProfile& pet) {
    cJSON* o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "u", pet.uid.c_str());
    cJSON_AddStringToObject(o, "n", pet.nickname.c_str());
    cJSON_AddStringToObject(o, "sc", pet.scene_id.c_str());
    cJSON_AddStringToObject(o, "sp", pet.species_id.c_str());
    cJSON_AddNumberToObject(o, "lv", pet.level);
    cJSON_AddNumberToObject(o, "xp", pet.xp);
    cJSON_AddNumberToObject(o, "hp", pet.hp_max);
    cJSON_AddNumberToObject(o, "a", pet.atk);
    cJSON_AddNumberToObject(o, "d", pet.def);
    cJSON_AddNumberToObject(o, "s", pet.spd);
    cJSON_AddNumberToObject(o, "en", pet.energy);
    cJSON_AddNumberToObject(o, "md", pet.mood);
    cJSON_AddNumberToObject(o, "w", pet.wins);
    cJSON_AddNumberToObject(o, "l", pet.losses);
    char* printed = cJSON_PrintUnformatted(o);
    std::string out = printed ? printed : "{}";
    if (printed) {
        cJSON_free(printed);
    }
    cJSON_Delete(o);
    return out;
}

bool PetFromStorageJson(const std::string& json, PetProfile& pet) {
    cJSON* o = cJSON_Parse(json.c_str());
    if (!o || !cJSON_IsObject(o)) {
        if (o) {
            cJSON_Delete(o);
        }
        return false;
    }
    auto str = [&](const char* k, std::string& dst) {
        cJSON* v = cJSON_GetObjectItem(o, k);
        if (cJSON_IsString(v) && v->valuestring) {
            dst = v->valuestring;
        }
    };
    auto num = [&](const char* k, int& dst) {
        cJSON* v = cJSON_GetObjectItem(o, k);
        if (cJSON_IsNumber(v)) {
            dst = v->valueint;
        }
    };
    PetProfile p;
    str("u", p.uid);
    str("n", p.nickname);
    str("sc", p.scene_id);
    str("sp", p.species_id);
    num("lv", p.level);
    num("xp", p.xp);
    num("hp", p.hp_max);
    num("a", p.atk);
    num("d", p.def);
    num("s", p.spd);
    num("en", p.energy);
    num("md", p.mood);
    num("w", p.wins);
    num("l", p.losses);
    cJSON_Delete(o);

    if (p.uid.empty() || !IsValidSpeciesForScene(p.scene_id, p.species_id)) {
        return false;
    }
    if (p.nickname.empty()) {
        p.nickname = SpeciesLabel(p.scene_id, p.species_id);
    }
    ClampPet(p);
    RefreshUnlockedSkills(p);
    pet = std::move(p);
    return true;
}

std::string PetSignaturePayload(const std::string& board_id, const PetProfile& pet) {
    std::string s = board_id + "|" + pet.uid + "|" + pet.scene_id + "|" + pet.species_id;
    char nums[96];
    std::snprintf(nums, sizeof(nums), "|%d|%d|%d|%d|%d|", pet.level, pet.hp_max, pet.atk, pet.def,
                  pet.spd);
    s += nums;
    for (size_t i = 0; i < pet.unlocked_skills.size(); ++i) {
        if (i) {
            s += ',';
        }
        s += pet.unlocked_skills[i];
    }
    return s;
}

}  // namespace diyfor::screensaver::pet
