#include "pet_manager.h"

#include <cJSON.h>
#include <esp_log.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <psa/crypto.h>

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "../screensaver_types.h"
#include "settings.h"

static const char* TAG = "PetManager";

namespace diyfor::screensaver::pet {

namespace {

constexpr const char* kNvsNamespace = "pets";
constexpr int64_t kFeedCooldownUs = 8LL * 1000 * 1000;
constexpr int64_t kFlushIntervalUs = 10LL * 1000 * 1000;
constexpr int kFeedXp = 5;
constexpr int kFeedMood = 5;
constexpr int kFeedEnergy = 10;
constexpr int kTrainEnergyCost = 20;
constexpr int kRestEnergy = 40;
constexpr int kMaxMatchXp = 150;
constexpr size_t kMaxEvents = 8;

int RandRange(int lo, int hi) {
    if (hi <= lo) {
        return lo;
    }
    return lo + static_cast<int>(esp_random() % static_cast<uint32_t>(hi - lo + 1));
}

std::string Lower(std::string s) {
    for (auto& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string AsciiOnly(const std::string& s, size_t max_len) {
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

std::string NumKey(const char* prefix, int i) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%s%d", prefix, i);
    return buf;
}

std::string Print(cJSON* root) {
    char* printed = cJSON_PrintUnformatted(root);
    std::string out = printed ? printed : "{}";
    if (printed) {
        cJSON_free(printed);
    }
    cJSON_Delete(root);
    return out;
}

cJSON* StringArray(const std::vector<std::string>& items) {
    cJSON* arr = cJSON_CreateArray();
    for (const auto& s : items) {
        cJSON_AddItemToArray(arr, cJSON_CreateString(s.c_str()));
    }
    return arr;
}

}  // namespace

PetManager& PetManager::GetInstance() {
    static PetManager inst;
    return inst;
}

void PetManager::Init() {
    std::lock_guard<std::mutex> lk(mu_);
    if (!loaded_) {
        LoadLocked();
    }
}

void PetManager::LoadLocked() {
    loaded_ = true;
    pets_.clear();
    Settings settings(kNvsNamespace, false);
    int count = static_cast<int>(
        std::clamp<int32_t>(settings.GetInt("cnt", 0), 0, kMaxPets));
    bool repaired = false;
    for (int i = 0; i < count; ++i) {
        std::string raw = settings.GetString(NumKey("p", i), "");
        Entry e;
        if (!raw.empty() && PetFromStorageJson(raw, e.pet)) {
            pets_.push_back(std::move(e));
        } else {
            repaired = true;
        }
    }
    if (repaired) {
        for (auto& e : pets_) {
            e.dirty = true;
        }
        meta_dirty_ = true;
    }
    active_uid_ = settings.GetString("act", "");
    next_id_ = static_cast<int>(std::max<int32_t>(1, settings.GetInt("nid", 1)));
    secret_hex_ = settings.GetString("sec", "");
    for (const auto& e : pets_) {
        int n = 0;
        if (std::sscanf(e.pet.uid.c_str(), "pet_%d", &n) == 1) {
            next_id_ = std::max(next_id_, n + 1);
        }
    }
    ESP_LOGI(TAG, "Loaded %d pets (active=%s)", static_cast<int>(pets_.size()),
             active_uid_.c_str());
}

void PetManager::FlushLocked() {
    bool any = meta_dirty_;
    for (const auto& e : pets_) {
        any = any || e.dirty;
    }
    if (!any) {
        return;
    }
    Settings settings(kNvsNamespace, true);
    for (size_t i = 0; i < pets_.size(); ++i) {
        if (pets_[i].dirty) {
            settings.SetString(NumKey("p", static_cast<int>(i)), PetToStorageJson(pets_[i].pet));
            pets_[i].dirty = false;
        }
    }
    if (meta_dirty_) {
        settings.SetInt("cnt", static_cast<int32_t>(pets_.size()));
        settings.SetString("act", active_uid_);
        settings.SetInt("nid", next_id_);
        if (!secret_hex_.empty()) {
            settings.SetString("sec", secret_hex_);
        }
        meta_dirty_ = false;
    }
    last_flush_us_ = esp_timer_get_time();
}

void PetManager::Flush() {
    std::lock_guard<std::mutex> lk(mu_);
    FlushLocked();
}

void PetManager::Tick() {
    std::lock_guard<std::mutex> lk(mu_);
    if (!loaded_) {
        return;
    }
    if (esp_timer_get_time() - last_flush_us_ >= kFlushIntervalUs) {
        FlushLocked();
    }
}

std::string PetManager::NextUidLocked() {
    char buf[24];
    std::snprintf(buf, sizeof(buf), "pet_%02d", next_id_++);
    meta_dirty_ = true;
    return buf;
}

std::string PetManager::SecretLocked() {
    if (secret_hex_.empty()) {
        char hex[33];
        uint8_t raw[16];
        esp_fill_random(raw, sizeof(raw));
        for (int i = 0; i < 16; ++i) {
            std::snprintf(hex + i * 2, 3, "%02x", raw[i]);
        }
        secret_hex_ = hex;
        meta_dirty_ = true;
    }
    return secret_hex_;
}

int PetManager::FindLocked(const std::string& target) const {
    if (pets_.empty()) {
        return -1;
    }
    if (target.empty()) {
        for (size_t i = 0; i < pets_.size(); ++i) {
            if (pets_[i].pet.uid == active_uid_) {
                return static_cast<int>(i);
            }
        }
        return 0;
    }
    for (size_t i = 0; i < pets_.size(); ++i) {
        if (pets_[i].pet.uid == target) {
            return static_cast<int>(i);
        }
    }
    const std::string t = Lower(target);
    for (size_t i = 0; i < pets_.size(); ++i) {
        if (Lower(pets_[i].pet.nickname) == t) {
            return static_cast<int>(i);
        }
    }
    int found = -1;
    for (size_t i = 0; i < pets_.size(); ++i) {
        if (pets_[i].pet.species_id == t) {
            if (pets_[i].pet.uid == active_uid_) {
                return static_cast<int>(i);
            }
            if (found < 0) {
                found = static_cast<int>(i);
            }
        }
    }
    return found;
}

void PetManager::PushEventLocked(PetEvent ev) {
    if (events_.size() >= kMaxEvents) {
        events_.pop_front();
    }
    events_.push_back(std::move(ev));
}

bool PetManager::PopEvent(PetEvent* ev) {
    std::lock_guard<std::mutex> lk(mu_);
    if (events_.empty()) {
        return false;
    }
    if (ev) {
        *ev = std::move(events_.front());
    }
    events_.pop_front();
    return true;
}

void PetManager::ClearEvents() {
    std::lock_guard<std::mutex> lk(mu_);
    events_.clear();
}

void PetManager::SyncRoster(const std::string& scene_id, const std::vector<std::string>& roster) {
    std::lock_guard<std::mutex> lk(mu_);
    if (!loaded_) {
        LoadLocked();
    }
    for (size_t i = 0; i < roster.size(); ++i) {
        const std::string& species = roster[i];
        if (!IsValidSpeciesForScene(scene_id, species)) {
            continue;
        }
        int needed = 0;
        for (size_t j = 0; j <= i; ++j) {
            needed += (roster[j] == species) ? 1 : 0;
        }
        int have = 0;
        for (const auto& e : pets_) {
            have += (e.pet.scene_id == scene_id && e.pet.species_id == species) ? 1 : 0;
        }
        if (have >= needed || static_cast<int>(pets_.size()) >= kMaxPets) {
            continue;
        }
        Entry e;
        e.pet = MakeNewPet(NextUidLocked(), scene_id, species);
        e.dirty = true;
        if (active_uid_.empty()) {
            active_uid_ = e.pet.uid;
        }
        pets_.push_back(std::move(e));
        meta_dirty_ = true;
    }
}

void PetManager::OnCreatureFed(const std::string& scene_id, const std::string& species_id) {
    std::lock_guard<std::mutex> lk(mu_);
    if (!loaded_) {
        return;
    }
    const int64_t now = esp_timer_get_time();
    int pick = -1;
    for (size_t i = 0; i < pets_.size(); ++i) {
        const Entry& e = pets_[i];
        if (e.pet.scene_id != scene_id || e.pet.species_id != species_id ||
            now - e.last_fed_us < kFeedCooldownUs) {
            continue;
        }
        if (e.pet.uid == active_uid_) {
            pick = static_cast<int>(i);  // the champion always eats first
            break;
        }
        if (pick < 0 || e.last_fed_us < pets_[pick].last_fed_us) {
            pick = static_cast<int>(i);
        }
    }
    if (pick < 0) {
        return;
    }
    Entry& e = pets_[pick];
    e.last_fed_us = now;
    e.pet.mood = std::min(100, e.pet.mood + kFeedMood);
    e.pet.energy = std::min(100, e.pet.energy + kFeedEnergy);
    LevelUpInfo up = AddXp(e.pet, kFeedXp);
    e.dirty = true;
    if (up.levels_gained > 0) {
        PetEvent ev;
        ev.type = PetEvent::Type::kLevelUp;
        ev.text = SpeciesLabel(e.pet.scene_id, e.pet.species_id) + " Lv" +
                  std::to_string(e.pet.level) + "!";
        ev.color = SpeciesColor(e.pet.scene_id, e.pet.species_id);
        PushEventLocked(std::move(ev));
    }
}

TrainResult PetManager::Train(const std::string& target, const std::string& drill_in) {
    TrainResult r;
    std::lock_guard<std::mutex> lk(mu_);
    if (!loaded_) {
        LoadLocked();
    }
    const std::string drill = Lower(drill_in.empty() ? "atk" : drill_in);
    if (drill != "atk" && drill != "def" && drill != "spd" && drill != "rest") {
        r.error = "drill must be atk, def, spd or rest";
        return r;
    }
    int idx = FindLocked(target);
    if (idx < 0) {
        r.error = pets_.empty() ? "No pets yet - open a screensaver scene first"
                                : "Pet not found";
        return r;
    }
    Entry& e = pets_[idx];
    r.drill = drill;
    PetEvent ev;
    ev.type = PetEvent::Type::kTrain;
    ev.drill = drill;
    ev.scene_id = e.pet.scene_id;
    ev.species_id = e.pet.species_id;
    ev.color = SpeciesColor(e.pet.scene_id, e.pet.species_id);
    ev.text = SpeciesLabel(e.pet.scene_id, e.pet.species_id);

    if (drill == "rest") {
        e.pet.energy = std::min(100, e.pet.energy + kRestEnergy);
        e.pet.mood = std::min(100, e.pet.mood + 5);
    } else {
        if (e.pet.energy < kTrainEnergyCost) {
            r.error = "Pet is too tired (energy < 20) - rest or feed it first";
            r.pet = e.pet;
            return r;
        }
        e.pet.energy -= kTrainEnergyCost;
        r.xp_gained = RandRange(20, 35);
        if (drill == "atk") {
            r.stat_gained = RandRange(1, 3);
            e.pet.atk += r.stat_gained;
        } else if (drill == "def") {
            r.stat_gained = RandRange(1, 3);
            e.pet.def += r.stat_gained;
        } else {
            r.stat_gained = RandRange(1, 2);
            e.pet.spd += r.stat_gained;
        }
        LevelUpInfo up = AddXp(e.pet, r.xp_gained);
        r.levels_gained = up.levels_gained;
        r.new_skills = std::move(up.new_skills);
    }
    ClampPet(e.pet);
    e.dirty = true;
    PushEventLocked(std::move(ev));
    if (r.levels_gained > 0) {
        PetEvent up_ev;
        up_ev.type = PetEvent::Type::kLevelUp;
        up_ev.text = SpeciesLabel(e.pet.scene_id, e.pet.species_id) + " Lv" +
                     std::to_string(e.pet.level) + "!";
        up_ev.color = SpeciesColor(e.pet.scene_id, e.pet.species_id);
        PushEventLocked(std::move(up_ev));
    }
    r.ok = true;
    r.pet = e.pet;
    FlushLocked();
    return r;
}

bool PetManager::SelectChampion(const std::string& target, PetProfile* out, std::string* error) {
    std::lock_guard<std::mutex> lk(mu_);
    if (!loaded_) {
        LoadLocked();
    }
    int idx = target.empty() ? -1 : FindLocked(target);
    if (idx < 0) {
        if (error) {
            *error = "Pet not found";
        }
        return false;
    }
    active_uid_ = pets_[idx].pet.uid;
    meta_dirty_ = true;
    if (out) {
        *out = pets_[idx].pet;
    }
    FlushLocked();
    return true;
}

bool PetManager::Rename(const std::string& target, const std::string& nickname,
                        std::string* error) {
    std::lock_guard<std::mutex> lk(mu_);
    int idx = target.empty() ? -1 : FindLocked(target);
    if (idx < 0 || nickname.empty()) {
        if (error) {
            *error = idx < 0 ? "Pet not found" : "Empty nickname";
        }
        return false;
    }
    pets_[idx].pet.nickname = nickname;
    ClampPet(pets_[idx].pet);
    pets_[idx].dirty = true;
    FlushLocked();
    return true;
}

std::string PetManager::Sign(const std::string& board_id, const PetProfile& pet) {
    std::string key;
    {
        std::lock_guard<std::mutex> lk(mu_);
        key = SecretLocked();
        FlushLocked();
    }
    const std::string payload = PetSignaturePayload(board_id, pet);
    uint8_t mac[32] = {};
    psa_status_t status = psa_crypto_init();
    if (status != PSA_SUCCESS) {
        return "";
    }

    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attributes, PSA_KEY_TYPE_HMAC);
    psa_set_key_bits(&attributes, key.size() * 8);
    psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_SIGN_MESSAGE);
    psa_set_key_algorithm(&attributes, PSA_ALG_HMAC(PSA_ALG_SHA_256));
    psa_key_id_t key_id = PSA_KEY_ID_NULL;
    status = psa_import_key(&attributes, reinterpret_cast<const uint8_t*>(key.data()), key.size(),
                            &key_id);
    psa_reset_key_attributes(&attributes);
    if (status != PSA_SUCCESS) {
        return "";
    }

