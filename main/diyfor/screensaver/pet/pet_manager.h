#pragma once

#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "pet_types.h"

namespace diyfor::screensaver::pet {

// Short-lived notifications for the LCD (toast / fireworks / training animation).
struct PetEvent {
    enum class Type { kFed, kLevelUp, kTrain, kWin, kLose };
    Type type = Type::kFed;
    std::string text;       // ASCII, safe for the default LVGL font
    std::string drill;      // kTrain: atk | def | spd | rest
    std::string scene_id;   // pet that triggered the event (for the training animation)
    std::string species_id;
    uint32_t color = 0xFFFFFF;  // species preview colour (0xRRGGBB)
};

struct TrainResult {
    bool ok = false;
    std::string error;
    PetProfile pet;
    std::string drill;
    int xp_gained = 0;
    int stat_gained = 0;  // value added to the trained stat (0 for rest)
    int levels_gained = 0;
    std::vector<std::string> new_skills;
};

struct MatchOutcome {
    bool ok = false;
    std::string error;
    int http_status = 400;  // suggested HTTP status when !ok
    PetProfile pet;
    bool won = false;
    int xp_gained = 0;
    int levels_gained = 0;
};

// Pet roster + RPG progress, persisted in NVS namespace "pets" (one key per pet).
// Thread safe: scenes call OnCreatureFed from the LVGL task, HTTP / MCP from the main task.
class PetManager {
public:
    static PetManager& GetInstance();

    PetManager(const PetManager&) = delete;
    PetManager& operator=(const PetManager&) = delete;

    void Init();
    // Adopts one pet per roster entry that has none yet. Existing pets are never deleted.
    void SyncRoster(const std::string& scene_id, const std::vector<std::string>& roster);
    // Feeding hook (+5 XP, +5 mood, +10 energy, per-pet cooldown against spam).
    void OnCreatureFed(const std::string& scene_id, const std::string& species_id);
    // drill: atk | def | spd | rest. target: uid / nickname / species id, empty = champion.
    TrainResult Train(const std::string& target, const std::string& drill);
    bool SelectChampion(const std::string& target, PetProfile* out, std::string* error);
    bool Rename(const std::string& target, const std::string& nickname, std::string* error);

    // Anti-cheat helper: tag over the signed stat payload, keyed with a per-device secret.
    std::string Sign(const std::string& board_id, const PetProfile& pet);
    MatchOutcome ApplyMatchResult(const std::string& board_id, const std::string& uid,
                                  const std::string& winner_uid, int xp_gained, const std::string& sig,
                                  const std::string& opponent_name);

    bool GetPet(const std::string& target, PetProfile* out) const;  // empty target = champion
    std::vector<PetProfile> ListPets() const;
    std::string ActiveUid() const;

    // JSON helpers (HTTP + MCP)
    std::string ListJson() const;                           // {"active_pet_uid":..,"pets":[..]}
    std::string PetJson(const PetProfile& pet) const;       // full pet incl. skills detail
    bool ExportJson(const std::string& board_id, const std::string& board_name,
                    const std::string& target, std::string* json, std::string* error);

    // LCD side: events are consumed by the screensaver host timer.
    bool PopEvent(PetEvent* ev);
    void ClearEvents();
    // Flushes dirty pets to NVS (called every second by ScreensaverManager::OnClockTick).
    void Tick();
    void Flush();

private:
    PetManager() = default;

    struct Entry {
        PetProfile pet;
        bool dirty = false;
        int64_t last_fed_us = -1000000000LL;
    };

    int FindLocked(const std::string& target) const;  // -1 when not found
    void PushEventLocked(PetEvent ev);
    void LoadLocked();
    void FlushLocked();
    std::string SecretLocked();
    std::string NextUidLocked();

    mutable std::mutex mu_;
    bool loaded_ = false;
    std::vector<Entry> pets_;
    std::string active_uid_;
    int next_id_ = 1;
    bool meta_dirty_ = false;
    int64_t last_flush_us_ = 0;
    std::string secret_hex_;
    std::deque<PetEvent> events_;
};

}  // namespace diyfor::screensaver::pet
