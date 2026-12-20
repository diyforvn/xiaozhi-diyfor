#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <lvgl.h>

#include "battle_session.h"
#include "pet_fx.h"
#include "pet_manager.h"

namespace diyfor::screensaver::pet {

// Game-style pet screens drawn over the LCD screensaver:
//   * Train screen  - pick a pet from the list, see level / XP / stats / skills and train it.
//   * Battle screen - live view of an arena match driven by the web arena (HP, skills, damage).
// All widgets are children of the screensaver overlay and use the default (ASCII) LVGL font.
class PetUi {
public:
    enum class Mode { kClosed, kTrain, kBattle };

    struct Hooks {
        // Show a short message on the host toast label.
        std::function<void(const std::string&, int)> toast;
        // Called whenever the pet UI opens / closes so the host can hide its own HUD.
        std::function<void(bool open)> on_open_changed;
    };

    void Build(lv_obj_t* overlay, int screen_w, int screen_h, int canvas_w, int canvas_h,
               PetFx* fx, Hooks hooks);
    // The overlay was deleted by the host: forget every widget pointer.
    void Detach();

    void OpenTrain();
    void Close();
    bool IsOpen() const { return mode_ != Mode::kClosed; }
    Mode mode() const { return mode_; }

    // Called every LVGL timer tick (display already locked).
    void Tick(uint32_t dt_ms);
    // Dims the scene and draws the pet sprites for the current screen (before PetFx::Draw).
    void DrawBackdrop(uint16_t* buf, int w, int h);

private:
    struct Bar {
        lv_obj_t* track = nullptr;
        lv_obj_t* fill = nullptr;
        int width = 0;
    };
    struct SideHud {
        lv_obj_t* box = nullptr;
        lv_obj_t* name = nullptr;
        lv_obj_t* hp_text = nullptr;
        lv_obj_t* status = nullptr;
        Bar hp;
        Bar shield;
        Bar rage;
        lv_obj_t* dmg = nullptr;  // floating damage / heal number
    };

    // --- construction helpers
    lv_obj_t* MakeButton(lv_obj_t* parent, const char* text, uint32_t color, int height, int pad_x);
    lv_obj_t* MakeLabel(lv_obj_t* parent, const char* text, uint32_t color = 0xFFFFFF);
    Bar MakeBar(lv_obj_t* parent, int width, int height, uint32_t fill_color);
    static void SetBar(Bar& bar, float value, float max_value);
    void BuildTrain();
    void BuildBattle();
    SideHud MakeSideHud(lv_obj_t* parent, bool left, int x, int y, int w);

    // --- train screen
    void RefreshTrain();
    void ShowList(bool show);
    void SelectIndex(int idx);
    void DoTrain(const char* drill);
    void SetStageRect();
    std::vector<PetProfile> pets_;
    int view_idx_ = 0;
    std::string view_uid_;
    uint32_t refresh_ms_ = 0;
    int stage_x_ = 0, stage_y_ = 0, stage_w_ = 0, stage_h_ = 0;  // canvas coordinates

    // --- battle screen
    void HandleBattleEvent(const BattleEvent& ev);
    void StartBattle(const BattleEvent& ev);
    void ApplyAction(const BattleEvent& ev);
    void EndBattle(bool me_won);
    void UpdateBattleHud(uint32_t dt_ms);
    void ShowFloating(int side, const std::string& text, uint32_t color);
    BattleFighter fighter_[2];
    float shown_hp_[2] = {0, 0};
    float lunge_[2] = {0, 0};      // 0..1 attack animation progress (0 = idle)
    float flash_[2] = {0, 0};      // red hit flash
    float float_t_[2] = {-1, -1};  // floating number animation (seconds, <0 = hidden)
    float hit_delay_[2] = {-1, -1};  // time until the target of side i's attack gets hit
    int pending_dmg_[2] = {0, 0};
    bool pending_crit_[2] = {false, false};
    float end_timer_ = -1;
    float anim_t_ = 0;
    float shake_ = 0;

    // --- static callbacks
    static void OnBack(lv_event_t* e);
    static void OnPrev(lv_event_t* e);
    static void OnNext(lv_event_t* e);
    static void OnName(lv_event_t* e);
    static void OnListItem(lv_event_t* e);
    static void OnDrill(lv_event_t* e);
    static void OnMain(lv_event_t* e);

    lv_obj_t* overlay_ = nullptr;
    int sw_ = 320, sh_ = 240, cw_ = 320, ch_ = 240;
    PetFx* fx_ = nullptr;
    Hooks hooks_;
    Mode mode_ = Mode::kClosed;

    // train widgets
    lv_obj_t* train_root_ = nullptr;
    lv_obj_t* panel_ = nullptr;
    lv_obj_t* name_btn_ = nullptr;
    lv_obj_t* name_lbl_ = nullptr;
    lv_obj_t* lbl_level_ = nullptr;
    lv_obj_t* lbl_stats_ = nullptr;
    lv_obj_t* lbl_rec_ = nullptr;
    lv_obj_t* lbl_skills_head_ = nullptr;
    lv_obj_t* lbl_skill_[6] = {};
    lv_obj_t* drill_btn_[4] = {};
    lv_obj_t* main_btn_ = nullptr;
    lv_obj_t* list_ = nullptr;
    Bar xp_bar_, en_bar_, mood_bar_;
    int body_w_ = 120;

    // battle widgets
    lv_obj_t* battle_root_ = nullptr;
    lv_obj_t* action_lbl_ = nullptr;
    lv_obj_t* banner_ = nullptr;
    SideHud hud_[2];
};

}  // namespace diyfor::screensaver::pet