    size_t mac_size = 0;
    status = psa_mac_compute(key_id, PSA_ALG_HMAC(PSA_ALG_SHA_256),
                             reinterpret_cast<const uint8_t*>(payload.data()), payload.size(),
                             mac, sizeof(mac), &mac_size);
    const psa_status_t destroy_status = psa_destroy_key(key_id);
    if (status != PSA_SUCCESS || destroy_status != PSA_SUCCESS || mac_size != sizeof(mac)) {
        return "";
    }
    char hex[17];
    for (int i = 0; i < 8; ++i) {
        std::snprintf(hex + i * 2, 3, "%02x", mac[i]);
    }
    return hex;
}

MatchOutcome PetManager::ApplyMatchResult(const std::string& board_id, const std::string& uid,
                                          const std::string& winner_uid, int xp_gained,
                                          const std::string& sig,
                                          const std::string& opponent_name) {
    MatchOutcome out;
    PetProfile snapshot;
    if (!GetPet(uid, &snapshot) || snapshot.uid != uid) {
        out.error = "Pet not found";
        out.http_status = 404;
        return out;
    }
    const std::string expected = Sign(board_id, snapshot);
    if (expected.empty() || sig != expected) {
        out.error = "Stale or invalid fighter signature - export the fighter again";
        out.http_status = 409;
        return out;
    }

    std::lock_guard<std::mutex> lk(mu_);
    int idx = FindLocked(uid);
    if (idx < 0) {
        out.error = "Pet not found";
        out.http_status = 404;
        return out;
    }
    Entry& e = pets_[idx];
    out.won = (winner_uid == uid);
    out.xp_gained = std::clamp(xp_gained, 0, kMaxMatchXp);
    if (out.won) {
        ++e.pet.wins;
        e.pet.mood = std::min(100, e.pet.mood + 10);
    } else {
        ++e.pet.losses;
        e.pet.mood = std::max(0, e.pet.mood - 5);
    }
    LevelUpInfo up = AddXp(e.pet, out.xp_gained);
    out.levels_gained = up.levels_gained;
    ClampPet(e.pet);
    e.dirty = true;

    PetEvent ev;
    ev.type = out.won ? PetEvent::Type::kWin : PetEvent::Type::kLose;
    std::string foe = AsciiOnly(opponent_name, 12);
    ev.text = std::string(out.won ? "WIN +" : "GG +") + std::to_string(out.xp_gained) + " XP" +
              (foe.empty() ? "" : " vs " + foe);
    ev.color = SpeciesColor(e.pet.scene_id, e.pet.species_id);
    PushEventLocked(std::move(ev));
    if (up.levels_gained > 0) {
        PetEvent lv;
        lv.type = PetEvent::Type::kLevelUp;
        lv.text = SpeciesLabel(e.pet.scene_id, e.pet.species_id) + " Lv" +
                  std::to_string(e.pet.level) + "!";
        lv.color = SpeciesColor(e.pet.scene_id, e.pet.species_id);
        PushEventLocked(std::move(lv));
    }
    out.pet = e.pet;
    out.ok = true;
    FlushLocked();
    return out;
}

bool PetManager::GetPet(const std::string& target, PetProfile* out) const {
    std::lock_guard<std::mutex> lk(mu_);
    int idx = FindLocked(target);
    if (idx < 0) {
        return false;
    }
    if (out) {
        *out = pets_[idx].pet;
    }
    return true;
}

std::vector<PetProfile> PetManager::ListPets() const {
    std::lock_guard<std::mutex> lk(mu_);
    std::vector<PetProfile> list;
    list.reserve(pets_.size());
    for (const auto& e : pets_) {
        list.push_back(e.pet);
    }
    return list;
}

std::string PetManager::ActiveUid() const {
    std::lock_guard<std::mutex> lk(mu_);
    int idx = FindLocked("");
    return idx < 0 ? std::string() : pets_[idx].pet.uid;
}

std::string PetManager::PetJson(const PetProfile& pet) const {
    cJSON* o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "uid", pet.uid.c_str());
    cJSON_AddStringToObject(o, "nickname", pet.nickname.c_str());
    cJSON_AddStringToObject(o, "scene_id", pet.scene_id.c_str());
    cJSON_AddStringToObject(o, "species_id", pet.species_id.c_str());
    cJSON_AddNumberToObject(o, "level", pet.level);
    cJSON_AddNumberToObject(o, "xp", pet.xp);
    cJSON_AddNumberToObject(o, "xp_next", XpToNextLevel(pet.level));
    cJSON_AddNumberToObject(o, "hp_max", pet.hp_max);
    cJSON_AddNumberToObject(o, "atk", pet.atk);
    cJSON_AddNumberToObject(o, "def", pet.def);
    cJSON_AddNumberToObject(o, "spd", pet.spd);
    cJSON_AddNumberToObject(o, "energy", pet.energy);
    cJSON_AddNumberToObject(o, "mood", pet.mood);
    cJSON_AddNumberToObject(o, "wins", pet.wins);
    cJSON_AddNumberToObject(o, "losses", pet.losses);
    cJSON_AddItemToObject(o, "skills", StringArray(pet.unlocked_skills));
    cJSON* detail = cJSON_AddArrayToObject(o, "skill_detail");
    for (const auto& s : GetSpeciesSkills(pet.scene_id, pet.species_id)) {
        cJSON* so = cJSON_CreateObject();
        cJSON_AddStringToObject(so, "id", s.id.c_str());
        cJSON_AddStringToObject(so, "name", s.name.c_str());
        cJSON_AddNumberToObject(so, "power", s.power);
        cJSON_AddNumberToObject(so, "cooldown_turns", s.cooldown_turns);
        cJSON_AddStringToObject(so, "effect", s.effect.c_str());
        cJSON_AddNumberToObject(so, "unlock_level", s.unlock_level);
        cJSON_AddBoolToObject(so, "unlocked", s.unlock_level <= pet.level);
        cJSON_AddItemToArray(detail, so);
    }
    return Print(o);
}

