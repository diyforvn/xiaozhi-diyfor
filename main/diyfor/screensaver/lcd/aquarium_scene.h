#pragma once

#include <string>
#include <vector>

#include "lcd_screensaver.h"

namespace diyfor::screensaver::lcd {

class AquariumScene : public LcdScreensaverScene {
public:
    static constexpr int kMaxFish = 16;
    static constexpr int kMaxBubbles = 48;
    static constexpr int kMaxFood = 24;
    static constexpr int kMaxRipples = 8;

    const char* Id() const override { return "aquarium"; }
    const char* DisplayName() const override { return "Aquarium"; }
    const char* AddButtonLabel() const override { return "+Ca"; }
    std::vector<std::string> CurrentRoster() const override;

    void Init(int width, int height, const ScreensaverConfig& cfg) override;
    void ApplyConfig(const ScreensaverConfig& cfg) override;
    void Step(uint32_t dt_ms, const ScreensaverConfig& cfg) override;
    void Render(uint16_t* buf, int width, int height, const ScreensaverConfig& cfg) override;
    void OnInteract(int x, int y, InteractionAction action,
                    const std::string& species_id = "") override;
    bool HitTestCreature(int x, int y) const override;

private:
    enum class FishKind {
        kClownfish = 0,
        kBlueTang,
        kGoldfish,
        kNeon,
        kKoi,
        kAngelfish,
        kPuffer,
        kShark,
    };

    struct Fish {
        float x = 0.0f;
        float y = 0.0f;
        float vx = 30.0f;
        float vy = 0.0f;
        float base_speed = 32.0f;
        float scale = 1.0f;
        float phase = 0.0f;
        float scared_sec = 0.0f;
        float happy_sec = 0.0f;
        float bubble_cd = 1.5f;
        FishKind kind = FishKind::kClownfish;
        std::string species_id = "clownfish";
        bool facing_right = true;
    };

    struct Bubble {
        float x = 0.0f;
        float y = 0.0f;
        float vy = 25.0f;
        float r = 2.0f;
        float phase = 0.0f;
        bool active = false;
    };

    struct FoodPellet {
        float x = 0.0f;
        float y = 0.0f;
        float vy = 16.0f;
        uint16_t color = 0;
        bool active = false;
    };

    struct Ripple {
        float x = 0.0f;
        float y = 0.0f;
        float r = 2.0f;
        float max_r = 28.0f;
        uint16_t color = 0xFFFF;
        bool active = false;
    };

    struct Seaweed {
        float x = 0.0f;
        float height = 40.0f;
        float phase = 0.0f;
        int blades = 2;
        uint16_t color_base = 0;
        uint16_t color_tip = 0;
    };

    struct Palette {
        uint16_t water_top;
        uint16_t water_bot;
        uint16_t surface_line;
        uint16_t ray_color;
        uint16_t sand_top;
        uint16_t sand_bot;
        uint16_t rock_color;
        uint16_t coral_a;
        uint16_t coral_b;
    };

    static FishKind KindFromId(const std::string& id);
    Palette GetPalette(const std::string& wallpaper) const;
    void RebuildSeaweed(int count);
    void SyncFishRoster(const std::vector<std::string>& roster);
    void SpawnFish(float x, float y, const std::string& species_id);
    void SpawnBubble(float x, float y, float r);
    void SpawnFood(int x, int y, int count);
    void SpawnRipple(float x, float y, uint16_t color, float max_r);
    void TeaseAt(int x, int y);

    int width_ = 320;
    int height_ = 240;
    float time_sec_ = 0.0f;
    float ambient_bubble_cd_ = 0.4f;
    int sand_y_ = 205;
    int surface_y_ = 16;

    std::vector<Fish> fish_;
    std::vector<Seaweed> seaweeds_;
    Bubble bubbles_[kMaxBubbles] = {};
    FoodPellet food_[kMaxFood] = {};
    Ripple ripples_[kMaxRipples] = {};
    int last_seaweed_cfg_ = -1;
};

}  // namespace diyfor::screensaver::lcd