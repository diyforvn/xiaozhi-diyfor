#pragma once

#include <string>
#include <vector>

#include "../screensaver_types.h"

namespace diyfor::screensaver::oled {

// OLED screensaver branch stub (to be implemented after LCD).
class OledScreensaverHost {
public:
    std::vector<ScreensaverInfo> ListScenes() const;
    bool HasScene(const std::string& id) const;
    bool Start(const std::string& scene_id, const ScreensaverConfig& cfg);
    void Stop();
    void ApplyConfig(const ScreensaverConfig& cfg);
    bool IsActive() const { return active_; }

private:
    bool active_ = false;
};

}  // namespace diyfor::screensaver::oled
