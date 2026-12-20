#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <lvgl.h>

#include "../pet/pet_fx.h"
#include "../pet/pet_ui.h"
#include "../screensaver_types.h"
#include "lcd_screensaver.h"

namespace diyfor::screensaver::lcd {

class LcdScreensaverHost {
public:
    using RosterChangedCallback =
        std::function<void(const std::string& scene_id, const std::vector<std::string>& roster)>;

    LcdScreensaverHost();
    ~LcdScreensaverHost();

    std::vector<ScreensaverInfo> ListScenes() const;
    bool HasScene(const std::string& id) const;

    bool Start(const std::string& scene_id, const ScreensaverConfig& cfg,
               std::function<void()> on_exit_cb,
               RosterChangedCallback on_roster_changed_cb = nullptr);
    void Stop();
    void ApplyConfig(const ScreensaverConfig& cfg);
    void TriggerInteract(InteractionAction action, int norm_x = -1, int norm_y = -1,
                         const std::string& species_id = "");
    bool OnDisplayRotationChanged();
    // Opens the game-style pet training screen (same as the "Pet" HUD button).
    bool OpenPetScreen();

    bool IsActive() const { return active_; }
    std::string ActiveSceneId() const { return active_scene_ ? active_scene_->Id() : ""; }
    std::vector<std::string> ActiveRoster() const {
        return active_scene_ ? active_scene_->CurrentRoster() : std::vector<std::string>{};
    }

private:
    std::unique_ptr<LcdScreensaverScene> CreateScene(const std::string& id) const;
    bool AllocCanvasBuffer(int screen_w, int screen_h);
    void FreeCanvasBuffer();
    void BuildOverlay(int screen_w, int screen_h);
    void RebuildSpeciesBar();
    void SetSpeciesPickerVisible(bool visible);
    void NotifyRosterChanged();
    void UpdateHudLabels();
    void UpdateClockLabel();
    void ProcessPetEvents();
    void OnPetUiOpenChanged(bool open);
    void ShowPetToast(const std::string& text, int duration_ms);

    static void OnTimerTick(lv_timer_t* timer);
    static void OnCanvasEvent(lv_event_t* e);
    static void OnModeBtnEvent(lv_event_t* e);
    static void OnAddBtnEvent(lv_event_t* e);
    static void OnSpeciesBtnEvent(lv_event_t* e);
    static void OnRemoveBtnEvent(lv_event_t* e);
    static void OnExitBtnEvent(lv_event_t* e);
    static void OnPetBtnEvent(lv_event_t* e);

    bool active_ = false;
    bool species_picker_open_ = false;
    ScreensaverConfig cfg_;
    std::function<void()> on_exit_cb_;
    RosterChangedCallback on_roster_changed_cb_;
    std::unique_ptr<LcdScreensaverScene> active_scene_;
    std::vector<SpeciesInfo> cached_species_;

    InteractionAction touch_mode_ = InteractionAction::kFeed;

    uint16_t* canvas_buf_ = nullptr;
    int screen_w_ = 320;
    int screen_h_ = 240;
    int buf_w_ = 320;
    int buf_h_ = 240;
    int64_t last_tick_us_ = 0;
    int last_clock_min_ = -1;

    lv_obj_t* overlay_ = nullptr;
    lv_obj_t* canvas_ = nullptr;
    lv_obj_t* clock_pill_ = nullptr;
    lv_obj_t* clock_label_ = nullptr;
    lv_obj_t* exit_btn_ = nullptr;
    lv_obj_t* pet_toast_ = nullptr;
    int toast_ms_left_ = 0;
    pet::PetFx pet_fx_;
    pet::PetUi pet_ui_;
    lv_obj_t* pet_btn_ = nullptr;
    lv_obj_t* species_bar_ = nullptr;
    lv_obj_t* hud_bar_ = nullptr;
    lv_obj_t* feed_btn_ = nullptr;
    lv_obj_t* tease_btn_ = nullptr;
    lv_obj_t* add_btn_ = nullptr;
    lv_obj_t* add_label_ = nullptr;
    lv_timer_t* timer_ = nullptr;
};

}  // namespace diyfor::screensaver::lcd