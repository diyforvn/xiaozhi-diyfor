#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "../screensaver_types.h"

namespace diyfor::screensaver::lcd {

class LcdScreensaverScene {
public:
    virtual ~LcdScreensaverScene() = default;

    virtual const char* Id() const = 0;
    virtual const char* DisplayName() const = 0;
    virtual const char* AddButtonLabel() const = 0;

    virtual std::vector<SpeciesInfo> SupportedSpecies() const {
        return GetSceneSpeciesCatalog(Id());
    }
    virtual std::vector<std::string> CurrentRoster() const = 0;

    virtual void Init(int width, int height, const ScreensaverConfig& cfg) = 0;
    virtual void ApplyConfig(const ScreensaverConfig& cfg) = 0;
    virtual void Step(uint32_t dt_ms, const ScreensaverConfig& cfg) = 0;
    virtual void Render(uint16_t* buf, int width, int height, const ScreensaverConfig& cfg) = 0;

    // Handles a touch or virtual action at canvas pixel coordinates (x, y).
    virtual void OnInteract(int x, int y, InteractionAction action,
                            const std::string& species_id = "") = 0;

    // Returns true if (x, y) hits an animated creature.
    virtual bool HitTestCreature(int x, int y) const = 0;

    // Step 2 (pets): fired when a creature eats food. (scene_id, species_id)
    using FedCallback = std::function<void(const std::string&, const std::string&)>;
    void SetFedCallback(FedCallback cb) { on_fed_ = std::move(cb); }

protected:
    void NotifyFed(const std::string& species_id) {
        if (on_fed_) {
            on_fed_(Id(), species_id);
        }
    }

private:
    FedCallback on_fed_;
};

}  // namespace diyfor::screensaver::lcd