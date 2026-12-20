#pragma once

#include <cstdint>
#include <string>

namespace diyfor::screensaver::pet {

// Canvas-level effects drawn on top of a screensaver scene (RGB565 buffer):
// level-up fireworks, a 5 second training drill (target dummy + power bar + lunging pet),
// and win confetti / consolation rain after an arena match. Pure drawing, no LVGL.
class PetFx {
public:
    static constexpr int kMaxParticles = 96;

    void Reset();
    void StartFireworks(uint32_t color_rgb);
    void StartTraining(const std::string& drill, const std::string& scene_id,
                       const std::string& species_id, uint32_t color_rgb,
                       uint32_t duration_ms = 5000);
    // Restricts the training animation / fireworks to a part of the canvas (pet screen "stage").
    void SetStage(int x, int y, int w, int h);
    void ClearStage();
    // Spark burst used for arena hits (canvas coordinates).
    void Burst(float x, float y, uint32_t color_rgb, int count = 14);
    void StartCelebrate(bool win);

    void Update(uint32_t dt_ms, int w, int h);
    void Draw(uint16_t* buf, int w, int h) const;
    bool Active() const;
    bool Training() const { return train_ms_left_ > 0; }

private:
    struct Particle {
        float x = 0, y = 0, vx = 0, vy = 0, life = 0, max_life = 1, gravity = 0;
        uint16_t color = 0;
        uint8_t size = 1;
    };

    uint32_t Rand();
    uint32_t ColorRgb() const;
    float RandF(float lo, float hi);
    void Spawn(float x, float y, float vx, float vy, float life, float gravity, uint16_t color,
               uint8_t size);
    void BurstInternal(float x, float y, uint16_t base_color);

    Particle particles_[kMaxParticles] = {};
    uint32_t rng_ = 0x1234ABCDu;
    int w_ = 320;
    int h_ = 240;

    // fireworks
    float fw_timer_ = 0;
    int fw_bursts_left_ = 0;
    uint16_t fw_color_ = 0xFFFF;

    // training
    uint32_t train_ms_left_ = 0;
    uint32_t train_total_ms_ = 5000;
    float train_phase_ = 0;
    float hit_flash_ = 0;
    int hits_ = 0;
    bool hit_armed_ = true;
    std::string drill_ = "atk";
    std::string scene_id_ = "aquarium";
    std::string species_id_ = "clownfish";
    bool stage_set_ = false;
    int stage_x_ = 0, stage_y_ = 0, stage_w_ = 0, stage_h_ = 0;
    float anim_t_ = 0;
    uint16_t pet_color_ = 0xFFFF;
    uint32_t pet_rgb_ = 0xFFFFFF;

    // celebrate
    float celebrate_ms_left_ = 0;
    bool celebrate_win_ = true;
    float spawn_acc_ = 0;
};

}  // namespace diyfor::screensaver::pet
