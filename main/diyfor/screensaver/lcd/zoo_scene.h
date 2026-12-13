#pragma once

#include <string>
#include <vector>

#include "lcd_screensaver.h"

namespace diyfor::screensaver::lcd {

class ZooScene : public LcdScreensaverScene {
public:
    static constexpr int kMaxAnimals = 14;
    static constexpr int kMaxTreats = 24;
    static constexpr int kMaxParticles = 24;

    const char* Id() const override { return "zoo"; }
    const char* DisplayName() const override { return "Zoo"; }
    const char* AddButtonLabel() const override { return "+Thu"; }
    std::vector<std::string> CurrentRoster() const override;

    void Init(int width, int height, const ScreensaverConfig& cfg) override;
    void ApplyConfig(const ScreensaverConfig& cfg) override;
    void Step(uint32_t dt_ms, const ScreensaverConfig& cfg) override;
    void Render(uint16_t* buf, int width, int height, const ScreensaverConfig& cfg) override;
    void OnInteract(int x, int y, InteractionAction action,
                    const std::string& species_id = "") override;
    bool HitTestCreature(int x, int y) const override;

private:
    enum class AnimalKind {
        kLion = 0,
        kTiger,
        kElephant,
        kGiraffe,
        kPanda,
        kMonkey,
        kZebra,
    };

    struct Animal {
        AnimalKind kind = AnimalKind::kLion;
        std::string species_id = "lion";
        float x = 0.0f;
        float y = 0.0f;
        float vx = 0.0f;
        float vy = 0.0f;
        float target_x = 0.0f;
        float target_y = 0.0f;
        float jump_y = 0.0f;
        float jump_vy = 0.0f;
        float wait_sec = 0.0f;
        float eat_sec = 0.0f;
        float scared_sec = 0.0f;
        float happy_sec = 0.0f;
        float walk_phase = 0.0f;
        float scale = 1.0f;
        bool facing_right = true;
    };

    struct Treat {
        float x = 0.0f;
        float y = 0.0f;
        uint16_t color = 0;
        int shape = 0;  // 0=apple, 1=banana, 2=bamboo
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
        int kind = 0;  // 0=dust/leaf, 1=ripple, 2=ambient
    };

    struct Palette {
        uint16_t sky_top;
        uint16_t sky_bot;
        uint16_t sun_moon;
        uint16_t hill_far;
        uint16_t ground_top;
        uint16_t ground_bot;
        uint16_t trunk;
        uint16_t foliage;
        uint16_t water_pool;
        bool is_night;
    };

    static AnimalKind KindFromId(const std::string& id);
    Palette GetPalette(const std::string& wallpaper) const;
    void SyncRoster(const std::vector<std::string>& roster);
    void SpawnAnimal(const std::string& species_id, float x, float y);
    void SpawnTreats(int x, int y, int count);
    void SpawnParticle(float x, float y, float vx, float vy, float life, uint16_t color, int kind);
    void TeaseAt(int x, int y);

    int width_ = 320;
    int height_ = 240;
    int horizon_y_ = 94;
    float time_sec_ = 0.0f;
    float ambient_cd_ = 0.3f;

    std::vector<Animal> animals_;
    Treat treats_[kMaxTreats] = {};
    Particle particles_[kMaxParticles] = {};
};

}  // namespace diyfor::screensaver::lcd