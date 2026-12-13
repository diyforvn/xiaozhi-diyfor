#pragma once

#include <string>
#include <vector>

#include "lcd_screensaver.h"

namespace diyfor::screensaver::lcd {

class FarmScene : public LcdScreensaverScene {
public:
    static constexpr int kMaxBirds = 16;
    static constexpr int kMaxGrains = 28;
    static constexpr int kMaxParticles = 24;

    const char* Id() const override { return "farm"; }
    const char* DisplayName() const override { return "Farm"; }
    const char* AddButtonLabel() const override { return "+Gia cam"; }
    std::vector<std::string> CurrentRoster() const override;

    void Init(int width, int height, const ScreensaverConfig& cfg) override;
    void ApplyConfig(const ScreensaverConfig& cfg) override;
    void Step(uint32_t dt_ms, const ScreensaverConfig& cfg) override;
    void Render(uint16_t* buf, int width, int height, const ScreensaverConfig& cfg) override;
    void OnInteract(int x, int y, InteractionAction action,
                    const std::string& species_id = "") override;
    bool HitTestCreature(int x, int y) const override;

private:
    enum class BirdKind {
        kChicken = 0,
        kRooster,
        kChick,
        kDuck,
        kMallard,
        kGoose,
        kTurkey,
    };

    struct Bird {
        BirdKind kind = BirdKind::kChicken;
        std::string species_id = "chicken";
        int variant = 0;
        float x = 0.0f;
        float y = 0.0f;
        float vx = 0.0f;
        float vy = 0.0f;
        float target_x = 0.0f;
        float target_y = 0.0f;
        float jump_y = 0.0f;
        float jump_vy = 0.0f;
        float wait_sec = 0.0f;
        float peck_sec = 0.0f;
        float scared_sec = 0.0f;
        float happy_sec = 0.0f;
        float walk_phase = 0.0f;
        float scale = 1.0f;
        bool facing_right = true;
        bool in_pond = false;
    };

    struct Grain {
        float x = 0.0f;
        float y = 0.0f;
        uint16_t color = 0;
        bool active = false;
    };

    struct Particle {
        float x = 0.0f;
        float y = 0.0f;
        float vx = 0.0f;
        float vy = 0.0f;
        float life = 0.0f;
        float max_life = 1.0f;
        uint16_t color = 0;
        int kind = 0;  // 0=feather, 1=ring/ripple, 2=ambient
    };

    struct Palette {
        uint16_t sky_top;
        uint16_t sky_bot;
        uint16_t sun_moon;
        uint16_t hill_far;
        uint16_t grass_top;
        uint16_t grass_bot;
        uint16_t pond_outer;
        uint16_t pond_inner;
        uint16_t barn_wall;
        uint16_t barn_roof;
        uint16_t fence;
        bool is_night;
    };

    static BirdKind KindFromId(const std::string& id);
    static bool IsWaterfowl(BirdKind kind);
    Palette GetPalette(const std::string& wallpaper) const;
    void SyncRoster(const std::vector<std::string>& roster);
    void SpawnBird(const std::string& species_id, float x, float y);
    void SpawnGrains(int x, int y, int count);
    void SpawnParticle(float x, float y, float vx, float vy, float life, uint16_t color, int kind);
    void TeaseAt(int x, int y);
    bool IsInsidePond(float x, float y, const ScreensaverConfig& cfg) const;

    int width_ = 320;
    int height_ = 240;
    int horizon_y_ = 96;
    int pond_cx_ = 240;
    int pond_cy_ = 185;
    int pond_rx_ = 55;
    int pond_ry_ = 26;
    float time_sec_ = 0.0f;
    float ambient_cd_ = 0.25f;

    std::vector<Bird> birds_;
    Grain grains_[kMaxGrains] = {};
    Particle particles_[kMaxParticles] = {};
};

}  // namespace diyfor::screensaver::lcd