#include "pet_ui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "../lcd/canvas_gfx.h"
#include "pet_sprite.h"
#include "pet_types.h"

namespace diyfor::screensaver::pet {

namespace gfx = diyfor::screensaver::gfx;

namespace {

constexpr uint32_t kPanelBg = 0x0B1524;
constexpr uint32_t kAccent = 0x38BDF8;
constexpr uint32_t kText = 0xE6EDF8;
constexpr uint32_t kMuted = 0x6B7C99;
const char* const kDrillIds[4] = {"atk", "def", "spd", "rest"};

const char* EffectShort(const std::string& e) {
    if (e == "damage") return "DMG";
    if (e == "crit") return "CRIT";
    if (e == "pierce") return "PIERCE";
    if (e == "stun") return "STUN";
    if (e == "shield") return "SHIELD";
    if (e == "heal") return "HEAL";
    if (e == "buff_atk") return "ATK+";
    if (e == "debuff_atk") return "ATK-";
    if (e == "debuff_def") return "DEF-";
    if (e == "reflect") return "THORN";
    if (e == "evade") return "DODGE";
    return "";
}

std::string PetName(const PetProfile& p) {
    std::string n = ToAscii(p.nickname, 16);
    return n.empty() ? SpeciesLabel(p.scene_id, p.species_id) : n;
}

PetUi* Self(lv_event_t* e) { return static_cast<PetUi*>(lv_event_get_user_data(e)); }

}  // namespace

// ---------------------------------------------------------------------------------------------
// construction helpers
// ---------------------------------------------------------------------------------------------

lv_obj_t* PetUi::MakeLabel(lv_obj_t* parent, const char* text, uint32_t color) {
    lv_obj_t* l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, LV_FONT_DEFAULT, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    return l;
}

lv_obj_t* PetUi::MakeButton(lv_obj_t* parent, const char* text, uint32_t color, int height,
                            int pad_x) {
    lv_obj_t* btn = lv_obj_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_set_size(btn, LV_SIZE_CONTENT, height);
    lv_obj_set_style_pad_left(btn, pad_x, 0);
    lv_obj_set_style_pad_right(btn, pad_x, 0);
    lv_obj_set_style_pad_top(btn, 2, 0);
    lv_obj_set_style_pad_bottom(btn, 2, 0);
    lv_obj_set_style_radius(btn, height / 2, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_80, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_opa(btn, LV_OPA_30, 0);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t* l = MakeLabel(btn, text);
    lv_obj_center(l);
    return btn;
}

PetUi::Bar PetUi::MakeBar(lv_obj_t* parent, int width, int height, uint32_t fill_color) {
    Bar b;
    b.width = width;
    b.track = lv_obj_create(parent);
    lv_obj_remove_style_all(b.track);
    lv_obj_set_size(b.track, width, height);
    lv_obj_set_style_bg_color(b.track, lv_color_hex(0x1F2A44), 0);
    lv_obj_set_style_bg_opa(b.track, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(b.track, height / 2, 0);
    lv_obj_remove_flag(b.track, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(b.track, LV_OBJ_FLAG_CLICKABLE);
    b.fill = lv_obj_create(b.track);
    lv_obj_remove_style_all(b.fill);
    lv_obj_set_size(b.fill, 0, height);
    lv_obj_set_pos(b.fill, 0, 0);
    lv_obj_set_style_bg_color(b.fill, lv_color_hex(fill_color), 0);
    lv_obj_set_style_bg_opa(b.fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(b.fill, height / 2, 0);
    lv_obj_remove_flag(b.fill, LV_OBJ_FLAG_CLICKABLE);
    return b;
}

void PetUi::SetBar(Bar& bar, float value, float max_value) {
    if (!bar.fill) return;
    int w = 0;
    if (max_value > 0) {
        w = static_cast<int>(std::clamp(value / max_value, 0.0f, 1.0f) * bar.width);
    }
    lv_obj_set_width(bar.fill, w);
}

void PetUi::Build(lv_obj_t* overlay, int screen_w, int screen_h, int canvas_w, int canvas_h,
                  PetFx* fx, Hooks hooks) {
    overlay_ = overlay;
    sw_ = std::max(64, screen_w);
    sh_ = std::max(64, screen_h);
    cw_ = std::max(32, canvas_w);
    ch_ = std::max(32, canvas_h);
    fx_ = fx;
    hooks_ = std::move(hooks);
    mode_ = Mode::kClosed;
    BuildTrain();
    BuildBattle();
}

void PetUi::Detach() {
    overlay_ = nullptr;
    train_root_ = panel_ = name_btn_ = name_lbl_ = lbl_level_ = lbl_stats_ = lbl_rec_ = nullptr;
    lbl_skills_head_ = main_btn_ = list_ = battle_root_ = action_lbl_ = banner_ = nullptr;
    for (auto& l : lbl_skill_) l = nullptr;
    for (auto& b : drill_btn_) b = nullptr;
    xp_bar_ = en_bar_ = mood_bar_ = Bar{};
    hud_[0] = hud_[1] = SideHud{};
    mode_ = Mode::kClosed;
    if (fx_) fx_->ClearStage();
}

// ---------------------------------------------------------------------------------------------
// train screen
// ---------------------------------------------------------------------------------------------

void PetUi::BuildTrain() {
    const bool land = sw_ >= sh_;
    int px, py, pw, ph;
    int stx, sty, stw, sth;
    if (land) {
        px = sw_ * 42 / 100;
        py = 30;
        pw = sw_ - px - 4;
        ph = sh_ - py - 4;
        stx = 4; sty = 30; stw = px - 8; sth = ph;
    } else {
        px = 4;
        py = sh_ * 36 / 100;
        pw = sw_ - 8;
        ph = sh_ - py - 4;
        stx = 4; sty = 30; stw = sw_ - 8; sth = py - 34;
    }
    // stage rectangle in canvas pixels
    const float kx = static_cast<float>(cw_) / sw_, ky = static_cast<float>(ch_) / sh_;
    stage_x_ = static_cast<int>(stx * kx);
    stage_y_ = static_cast<int>(sty * ky);
    stage_w_ = static_cast<int>(stw * kx);
    stage_h_ = static_cast<int>(sth * ky);

    train_root_ = lv_obj_create(overlay_);
    lv_obj_remove_style_all(train_root_);
    lv_obj_set_size(train_root_, sw_, sh_);
    lv_obj_remove_flag(train_root_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(train_root_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(train_root_, LV_OBJ_FLAG_HIDDEN);

    // title chip (top-left)
    lv_obj_t* back = MakeButton(train_root_, "< Back", 0x1A2233, 22, 8);
    lv_obj_align(back, LV_ALIGN_TOP_LEFT, 6, 4);
    lv_obj_add_event_cb(back, OnBack, LV_EVENT_CLICKED, this);

    panel_ = lv_obj_create(train_root_);
    lv_obj_remove_style_all(panel_);
    lv_obj_set_pos(panel_, px, py);
    lv_obj_set_size(panel_, pw, ph);
    lv_obj_set_style_bg_color(panel_, lv_color_hex(kPanelBg), 0);
    lv_obj_set_style_bg_opa(panel_, LV_OPA_80, 0);
    lv_obj_set_style_radius(panel_, 10, 0);
    lv_obj_set_style_border_width(panel_, 1, 0);
    lv_obj_set_style_border_color(panel_, lv_color_hex(kAccent), 0);
    lv_obj_set_style_border_opa(panel_, LV_OPA_50, 0);
    lv_obj_set_style_pad_all(panel_, 5, 0);
    lv_obj_set_style_pad_row(panel_, 3, 0);
    lv_obj_set_flex_flow(panel_, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(panel_, LV_OBJ_FLAG_SCROLLABLE);

    const int inner_w = pw - 10;
    body_w_ = inner_w - 6;

    // header: [<] name [>]
    lv_obj_t* head = lv_obj_create(panel_);
    lv_obj_remove_style_all(head);
    lv_obj_set_size(head, inner_w, 26);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(head, 4, 0);
    lv_obj_remove_flag(head, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t* prev = MakeButton(head, "<", 0x16243D, 24, 9);
    lv_obj_add_event_cb(prev, OnPrev, LV_EVENT_CLICKED, this);
    name_btn_ = MakeButton(head, "-", 0x16243D, 24, 6);
    lv_obj_set_width(name_btn_, std::max(40, inner_w - 2 * 30 - 8));
    lv_obj_add_event_cb(name_btn_, OnName, LV_EVENT_CLICKED, this);
    name_lbl_ = lv_obj_get_child(name_btn_, 0);
    lv_obj_t* next = MakeButton(head, ">", 0x16243D, 24, 9);
    lv_obj_add_event_cb(next, OnNext, LV_EVENT_CLICKED, this);

    // scrollable body
    lv_obj_t* body = lv_obj_create(panel_);
    lv_obj_remove_style_all(body);
    lv_obj_set_width(body, inner_w);
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(body, 2, 0);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_OFF);

    lbl_level_ = MakeLabel(body, "Lv 1");
    xp_bar_ = MakeBar(body, body_w_, 7, 0xA855F7);
    lbl_stats_ = MakeLabel(body, "HP -  ATK -\nDEF -  SPD -");
    lbl_rec_ = MakeLabel(body, "Energy -  Mood -", 0x9FB3D1);
    en_bar_ = MakeBar(body, body_w_, 5, 0xFBBF24);
    mood_bar_ = MakeBar(body, body_w_, 5, 0xF472B6);
    lbl_skills_head_ = MakeLabel(body, "Skills", kAccent);
    for (auto& l : lbl_skill_) {
        l = MakeLabel(body, "");
        lv_obj_set_width(l, body_w_);
    }

    // footer: drills + set main
    lv_obj_t* foot = lv_obj_create(panel_);
    lv_obj_remove_style_all(foot);
    lv_obj_set_size(foot, inner_w, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(foot, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(foot, 3, 0);
    lv_obj_set_style_pad_column(foot, 3, 0);
    lv_obj_remove_flag(foot, LV_OBJ_FLAG_SCROLLABLE);
    static const char* const kLabels[4] = {"ATK", "DEF", "SPD", "REST"};
    static const uint32_t kColors[4] = {0xC62828, 0x1565C0, 0xB7791F, 0x2E7D32};
    for (int i = 0; i < 4; ++i) {
        drill_btn_[i] = MakeButton(foot, kLabels[i], kColors[i], 26, 7);
        lv_obj_set_user_data(drill_btn_[i], reinterpret_cast<void*>(static_cast<intptr_t>(i)));
        lv_obj_add_event_cb(drill_btn_[i], OnDrill, LV_EVENT_CLICKED, this);
    }
    main_btn_ = MakeButton(foot, "Set Main", 0x6A1B9A, 26, 7);
    lv_obj_add_event_cb(main_btn_, OnMain, LV_EVENT_CLICKED, this);

    // pet list popup
    list_ = lv_obj_create(train_root_);
    lv_obj_remove_style_all(list_);
    lv_obj_set_pos(list_, px + 4, py + 34);
    lv_obj_set_size(list_, pw - 8, std::max(40, ph - 42));
    lv_obj_set_style_bg_color(list_, lv_color_hex(0x091322), 0);
    lv_obj_set_style_bg_opa(list_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(list_, 8, 0);
    lv_obj_set_style_border_width(list_, 1, 0);
    lv_obj_set_style_border_color(list_, lv_color_hex(kAccent), 0);
    lv_obj_set_style_pad_all(list_, 4, 0);
    lv_obj_set_style_pad_row(list_, 3, 0);
    lv_obj_set_flex_flow(list_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(list_, LV_DIR_VER);
    lv_obj_add_flag(list_, LV_OBJ_FLAG_HIDDEN);
}

void PetUi::OpenTrain() {
    if (!train_root_ || mode_ == Mode::kBattle) return;
    const bool was_open = IsOpen();
    pets_ = PetManager::GetInstance().ListPets();
    if (view_uid_.empty()) view_uid_ = PetManager::GetInstance().ActiveUid();
    ShowList(false);
    RefreshTrain();
    lv_obj_remove_flag(train_root_, LV_OBJ_FLAG_HIDDEN);
    mode_ = Mode::kTrain;
    refresh_ms_ = 0;
    if (fx_) fx_->SetStage(stage_x_, stage_y_, stage_w_, stage_h_);
    if (!was_open && hooks_.on_open_changed) hooks_.on_open_changed(true);
}

void PetUi::Close() {
    if (mode_ == Mode::kClosed) return;
    mode_ = Mode::kClosed;
    if (train_root_) lv_obj_add_flag(train_root_, LV_OBJ_FLAG_HIDDEN);
    if (battle_root_) lv_obj_add_flag(battle_root_, LV_OBJ_FLAG_HIDDEN);
    ShowList(false);
    if (fx_) fx_->ClearStage();
    end_timer_ = -1;
    if (hooks_.on_open_changed) hooks_.on_open_changed(false);
}

void PetUi::ShowList(bool show) {
    if (!list_) return;
    if (!show) {
        lv_obj_add_flag(list_, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_clean(list_);
    pets_ = PetManager::GetInstance().ListPets();
    const std::string active = PetManager::GetInstance().ActiveUid();
    for (size_t i = 0; i < pets_.size(); ++i) {
        char buf[48];
        std::snprintf(buf, sizeof(buf), "%s%s  Lv%d", pets_[i].uid == active ? "* " : "",
                      PetName(pets_[i]).c_str(), pets_[i].level);
        lv_obj_t* it = MakeButton(list_, buf, pets_[i].uid == view_uid_ ? 0x1D4ED8 : 0x16243D, 24, 8);
        lv_obj_set_style_border_color(it, lv_color_hex(SpeciesColor(pets_[i].scene_id, pets_[i].species_id)), 0);
        lv_obj_set_style_border_opa(it, LV_OPA_90, 0);
        lv_obj_set_user_data(it, reinterpret_cast<void*>(static_cast<intptr_t>(i)));
        lv_obj_add_event_cb(it, OnListItem, LV_EVENT_CLICKED, this);
    }
    if (pets_.empty()) {
        MakeLabel(list_, "No pets yet", kMuted);
    }
    lv_obj_remove_flag(list_, LV_OBJ_FLAG_HIDDEN);
}

void PetUi::SelectIndex(int idx) {
    if (pets_.empty()) return;
    const int n = static_cast<int>(pets_.size());
    idx = ((idx % n) + n) % n;
    view_uid_ = pets_[idx].uid;
    RefreshTrain();
}

void PetUi::RefreshTrain() {
    if (!train_root_) return;
    pets_ = PetManager::GetInstance().ListPets();
    if (pets_.empty()) {
        lv_label_set_text(name_lbl_, "No pets yet");
        lv_label_set_text(lbl_level_, "Feed or add animals first");
        lv_label_set_text(lbl_stats_, "");
        lv_label_set_text(lbl_rec_, "");
        for (auto& l : lbl_skill_) lv_label_set_text(l, "");
        return;
    }
    int idx = 0;
    bool found = false;
    for (size_t i = 0; i < pets_.size(); ++i) {
        if (pets_[i].uid == view_uid_) {
            idx = static_cast<int>(i);
            found = true;
            break;
        }
    }
    if (!found) view_uid_ = pets_[0].uid;
    view_idx_ = idx;
    const PetProfile& p = pets_[idx];
    const bool is_main = p.uid == PetManager::GetInstance().ActiveUid();

    char buf[96];
    std::snprintf(buf, sizeof(buf), "%s%s (%d/%d)", is_main ? "* " : "", PetName(p).c_str(), idx + 1,
                  static_cast<int>(pets_.size()));
    lv_label_set_text(name_lbl_, buf);

    if (p.level >= kMaxLevel) {
        std::snprintf(buf, sizeof(buf), "Lv %d (MAX)", p.level);
    } else {
        std::snprintf(buf, sizeof(buf), "Lv %d   XP %d/%d", p.level, p.xp, XpToNextLevel(p.level));
    }
    lv_label_set_text(lbl_level_, buf);
    SetBar(xp_bar_, static_cast<float>(p.xp), static_cast<float>(XpToNextLevel(p.level)));

    std::snprintf(buf, sizeof(buf), "HP %d   ATK %d\nDEF %d   SPD %d", p.hp_max, p.atk, p.def, p.spd);
    lv_label_set_text(lbl_stats_, buf);
    std::snprintf(buf, sizeof(buf), "En %d  Mood %d  W%d/L%d", p.energy, p.mood, p.wins, p.losses);
    lv_label_set_text(lbl_rec_, buf);
    SetBar(en_bar_, static_cast<float>(p.energy), 100.0f);
    SetBar(mood_bar_, static_cast<float>(p.mood), 100.0f);

    const auto skills = GetSpeciesSkills(p.scene_id, p.species_id);
    for (size_t i = 0; i < 6; ++i) {
        if (i < skills.size()) {
            const bool open = skills[i].unlock_level <= p.level;
            std::snprintf(buf, sizeof(buf), "Lv%d %s %s%d%s", skills[i].unlock_level,
                          SkillAsciiName(skills[i].id).c_str(), EffectShort(skills[i].effect),
                          skills[i].power, open ? "" : " [locked]");
            lv_label_set_text(lbl_skill_[i], buf);
            lv_obj_set_style_text_color(lbl_skill_[i], lv_color_hex(open ? kText : kMuted), 0);
        } else {
            lv_label_set_text(lbl_skill_[i], "");
        }
    }

    lv_label_set_text(lv_obj_get_child(main_btn_, 0), is_main ? "Main *" : "Set Main");
    for (int i = 0; i < 3; ++i) {
        lv_obj_set_style_bg_opa(drill_btn_[i], p.energy >= 20 ? LV_OPA_80 : LV_OPA_30, 0);
    }
}

void PetUi::DoTrain(const char* drill) {
    if (!fx_ || fx_->Training()) return;
    TrainResult r = PetManager::GetInstance().Train(view_uid_, drill);
    if (!r.ok) {
        if (hooks_.toast) hooks_.toast(ToAscii(r.error, 48), 2500);
    }
    RefreshTrain();
}

void PetUi::OnBack(lv_event_t* e) {
    if (auto* s = Self(e)) s->Close();
}
void PetUi::OnPrev(lv_event_t* e) {
    if (auto* s = Self(e)) {
        s->ShowList(false);
        s->SelectIndex(s->view_idx_ - 1);
    }
}
void PetUi::OnNext(lv_event_t* e) {
    if (auto* s = Self(e)) {
        s->ShowList(false);
        s->SelectIndex(s->view_idx_ + 1);
    }
}
void PetUi::OnName(lv_event_t* e) {
    if (auto* s = Self(e)) s->ShowList(lv_obj_has_flag(s->list_, LV_OBJ_FLAG_HIDDEN));
}
void PetUi::OnListItem(lv_event_t* e) {
    auto* s = Self(e);
    if (!s) return;
    lv_obj_t* t = static_cast<lv_obj_t*>(lv_event_get_target(e));
    int idx = static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(t)));
    s->ShowList(false);
    s->SelectIndex(idx);
}
void PetUi::OnDrill(lv_event_t* e) {
    auto* s = Self(e);
    if (!s) return;
    lv_obj_t* t = static_cast<lv_obj_t*>(lv_event_get_target(e));
    int i = static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(t)));
    if (i >= 0 && i < 4) s->DoTrain(kDrillIds[i]);
}
void PetUi::OnMain(lv_event_t* e) {
    auto* s = Self(e);
    if (!s || s->view_uid_.empty()) return;
    std::string err;
    PetManager::GetInstance().SelectChampion(s->view_uid_, nullptr, &err);
    s->RefreshTrain();
    if (s->hooks_.toast) s->hooks_.toast("Main fighter set", 1500);
}

// ---------------------------------------------------------------------------------------------
// battle screen
// ---------------------------------------------------------------------------------------------

PetUi::SideHud PetUi::MakeSideHud(lv_obj_t* parent, bool left, int x, int y, int w) {
    SideHud h;
    h.box = lv_obj_create(parent);
    lv_obj_remove_style_all(h.box);
    lv_obj_set_pos(h.box, x, y);
    lv_obj_set_size(h.box, w, 50);
    lv_obj_set_style_bg_color(h.box, lv_color_hex(kPanelBg), 0);
    lv_obj_set_style_bg_opa(h.box, LV_OPA_70, 0);
    lv_obj_set_style_radius(h.box, 8, 0);
    lv_obj_set_style_border_width(h.box, 1, 0);
    lv_obj_set_style_border_color(h.box, lv_color_hex(left ? 0x38BDF8 : 0xFB7185), 0);
    lv_obj_set_style_border_opa(h.box, LV_OPA_70, 0);
    lv_obj_set_style_pad_all(h.box, 4, 0);
    lv_obj_remove_flag(h.box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(h.box, LV_OBJ_FLAG_CLICKABLE);

    const int bw = w - 10;
    h.name = MakeLabel(h.box, "-");
    lv_obj_set_pos(h.name, 0, -2);
    h.hp = MakeBar(h.box, bw, 9, 0x22C55E);
    lv_obj_set_pos(h.hp.track, 0, 15);
    h.shield = MakeBar(h.box, bw, 3, 0x60A5FA);
    lv_obj_set_style_bg_opa(h.shield.track, LV_OPA_TRANSP, 0);
    lv_obj_set_pos(h.shield.track, 0, 15);
    h.rage = MakeBar(h.box, bw, 4, 0xA855F7);
    lv_obj_set_pos(h.rage.track, 0, 27);
    h.hp_text = MakeLabel(h.box, "", 0x9FB3D1);
    lv_obj_set_pos(h.hp_text, 0, 31);
    h.status = nullptr;

    h.dmg = MakeLabel(parent, "", 0xFCA5A5);
    lv_obj_set_style_bg_color(h.dmg, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(h.dmg, LV_OPA_50, 0);
    lv_obj_set_style_radius(h.dmg, 6, 0);
    lv_obj_set_style_pad_hor(h.dmg, 4, 0);
    lv_obj_add_flag(h.dmg, LV_OBJ_FLAG_HIDDEN);
    return h;
}

void PetUi::BuildBattle() {
    battle_root_ = lv_obj_create(overlay_);
    lv_obj_remove_style_all(battle_root_);
    lv_obj_set_size(battle_root_, sw_, sh_);
    lv_obj_remove_flag(battle_root_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(battle_root_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(battle_root_, LV_OBJ_FLAG_HIDDEN);

    const int w = std::max(90, sw_ / 2 - 12);
    hud_[0] = MakeSideHud(battle_root_, true, 6, 28, w);
    hud_[1] = MakeSideHud(battle_root_, false, sw_ - w - 6, 28, w);

    action_lbl_ = MakeLabel(battle_root_, "");
    lv_obj_set_style_bg_color(action_lbl_, lv_color_hex(kPanelBg), 0);
    lv_obj_set_style_bg_opa(action_lbl_, LV_OPA_80, 0);
    lv_obj_set_style_radius(action_lbl_, 10, 0);
    lv_obj_set_style_pad_hor(action_lbl_, 8, 0);
    lv_obj_set_style_pad_ver(action_lbl_, 3, 0);
    lv_obj_align(action_lbl_, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_add_flag(action_lbl_, LV_OBJ_FLAG_HIDDEN);

    banner_ = MakeLabel(battle_root_, "", 0xFDE047);
    lv_obj_set_style_bg_color(banner_, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(banner_, LV_OPA_70, 0);
    lv_obj_set_style_radius(banner_, 10, 0);
    lv_obj_set_style_pad_hor(banner_, 14, 0);
    lv_obj_set_style_pad_ver(banner_, 8, 0);
    lv_obj_set_style_text_letter_space(banner_, 2, 0);
    lv_obj_align(banner_, LV_ALIGN_CENTER, 0, -sh_ / 6);
    lv_obj_add_flag(banner_, LV_OBJ_FLAG_HIDDEN);
}

void PetUi::HandleBattleEvent(const BattleEvent& ev) {
    switch (ev.type) {
        case BattleEvent::Type::kStart: StartBattle(ev); break;
        case BattleEvent::Type::kAction:
            if (mode_ == Mode::kBattle) ApplyAction(ev);
            break;
        case BattleEvent::Type::kEnd:
            if (mode_ == Mode::kBattle) EndBattle(ev.me_won);
            break;
    }
}

void PetUi::StartBattle(const BattleEvent& ev) {
    if (!battle_root_) return;
    const bool was_open = IsOpen();
    ShowList(false);
    if (train_root_) lv_obj_add_flag(train_root_, LV_OBJ_FLAG_HIDDEN);
    fighter_[0] = ev.me;
    fighter_[1] = ev.foe;
    for (int i = 0; i < 2; ++i) {
        fighter_[i].hp = std::clamp(fighter_[i].hp, 0, std::max(1, fighter_[i].hp_max));
        shown_hp_[i] = static_cast<float>(fighter_[i].hp);
        lunge_[i] = flash_[i] = 0;
        float_t_[i] = -1;
        hit_delay_[i] = -1;
        lv_obj_add_flag(hud_[i].dmg, LV_OBJ_FLAG_HIDDEN);
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%s Lv%d", fighter_[i].name.c_str(), fighter_[i].level);
        lv_label_set_text(hud_[i].name, buf);
    }
    lv_obj_add_flag(banner_, LV_OBJ_FLAG_HIDDEN);
    char intro[96];
    std::snprintf(intro, sizeof(intro), "%s vs %s", fighter_[0].name.c_str(), fighter_[1].name.c_str());
    lv_label_set_text(action_lbl_, intro);
    lv_obj_remove_flag(action_lbl_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(action_lbl_, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_remove_flag(battle_root_, LV_OBJ_FLAG_HIDDEN);
    if (fx_) fx_->ClearStage();
    mode_ = Mode::kBattle;
    end_timer_ = -1;
    shake_ = 0;
    if (!was_open && hooks_.on_open_changed) hooks_.on_open_changed(true);
}

void PetUi::ApplyAction(const BattleEvent& ev) {
    const int a = ev.actor_me ? 0 : 1, t = 1 - a;
    fighter_[0].hp = ev.hp_me;
    fighter_[1].hp = ev.hp_foe;
    fighter_[0].shield = ev.sh_me;
    fighter_[1].shield = ev.sh_foe;
    fighter_[0].rage = ev.rage_me;
    fighter_[1].rage = ev.rage_foe;

    char buf[128];
    const std::string skill = SkillAsciiName(ev.skill_id);
    std::string note = ToAscii(ev.note, 12);
    if (ev.dmg > 0) {
        std::snprintf(buf, sizeof(buf), "%s: %s -%d%s%s", fighter_[a].name.c_str(), skill.c_str(), ev.dmg,
                      note.empty() ? "" : " ", note.c_str());
    } else {
        std::snprintf(buf, sizeof(buf), "%s: %s%s%s", fighter_[a].name.c_str(), skill.c_str(),
                      note.empty() ? "" : " ", note.c_str());
    }
    lv_label_set_text(action_lbl_, buf);
    lv_obj_remove_flag(action_lbl_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(action_lbl_, LV_ALIGN_BOTTOM_MID, 0, -8);

    const bool offensive = ev.effect == "damage" || ev.effect == "crit" || ev.effect == "pierce" ||
                           ev.effect == "stun";
    if (offensive) {
        lunge_[a] = 0.001f;
        hit_delay_[a] = 0.22f;
        pending_dmg_[a] = ev.dmg;
        pending_crit_[a] = note.find("CRIT") != std::string::npos;
    } else if (ev.effect == "heal" && ev.amount > 0) {
        std::snprintf(buf, sizeof(buf), "+%d", ev.amount);
        ShowFloating(a, buf, 0x86EFAC);
    } else if (ev.effect == "shield" && ev.amount > 0) {
        std::snprintf(buf, sizeof(buf), "SH +%d", ev.amount);
        ShowFloating(a, buf, 0x93C5FD);
    } else if (!note.empty()) {
        ShowFloating(a, note, 0xFDBA74);
    } else {
        ShowFloating(a, skill, 0xFDBA74);
    }
    (void)t;
}

void PetUi::EndBattle(bool me_won) {
    lv_label_set_text(banner_, me_won ? "VICTORY!" : "DEFEAT");
    lv_obj_set_style_text_color(banner_, lv_color_hex(me_won ? 0xFDE047 : 0x93C5FD), 0);
    lv_obj_remove_flag(banner_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(banner_, LV_ALIGN_CENTER, 0, -sh_ / 6);
    if (fx_) fx_->StartCelebrate(me_won);
    end_timer_ = 4.5f;
}

void PetUi::ShowFloating(int side, const std::string& text, uint32_t color) {
    if (!hud_[side].dmg) return;
    lv_label_set_text(hud_[side].dmg, text.c_str());
    lv_obj_set_style_text_color(hud_[side].dmg, lv_color_hex(color), 0);
    lv_obj_remove_flag(hud_[side].dmg, LV_OBJ_FLAG_HIDDEN);
    float_t_[side] = 0;
}

void PetUi::UpdateBattleHud(uint32_t dt_ms) {
    const float dt = dt_ms / 1000.0f;
    const float scale = std::clamp(ch_ / 170.0f, 0.6f, 1.3f);
    for (int i = 0; i < 2; ++i) {
        const int t = 1 - i;
        if (lunge_[i] > 0) {
            lunge_[i] += dt / 0.5f;
            if (lunge_[i] >= 1.0f) lunge_[i] = 0;
        }
        if (hit_delay_[i] >= 0) {
            hit_delay_[i] -= dt;
            if (hit_delay_[i] < 0) {
                hit_delay_[i] = -1;
                const float tx = cw_ * (t == 0 ? 0.27f : 0.73f);
                const float ty = ch_ * 0.80f - 45 * scale;
                if (pending_dmg_[i] > 0) {
                    flash_[t] = 1.0f;
                    shake_ = pending_crit_[i] ? 7.0f : 3.5f;
                    if (fx_) fx_->Burst(tx, ty, pending_crit_[i] ? 0xFDE047 : 0xF87171, pending_crit_[i] ? 24 : 14);
                    char b[24];
                    std::snprintf(b, sizeof(b), "-%d", pending_dmg_[i]);
                    ShowFloating(t, b, pending_crit_[i] ? 0xFDE047 : 0xFCA5A5);
                } else {
                    ShowFloating(t, "MISS", 0xCBD5E1);
                }
            }
        }
        flash_[i] = std::max(0.0f, flash_[i] - dt * 3.0f);

        if (float_t_[i] >= 0) {
            float_t_[i] += dt;
            const float sx = sw_ * (i == 0 ? 0.27f : 0.73f);
            const float y = sh_ * 0.80f - 110 * scale - float_t_[i] * 26;
            lv_obj_set_pos(hud_[i].dmg, static_cast<int>(sx) - 18, static_cast<int>(y));
            if (float_t_[i] > 1.2f) {
                float_t_[i] = -1;
                lv_obj_add_flag(hud_[i].dmg, LV_OBJ_FLAG_HIDDEN);
            }
        }

        // smooth HP
        shown_hp_[i] += (fighter_[i].hp - shown_hp_[i]) * std::min(1.0f, dt * 6.0f);
        const float mx = static_cast<float>(std::max(1, fighter_[i].hp_max));
        const float pct = shown_hp_[i] / mx;
        lv_obj_set_style_bg_color(hud_[i].hp.fill,
                                  lv_color_hex(pct > 0.5f ? 0x22C55E : (pct > 0.25f ? 0xEAB308 : 0xEF4444)), 0);
        SetBar(hud_[i].hp, shown_hp_[i], mx);
        SetBar(hud_[i].shield, static_cast<float>(fighter_[i].shield), mx);
        SetBar(hud_[i].rage, static_cast<float>(fighter_[i].rage), 100.0f);
        char b[48];
        std::snprintf(b, sizeof(b), "%d/%d%s", std::max(0, static_cast<int>(std::lround(shown_hp_[i]))),
                      fighter_[i].hp_max, fighter_[i].shield > 0 ? "  SH" : "");
        lv_label_set_text(hud_[i].hp_text, b);
    }
    shake_ = std::max(0.0f, shake_ - dt * 14.0f);
    if (end_timer_ >= 0) {
        end_timer_ -= dt;
        if (end_timer_ <= 0) Close();
    }
}

// ---------------------------------------------------------------------------------------------
// per-frame
// ---------------------------------------------------------------------------------------------

void PetUi::Tick(uint32_t dt_ms) {
    anim_t_ += dt_ms / 1000.0f;
    BattleEvent ev;
    while (BattleSession::GetInstance().Pop(&ev)) {
        HandleBattleEvent(ev);
    }
    if (mode_ == Mode::kTrain) {
        refresh_ms_ += dt_ms;
        if (refresh_ms_ >= 1000) {
            refresh_ms_ = 0;
            if (list_ && lv_obj_has_flag(list_, LV_OBJ_FLAG_HIDDEN)) RefreshTrain();
        }
    } else if (mode_ == Mode::kBattle) {
        UpdateBattleHud(dt_ms);
    }
}

void PetUi::DrawBackdrop(uint16_t* buf, int w, int h) {
    if (mode_ == Mode::kClosed || !buf) return;
    gfx::FillRectAlpha(buf, w, h, 0, 0, w, h, gfx::Hex565(0x000000), mode_ == Mode::kTrain ? 150 : 110);
    if (mode_ == Mode::kTrain) {
        if (view_idx_ < 0 || view_idx_ >= static_cast<int>(pets_.size())) return;
        const PetProfile& p = pets_[view_idx_];
        // stage platform
        const int cx = stage_x_ + stage_w_ / 2;
        const int ground = stage_y_ + static_cast<int>(stage_h_ * 0.80f);
        gfx::FillEllipse(buf, w, h, cx, ground + 6, stage_w_ * 2 / 5, std::max(4, stage_h_ / 14),
                         gfx::Hex565(SpeciesColor(p.scene_id, p.species_id)), 60);
        if (!fx_ || !fx_->Training()) {
            const float scale = std::clamp(stage_h_ / 150.0f, 0.5f, 1.4f);
            DrawPetSprite(buf, w, h, p.scene_id, p.species_id, SpeciesColor(p.scene_id, p.species_id), cx,
                          ground, scale, true, anim_t_);
        }
        return;
    }
    // battle
    const float scale = std::clamp(h / 170.0f, 0.6f, 1.3f);
    const int ground = static_cast<int>(h * 0.80f);
    const int jitter = shake_ > 0.1f ? static_cast<int>(std::sin(anim_t_ * 70.0f) * shake_) : 0;
    gfx::FillEllipse(buf, w, h, w / 2, ground + 8, w * 2 / 5, std::max(5, h / 16), gfx::Hex565(0x000000), 70);
    for (int i = 0; i < 2; ++i) {
        const BattleFighter& f = fighter_[i];
        if (f.species_id.empty()) continue;
        const float dir = i == 0 ? 1.0f : -1.0f;
        const float off = lunge_[i] > 0 ? std::sin(lunge_[i] * 3.14159f) * w * 0.14f * dir : 0.0f;
        const int x = static_cast<int>(w * (i == 0 ? 0.27f : 0.73f) + off) + jitter;
        const bool dead = fighter_[i].hp <= 0 && shown_hp_[i] < 1.0f;
        DrawPetSprite(buf, w, h, f.scene_id, f.species_id, f.color, x, ground + (dead ? 10 : 0), scale,
                      i == 0, anim_t_ + i * 0.7f, dead ? 0.7f : flash_[i]);
    }
}

}  // namespace diyfor::screensaver::pet
