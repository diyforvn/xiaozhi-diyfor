#include "oled_screensaver.h"

namespace diyfor::screensaver::oled {

std::vector<ScreensaverInfo> OledScreensaverHost::ListScenes() const {
    // OLED branch reserved for future screensavers (e.g., starfield, digital clock, aquarium mini).
    return {};
}

bool OledScreensaverHost::HasScene(const std::string&) const {
    return false;
}

bool OledScreensaverHost::Start(const std::string&, const ScreensaverConfig&) {
    active_ = false;
    return false;
}

void OledScreensaverHost::Stop() {
    active_ = false;
}

void OledScreensaverHost::ApplyConfig(const ScreensaverConfig&) {}

}  // namespace diyfor::screensaver::oled
