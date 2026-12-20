#pragma once

#include <mutex>
#include <string>
#include <vector>

#include "device_state.h"
#include "lcd/lcd_screensaver_host.h"
#include "oled/oled_screensaver.h"
#include "pet/pet_manager.h"
#include "screensaver_types.h"

namespace diyfor::screensaver {

class ScreensaverManager {
public:
    static ScreensaverManager& GetInstance();

    ScreensaverManager(const ScreensaverManager&) = delete;
    ScreensaverManager& operator=(const ScreensaverManager&) = delete;

    void Init();
    void OnNetworkConnected();
    void OnDeviceStateChanged(DeviceState new_state);
    void OnClockTick();
    void OnDisplayRotationChanged();

    std::vector<ScreensaverInfo> ListAvailableScenes() const;
    ScreensaverConfig GetConfig() const;
    bool SetScene(const std::string& scene_id, bool show_now = true);
    bool UpdateConfigJson(const std::string& json_str, std::string* error = nullptr);
    bool ShowNow();
    void HideNow();
    bool Interact(const std::string& action, int norm_x = -1, int norm_y = -1,
                  const std::string& species_id = "");
    void SyncRosterFromScene(const std::string& scene_id, const std::vector<std::string>& roster);

    // --- Step 2: pets / arena -------------------------------------------------------------
    std::string BoardId() const;    // MAC without separators, upper-case (e.g. "A4CF12...")
    std::string BoardName() const;  // user visible name, from ScreensaverConfig::board_name
    std::string MdnsHost() const;   // e.g. "xiaozhi-1.local"
    // Trains a pet and plays the drill on the LCD when the screensaver can be shown.
    pet::TrainResult TrainPet(const std::string& target, const std::string& drill);
    // Applies an arena result (signature checked) and plays win / consolation effects.
    // Shows the game-style pet training screen on the LCD (screensaver is started if idle).
    bool OpenPetScreen();
    // Makes sure the LCD screensaver is up before the web arena streams a live battle.
    bool BeginBattleDisplay();
    pet::MatchOutcome ApplyPetMatch(const std::string& uid, const std::string& winner_uid,
                                    int xp_gained, const std::string& sig,
                                    const std::string& opponent_name);

private:
    ScreensaverManager() = default;

    void LoadFromNvs();
    void SaveToNvs(const ScreensaverConfig& cfg);
    void RegisterMcpTools();
    void RegisterPetMcpTools();
    void EnsureScreensaverVisibleForFx();
    bool StartMdns();
    bool StartHttpServer();
    void StartSerialCommandTask();
    void ProcessSerialLine(const std::string& line);
    bool IsLcdBranchActive() const;
    bool IsOledBranchActive() const;

    mutable std::mutex mu_;
    bool initialized_ = false;
    bool mdns_started_ = false;
    bool http_server_started_ = false;
    bool dismissed_until_next_idle_ = false;
    DeviceState current_state_ = kDeviceStateStarting;
    int idle_seconds_ = 0;

    ScreensaverConfig cfg_;
    lcd::LcdScreensaverHost lcd_host_;
    oled::OledScreensaverHost oled_host_;
};

}  // namespace diyfor::screensaver