std::string PetManager::ListJson() const {
    cJSON* root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "active_pet_uid", ActiveUid().c_str());
    cJSON* arr = cJSON_AddArrayToObject(root, "pets");
    for (const auto& p : ListPets()) {
        cJSON* parsed = cJSON_Parse(PetJson(p).c_str());
        if (parsed) {
            cJSON_AddItemToArray(arr, parsed);
        }
    }
    return Print(root);
}

bool PetManager::ExportJson(const std::string& board_id, const std::string& board_name,
                            const std::string& target, std::string* json, std::string* error) {
    PetProfile pet;
    if (!GetPet(target, &pet)) {
        if (error) {
            *error = "Pet not found";
        }
        return false;
    }
    const std::string sig = Sign(board_id, pet);
    if (sig.empty()) {
        if (error) {
            *error = "Unable to sign fighter";
        }
        return false;
    }
    cJSON* root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "v", 1);
    cJSON_AddStringToObject(root, "board_id", board_id.c_str());
    cJSON_AddStringToObject(root, "board_name", board_name.c_str());
    cJSON* p = cJSON_AddObjectToObject(root, "pet");
    cJSON_AddStringToObject(p, "uid", pet.uid.c_str());
    cJSON_AddStringToObject(p, "nickname", pet.nickname.c_str());
    cJSON_AddStringToObject(p, "scene_id", pet.scene_id.c_str());
    cJSON_AddStringToObject(p, "species_id", pet.species_id.c_str());
    cJSON_AddNumberToObject(p, "level", pet.level);
    cJSON_AddNumberToObject(p, "hp_max", pet.hp_max);
    cJSON_AddNumberToObject(p, "atk", pet.atk);
    cJSON_AddNumberToObject(p, "def", pet.def);
    cJSON_AddNumberToObject(p, "spd", pet.spd);
    cJSON_AddItemToObject(p, "skills", StringArray(pet.unlocked_skills));
    cJSON_AddStringToObject(root, "sig", sig.c_str());
    if (json) {
        *json = Print(root);
    } else {
        cJSON_Delete(root);
    }
    return true;
}

}  // namespace diyfor::screensaver::pet
