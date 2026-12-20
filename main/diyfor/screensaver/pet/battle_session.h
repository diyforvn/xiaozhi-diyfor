#pragma once

#include <cstdint>
#include <deque>
#include <mutex>
#include <string>

namespace diyfor::screensaver::pet {

// One side of a live arena match as shown on the board LCD.
struct BattleFighter {
    std::string name;        // ASCII, e.g. "Ca map"
    std::string owner;       // board name of the owner, ASCII
    std::string scene_id;
    std::string species_id;
    uint32_t color = 0xFFFFFF;
    int level = 1;
    int hp_max = 100;
    int hp = 100;
    int shield = 0;
    int rage = 0;
};

// Messages pushed by the web arena (via /api/battle/*) and consumed by the LCD host.
struct BattleEvent {
    enum class Type { kStart, kAction, kEnd };
    Type type = Type::kAction;

    // kStart
    BattleFighter me;
    BattleFighter foe;

    // kAction (actor_me = true when this board's pet acted)
    bool actor_me = true;
    std::string skill_id;  // "tackle" for the basic attack
    std::string effect;    // damage | crit | pierce | stun | shield | heal | buff_atk ...
    std::string note;      // ASCII flourish: "CRIT", "MISS", "DODGE", "STUN", ...
    int dmg = 0;           // damage dealt to the other side (0 for support skills)
    int amount = 0;        // heal / shield amount for support skills
    int hp_me = 0, hp_foe = 0;
    int sh_me = 0, sh_foe = 0;
    int rage_me = 0, rage_foe = 0;

    // kEnd
    bool me_won = false;
};

// Thread-safe mailbox between HTTP handlers (producers) and the LVGL timer (consumer).
class BattleSession {
public:
    static BattleSession& GetInstance();

    // Drops anything left over from a previous match and queues the start message.
    void Start(const BattleFighter& me, const BattleFighter& foe);
    void PushAction(const BattleEvent& ev);
    void End(bool me_won);

    bool Pop(BattleEvent* ev);
    void Clear();

private:
    BattleSession() = default;
    void PushLocked(BattleEvent ev);

    std::mutex mu_;
    std::deque<BattleEvent> q_;
};

}  // namespace diyfor::screensaver::pet
