#include "sky_scene.h"

#include <algorithm>
#include <cmath>

#include <esp_random.h>

#include "canvas_gfx.h"

namespace diyfor::screensaver::lcd {

namespace {

inline float Rand01() { return static_cast<float>(esp_random() & 0xFFFF) / 65535.0f; }

inline float RandRange(float lo, float hi) { return lo + (hi - lo) * Rand01(); }

}  // namespace

SkyScene::SkyBirdKind SkyScene::KindFromId(const std::string& id) {
    if (id == "parrot")
        return SkyBirdKind::kParrot;
    if (id == "swallow")
        return SkyBirdKind::kSwallow;
    if (id == "dove")
        return SkyBirdKind::kDove;
    if (id == "owl")
        return SkyBirdKind::kOwl;
    if (id == "flamingo")
        return SkyBirdKind::kFlamingo;
    return SkyBirdKind::kEagle;
}

std::vector<std::string> SkyScene::CurrentRoster() const {
    std::vector<std::string> out;
    out.reserve(birds_.size());
    for (const auto& b : birds_) {
        out.push_back(b.species_id);
    }
    return out;
}

SkyScene::Palette SkyScene::GetPalette(const std::string& wp) const {
    if (wp == "golden_dusk") {
        return {
            gfx::Hex565(0x311B5B),
            gfx::Hex565(0xFF7043),
            gfx::Hex565(0xFFD54F),
            gfx::Hex565(0xFFCCBC),
            gfx::Hex565(0x4A235A),
            gfx::Hex565(0x2E153B),
            false,
            false,
            false,
        };
    }
    if (wp == "aurora_night") {
        return {
            gfx::Hex565(0x050B18),
            gfx::Hex565(0x112240),
            gfx::Hex565(0xFFFDE7),
            gfx::Hex565(0x334155),
            gfx::Hex565(0x0F172A),
            gfx::Hex565(0x091020),
            true,
            true,
            false,
        };
    }
    if (wp == "rainbow_morning") {
        return {
            gfx::Hex565(0x38BDF8),
            gfx::Hex565(0xFCE7F3),
            gfx::Hex565(0xFEF08A),
            gfx::Hex565(0xFFFFFF),
            gfx::Hex565(0x6EE7B7),
            gfx::Hex565(0x34D399),
            false,
            false,
            true,
        };
    }
    // blue_sky
    return {
        gfx::Hex565(0x0284C7),
        gfx::Hex565(0xBAE6FD),
        gfx::Hex565(0xFDE047),
        gfx::Hex565(0xFFFFFF),
        gfx::Hex565(0x38A169),
        gfx::Hex565(0x2F855A),
        false,
        false,
        false,
    };
}

void SkyScene::Init(int width, int height, const ScreensaverConfig& cfg) {
    width_ = std::max(64, width);
    height_ = std::max(64, height);
    time_sec_ = 0.0f;

    for (auto& s : seeds_)
        s.active = false;
    for (auto& p : particles_)
        p.life = 0.0f;

    birds_.clear();
    SyncRoster(cfg.sky_species);
}

void SkyScene::ApplyConfig(const ScreensaverConfig& cfg) { SyncRoster(cfg.sky_species); }

void SkyScene::SyncRoster(const std::vector<std::string>& roster) {
    std::vector<std::string> desired = roster;
    if (desired.empty()) {
        desired.push_back("eagle");
    }
    if (static_cast<int>(desired.size()) > kMaxBirds) {
        desired.resize(kMaxBirds);
    }

    std::vector<SkyBird> next;
    next.reserve(desired.size());
    std::vector<bool> used(birds_.size(), false);

    for (const auto& sp : desired) {
        int match_idx = -1;
        for (size_t i = 0; i < birds_.size(); ++i) {
            if (!used[i] && birds_[i].species_id == sp) {
                match_idx = static_cast<int>(i);
                break;
            }
        }
        if (match_idx >= 0) {
            used[match_idx] = true;
            next.push_back(birds_[match_idx]);
        } else {
            birds_.swap(next);
            float sx = RandRange(width_ * 0.14f, width_ * 0.86f);
            float sy = RandRange(height_ * 0.16f, height_ * 0.72f);
            SpawnBird(sp, sx, sy);
            birds_.swap(next);
        }
    }
    birds_ = std::move(next);
}

void SkyScene::SpawnBird(const std::string& species_id, float x, float y) {
    if (static_cast<int>(birds_.size()) >= kMaxBirds) {
        return;
    }
    std::string sp = IsValidSpeciesForScene("sky", species_id) ? species_id : "eagle";
    SkyBird b;
    b.species_id = sp;
    b.kind = KindFromId(sp);
    b.x = std::clamp(x, 20.0f, static_cast<float>(width_ - 20));
    b.y = std::clamp(y, 24.0f, static_cast<float>(height_ - 34));
    b.facing_right = (esp_random() & 1) != 0;
    float base = RandRange(30.0f, 48.0f);
    if (b.kind == SkyBirdKind::kSwallow)
        base *= 1.32f;
    else if (b.kind == SkyBirdKind::kOwl)
        base *= 0.78f;
    else if (b.kind == SkyBirdKind::kEagle)
        base *= 1.08f;
    b.base_speed = base;
    b.vx = b.facing_right ? b.base_speed : -b.base_speed;
    b.vy = RandRange(-5.0f, 5.0f);
    float sc = std::min(width_, height_) / 240.0f;
    if (b.kind == SkyBirdKind::kEagle || b.kind == SkyBirdKind::kFlamingo) {
        b.scale = RandRange(1.05f, 1.25f) * sc;
    } else if (b.kind == SkyBirdKind::kSwallow) {
        b.scale = RandRange(0.78f, 0.94f) * sc;
    } else {
        b.scale = RandRange(0.90f, 1.12f) * sc;
    }
    b.wing_phase = RandRange(0.0f, 6.28f);
    birds_.push_back(std::move(b));
}

void SkyScene::SpawnSeeds(int x, int y, int count) {
    for (int i = 0; i < count; ++i) {
        for (auto& s : seeds_) {
            if (!s.active) {
                s.active = true;
                s.x = std::clamp(x + RandRange(-16.0f, 16.0f), 10.0f,
                                 static_cast<float>(width_ - 10));
                s.y = std::clamp(y + RandRange(-10.0f, 10.0f), 14.0f,
                                 static_cast<float>(height_ - 28));
                s.vy = RandRange(8.0f, 16.0f);
                s.color = (i % 2 == 0) ? gfx::Hex565(0xFDE047) : gfx::Hex565(0xFB7185);
                break;
            }
        }
    }
    SpawnParticle(static_cast<float>(x), static_cast<float>(y), 0.0f, 0.0f, 0.45f,
                  gfx::Hex565(0xFEF08A), 1);
}

void SkyScene::SpawnParticle(float x, float y, float vx, float vy, float life, uint16_t color,
                             int kind) {
    for (auto& p : particles_) {
        if (p.life <= 0.0f) {
            p.x = x;
            p.y = y;
            p.vx = vx;
            p.vy = vy;
            p.life = life;
            p.max_life = life;
            p.color = color;
            p.kind = kind;
            return;
        }
    }
}

void SkyScene::TeaseAt(int x, int y) {
    SpawnParticle(static_cast<float>(x), static_cast<float>(y), 0.0f, 0.0f, 0.55f,
                  gfx::Hex565(0xE0F2FE), 1);
    float radius = std::min(width_, height_) * 0.48f;
    for (auto& b : birds_) {
        float dx = b.x - x;
        float dy = b.y - y;
        float dist = std::sqrt(dx * dx + dy * dy);
        if (dist < radius) {
            if (dist < 1.0f) {
                dx = (esp_random() & 1) ? 1.0f : -1.0f;
                dy = -0.3f;
                dist = 1.0f;
            }
            b.vx = (dx / dist) * b.base_speed * 2.5f;
            b.vy = (dy / dist) * b.base_speed * 1.9f;
            b.facing_right = (b.vx >= 0.0f);
            b.scared_sec = 1.5f;
            for (int f = 0; f < 2; ++f) {
                SpawnParticle(b.x, b.y, RandRange(-20.0f, 20.0f), RandRange(8.0f, 24.0f), 0.85f,
                              gfx::Hex565(0xFFFFFF), 0);
            }
        }
    }
}

bool SkyScene::HitTestCreature(int x, int y) const {
    for (const auto& b : birds_) {
        float hit_r = 18.0f * std::max(0.8f, b.scale);
        float dx = b.x - x;
        float dy = b.y - y;
        if (dx * dx + dy * dy <= hit_r * hit_r) {
            return true;
        }
    }
    return false;
}

void SkyScene::OnInteract(int x, int y, InteractionAction action, const std::string& species_id) {
    if (action == InteractionAction::kFeed) {
        SpawnSeeds(x, y, 5);
    } else if (action == InteractionAction::kTease) {
        TeaseAt(x, y);
    } else if (action == InteractionAction::kRemoveEntity) {
        if (birds_.size() > 1) {
            SpawnParticle(birds_.back().x, birds_.back().y, 0.0f, 12.0f, 0.6f,
                          gfx::Hex565(0xFF8A80), 0);
            birds_.pop_back();
        }
    } else if (action == InteractionAction::kAddEntity) {
        if (static_cast<int>(birds_.size()) < kMaxBirds) {
            std::string chosen = species_id;
            if (!IsValidSpeciesForScene("sky", chosen)) {
                auto cat = SupportedSpecies();
                chosen = cat[birds_.size() % cat.size()].id;
            }
            SpawnBird(chosen, static_cast<float>(x), static_cast<float>(y));
            SpawnParticle(static_cast<float>(x), static_cast<float>(y), 0.0f, 0.0f, 0.5f,
                          gfx::Hex565(0xBAE6FD), 1);
        } else {
            SpawnParticle(static_cast<float>(x), static_cast<float>(y), 0.0f, 0.0f, 0.5f,
                          gfx::Hex565(0xFFFFFF), 1);
        }
    }
}

void SkyScene::Step(uint32_t dt_ms, const ScreensaverConfig& cfg) {
    float dt = std::clamp(dt_ms / 1000.0f, 0.005f, 0.1f);
    time_sec_ += dt;
    float speed_mul = std::clamp(cfg.sky_speed, 40, 200) / 100.0f;

    if (cfg.sky_weather != "clear") {
        ambient_cd_ -= dt;
        if (ambient_cd_ <= 0.0f) {
            if (cfg.sky_weather == "sparkles") {
                ambient_cd_ = 0.25f;
                SpawnParticle(RandRange(10.0f, width_ - 10.0f), RandRange(12.0f, height_ - 36.0f),
                              RandRange(-6.0f, 6.0f), RandRange(-6.0f, 6.0f), 1.6f,
                              gfx::Hex565(0xFEF08A), 2);
            } else if (cfg.sky_weather == "rain") {
                ambient_cd_ = 0.10f;
                SpawnParticle(RandRange(0.0f, static_cast<float>(width_)), 4.0f, -18.0f, 120.0f,
                              1.4f, gfx::Hex565(0x93C5FD), 0);
            } else {
                ambient_cd_ = 0.45f;
                SpawnParticle(0.0f, RandRange(18.0f, height_ - 45.0f), RandRange(42.0f, 68.0f),
                              RandRange(-4.0f, 6.0f), 2.4f, gfx::Hex565(0xE0F2FE), 2);
            }
        }
    }

    for (auto& s : seeds_) {
        if (!s.active)
            continue;
        s.y += s.vy * dt;
        s.x += std::sinf(time_sec_ * 3.0f + s.y * 0.12f) * 8.0f * dt;
        if (s.y >= height_ - 22.0f) {
            s.active = false;
        }
    }

    for (auto& p : particles_) {
        if (p.life <= 0.0f)
            continue;
        p.life -= dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
    }

    for (auto& b : birds_) {
        float flap_rate =
            (b.scared_sec > 0.0f ? 18.0f : (b.kind == SkyBirdKind::kEagle ? 6.5f : 11.0f));
        b.wing_phase += dt * flap_rate;
        if (b.scared_sec > 0.0f)
            b.scared_sec = std::max(0.0f, b.scared_sec - dt);
        if (b.happy_sec > 0.0f)
            b.happy_sec = std::max(0.0f, b.happy_sec - dt);

        int target_seed = -1;
        float best_d2 = 1e9f;
        if (b.scared_sec <= 0.0f) {
            for (int i = 0; i < kMaxSeeds; ++i) {
                if (!seeds_[i].active)
                    continue;
                float dx = seeds_[i].x - b.x;
                float dy = seeds_[i].y - b.y;
                float d2 = dx * dx + dy * dy;
                if (d2 < best_d2) {
                    best_d2 = d2;
                    target_seed = i;
                }
            }
        }

        if (target_seed >= 0) {
            float dx = seeds_[target_seed].x - b.x;
            float dy = seeds_[target_seed].y - b.y;
            float dist = std::sqrt(best_d2);
            if (dist < 12.0f * b.scale) {
                seeds_[target_seed].active = false;
                b.happy_sec = 1.0f;
                NotifyFed(b.species_id);
            } else {
                float spd = b.base_speed * speed_mul * 1.85f;
                b.vx += ((dx / dist) * spd - b.vx) * std::min(1.0f, dt * 6.0f);
                b.vy += ((dy / dist) * spd - b.vy) * std::min(1.0f, dt * 6.0f);
            }
        } else if (b.scared_sec <= 0.0f) {
            float target_vx = (b.facing_right ? 1.0f : -1.0f) * b.base_speed * speed_mul;
            b.vx += (target_vx - b.vx) * std::min(1.0f, dt * 2.5f);
            float swoop_amp = (b.kind == SkyBirdKind::kSwallow) ? 18.0f : 10.0f;
            float target_vy = std::sinf(time_sec_ * 1.5f + b.wing_phase * 0.2f) * swoop_amp;
            b.vy += (target_vy - b.vy) * std::min(1.0f, dt * 2.5f);
        } else {
            b.vx *= (1.0f - dt * 1.1f);
            b.vy *= (1.0f - dt * 1.2f);
        }

        b.x += b.vx * dt;
        b.y += b.vy * dt;

        float margin_x = 18.0f * b.scale;
        if (b.x < margin_x) {
            b.x = margin_x;
            b.vx = std::abs(b.vx);
            b.facing_right = true;
        } else if (b.x > width_ - margin_x) {
            b.x = width_ - margin_x;
            b.vx = -std::abs(b.vx);
            b.facing_right = false;
        } else if (std::abs(b.vx) > 4.0f) {
            b.facing_right = (b.vx >= 0.0f);
        }

        float min_y = 20.0f;
        float max_y = height_ - 34.0f;
        if (b.y < min_y) {
            b.y = min_y;
            b.vy = std::abs(b.vy);
        } else if (b.y > max_y) {
            b.y = max_y;
            b.vy = -std::abs(b.vy);
        }
    }
}

void SkyScene::Render(uint16_t* buf, int width, int height, const ScreensaverConfig& cfg) {
    const Palette pal = GetPalette(cfg.sky_wallpaper);
    float sc = std::min(width, height) / 240.0f;

    // 1. Sky gradient
    gfx::FillGradientV(buf, width, height, 0, height, pal.sky_top, pal.sky_bot);

    // 2. Stars & Aurora (if aurora_night)
    if (pal.is_night) {
        for (int i = 0; i < 24; ++i) {
            int sx = (i * 59 + 17) % width;
            int sy = (i * 37 + 11) % std::max(20, height - 40);
            uint8_t tw = static_cast<uint8_t>(120 + 125 * std::sinf(time_sec_ * 2.5f + i));
            gfx::BlendPixel(buf, width, height, sx, sy, gfx::Hex565(0xFFFDE7), tw);
        }
    }
    if (pal.has_aurora) {
        for (int x = 0; x < width; x += 2) {
            int ay =
                static_cast<int>(height * 0.25f + std::sinf(x * 0.03f + time_sec_ * 1.1f) * 16.0f);
            gfx::FillRectAlpha(buf, width, height, x, ay, 2, static_cast<int>(18 * sc),
                               gfx::Hex565(0x2DD4BF), 55);
            gfx::FillRectAlpha(buf, width, height, x, ay - 6, 2, static_cast<int>(10 * sc),
                               gfx::Hex565(0xA855F7), 35);
        }
    }
    if (pal.has_rainbow) {
        static constexpr uint32_t kRainbow[] = {0xEF4444, 0xF97316, 0xFACC15,
                                                0x22C55E, 0x3B82F6, 0x8B5CF6};
        int rcx = width / 2;
        int rcy = static_cast<int>(height * 0.88f);
        int base_r = static_cast<int>(std::min(width, height) * 0.62f);
        for (int i = 0; i < 6; ++i) {
            gfx::DrawCircle(buf, width, height, rcx, rcy, base_r - i * 3, gfx::Hex565(kRainbow[i]),
                            70);
            gfx::DrawCircle(buf, width, height, rcx, rcy, base_r - i * 3 - 1,
                            gfx::Hex565(kRainbow[i]), 70);
        }
    }

    // 3. Sun or Moon
    int sun_x = static_cast<int>(width * 0.82f);
    int sun_y = static_cast<int>(height * 0.18f);
    int sun_r = std::max(8, static_cast<int>(14 * sc));
    gfx::FillCircle(buf, width, height, sun_x, sun_y, sun_r + 6, pal.sun_moon, 45);
    gfx::FillCircle(buf, width, height, sun_x, sun_y, sun_r, pal.sun_moon);

    // 4. Clouds + gentle hot air balloon
    if (cfg.sky_show_clouds) {
        uint8_t calpha = pal.is_night ? 90 : 195;
        for (int c = 0; c < 3; ++c) {
            int cx = static_cast<int>(std::fmod(time_sec_ * (7.0f + c * 3.0f) + c * width * 0.42f,
                                                width + 70.0f)) -
                     35;
            int cy = static_cast<int>(height * (0.20f + c * 0.19f));
            gfx::FillCircle(buf, width, height, cx, cy, static_cast<int>(11 * sc), pal.cloud_col,
                            calpha);
            gfx::FillCircle(buf, width, height, cx + static_cast<int>(11 * sc), cy - 3,
                            static_cast<int>(13 * sc), pal.cloud_col, calpha);
            gfx::FillCircle(buf, width, height, cx + static_cast<int>(23 * sc), cy,
                            static_cast<int>(10 * sc), pal.cloud_col, calpha);
        }
        // Distant hot air balloon
        int bx = static_cast<int>(width * 0.18f + std::sinf(time_sec_ * 0.4f) * 14.0f);
        int by = static_cast<int>(height * 0.42f + std::cosf(time_sec_ * 0.7f) * 8.0f);
        gfx::FillCircle(buf, width, height, bx, by, static_cast<int>(7 * sc), gfx::Hex565(0xFB7185),
                        210);
        gfx::DrawLine(buf, width, height, bx - 2, by + static_cast<int>(6 * sc), bx - 1,
                      by + static_cast<int>(11 * sc), gfx::Hex565(0x78350F), 1);
        gfx::DrawLine(buf, width, height, bx + 2, by + static_cast<int>(6 * sc), bx + 1,
                      by + static_cast<int>(11 * sc), gfx::Hex565(0x78350F), 1);
        gfx::FillRect(buf, width, height, bx - 2, by + static_cast<int>(11 * sc), 4, 3,
                      gfx::Hex565(0x92400E));
    }

    // 5. Distant mountains along bottom edge
    int m_base = height;
    gfx::FillEllipse(buf, width, height, static_cast<int>(width * 0.25f), m_base + 4,
                     static_cast<int>(width * 0.40f), static_cast<int>(24 * sc), pal.hill_far);
    gfx::FillEllipse(buf, width, height, static_cast<int>(width * 0.75f), m_base + 4,
                     static_cast<int>(width * 0.42f), static_cast<int>(26 * sc), pal.hill_near);

    // 6. Floating seeds/berries
    for (const auto& s : seeds_) {
        if (!s.active)
            continue;
        gfx::FillCircle(buf, width, height, static_cast<int>(s.x), static_cast<int>(s.y),
                        std::max(2, static_cast<int>(2.5f * sc)), s.color);
    }

    // 7. Flying birds
    for (const auto& b : birds_) {
        int dir = b.facing_right ? 1 : -1;
        int bx = static_cast<int>(b.x);
        int by = static_cast<int>(b.y);
        float s = b.scale;
        int wing_flap = static_cast<int>(std::sinf(b.wing_phase) * 9.0f * s);

        uint16_t body_col = gfx::Hex565(0x795548);
        uint16_t wing_col = gfx::Hex565(0x5D4037);
        uint16_t head_col = body_col;
        uint16_t beak_col = gfx::Hex565(0xF59E0B);

        if (b.kind == SkyBirdKind::kEagle) {
            body_col = gfx::Hex565(0x6D4C41);
            wing_col = gfx::Hex565(0x4E342E);
            head_col = gfx::Hex565(0xFFFFFF);
        } else if (b.kind == SkyBirdKind::kParrot) {
            body_col = gfx::Hex565(0xEF4444);
            wing_col = gfx::Hex565(0x22C55E);
            head_col = gfx::Hex565(0xEF4444);
            beak_col = gfx::Hex565(0xFACC15);
        } else if (b.kind == SkyBirdKind::kSwallow) {
            body_col = gfx::Hex565(0x1E3A8A);
            wing_col = gfx::Hex565(0x172554);
            head_col = gfx::Hex565(0x1E3A8A);
        } else if (b.kind == SkyBirdKind::kDove) {
            body_col = gfx::Hex565(0xF8FAFC);
            wing_col = gfx::Hex565(0xE2E8F0);
            head_col = gfx::Hex565(0xFFFFFF);
        } else if (b.kind == SkyBirdKind::kOwl) {
            body_col = gfx::Hex565(0x8D6E63);
            wing_col = gfx::Hex565(0x5D4037);
            head_col = gfx::Hex565(0xA1887F);
        } else if (b.kind == SkyBirdKind::kFlamingo) {
            body_col = gfx::Hex565(0xF472B6);
            wing_col = gfx::Hex565(0xEC4899);
            head_col = gfx::Hex565(0xF9A8D4);
            beak_col = gfx::Hex565(0x1E293B);
        }

        // Back wing (far side)
        gfx::FillTriangle(buf, width, height, bx - dir * 2, by - 1, bx + dir * 3, by - 1,
                          bx - dir * static_cast<int>(5 * s),
                          by - static_cast<int>(7 * s) - wing_flap / 2, wing_col);

        // Tail
        if (b.kind == SkyBirdKind::kSwallow) {
            // Forked V-tail
            gfx::DrawLine(buf, width, height, bx - dir * static_cast<int>(6 * s), by,
                          bx - dir * static_cast<int>(13 * s), by - 4, wing_col, 2);
            gfx::DrawLine(buf, width, height, bx - dir * static_cast<int>(6 * s), by,
                          bx - dir * static_cast<int>(13 * s), by + 4, wing_col, 2);
        } else if (b.kind == SkyBirdKind::kFlamingo) {
            // Long trailing legs in flight
            gfx::DrawLine(buf, width, height, bx - dir * static_cast<int>(6 * s), by + 1,
                          bx - dir * static_cast<int>(18 * s), by + 3, gfx::Hex565(0xF472B6), 1);
        } else {
            gfx::FillTriangle(buf, width, height, bx - dir * static_cast<int>(6 * s), by,
                              bx - dir * static_cast<int>(13 * s), by - static_cast<int>(3 * s),
                              bx - dir * static_cast<int>(13 * s), by + static_cast<int>(3 * s),
                              wing_col);
        }

        // Body
        gfx::FillEllipse(buf, width, height, bx, by, static_cast<int>(8 * s),
                         static_cast<int>(4.2f * s), body_col);
        if (b.kind == SkyBirdKind::kSwallow) {
            gfx::FillEllipse(buf, width, height, bx + dir * 1, by + 2, static_cast<int>(5 * s),
                             static_cast<int>(2 * s), gfx::Hex565(0xFFFFFF));
        }

        // Head & Neck
        int hx = bx + dir * static_cast<int>(b.kind == SkyBirdKind::kFlamingo ? 12 * s : 7 * s);
        int hy = by - static_cast<int>(b.kind == SkyBirdKind::kFlamingo ? 3 * s : 2 * s);
        if (b.kind == SkyBirdKind::kFlamingo) {
            gfx::DrawLine(buf, width, height, bx + dir * static_cast<int>(5 * s), by, hx, hy,
                          head_col, std::max(2, static_cast<int>(2.5f * s)));
        }
        gfx::FillCircle(buf, width, height, hx, hy, static_cast<int>(3.8f * s), head_col);
        if (b.kind == SkyBirdKind::kOwl) {
            gfx::FillCircle(buf, width, height, hx + dir * 1, hy - 1, 2, gfx::Hex565(0xFDE047));
        }

        // Beak
        gfx::FillTriangle(buf, width, height, hx + dir * 2, hy - 1, hx + dir * 2, hy + 2,
                          hx + dir * static_cast<int>(7 * s), hy + 1, beak_col);
        gfx::PutPixel(buf, width, height, hx + dir * 2, hy - 1, gfx::Hex565(0x111111));

        // Near wing (flapping up and down)
        gfx::FillTriangle(buf, width, height, bx - dir * 3, by, bx + dir * 3, by,
                          bx - dir * static_cast<int>(4 * s), by + wing_flap, wing_col);

        int top_y = by - static_cast<int>(12 * s);
        if (b.happy_sec > 0.0f) {
            gfx::FillCircle(buf, width, height, bx - 2, top_y, 2, gfx::Hex565(0xFF4081));
            gfx::FillCircle(buf, width, height, bx + 2, top_y, 2, gfx::Hex565(0xFF4081));
            gfx::FillTriangle(buf, width, height, bx - 4, top_y + 1, bx + 4, top_y + 1, bx,
                              top_y + 5, gfx::Hex565(0xFF4081));
        } else if (b.scared_sec > 0.0f) {
            gfx::FillRect(buf, width, height, bx - 1, top_y - 2, 2, 5, gfx::Hex565(0xFFEB3B));
            gfx::FillRect(buf, width, height, bx - 1, top_y + 4, 2, 2, gfx::Hex565(0xFFEB3B));
        }
    }

    // 8. Particles
    for (const auto& p : particles_) {
        if (p.life <= 0.0f)
            continue;
        uint8_t alpha =
            static_cast<uint8_t>(std::clamp(p.life / p.max_life * 220.0f, 0.0f, 220.0f));
        if (p.kind == 1) {
            int r = static_cast<int>((1.0f - p.life / p.max_life) * 28.0f + 4.0f);
            gfx::DrawCircle(buf, width, height, static_cast<int>(p.x), static_cast<int>(p.y), r,
                            p.color, alpha);
        } else if (p.kind == 0 && cfg.sky_weather == "rain") {
            gfx::DrawLine(buf, width, height, static_cast<int>(p.x), static_cast<int>(p.y),
                          static_cast<int>(p.x - 2), static_cast<int>(p.y + 6), p.color, 1, alpha);
        } else {
            gfx::FillCircle(buf, width, height, static_cast<int>(p.x), static_cast<int>(p.y), 2,
                            p.color, alpha);
        }
    }
}

}  // namespace diyfor::screensaver::lcd