#pragma once

#include <string>
#include <vector>

#include "lcd_screensaver.h"

namespace diyfor::screensaver::lcd {

class SkyScene : public LcdScreensaverScene {
public:
    static constexpr int kMaxBirds = 14;
    static constexpr int kMaxSeeds = 24;
    static constexpr int kMaxParticles = 28;

    const char* Id() const override { return "sky"; }
    const char* DisplayName() const override { return "Sky"; }
    const char* AddButtonLabel() const override { return "+Chim"; }
    std::vector<std::string> CurrentRoster() const override;

    void Init(int width, int height, const ScreensaverConfig& cfg) override;
    void ApplyConfig(const ScreensaverConfig& cfg) override;
    void Step(uint32_t dt_ms, const ScreensaverConfig& cfg) override;
    void Render(uint16_t* buf, int width, int height, const ScreensaverConfig& cfg) override;
    void OnInteract(int x, int y, InteractionAction action,
                    const std::string& species_id = "") override;
    bool HitTestCreature(int x, int y) const override;

private:
    enum class SkyBirdKind {
        kEagle = 0,
        kParrot,
        kSwallow,
        kDove,
        kOwl,
        kFlamingo,
    };

    struct SkyBird {
        SkyBirdKind kind = SkyBirdKind::kEagle;
        std::string species_id = "eagle";
        float x = 0.0f;
        float y = 0.0f;
        float vx = 34.0f;
        float vy = 0.0f;
        float base_speed = 36.0f;
        float scale = 1.0f;
        float wing_phase = 0.0f;
        float scared_sec = 0.0f;
        float happy_sec = 0.0f;
        bool facing_right = true;
    };

    struct SkySeed {
        float x = 0.0f;
        float y = 0.0f;
        float vy = 14.0f;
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
        int kind = 0;  // 0=feather/rain, 1=wind ring, 2=sparkle
    };

    struct Palette {
        uint16_t sky_top;
        uint16_t sky_bot;
        uint16_t sun_moon;
        uint16_t cloud_col;
        uint16_t hill_far;
        uint16_t hill_near;
        bool is_night;
        bool has_aurora;
        bool has_rainbow;
    };

    static SkyBirdKind KindFromId(const std::string& id);
    Palette GetPalette(const std::string& wallpaper) const;
    void SyncRoster(const std::vector<std::string>& roster);
    void SpawnBird(const std::string& species_id, float x, float y);
    void SpawnSeeds(int x, int y, int count);
    void SpawnParticle(float x, float y, float vx, float vy, float life, uint16_t color, int kind);
    void TeaseAt(int x, int y);

    int width_ = 320;
    int height_ = 240;
    float time_sec_ = 0.0f;
    float ambient_cd_ = 0.25f;

    std::vector<SkyBird> birds_;
    SkySeed seeds_[kMaxSeeds] = {};
    Particle particles_[kMaxParticles] = {};
};

}  // namespace diyfor::screensaver::lcd