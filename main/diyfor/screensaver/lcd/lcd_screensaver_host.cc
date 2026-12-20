#include "lcd_screensaver_host.h"

#include <algorithm>
#include <cctype>
#include <ctime>

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>

#include "application.h"
#include "aquarium_scene.h"
#include "board.h"
#include "display.h"
#include "farm_scene.h"
#include "../pet/pet_manager.h"
#include "sky_scene.h"
#include "zoo_scene.h"

static const char* TAG = "LcdScreensaver";

namespace diyfor::screensaver::lcd {

namespace {

lv_obj_t* CreatePillButton(lv_obj_t* parent, const char* text, uint32_t bg_hex, int height_px = 24,
                           int pad_x = 8) {
    lv_obj_t* btn = lv_obj_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_set_size(btn, LV_SIZE_CONTENT, height_px);
    lv_obj_set_style_pad_left(btn, pad_x, 0);
    lv_obj_set_style_pad_right(btn, pad_x, 0);
    lv_obj_set_style_pad_top(btn, 2, 0);
    lv_obj_set_style_pad_bottom(btn, 2, 0);
    lv_obj_set_style_radius(btn, height_px / 2, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(bg_hex), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_70, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_opa(btn, LV_OPA_30, 0);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(btn, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, LV_FONT_DEFAULT, 0);
    lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
    lv_obj_center(lbl);
    return btn;
}

}  // namespace

LcdScreensaverHost::LcdScreensaverHost() = default;

LcdScreensaverHost::~LcdScreensaverHost() { Stop(); }

std::vector<ScreensaverInfo> LcdScreensaverHost::ListScenes() const {
    return {
        {"aquarium", "Be ca (Aquarium)",
         "8 loai ca boi (ca he, ca map, ca noc, Koi...), rong reu, nha bot, cho an/choc",
         ScreensaverBranch::kLcd},
        {"farm", "Trang trai (Farm)",
         "7 loai gia cam (ga mai, ga trong, ga con, vit, ngong, ga tay), ao boi, cho an/choc",
         ScreensaverBranch::kLcd},
        {"zoo", "Vuon thu (Zoo)",
         "7 loai thu (su tu, ho, voi, huou cao co, gau truc, khi, ngua van), cho an/choc",
         ScreensaverBranch::kLcd},
        {"sky", "Bau troi (Sky)",
         "6 loai chim (dai bang, vet, chim en, bo cau, cu meo, hong hac), cuc quang/cau vong",
         ScreensaverBranch::kLcd},
    };
}

bool LcdScreensaverHost::HasScene(const std::string& id) const {
    return id == "aquarium" || id == "farm" || id == "zoo" || id == "sky";
}

std::unique_ptr<LcdScreensaverScene> LcdScreensaverHost::CreateScene(const std::string& id) const {
    if (id == "aquarium")
        return std::make_unique<AquariumScene>();
    if (id == "farm")
        return std::make_unique<FarmScene>();
    if (id == "zoo")
        return std::make_unique<ZooScene>();
    if (id == "sky")
        return std::make_unique<SkyScene>();
    return nullptr;
}

bool LcdScreensaverHost::AllocCanvasBuffer(int screen_w, int screen_h) {
    FreeCanvasBuffer();
    screen_w_ = std::max(64, screen_w);
    screen_h_ = std::max(64, screen_h);

    const size_t full_bytes = static_cast<size_t>(screen_w_) * screen_h_ * sizeof(uint16_t);
    canvas_buf_ =
        static_cast<uint16_t*>(heap_caps_malloc(full_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (canvas_buf_ != nullptr) {
        buf_w_ = screen_w_;
        buf_h_ = screen_h_;
        return true;
    }

    if (full_bytes <= 80 * 1024) {
        canvas_buf_ = static_cast<uint16_t*>(
            heap_caps_malloc(full_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
        if (canvas_buf_ != nullptr) {
            buf_w_ = screen_w_;
            buf_h_ = screen_h_;
            return true;
        }
    }

    buf_w_ = std::max(64, screen_w_ / 2);
    buf_h_ = std::max(64, screen_h_ / 2);
    const size_t half_bytes = static_cast<size_t>(buf_w_) * buf_h_ * sizeof(uint16_t);
    canvas_buf_ =
        static_cast<uint16_t*>(heap_caps_malloc(half_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (canvas_buf_ == nullptr) {
        ESP_LOGE(TAG, "Failed to allocate canvas buffer (%u bytes)",
                 static_cast<unsigned>(half_bytes));
        return false;
    }
    ESP_LOGI(TAG, "Using half-res canvas (%dx%d -> %dx%d)", buf_w_, buf_h_, screen_w_, screen_h_);
    return true;
}

void LcdScreensaverHost::FreeCanvasBuffer() {
    if (canvas_buf_ != nullptr) {
        heap_caps_free(canvas_buf_);
        canvas_buf_ = nullptr;
    }
}

void LcdScreensaverHost::BuildOverlay(int screen_w, int screen_h) {
    overlay_ = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(overlay_);
    lv_obj_set_size(overlay_, screen_w, screen_h);
    lv_obj_set_style_bg_color(overlay_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(overlay_, LV_OPA_COVER, 0);
    lv_obj_remove_flag(overlay_, LV_OBJ_FLAG_SCROLLABLE);

    canvas_ = lv_canvas_create(overlay_);
    lv_canvas_set_buffer(canvas_, canvas_buf_, buf_w_, buf_h_, LV_COLOR_FORMAT_RGB565);
    if (buf_w_ != screen_w || buf_h_ != screen_h) {
        const uint32_t sx = static_cast<uint32_t>((screen_w * 256 + buf_w_ / 2) / buf_w_);
        const uint32_t sy = static_cast<uint32_t>((screen_h * 256 + buf_h_ / 2) / buf_h_);
        lv_image_set_scale_x(canvas_, sx);
        lv_image_set_scale_y(canvas_, sy);
    }
    lv_obj_center(canvas_);
    lv_obj_add_flag(canvas_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(canvas_, OnCanvasEvent, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(canvas_, OnCanvasEvent, LV_EVENT_LONG_PRESSED, this);

    // Top-left clock pill
    clock_pill_ = lv_obj_create(overlay_);
    lv_obj_remove_style_all(clock_pill_);
    lv_obj_set_size(clock_pill_, LV_SIZE_CONTENT, 22);
    lv_obj_set_style_pad_left(clock_pill_, 8, 0);
    lv_obj_set_style_pad_right(clock_pill_, 8, 0);
    lv_obj_set_style_pad_top(clock_pill_, 2, 0);
    lv_obj_set_style_pad_bottom(clock_pill_, 2, 0);
    lv_obj_set_style_radius(clock_pill_, 11, 0);
    lv_obj_set_style_bg_color(clock_pill_, lv_color_hex(0x0B1524), 0);
    lv_obj_set_style_bg_opa(clock_pill_, LV_OPA_50, 0);
    lv_obj_align(clock_pill_, LV_ALIGN_TOP_LEFT, 8, 6);
    clock_label_ = lv_label_create(clock_pill_);
    lv_label_set_text(clock_label_, "--:--");
    lv_obj_set_style_text_font(clock_label_, LV_FONT_DEFAULT, 0);
    lv_obj_set_style_text_color(clock_label_, lv_color_white(), 0);
    lv_obj_center(clock_label_);

    // Top-right exit button
    exit_btn_ = CreatePillButton(overlay_, "X", 0x1A2233);
    lv_obj_align(exit_btn_, LV_ALIGN_TOP_RIGHT, -8, 6);
    lv_obj_add_event_cb(exit_btn_, OnExitBtnEvent, LV_EVENT_CLICKED, this);

    // Pet toast (level-up / training / match result). ASCII only: default LVGL font.
    pet_toast_ = lv_label_create(overlay_);
    lv_label_set_text(pet_toast_, "");
    lv_obj_set_style_text_font(pet_toast_, LV_FONT_DEFAULT, 0);
    lv_obj_set_style_text_color(pet_toast_, lv_color_white(), 0);
    lv_obj_set_style_bg_color(pet_toast_, lv_color_hex(0x0B1524), 0);
    lv_obj_set_style_bg_opa(pet_toast_, LV_OPA_70, 0);
    lv_obj_set_style_radius(pet_toast_, 10, 0);
    lv_obj_set_style_pad_hor(pet_toast_, 8, 0);
    lv_obj_set_style_pad_ver(pet_toast_, 3, 0);
    lv_obj_align(pet_toast_, LV_ALIGN_TOP_MID, 0, 32);
    lv_obj_add_flag(pet_toast_, LV_OBJ_FLAG_HIDDEN);
    toast_ms_left_ = 0;

    // Species picker tray (hidden until user taps +Add)
    species_bar_ = lv_obj_create(overlay_);
    lv_obj_remove_style_all(species_bar_);
    lv_obj_set_width(species_bar_, std::max(160, screen_w - 16));
    lv_obj_set_height(species_bar_, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(species_bar_, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(species_bar_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(species_bar_, 5, 0);
    lv_obj_set_style_pad_row(species_bar_, 4, 0);
    lv_obj_set_style_pad_column(species_bar_, 4, 0);
    lv_obj_set_style_radius(species_bar_, 12, 0);
    lv_obj_set_style_bg_color(species_bar_, lv_color_hex(0x091322), 0);
    lv_obj_set_style_bg_opa(species_bar_, LV_OPA_80, 0);
    lv_obj_set_style_border_width(species_bar_, 1, 0);
    lv_obj_set_style_border_color(species_bar_, lv_color_hex(0x38BDF8), 0);
    lv_obj_set_style_border_opa(species_bar_, LV_OPA_50, 0);
    lv_obj_align(species_bar_, LV_ALIGN_BOTTOM_MID, 0, -34);
    lv_obj_remove_flag(species_bar_, LV_OBJ_FLAG_SCROLLABLE);

    // Bottom interactive HUD bar
    hud_bar_ = lv_obj_create(overlay_);
    lv_obj_remove_style_all(hud_bar_);
    // Fixed width + wrap: on narrow LCDs the buttons flow onto a second row instead of
    // running off the edges of the screen.
    lv_obj_set_size(hud_bar_, screen_w - 12, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(hud_bar_, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(hud_bar_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(hud_bar_, 6, 0);
    lv_obj_set_style_pad_row(hud_bar_, 4, 0);
    lv_obj_align(hud_bar_, LV_ALIGN_BOTTOM_MID, 0, -6);

    feed_btn_ = CreatePillButton(hud_bar_, "Cho an", 0x2E7D32);
    lv_obj_set_user_data(feed_btn_,
                         reinterpret_cast<void*>(static_cast<intptr_t>(InteractionAction::kFeed)));
    lv_obj_add_event_cb(feed_btn_, OnModeBtnEvent, LV_EVENT_CLICKED, this);

    tease_btn_ = CreatePillButton(hud_bar_, "Choc", 0xEF6C00);
    lv_obj_set_user_data(tease_btn_,
                         reinterpret_cast<void*>(static_cast<intptr_t>(InteractionAction::kTease)));
    lv_obj_add_event_cb(tease_btn_, OnModeBtnEvent, LV_EVENT_CLICKED, this);

    add_btn_ = CreatePillButton(hud_bar_, active_scene_->AddButtonLabel(), 0x0277BD);
    add_label_ = lv_obj_get_child(add_btn_, 0);
    lv_obj_add_event_cb(add_btn_, OnAddBtnEvent, LV_EVENT_CLICKED, this);

    // "Pet" entry lives in the top row next to the X button, so it is always visible
    // (even when the bottom HUD is hidden or crowded).
    pet_btn_ = CreatePillButton(overlay_, "Pet", 0x6A1B9A);
    lv_obj_align(pet_btn_, LV_ALIGN_TOP_RIGHT, -46, 6);
    lv_obj_add_event_cb(pet_btn_, OnPetBtnEvent, LV_EVENT_CLICKED, this);

    // Game-style pet screens (training list + live arena view) sit above the HUD.
    {
        pet::PetUi::Hooks hooks;
        hooks.toast = [this](const std::string& text, int ms) { ShowPetToast(text, ms); };
        hooks.on_open_changed = [this](bool open) { OnPetUiOpenChanged(open); };
        pet_ui_.Build(overlay_, screen_w, screen_h, buf_w_, buf_h_, &pet_fx_, std::move(hooks));
    }
    lv_obj_move_foreground(exit_btn_);
    lv_obj_move_foreground(pet_toast_);

    species_picker_open_ = false;
    RebuildSpeciesBar();
    UpdateHudLabels();
    UpdateClockLabel();
}

void LcdScreensaverHost::RebuildSpeciesBar() {
    if (!species_bar_ || !active_scene_)
        return;
    lv_obj_clean(species_bar_);
    cached_species_ = active_scene_->SupportedSpecies();

    for (size_t i = 0; i < cached_species_.size(); ++i) {
        const auto& sp = cached_species_[i];
        lv_obj_t* btn = CreatePillButton(species_bar_, sp.label, 0x16243D, 21, 7);
        lv_obj_set_style_border_color(btn, lv_color_hex(sp.preview_color), 0);
        lv_obj_set_style_border_opa(btn, LV_OPA_90, 0);
        lv_obj_set_user_data(btn, reinterpret_cast<void*>(static_cast<uintptr_t>(i)));
        lv_obj_add_event_cb(btn, OnSpeciesBtnEvent, LV_EVENT_CLICKED, this);
    }

    lv_obj_t* rem_btn = CreatePillButton(species_bar_, "-Bot", 0x7F1D1D, 21, 7);
    lv_obj_add_event_cb(rem_btn, OnRemoveBtnEvent, LV_EVENT_CLICKED, this);
}

void LcdScreensaverHost::SetSpeciesPickerVisible(bool visible) {
    species_picker_open_ = visible;
    if (!species_bar_)
        return;
    if (species_picker_open_ && cfg_.show_hud) {
        lv_obj_remove_flag(species_bar_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(species_bar_, LV_OBJ_FLAG_HIDDEN);
    }
    if (add_btn_) {
        lv_obj_set_style_border_opa(add_btn_, species_picker_open_ ? LV_OPA_90 : LV_OPA_30, 0);
    }
}

void LcdScreensaverHost::NotifyRosterChanged() {
    if (!on_roster_changed_cb_ || !active_scene_)
        return;
    std::string scene_id = active_scene_->Id();
    std::vector<std::string> roster = active_scene_->CurrentRoster();
    auto cb = on_roster_changed_cb_;
    Application::GetInstance().Schedule([cb = std::move(cb), scene_id = std::move(scene_id),
                                         roster = std::move(roster)]() { cb(scene_id, roster); });
}

void LcdScreensaverHost::UpdateHudLabels() {
    if (!overlay_)
        return;
    if (cfg_.show_clock) {
        lv_obj_remove_flag(clock_pill_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(clock_pill_, LV_OBJ_FLAG_HIDDEN);
    }

    if (cfg_.show_hud) {
        lv_obj_remove_flag(hud_bar_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(hud_bar_, LV_OBJ_FLAG_HIDDEN);
        species_picker_open_ = false;
    }

    SetSpeciesPickerVisible(species_picker_open_);

    if (feed_btn_ && tease_btn_) {
        bool is_feed = (touch_mode_ == InteractionAction::kFeed);
        lv_obj_set_style_bg_opa(feed_btn_, is_feed ? LV_OPA_90 : LV_OPA_50, 0);
        lv_obj_set_style_border_opa(feed_btn_, is_feed ? LV_OPA_90 : LV_OPA_20, 0);
        lv_obj_set_style_bg_opa(tease_btn_, !is_feed ? LV_OPA_90 : LV_OPA_50, 0);
        lv_obj_set_style_border_opa(tease_btn_, !is_feed ? LV_OPA_90 : LV_OPA_20, 0);
    }

    if (add_label_ && active_scene_) {
        lv_label_set_text(add_label_, active_scene_->AddButtonLabel());
    }
}

void LcdScreensaverHost::ShowPetToast(const std::string& text, int duration_ms) {
    if (!pet_toast_) {
        return;
    }
    lv_label_set_text(pet_toast_, text.c_str());
    lv_obj_remove_flag(pet_toast_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(pet_toast_, LV_ALIGN_TOP_MID, 0, 32);
    toast_ms_left_ = duration_ms;
}

// Runs inside the LVGL timer (display already locked).
void LcdScreensaverHost::ProcessPetEvents() {
    pet::PetEvent ev;
    while (pet::PetManager::GetInstance().PopEvent(&ev)) {
        switch (ev.type) {
            case pet::PetEvent::Type::kLevelUp:
                pet_fx_.StartFireworks(ev.color);
                ShowPetToast("LEVEL UP! " + ev.text, 3000);
                break;
            case pet::PetEvent::Type::kTrain: {
                pet_fx_.StartTraining(ev.drill, ev.scene_id, ev.species_id, ev.color, 5000);
                std::string label = ev.drill == "rest" ? "REST" : "TRAIN " + ev.drill;
                for (auto& c : label) {
                    c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
                }
                ShowPetToast(label + ": " + ev.text, 5000);
                break;
            }
            case pet::PetEvent::Type::kWin:
                if (pet_ui_.mode() != pet::PetUi::Mode::kBattle) pet_fx_.StartCelebrate(true);
                ShowPetToast(ev.text, 3500);
                break;
            case pet::PetEvent::Type::kLose:
                if (pet_ui_.mode() != pet::PetUi::Mode::kBattle) pet_fx_.StartCelebrate(false);
                ShowPetToast(ev.text, 3000);
                break;
            default:
                break;
        }
    }
}

void LcdScreensaverHost::UpdateClockLabel() {
    if (!clock_label_ || !cfg_.show_clock)
        return;
    time_t now = time(nullptr);
    struct tm* tm_now = localtime(&now);
    if (tm_now && tm_now->tm_year >= 2025 - 1900) {
        int cur_min = tm_now->tm_hour * 60 + tm_now->tm_min;
        if (cur_min != last_clock_min_) {
            last_clock_min_ = cur_min;
            char buf[16];
            strftime(buf, sizeof(buf), "%H:%M", tm_now);
            lv_label_set_text(clock_label_, buf);
        }
    }
}

bool LcdScreensaverHost::Start(const std::string& scene_id, const ScreensaverConfig& cfg,
                               std::function<void()> on_exit_cb,
                               RosterChangedCallback on_roster_changed_cb) {
    auto display = Board::GetInstance().GetDisplay();
    if (!display || !display->SupportsGuiOperations() || display->IsMonochrome()) {
        return false;
    }

    auto scene = CreateScene(scene_id);
    if (!scene) {
        return false;
    }

    Stop();

    cfg_ = cfg;
    on_exit_cb_ = std::move(on_exit_cb);
    on_roster_changed_cb_ = std::move(on_roster_changed_cb);
    touch_mode_ = InteractionAction::kFeed;

    if (!AllocCanvasBuffer(display->width(), display->height())) {
        return false;
    }

    active_scene_ = std::move(scene);
    active_scene_->Init(buf_w_, buf_h_, cfg_);
    active_scene_->SetFedCallback([](const std::string& scene_id, const std::string& species_id) {
        pet::PetManager::GetInstance().OnCreatureFed(scene_id, species_id);
    });
    pet_fx_.Reset();
    pet::PetManager::GetInstance().ClearEvents();

    {
        DisplayLockGuard lock(display);
        if (!lock) {
            active_scene_.reset();
            FreeCanvasBuffer();
            return false;
        }
        BuildOverlay(display->width(), display->height());
        active_scene_->Render(canvas_buf_, buf_w_, buf_h_, cfg_);
        lv_obj_invalidate(canvas_);
        last_tick_us_ = esp_timer_get_time();
        uint32_t period_ms =
            static_cast<uint32_t>(std::clamp(1000 / std::clamp(cfg_.fps, 10, 30), 33, 100));
        timer_ = lv_timer_create(OnTimerTick, period_ms, this);
    }

    active_ = true;
    ESP_LOGI(TAG, "Started LCD screensaver '%s' (%dx%d, canvas %dx%d)", scene_id.c_str(), screen_w_,
             screen_h_, buf_w_, buf_h_);
    return true;
}

void LcdScreensaverHost::Stop() {
    if (!active_ && !overlay_ && !canvas_buf_) {
        return;
    }
    active_ = false;
    species_picker_open_ = false;
    auto display = Board::GetInstance().GetDisplay();
    if (display && display->SupportsGuiOperations()) {
        DisplayLockGuard lock(display);
        if (timer_) {
            lv_timer_delete(timer_);
            timer_ = nullptr;
        }
        if (overlay_) {
            pet_ui_.Detach();
            lv_obj_delete(overlay_);
            overlay_ = nullptr;
            canvas_ = nullptr;
            clock_pill_ = nullptr;
            clock_label_ = nullptr;
            exit_btn_ = nullptr;
            pet_btn_ = nullptr;
            pet_toast_ = nullptr;
            species_bar_ = nullptr;
            hud_bar_ = nullptr;
            feed_btn_ = nullptr;
            tease_btn_ = nullptr;
            add_btn_ = nullptr;
            add_label_ = nullptr;
        }
    }
    active_scene_.reset();
    cached_species_.clear();
    FreeCanvasBuffer();
    last_clock_min_ = -1;
}

void LcdScreensaverHost::ApplyConfig(const ScreensaverConfig& cfg) {
    cfg_ = cfg;
    if (!active_ || !active_scene_)
        return;

    auto display = Board::GetInstance().GetDisplay();
    if (!display)
        return;
    DisplayLockGuard lock(display);
    if (!lock)
        return;

    active_scene_->ApplyConfig(cfg_);
    UpdateHudLabels();
    if (timer_) {
        uint32_t period_ms =
            static_cast<uint32_t>(std::clamp(1000 / std::clamp(cfg_.fps, 10, 30), 33, 100));
        lv_timer_set_period(timer_, period_ms);
    }
}

bool LcdScreensaverHost::OnDisplayRotationChanged() {
    if (!active_ || !active_scene_) {
        return true;
    }

    auto display = Board::GetInstance().GetDisplay();
    if (!display) {
        return false;
    }

    DisplayLockGuard lock(display);
    if (!lock) {
        return false;
    }

    if (overlay_) {
        pet_ui_.Detach();
        lv_obj_delete(overlay_);
        overlay_ = nullptr;
        canvas_ = nullptr;
        clock_pill_ = nullptr;
        clock_label_ = nullptr;
        exit_btn_ = nullptr;
        pet_btn_ = nullptr;
        pet_toast_ = nullptr;
        species_bar_ = nullptr;
        hud_bar_ = nullptr;
        feed_btn_ = nullptr;
        tease_btn_ = nullptr;
        add_btn_ = nullptr;
        add_label_ = nullptr;
    }
    FreeCanvasBuffer();

    if (!AllocCanvasBuffer(display->width(), display->height())) {
        if (timer_) {
            lv_timer_delete(timer_);
            timer_ = nullptr;
        }
        active_ = false;
        active_scene_.reset();
        return false;
    }

    active_scene_->Init(buf_w_, buf_h_, cfg_);
    BuildOverlay(display->width(), display->height());
    active_scene_->Render(canvas_buf_, buf_w_, buf_h_, cfg_);
    lv_obj_invalidate(canvas_);
    last_tick_us_ = esp_timer_get_time();
    return true;
}

void LcdScreensaverHost::TriggerInteract(InteractionAction action, int norm_x, int norm_y,
                                         const std::string& species_id) {
    if (!active_ || !active_scene_)
        return;
    auto display = Board::GetInstance().GetDisplay();
    if (!display)
        return;
    DisplayLockGuard lock(display);
    if (!lock)
        return;

    int cx = (norm_x >= 0 && norm_x <= 100) ? (buf_w_ * norm_x / 100) : (buf_w_ / 2);
    int cy = (norm_y >= 0 && norm_y <= 100) ? (buf_h_ * norm_y / 100) : (buf_h_ / 2);
    active_scene_->OnInteract(cx, cy, action, species_id);
    if (action == InteractionAction::kAddEntity || action == InteractionAction::kRemoveEntity) {
        NotifyRosterChanged();
    }
}

void LcdScreensaverHost::OnTimerTick(lv_timer_t* timer) {
    auto* self = static_cast<LcdScreensaverHost*>(lv_timer_get_user_data(timer));
    if (!self || !self->active_ || !self->active_scene_ || !self->canvas_buf_)
        return;

    int64_t now = esp_timer_get_time();
    uint32_t dt_ms =
        static_cast<uint32_t>(std::clamp<int64_t>((now - self->last_tick_us_) / 1000, 10, 100));
    self->last_tick_us_ = now;

    self->active_scene_->Step(dt_ms, self->cfg_);
    self->active_scene_->Render(self->canvas_buf_, self->buf_w_, self->buf_h_, self->cfg_);
    self->ProcessPetEvents();
    self->pet_ui_.Tick(dt_ms);
    self->pet_ui_.DrawBackdrop(self->canvas_buf_, self->buf_w_, self->buf_h_);
    if (self->pet_fx_.Active()) {
        self->pet_fx_.Update(dt_ms, self->buf_w_, self->buf_h_);
        self->pet_fx_.Draw(self->canvas_buf_, self->buf_w_, self->buf_h_);
    }
    if (self->pet_toast_ && self->toast_ms_left_ > 0) {
        self->toast_ms_left_ -= static_cast<int>(dt_ms);
        if (self->toast_ms_left_ <= 0) {
            lv_obj_add_flag(self->pet_toast_, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (self->canvas_) {
        lv_obj_invalidate(self->canvas_);
    }
    self->UpdateClockLabel();
}

void LcdScreensaverHost::OnCanvasEvent(lv_event_t* e) {
    auto* self = static_cast<LcdScreensaverHost*>(lv_event_get_user_data(e));
    if (!self || !self->active_ || !self->active_scene_)
        return;

    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_LONG_PRESSED) {
        if (self->on_exit_cb_) {
            Application::GetInstance().Schedule([cb = self->on_exit_cb_]() { cb(); });
        }
        return;
    }

    if (code == LV_EVENT_CLICKED) {
        if (self->pet_ui_.IsOpen()) {
            return;
        }
        if (self->species_picker_open_) {
            self->SetSpeciesPickerVisible(false);
            return;
        }
        if (self->cfg_.touch_to_wake) {
            if (self->on_exit_cb_) {
                Application::GetInstance().Schedule([cb = self->on_exit_cb_]() { cb(); });
            }
            return;
        }

        lv_point_t pt = {self->screen_w_ / 2, self->screen_h_ / 2};
        lv_indev_t* indev = lv_indev_active();
        if (indev) {
            lv_indev_get_point(indev, &pt);
        }
        int cx = static_cast<int>(std::clamp<decltype(pt.x)>(
            pt.x * self->buf_w_ / std::max(1, self->screen_w_), 0, self->buf_w_ - 1));
        int cy = static_cast<int>(std::clamp<decltype(pt.y)>(
            pt.y * self->buf_h_ / std::max(1, self->screen_h_), 0, self->buf_h_ - 1));

        InteractionAction act = self->touch_mode_;
        if (act == InteractionAction::kFeed && self->active_scene_->HitTestCreature(cx, cy)) {
            act = InteractionAction::kTease;
        }
        self->active_scene_->OnInteract(cx, cy, act);
    }
}

void LcdScreensaverHost::OnModeBtnEvent(lv_event_t* e) {
    auto* self = static_cast<LcdScreensaverHost*>(lv_event_get_user_data(e));
    if (!self)
        return;
    lv_obj_t* target = static_cast<lv_obj_t*>(lv_event_get_target(e));
    auto mode =
        static_cast<InteractionAction>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(target)));
    self->touch_mode_ = mode;
    self->SetSpeciesPickerVisible(false);
    self->UpdateHudLabels();

    if (self->active_scene_) {
        int cx = self->buf_w_ / 2;
        int cy =
            (mode == InteractionAction::kFeed) ? (self->buf_h_ * 45 / 100) : (self->buf_h_ / 2);
        self->active_scene_->OnInteract(cx, cy, mode);
    }
}

void LcdScreensaverHost::OnAddBtnEvent(lv_event_t* e) {
    auto* self = static_cast<LcdScreensaverHost*>(lv_event_get_user_data(e));
    if (!self || !self->active_scene_)
        return;
    self->SetSpeciesPickerVisible(!self->species_picker_open_);
}

void LcdScreensaverHost::OnSpeciesBtnEvent(lv_event_t* e) {
    auto* self = static_cast<LcdScreensaverHost*>(lv_event_get_user_data(e));
    if (!self || !self->active_scene_)
        return;
    lv_obj_t* target = static_cast<lv_obj_t*>(lv_event_get_target(e));
    size_t idx = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(target));
    if (idx >= self->cached_species_.size())
        return;

    const std::string sp_id = self->cached_species_[idx].id;
    self->active_scene_->OnInteract(self->buf_w_ / 2, self->buf_h_ / 2,
                                    InteractionAction::kAddEntity, sp_id);
    self->NotifyRosterChanged();
}

void LcdScreensaverHost::OnRemoveBtnEvent(lv_event_t* e) {
    auto* self = static_cast<LcdScreensaverHost*>(lv_event_get_user_data(e));
    if (!self || !self->active_scene_)
        return;
    self->active_scene_->OnInteract(self->buf_w_ / 2, self->buf_h_ / 2,
                                    InteractionAction::kRemoveEntity);
    self->NotifyRosterChanged();
}

void LcdScreensaverHost::OnPetBtnEvent(lv_event_t* e) {
    auto* self = static_cast<LcdScreensaverHost*>(lv_event_get_user_data(e));
    if (!self)
        return;
    self->SetSpeciesPickerVisible(false);
    self->pet_ui_.OpenTrain();
}

void LcdScreensaverHost::OnPetUiOpenChanged(bool open) {
    if (!overlay_)
        return;
    if (open) {
        SetSpeciesPickerVisible(false);
        if (hud_bar_) lv_obj_add_flag(hud_bar_, LV_OBJ_FLAG_HIDDEN);
        if (clock_pill_) lv_obj_add_flag(clock_pill_, LV_OBJ_FLAG_HIDDEN);
        if (pet_btn_) lv_obj_add_flag(pet_btn_, LV_OBJ_FLAG_HIDDEN);
    } else {
        if (pet_btn_) lv_obj_remove_flag(pet_btn_, LV_OBJ_FLAG_HIDDEN);
        UpdateHudLabels();
    }
}

bool LcdScreensaverHost::OpenPetScreen() {
    if (!active_ || !overlay_)
        return false;
    auto display = Board::GetInstance().GetDisplay();
    if (!display)
        return false;
    DisplayLockGuard lock(display);
    if (!lock)
        return false;
    pet_ui_.OpenTrain();
    return true;
}

void LcdScreensaverHost::OnExitBtnEvent(lv_event_t* e) {
    auto* self = static_cast<LcdScreensaverHost*>(lv_event_get_user_data(e));
    if (!self)
        return;
    if (self->on_exit_cb_) {
        Application::GetInstance().Schedule([cb = self->on_exit_cb_]() { cb(); });
    }
}

}  // namespace diyfor::screensaver::lcd