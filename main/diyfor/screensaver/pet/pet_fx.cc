#include "pet_fx.h"

#include <algorithm>
#include <cmath>

#include "../lcd/canvas_gfx.h"
#include "pet_sprite.h"

namespace diyfor::screensaver::pet {

namespace gfx = diyfor::screensaver::gfx;

namespace {
constexpr float kPi = 3.14159265f;

uint16_t DrillColor(const std::string& drill) {
    if (drill == "def") return gfx::Hex565(0x42A5F5);
    if (drill == "spd") return gfx::Hex565(0xFFD54F);
    if (drill == "rest") return gfx::Hex565(0x81C784);
    return gfx::Hex565(0xEF5350);  // atk
}
}  // namespace

uint32_t PetFx::ColorRgb() const { return pet_rgb_; }

uint32_t PetFx::Rand() {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return rng_;
}

float PetFx::RandF(float lo, float hi) {
    return lo + (hi - lo) * static_cast<float>(Rand() & 0xFFFF) / 65535.0f;
}

void PetFx::Reset() {
    for (auto& p : particles_) p.life = 0;
    fw_bursts_left_ = 0;
    train_ms_left_ = 0;
    celebrate_ms_left_ = 0;
    hit_flash_ = 0;
}

bool PetFx::Active() const {
    if (fw_bursts_left_ > 0 || train_ms_left_ > 0 || celebrate_ms_left_ > 0) return true;
    for (const auto& p : particles_) {
        if (p.life > 0) return true;
    }
    return false;
}

void PetFx::Spawn(float x, float y, float vx, float vy, float life, float gravity, uint16_t color,
                  uint8_t size) {
    for (auto& p : particles_) {
        if (p.life <= 0) {
            p.x = x; p.y = y; p.vx = vx; p.vy = vy;
            p.life = p.max_life = life;
            p.gravity = gravity; p.color = color; p.size = size;
            return;
        }
    }
}

void PetFx::BurstInternal(float x, float y, uint16_t base) {
    static const uint32_t kPalette[] = {0xFFEB3B, 0xFF7043, 0x66BB6A, 0x29B6F6, 0xEC407A, 0xFFFFFF};
    for (int i = 0; i < 18; ++i) {
        float a = RandF(0, 2 * kPi);
        float sp = RandF(25, 70);
        uint16_t c = (i % 3 == 0) ? base : gfx::Hex565(kPalette[Rand() % 6]);
        Spawn(x, y, std::cos(a) * sp, std::sin(a) * sp, RandF(0.7f, 1.3f), 55.0f, c, 2);
    }
}

void PetFx::StartFireworks(uint32_t color_rgb) {
    fw_bursts_left_ = 4;
    fw_timer_ = 0;
    fw_color_ = gfx::Hex565(color_rgb);
}

void PetFx::SetStage(int x, int y, int w, int h) {
    stage_set_ = w > 8 && h > 8;
    stage_x_ = x;
    stage_y_ = y;
    stage_w_ = w;
    stage_h_ = h;
}

void PetFx::ClearStage() { stage_set_ = false; }

void PetFx::Burst(float x, float y, uint32_t color_rgb, int count) {
    for (int i = 0; i < count; ++i) {
        float a = RandF(0, 2 * kPi);
        float sp = RandF(30, 95);
        Spawn(x, y, std::cos(a) * sp, std::sin(a) * sp - 20, RandF(0.35f, 0.8f), 120.0f,
              gfx::Hex565(color_rgb), 2);
    }
}

void PetFx::StartTraining(const std::string& drill, const std::string& scene_id,
                          const std::string& species_id, uint32_t color_rgb,
                          uint32_t duration_ms) {
    drill_ = drill;
    scene_id_ = scene_id;
    species_id_ = species_id;
    pet_color_ = gfx::Hex565(color_rgb);
    pet_rgb_ = color_rgb;
    train_total_ms_ = std::max<uint32_t>(1000, duration_ms);
    train_ms_left_ = train_total_ms_;
    train_phase_ = 0;
    hit_flash_ = 0;
    hits_ = 0;
    hit_armed_ = true;
}

void PetFx::StartCelebrate(bool win) {
    celebrate_win_ = win;
    celebrate_ms_left_ = win ? 3500.0f : 3000.0f;
    spawn_acc_ = 0;
}

void PetFx::Update(uint32_t dt_ms, int w, int h) {
    w_ = w;
    h_ = h;
    const float dt = static_cast<float>(dt_ms) / 1000.0f;

    for (auto& p : particles_) {
        if (p.life <= 0) continue;
        p.life -= dt;
        p.vy += p.gravity * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
    }

    if (fw_bursts_left_ > 0) {
        fw_timer_ -= dt;
        if (fw_timer_ <= 0) {
            if (stage_set_) {
                BurstInternal(stage_x_ + RandF(stage_w_ * 0.2f, stage_w_ * 0.8f),
                              stage_y_ + RandF(stage_h_ * 0.1f, stage_h_ * 0.5f), fw_color_);
            } else {
                BurstInternal(RandF(w * 0.2f, w * 0.8f), RandF(h * 0.15f, h * 0.5f), fw_color_);
            }
            --fw_bursts_left_;
            fw_timer_ = RandF(0.25f, 0.55f);
        }
    }

    if (train_ms_left_ > 0) {
        train_ms_left_ = (dt_ms >= train_ms_left_) ? 0 : train_ms_left_ - dt_ms;
        anim_t_ += dt;
        train_phase_ += dt * 2.0f * kPi * 1.2f;  // 1.2 swings per second
        hit_flash_ = std::max(0.0f, hit_flash_ - dt * 4.0f);
        // the pet reaches the dummy at the peak of each swing
        float swing = 0.5f + 0.5f * std::sin(train_phase_ - kPi / 2);
        if (swing > 0.93f && hit_armed_) {
            hit_armed_ = false;
            ++hits_;
            hit_flash_ = 1.0f;
            const int sx = stage_set_ ? stage_x_ : 0, sy = stage_set_ ? stage_y_ : 0;
            const int sw = stage_set_ ? stage_w_ : w, sh = stage_set_ ? stage_h_ : h;
            float tx = sx + sw * 0.74f;
            float ty = sy + sh * 0.58f;
            for (int i = 0; i < 8; ++i) {
                float a = RandF(-kPi, 0);
                Spawn(tx - 6, ty, std::cos(a) * 45, std::sin(a) * 45, 0.45f, 90.0f,
                      DrillColor(drill_), 2);
            }
        } else if (swing < 0.5f) {
            hit_armed_ = true;
        }
    }

    if (celebrate_ms_left_ > 0) {
        celebrate_ms_left_ -= dt * 1000.0f;
        spawn_acc_ += dt * (celebrate_win_ ? 40.0f : 14.0f);
        while (spawn_acc_ >= 1.0f) {
            spawn_acc_ -= 1.0f;
            if (celebrate_win_) {
                static const uint32_t pal[] = {0xFFEB3B, 0xFF7043, 0x66BB6A, 0x29B6F6, 0xEC407A};
                Spawn(RandF(0, w), -4, RandF(-12, 12), RandF(25, 55), 2.6f, 30.0f,
                      gfx::Hex565(pal[Rand() % 5]), 2);
            } else {
                Spawn(RandF(0, w), -4, RandF(-3, 3), RandF(18, 32), 3.2f, 6.0f,
                      gfx::Hex565(0x64B5F6), 1);
            }
        }
    }
}

void PetFx::Draw(uint16_t* buf, int w, int h) const {
    if (!buf) return;

    if (train_ms_left_ > 0) {
        const uint16_t accent = DrillColor(drill_);
        const float elapsed = 1.0f - static_cast<float>(train_ms_left_) / train_total_ms_;
        const int sx = stage_set_ ? stage_x_ : 0, sy = stage_set_ ? stage_y_ : 0;
        const int sw = stage_set_ ? stage_w_ : w, sh = stage_set_ ? stage_h_ : h;
        if (!stage_set_) {
            // no pet screen behind: dim the scene a little so the drill stands out
            gfx::FillRectAlpha(buf, w, h, 0, 0, w, h, gfx::Hex565(0x000000), 70);
        }
        const float sprite_scale = std::clamp(sh / 150.0f, 0.5f, 1.4f);
        const int ground = sy + static_cast<int>(sh * 0.80f);

        if (drill_ == "rest") {
            float pulse = 0.5f + 0.5f * std::sin(train_phase_ * 0.5f);
            int r = static_cast<int>(sh * (0.12f + 0.02f * pulse));
            int mx = sx + sw / 2 + sw / 4, my = sy + sh / 4;
            gfx::FillCircle(buf, w, h, mx, my, r, gfx::Hex565(0xFFF59D));
            gfx::FillCircle(buf, w, h, mx + r / 3, my - r / 4, r - 2, gfx::Hex565(0x0B1524), 220);
            for (int i = 0; i < 3; ++i) {
                float t = std::fmod(train_phase_ * 0.25f + i * 0.33f, 1.0f);
                gfx::FillCircle(buf, w, h, mx + r + 6 + static_cast<int>(t * 20),
                                my - r - static_cast<int>(t * 24), 2 + i, accent,
                                static_cast<uint8_t>(255 - t * 200));
            }
            DrawPetSprite(buf, w, h, scene_id_, species_id_, ColorRgb(), sx + sw / 2, ground,
                          sprite_scale, true, anim_t_ * 0.4f);
        } else {
            const int tx = sx + static_cast<int>(sw * 0.74f);
            const int ty = sy + static_cast<int>(sh * 0.58f);
            const int tr = std::max(10, sh / 7);
            gfx::FillRect(buf, w, h, tx - 2, ty, 4, std::max(4, ground - ty), gfx::Hex565(0x8D6E63));
            gfx::FillCircle(buf, w, h, tx, ty, tr, gfx::Hex565(0xFFFFFF));
            gfx::FillCircle(buf, w, h, tx, ty, tr * 2 / 3, gfx::Hex565(0xE53935));
            gfx::FillCircle(buf, w, h, tx, ty, tr / 3, gfx::Hex565(0xFFFFFF));
            if (hit_flash_ > 0) {
                gfx::DrawCircle(buf, w, h, tx, ty, tr + static_cast<int>((1 - hit_flash_) * 12), accent,
                                static_cast<uint8_t>(hit_flash_ * 255));
            }
            float swing = 0.5f + 0.5f * std::sin(train_phase_ - kPi / 2);
            float x0 = sx + sw * 0.28f;
            float x1 = tx - tr - 30 * sprite_scale;
            float px = x0 + (x1 - x0) * swing;
            float py = static_cast<float>(ground);
            if (drill_ == "spd") {
                py -= std::abs(std::sin(train_phase_ * 2.0f)) * 6.0f;
                for (int i = 1; i <= 3; ++i) {  // speed trails
                    gfx::FillEllipse(buf, w, h, static_cast<int>(px) - i * 12, static_cast<int>(py) - 14,
                                     std::max(2, 10 - i * 2), std::max(2, 6 - i), accent,
                                     static_cast<uint8_t>(130 - i * 35));
                }
            } else if (drill_ == "def") {
                px = x0 + (x1 - x0) * (0.15f + 0.2f * swing);  // braces in place
                gfx::DrawCircle(buf, w, h, static_cast<int>(px), static_cast<int>(py) - static_cast<int>(48 * sprite_scale),
                                static_cast<int>(52 * sprite_scale), accent, 200);
            } else {
                py -= std::sin(swing * kPi) * 14.0f;  // jump attack
            }
            DrawPetSprite(buf, w, h, scene_id_, species_id_, ColorRgb(), static_cast<int>(px),
                          static_cast<int>(py), sprite_scale, true, anim_t_);
        }

        const int bw = sw * 6 / 10;
        const int bx = sx + (sw - bw) / 2;
        const int bh = std::max(5, sh / 30);
        const int by = sy + sh - bh - 10;
        gfx::FillRect(buf, w, h, bx - 1, by - 1, bw + 2, bh + 2, gfx::Hex565(0x0B1524));
        float power = 0.5f + 0.5f * std::sin(train_phase_ - kPi / 2);
        gfx::FillRect(buf, w, h, bx, by, static_cast<int>(bw * power), bh,
                      gfx::Lerp565(gfx::Hex565(0x66BB6A), gfx::Hex565(0xEF5350),
                                   static_cast<uint8_t>(power * 255)));
        gfx::FillRect(buf, w, h, bx, by - 4, static_cast<int>(bw * elapsed), 2, accent);
    }

    for (const auto& p : particles_) {
        if (p.life <= 0) continue;
        uint8_t a = static_cast<uint8_t>(std::clamp(p.life / p.max_life, 0.0f, 1.0f) * 255);
        if (p.size <= 1) {
            gfx::BlendPixel(buf, w, h, static_cast<int>(p.x), static_cast<int>(p.y), p.color, a);
        } else {
            gfx::FillRectAlpha(buf, w, h, static_cast<int>(p.x), static_cast<int>(p.y), p.size,
                               p.size, p.color, a);
        }
    }
}

}  // namespace diyfor::screensaver::pet
