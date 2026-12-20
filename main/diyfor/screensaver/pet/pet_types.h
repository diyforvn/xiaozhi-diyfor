#pragma once

// Pet RPG data model (Step 2): profiles, skills, growth rules and the biome affinity wheel.
// This file is pure logic (no LVGL / NVS access) so it can be unit tested on a PC.

#include <cstdint>
#include <string>
#include <vector>

namespace diyfor::screensaver::pet {

constexpr int kMaxLevel = 50;
constexpr int kMaxPets = 48;

// Per-level growth (a Lv6 shark ends close to hp185 / atk32 / def20 / spd28).
constexpr int kGrowthHp = 15;
constexpr int kGrowthAtk = 3;
constexpr int kGrowthDef = 2;
constexpr int kGrowthSpd = 3;

struct PetSkill {
    std::string id;      // e.g. "tsunami", "crow", "sky_dive"
    std::string name;    // Vietnamese display name (UTF-8, for web / voice; not drawn on the LCD)
    int power = 0;       // base damage / heal / shield, or % for buff & debuff effects (15..80)
    int cooldown_turns = 0;  // 0..4
    std::string effect;  // damage | shield | stun | heal | crit | buff_atk | debuff_atk |
                         // debuff_def | reflect | evade | pierce
    int unlock_level = 1;    // 1, 3, 5 or 8
};

struct PetProfile {
    std::string uid;         // unique on this board, e.g. "pet_01"
    std::string nickname;
    std::string scene_id;    // "aquarium" | "farm" | "zoo" | "sky"
    std::string species_id;  // "shark", "puffer", "rooster", "lion", "eagle", ...
    int level = 1;           // 1..kMaxLevel
    int xp = 0;
    int hp_max = 100;
    int atk = 15;
    int def = 10;
    int spd = 12;
    int energy = 100;        // 0..100, drained by training
    int mood = 80;           // 0..100, raised by feeding / resting
    int wins = 0;
    int losses = 0;
    std::vector<std::string> unlocked_skills;
};

struct LevelUpInfo {
    int levels_gained = 0;
    std::vector<std::string> new_skills;  // skill ids unlocked by this gain
};

struct BaseStats {
    int hp;
    int atk;
    int def;
    int spd;
};

// --- skills ---------------------------------------------------------------------------------
// Every skill a species can ever learn, ordered by unlock level.
std::vector<PetSkill> GetSpeciesSkills(const std::string& scene_id, const std::string& species_id);
// Skill ids already unlocked at `level`.
std::vector<std::string> GetUnlockedSkillIds(const std::string& scene_id,
                                             const std::string& species_id, int level);
bool FindSkill(const std::string& scene_id, const std::string& species_id,
               const std::string& skill_id, PetSkill* out);

// --- stats / growth -------------------------------------------------------------------------
BaseStats GetBaseStats(const std::string& scene_id, const std::string& species_id);
int XpToNextLevel(int level);  // level * 100
PetProfile MakeNewPet(const std::string& uid, const std::string& scene_id,
                      const std::string& species_id);
// Adds XP, applies as many level-ups as it earns and refreshes unlocked_skills.
LevelUpInfo AddXp(PetProfile& pet, int xp);
void RefreshUnlockedSkills(PetProfile& pet);
void ClampPet(PetProfile& pet);

// "steel_spur" -> "Steel Spur" (the LCD cannot draw Vietnamese diacritics).
std::string SkillAsciiName(const std::string& skill_id);
// Keeps printable ASCII only and truncates to max_len bytes.
std::string ToAscii(const std::string& s, size_t max_len);

// ASCII label safe for the default LVGL font (e.g. "Ca map"). Falls back to the species id.
std::string SpeciesLabel(const std::string& scene_id, const std::string& species_id);
uint32_t SpeciesColor(const std::string& scene_id, const std::string& species_id);

// --- biome affinity -------------------------------------------------------------------------
// Wheel: aquarium -> farm -> zoo -> sky -> aquarium. The attacker deals +15% to the next biome.
double BiomeMultiplier(const std::string& attacker_scene, const std::string& defender_scene);

// --- serialisation --------------------------------------------------------------------------
// Compact JSON for NVS (one key per pet, < 256 bytes).
std::string PetToStorageJson(const PetProfile& pet);
bool PetFromStorageJson(const std::string& json, PetProfile& pet);
// Canonical text that is signed for the fighter export (stat fields only, no xp/mood/energy).
std::string PetSignaturePayload(const std::string& board_id, const PetProfile& pet);

}  // namespace diyfor::screensaver::pet
