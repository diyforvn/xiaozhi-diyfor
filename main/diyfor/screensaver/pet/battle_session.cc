#include "battle_session.h"

namespace diyfor::screensaver::pet {

namespace {
constexpr size_t kMaxQueued = 48;
}

BattleSession& BattleSession::GetInstance() {
    static BattleSession inst;
    return inst;
}

void BattleSession::PushLocked(BattleEvent ev) {
    if (q_.size() >= kMaxQueued) {
        q_.pop_front();
    }
    q_.push_back(std::move(ev));
}

void BattleSession::Start(const BattleFighter& me, const BattleFighter& foe) {
    std::lock_guard<std::mutex> lk(mu_);
    q_.clear();
    BattleEvent ev;
    ev.type = BattleEvent::Type::kStart;
    ev.me = me;
    ev.foe = foe;
    PushLocked(std::move(ev));
}

void BattleSession::PushAction(const BattleEvent& action) {
    std::lock_guard<std::mutex> lk(mu_);
    BattleEvent ev = action;
    ev.type = BattleEvent::Type::kAction;
    PushLocked(std::move(ev));
}

void BattleSession::End(bool me_won) {
    std::lock_guard<std::mutex> lk(mu_);
    BattleEvent ev;
    ev.type = BattleEvent::Type::kEnd;
    ev.me_won = me_won;
    PushLocked(std::move(ev));
}

bool BattleSession::Pop(BattleEvent* ev) {
    std::lock_guard<std::mutex> lk(mu_);
    if (q_.empty()) {
        return false;
    }
    if (ev) {
        *ev = std::move(q_.front());
    }
    q_.pop_front();
    return true;
}

void BattleSession::Clear() {
    std::lock_guard<std::mutex> lk(mu_);
    q_.clear();
}

}  // namespace diyfor::screensaver::pet
