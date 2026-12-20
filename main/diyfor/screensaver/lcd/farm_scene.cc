#include "farm_scene.h"

#include <algorithm>
#include <cmath>

#include <esp_random.h>

#include "canvas_gfx.h"

namespace diyfor::screensaver::lcd {

namespace {

inline float Rand01() { return static_cast<float>(esp_random() & 0xFFFF) / 65535.0f; }

inline float RandRange(float lo, float hi) { return lo + (hi - lo) * Rand01(); }

}  // namespace

FarmScene::BirdKind FarmScene::KindFromId(const std::string& id) {
    if (id == "rooster")
        return BirdKind::kRooster;
    if (id == "chick")
        return BirdKind::kChick;
    if (id == "duck")
        return BirdKind::kDuck;
    if (id == "mallard")
        return BirdKind::kMallard;
    if (id == "goose")
        return BirdKind::kGoose;
    if (id == "turkey")
        return BirdKind::kTurkey;
    return BirdKind::kChicken;
}

bool FarmScene::IsWaterfowl(BirdKind kind) {
    return kind == BirdKind::kDuck || kind == BirdKind::kMallard || kind == BirdKind::kGoose;
}

std::vector<std::string> FarmScene::CurrentRoster() const {
    std::vector<std::string> out;
    out.reserve(birds_.size());
    for (const auto& b : birds_) {
        out.push_back(b.species_id);
    }
    return out;
}

FarmScene::Palette FarmScene::GetPalette(const std::string& wp) const {
    if (wp == "golden_sunset") {
        return {
            gfx::Hex565(0x4A3F7A), gfx::Hex565(0xFF8A5B), gfx::Hex565(0xFFD166),
            gfx::Hex565(0x557A46), gfx::Hex565(0x7CB342), gfx::Hex565(0x4E7C26),
            gfx::Hex565(0x3B7A9E), gfx::Hex565(0x74B4D6), gfx::Hex565(0xA93226),
            gfx::Hex565(0x4E342E), gfx::Hex565(0xA16B47), false,
        };
    }
    if (wp == "starry_night") {
        return {
            gfx::Hex565(0x0B1026), gfx::Hex565(0x1D2D50), gfx::Hex565(0xFFF59D),
            gfx::Hex565(0x1E4620), gfx::Hex565(0x2E5E2E), gfx::Hex565(0x1B3B1B),
            gfx::Hex565(0x1A486B), gfx::Hex565(0x296E9C), gfx::Hex565(0x6D2121),
            gfx::Hex565(0x2B2121), gfx::Hex565(0x6D4C41), true,
        };
    }
    if (wp == "spring_blossom") {
        return {
            gfx::Hex565(0x7EC8E3), gfx::Hex565(0xFCE4EC), gfx::Hex565(0xFFF176),
            gfx::Hex565(0x81C784), gfx::Hex565(0x8BC34A), gfx::Hex565(0x689F38),
            gfx::Hex565(0x4FC3F7), gfx::Hex565(0x81D4FA), gfx::Hex565(0xE57373),
            gfx::Hex565(0x795548), gfx::Hex565(0xD7CCC8), false,
        };
    }
    return {
        gfx::Hex565(0x42A5F5), gfx::Hex565(0xB3E5FC), gfx::Hex565(0xFFEB3B), gfx::Hex565(0x66BB6A),
        gfx::Hex565(0x7ED957), gfx::Hex565(0x4CAF50), gfx::Hex565(0x29B6F6), gfx::Hex565(0x81D4FA),
        gfx::Hex565(0xD32F2F), gfx::Hex565(0x5D4037), gfx::Hex565(0xBC8A5F), false,
    };
}

void FarmScene::Init(int width, int height, const ScreensaverConfig& cfg) {
    width_ = std::max(64, width);
    height_ = std::max(64, height);
    horizon_y_ = static_cast<int>(height_ * 0.40f);
    pond_cx_ = static_cast<int>(width_ * 0.77f);
    pond_cy_ = static_cast<int>(height_ * 0.74f);
    pond_rx_ = std::max(22, static_cast<int>(width_ * 0.19f));
    pond_ry_ = std::max(14, static_cast<int>(height_ * 0.13f));
    time_sec_ = 0.0f;

    for (auto& g : grains_)
        g.active = false;
    for (auto& p : particles_)
        p.life = 0.0f;

    birds_.clear();
    SyncRoster(cfg.farm_species);
}

void FarmScene::ApplyConfig(const ScreensaverConfig& cfg) { SyncRoster(cfg.farm_species); }

void FarmScene::SyncRoster(const std::vector<std::string>& roster) {
    std::vector<std::string> desired = roster;
    if (desired.empty()) {
        desired.push_back("chicken");
    }
    if (static_cast<int>(desired.size()) > kMaxBirds) {
        desired.resize(kMaxBirds);
    }

    std::vector<Bird> next;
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
            BirdKind k = KindFromId(sp);
            float sx = IsWaterfowl(k) ? RandRange(width_ * 0.45f, width_ * 0.88f)
                                      : RandRange(width_ * 0.12f, width_ * 0.62f);
            float sy = RandRange(horizon_y_ + 22.0f, height_ - 26.0f);
            SpawnBird(sp, sx, sy);
            birds_.swap(next);
        }
    }
    birds_ = std::move(next);
}

void FarmScene::SpawnBird(const std::string& species_id, float x, float y) {
    if (static_cast<int>(birds_.size()) >= kMaxBirds) {
        return;
    }
    std::string sp = IsValidSpeciesForScene("farm", species_id) ? species_id : "chicken";
    Bird b;
    b.species_id = sp;
    b.kind = KindFromId(sp);
    b.variant = static_cast<int>(esp_random() % 3);
    b.x = std::clamp(x, 18.0f, static_cast<float>(width_ - 18));
    b.y = std::clamp(y, static_cast<float>(horizon_y_ + 18), static_cast<float>(height_ - 20));
    b.target_x = RandRange(20.0f, static_cast<float>(width_ - 20));
    b.target_y = RandRange(static_cast<float>(horizon_y_ + 20), static_cast<float>(height_ - 22));
    float sc = std::min(width_, height_) / 240.0f;
    if (b.kind == BirdKind::kChick)
        b.scale = RandRange(0.65f, 0.78f) * sc;
    else if (b.kind == BirdKind::kGoose || b.kind == BirdKind::kTurkey)
        b.scale = RandRange(1.1f, 1.28f) * sc;
    else
        b.scale = RandRange(0.92f, 1.15f) * sc;
    b.walk_phase = RandRange(0.0f, 6.28f);
    b.wait_sec = RandRange(0.2f, 1.4f);
    b.facing_right = (b.target_x >= b.x);
    birds_.push_back(std::move(b));
}

void FarmScene::SpawnGrains(int x, int y, int count) {
    int gy_min = horizon_y_ + 14;
    for (int i = 0; i < count; ++i) {
        for (auto& g : grains_) {
            if (!g.active) {
                g.active = true;
                g.x = std::clamp(x + RandRange(-18.0f, 18.0f), 10.0f,
                                 static_cast<float>(width_ - 10));
                g.y = std::clamp(y + RandRange(-10.0f, 12.0f), static_cast<float>(gy_min),
                                 static_cast<float>(height_ - 12));
                g.color = (i % 2 == 0) ? gfx::Hex565(0xFFD54F) : gfx::Hex565(0xFFA726);
                break;
            }
        }
    }
    SpawnParticle(static_cast<float>(x), static_cast<float>(y), 0.0f, -10.0f, 0.45f,
                  gfx::Hex565(0xFFF59D), 1);
}

void FarmScene::SpawnParticle(float x, float y, float vx, float vy, float life, uint16_t color,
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

void FarmScene::TeaseAt(int x, int y) {
    SpawnParticle(static_cast<float>(x), static_cast<float>(y), 0.0f, 0.0f, 0.5f,
                  gfx::Hex565(0xFFFFFF), 1);
    float radius = std::min(width_, height_) * 0.42f;
    for (auto& b : birds_) {
        float dx = b.x - x;
        float dy = b.y - y;
        float dist = std::sqrt(dx * dx + dy * dy);
        if (dist < radius) {
            if (dist < 1.0f) {
                dx = (esp_random() & 1) ? 1.0f : -1.0f;
                dy = 0.2f;
                dist = 1.0f;
            }
            b.vx = (dx / dist) * 76.0f;
            b.vy = (dy / dist) * 44.0f;
            b.facing_right = (b.vx >= 0.0f);
            b.jump_vy = -85.0f;
            b.scared_sec = 1.4f;
            b.wait_sec = 0.0f;
            b.peck_sec = 0.0f;
            for (int f = 0; f < 3; ++f) {
                SpawnParticle(
                    b.x, b.y - 8.0f, RandRange(-22.0f, 22.0f), RandRange(-32.0f, -12.0f), 0.9f,
                    IsWaterfowl(b.kind) ? gfx::Hex565(0xFFFFFF) : gfx::Hex565(0xFFF3E0), 0);
            }
        }
    }
}

bool FarmScene::HitTestCreature(int x, int y) const {
    for (const auto& b : birds_) {
        float hit_r = 18.0f * std::max(0.8f, b.scale);
        float dx = b.x - x;
        float dy = (b.y - 6.0f) - y;
        if (dx * dx + dy * dy <= hit_r * hit_r) {
            return true;
        }
    }
    return false;
}

bool FarmScene::IsInsidePond(float x, float y, const ScreensaverConfig& cfg) const {
    if (!cfg.farm_show_pond)
        return false;
    float dx = (x - pond_cx_) / static_cast<float>(pond_rx_);
    float dy = (y - pond_cy_) / static_cast<float>(pond_ry_);
    return (dx * dx + dy * dy) <= 0.92f;
}

void FarmScene::OnInteract(int x, int y, InteractionAction action, const std::string& species_id) {
    if (action == InteractionAction::kFeed) {
        SpawnGrains(x, y, 6);
    } else if (action == InteractionAction::kTease) {
        TeaseAt(x, y);
    } else if (action == InteractionAction::kRemoveEntity) {
        if (birds_.size() > 1) {
            SpawnParticle(birds_.back().x, birds_.back().y - 6.0f, 0.0f, -18.0f, 0.6f,
                          gfx::Hex565(0xFF8A80), 0);
            birds_.pop_back();
        }
    } else if (action == InteractionAction::kAddEntity) {
        if (static_cast<int>(birds_.size()) < kMaxBirds) {
            std::string chosen = species_id;
            if (!IsValidSpeciesForScene("farm", chosen)) {
                auto cat = SupportedSpecies();
                chosen = cat[birds_.size() % cat.size()].id;
            }
            SpawnBird(chosen, static_cast<float>(x), static_cast<float>(y));
            SpawnParticle(static_cast<float>(x), static_cast<float>(y), 0, -18.0f, 0.7f,
                          gfx::Hex565(0xFFFDE7), 0);
        } else {
            SpawnParticle(static_cast<float>(x), static_cast<float>(y), 0, 0, 0.5f,
                          gfx::Hex565(0xFFFFFF), 1);
        }
    }
}

void FarmScene::Step(uint32_t dt_ms, const ScreensaverConfig& cfg) {
    float dt = std::clamp(dt_ms / 1000.0f, 0.005f, 0.1f);
    time_sec_ += dt;
    float speed_mul = std::clamp(cfg.farm_speed, 40, 200) / 100.0f;

    if (cfg.farm_weather != "clear") {
        ambient_cd_ -= dt;
        if (ambient_cd_ <= 0.0f) {
            if (cfg.farm_weather == "fireflies") {
                ambient_cd_ = 0.35f;
                SpawnParticle(RandRange(10.0f, width_ - 10.0f),
                              RandRange(horizon_y_ - 10.0f, height_ - 20.0f),
                              RandRange(-10.0f, 10.0f), RandRange(-8.0f, 6.0f), 2.2f,
                              gfx::Hex565(0xEEFF41), 2);
            } else if (cfg.farm_weather == "petals") {
                ambient_cd_ = 0.30f;
                SpawnParticle(RandRange(0.0f, width_ * 0.8f), RandRange(4.0f, 30.0f),
                              RandRange(14.0f, 28.0f), RandRange(12.0f, 22.0f), 3.0f,
                              gfx::Hex565(0xFF80AB), 2);
            } else {
                ambient_cd_ = 0.55f;
                SpawnParticle(0.0f, RandRange(12.0f, horizon_y_ + 40.0f), RandRange(28.0f, 46.0f),
                              RandRange(4.0f, 10.0f), 2.8f, gfx::Hex565(0xC5E1A5), 2);
            }
        }
    }

    for (auto& p : particles_) {
        if (p.life <= 0.0f)
            continue;
        p.life -= dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        if (p.kind == 0) {
            p.vy += 28.0f * dt;
        }
    }

    for (auto& b : birds_) {
        if (b.scared_sec > 0.0f)
            b.scared_sec = std::max(0.0f, b.scared_sec - dt);
        if (b.happy_sec > 0.0f)
            b.happy_sec = std::max(0.0f, b.happy_sec - dt);
        if (b.peck_sec > 0.0f)
            b.peck_sec = std::max(0.0f, b.peck_sec - dt);

        if (b.jump_y < 0.0f || b.jump_vy < 0.0f) {
            b.jump_y += b.jump_vy * dt;
            b.jump_vy += 320.0f * dt;
            if (b.jump_y >= 0.0f) {
                b.jump_y = 0.0f;
                b.jump_vy = 0.0f;
            }
        }

        const bool water_bird = IsWaterfowl(b.kind);
        b.in_pond = water_bird && IsInsidePond(b.x, b.y, cfg);

        int target_grain = -1;
        float best_d2 = 1e9f;
        if (b.scared_sec <= 0.0f) {
            for (int i = 0; i < kMaxGrains; ++i) {
                if (!grains_[i].active)
                    continue;
                if (!water_bird && IsInsidePond(grains_[i].x, grains_[i].y, cfg)) {
                    continue;
                }
                float dx = grains_[i].x - b.x;
                float dy = grains_[i].y - b.y;
                float d2 = dx * dx + dy * dy;
                if (d2 < best_d2) {
                    best_d2 = d2;
                    target_grain = i;
                }
            }
        }

        if (b.scared_sec > 0.0f) {
            b.walk_phase += dt * 18.0f;
            b.x += b.vx * dt;
            b.y += b.vy * dt;
            b.vx *= (1.0f - dt * 1.4f);
            b.vy *= (1.0f - dt * 1.4f);
        } else if (target_grain >= 0) {
            float dx = grains_[target_grain].x - b.x;
            float dy = grains_[target_grain].y - b.y;
            float dist = std::sqrt(best_d2);
            if (dist < 10.0f * b.scale) {
                grains_[target_grain].active = false;
                b.peck_sec = 0.45f;
                b.happy_sec = 0.9f;
                NotifyFed(b.species_id);
            } else {
                float spd =
                    (b.kind == BirdKind::kChick ? 42.0f : (water_bird ? 32.0f : 36.0f)) * speed_mul;
                b.vx = (dx / dist) * spd;
                b.vy = (dy / dist) * spd;
                b.facing_right = (b.vx >= 0.0f);
                b.walk_phase += dt * 12.0f;
                b.x += b.vx * dt;
                b.y += b.vy * dt;
            }
        } else if (b.wait_sec > 0.0f) {
            b.wait_sec -= dt;
            if (b.wait_sec <= 0.0f) {
                if (water_bird && cfg.farm_show_pond && (esp_random() % 3 == 0)) {
                    b.target_x = pond_cx_ + RandRange(-pond_rx_ * 0.65f, pond_rx_ * 0.65f);
                    b.target_y = pond_cy_ + RandRange(-pond_ry_ * 0.60f, pond_ry_ * 0.60f);
                } else {
                    for (int attempt = 0; attempt < 5; ++attempt) {
                        float tx = RandRange(18.0f, static_cast<float>(width_ - 18));
                        float ty = RandRange(static_cast<float>(horizon_y_ + 18),
                                             static_cast<float>(height_ - 20));
                        if (!water_bird && IsInsidePond(tx, ty, cfg)) {
                            continue;
                        }
                        b.target_x = tx;
                        b.target_y = ty;
                        break;
                    }
                }
            }
        } else {
            float dx = b.target_x - b.x;
            float dy = b.target_y - b.y;
            float dist = std::sqrt(dx * dx + dy * dy);
            if (dist < 6.0f) {
                b.wait_sec = RandRange(0.8f, 2.5f);
                b.peck_sec = RandRange(0.35f, 0.85f);
                b.vx = 0.0f;
                b.vy = 0.0f;
            } else {
                float spd =
                    (b.kind == BirdKind::kChick ? 27.0f : (water_bird ? 20.0f : 22.0f)) * speed_mul;
                b.vx = (dx / dist) * spd;
                b.vy = (dy / dist) * spd;
                b.facing_right = (b.vx >= 0.0f);
                b.walk_phase += dt * 8.5f;
                b.x += b.vx * dt;
                b.y += b.vy * dt;
            }
        }

        b.x = std::clamp(b.x, 14.0f, static_cast<float>(width_ - 14));
        b.y =
            std::clamp(b.y, static_cast<float>(horizon_y_ + 16), static_cast<float>(height_ - 16));
    }
}

void FarmScene::Render(uint16_t* buf, int width, int height, const ScreensaverConfig& cfg) {
    const Palette pal = GetPalette(cfg.farm_wallpaper);
    float sc = std::min(width, height) / 240.0f;

    gfx::FillGradientV(buf, width, height, 0, horizon_y_, pal.sky_top, pal.sky_bot);
    gfx::FillGradientV(buf, width, height, horizon_y_, height, pal.grass_top, pal.grass_bot);

    if (pal.is_night) {
        for (int i = 0; i < 18; ++i) {
            int sx = (i * 53 + 19) % width;
            int sy = (i * 29 + 7) % std::max(10, horizon_y_ - 16);
            uint8_t tw = static_cast<uint8_t>(140 + 110 * std::sinf(time_sec_ * 2.5f + i));
            gfx::BlendPixel(buf, width, height, sx, sy, gfx::Hex565(0xFFFDE7), tw);
        }
    }

    int sun_x = static_cast<int>(width * 0.82f);
    int sun_y = static_cast<int>(horizon_y_ * 0.34f);
    int sun_r = std::max(8, static_cast<int>(13 * sc));
    gfx::FillCircle(buf, width, height, sun_x, sun_y, sun_r + 5, pal.sun_moon, 55);
    gfx::FillCircle(buf, width, height, sun_x, sun_y, sun_r, pal.sun_moon);

    for (int c = 0; c < 2; ++c) {
        int cx = static_cast<int>(
                     std::fmod(time_sec_ * (8.0f + c * 4.0f) + c * width * 0.55f, width + 60.0f)) -
                 30;
        int cy = static_cast<int>(horizon_y_ * (0.28f + c * 0.22f));
        uint16_t cloud_col = pal.is_night ? gfx::Hex565(0x37476A) : gfx::Hex565(0xFFFFFF);
        uint8_t cloud_alpha = pal.is_night ? 140 : 210;
        gfx::FillCircle(buf, width, height, cx, cy, static_cast<int>(10 * sc), cloud_col,
                        cloud_alpha);
        gfx::FillCircle(buf, width, height, cx + static_cast<int>(10 * sc), cy - 2,
                        static_cast<int>(12 * sc), cloud_col, cloud_alpha);
        gfx::FillCircle(buf, width, height, cx + static_cast<int>(22 * sc), cy,
                        static_cast<int>(9 * sc), cloud_col, cloud_alpha);
    }

    gfx::FillEllipse(buf, width, height, static_cast<int>(width * 0.28f), horizon_y_ + 4,
                     static_cast<int>(width * 0.38f), static_cast<int>(22 * sc), pal.hill_far);
    gfx::FillEllipse(buf, width, height, static_cast<int>(width * 0.78f), horizon_y_ + 6,
                     static_cast<int>(width * 0.34f), static_cast<int>(18 * sc), pal.hill_far);
    gfx::FillGradientV(buf, width, height, horizon_y_, height, pal.grass_top, pal.grass_bot);

    int bw = static_cast<int>(46 * sc);
    int bh = static_cast<int>(30 * sc);
    int bx = static_cast<int>(width * 0.08f);
    int by = horizon_y_ - bh + 5;
    gfx::FillRect(buf, width, height, bx, by, bw, bh, pal.barn_wall);
    gfx::FillTriangle(buf, width, height, bx - 4, by, bx + bw + 4, by, bx + bw / 2,
                      by - static_cast<int>(16 * sc), pal.barn_roof);
    gfx::FillRect(buf, width, height, bx + bw / 2 - static_cast<int>(6 * sc),
                  by + bh - static_cast<int>(15 * sc), static_cast<int>(12 * sc),
                  static_cast<int>(15 * sc), pal.barn_roof);
    gfx::FillRect(buf, width, height, bx + bw / 2 - 3, by + 4, 6, 5,
                  pal.is_night ? gfx::Hex565(0xFFD54F) : gfx::Hex565(0xFFF9C4));

    if (cfg.farm_wallpaper == "spring_blossom") {
        int tx = static_cast<int>(width * 0.90f);
        int ty = horizon_y_ + 4;
        gfx::FillRect(buf, width, height, tx - 3, ty - static_cast<int>(28 * sc), 6,
                      static_cast<int>(28 * sc), gfx::Hex565(0x6D4C41));
        gfx::FillCircle(buf, width, height, tx, ty - static_cast<int>(34 * sc),
                        static_cast<int>(16 * sc), gfx::Hex565(0xF48FB1));
        gfx::FillCircle(buf, width, height, tx - 9, ty - static_cast<int>(28 * sc),
                        static_cast<int>(11 * sc), gfx::Hex565(0xF8BBD0));
    }

    int fy = horizon_y_ - 2;
    gfx::FillRect(buf, width, height, 0, fy + 3, width, 2, pal.fence);
    gfx::FillRect(buf, width, height, 0, fy + 8, width, 2, pal.fence);
    for (int fx = 6; fx < width; fx += std::max(14, static_cast<int>(20 * sc))) {
        gfx::FillRect(buf, width, height, fx, fy, 3, 12, pal.fence);
    }

    if (cfg.farm_show_pond) {
        gfx::FillEllipse(buf, width, height, pond_cx_, pond_cy_, pond_rx_ + 3, pond_ry_ + 2,
                         gfx::Hex565(0x8D6E63));
        gfx::FillEllipse(buf, width, height, pond_cx_, pond_cy_, pond_rx_, pond_ry_,
                         pal.pond_outer);
        gfx::FillEllipse(buf, width, height, pond_cx_ - 3, pond_cy_ - 1, pond_rx_ - 6, pond_ry_ - 4,
                         pal.pond_inner);
        int wave_x = pond_cx_ + static_cast<int>(std::sinf(time_sec_ * 2.0f) * (pond_rx_ * 0.35f));
        gfx::DrawLine(buf, width, height, wave_x - 6, pond_cy_ + 2, wave_x + 6, pond_cy_ + 2,
                      gfx::Hex565(0xE1F5FE), 1, 170);
    }

    for (int i = 0; i < 10; ++i) {
        int gx = (i * 47 + 23) % (width - 16) + 8;
        int gy = horizon_y_ + 16 + ((i * 31) % std::max(12, height - horizon_y_ - 32));
        if (IsInsidePond(static_cast<float>(gx), static_cast<float>(gy), cfg))
            continue;
        gfx::DrawLine(buf, width, height, gx, gy, gx - 2, gy - 4, pal.grass_bot, 1);
        gfx::DrawLine(buf, width, height, gx, gy, gx + 2, gy - 4, pal.grass_bot, 1);
        if (i % 3 == 0) {
            gfx::PutPixel(buf, width, height, gx, gy - 5, gfx::Hex565(0xFFF176));
        }
    }

    for (const auto& g : grains_) {
        if (!g.active)
            continue;
        gfx::FillCircle(buf, width, height, static_cast<int>(g.x), static_cast<int>(g.y),
                        std::max(2, static_cast<int>(2.0f * sc)), g.color);
    }

    std::vector<const Bird*> sorted;
    sorted.reserve(birds_.size());
    for (const auto& b : birds_)
        sorted.push_back(&b);
    std::sort(sorted.begin(), sorted.end(),
              [](const Bird* a, const Bird* b) { return a->y < b->y; });

    for (const Bird* bp : sorted) {
        const Bird& b = *bp;
        int dir = b.facing_right ? 1 : -1;
        int bx_i = static_cast<int>(b.x);
        int by_i = static_cast<int>(b.y + b.jump_y);
        float s = b.scale;

        if (!b.in_pond) {
            gfx::FillEllipse(buf, width, height, bx_i, static_cast<int>(b.y + 3 * s),
                             static_cast<int>(8 * s), static_cast<int>(3 * s),
                             gfx::Hex565(0x1B3B1B), 100);
        } else {
            int rr = static_cast<int>((10 + std::sinf(time_sec_ * 5.0f + b.walk_phase) * 2.0f) * s);
            gfx::DrawCircle(buf, width, height, bx_i, by_i + 1, rr, gfx::Hex565(0xE1F5FE), 160);
        }

        int peck_dy = (b.peck_sec > 0.0f)
                          ? static_cast<int>(std::abs(std::sinf(time_sec_ * 18.0f)) * 4.0f * s)
                          : 0;
        int leg_swing = static_cast<int>(std::sinf(b.walk_phase) * 2.5f * s);
        int flap =
            (b.scared_sec > 0.0f) ? static_cast<int>(std::sinf(time_sec_ * 30.0f) * 4.0f) : 0;

        if (b.kind == BirdKind::kChicken || b.kind == BirdKind::kRooster ||
            b.kind == BirdKind::kChick) {
            bool is_rooster = (b.kind == BirdKind::kRooster);
            bool is_chick = (b.kind == BirdKind::kChick);
            uint16_t body_col = is_chick ? gfx::Hex565(0xFFEE58)
                                : is_rooster
                                    ? gfx::Hex565(0xD84315)
                                    : (b.variant == 0 ? gfx::Hex565(0xFFF8E1)
                                                      : (b.variant == 1 ? gfx::Hex565(0xE6A15C)
                                                                        : gfx::Hex565(0xFFE082)));
            uint16_t wing_col = is_chick ? gfx::Hex565(0xFDD835)
                                : is_rooster
                                    ? gfx::Hex565(0xFFB300)
                                    : (b.variant == 0 ? gfx::Hex565(0xFFE0B2)
                                                      : (b.variant == 1 ? gfx::Hex565(0xB87333)
                                                                        : gfx::Hex565(0xFFB300)));

            gfx::DrawLine(buf, width, height, bx_i - 2, by_i, bx_i - 2 + leg_swing,
                          by_i + static_cast<int>(5 * s), gfx::Hex565(0xFF9800), 1);
            gfx::DrawLine(buf, width, height, bx_i + 2, by_i, bx_i + 2 - leg_swing,
                          by_i + static_cast<int>(5 * s), gfx::Hex565(0xFF9800), 1);

            if (is_rooster) {
                // Curved colorful rooster tail plumes
                gfx::FillTriangle(
                    buf, width, height, bx_i - dir * static_cast<int>(6 * s), by_i - 3,
                    bx_i - dir * static_cast<int>(15 * s), by_i - static_cast<int>(13 * s),
                    bx_i - dir * static_cast<int>(11 * s), by_i - 1, gfx::Hex565(0x1B5E20));
                gfx::FillTriangle(
                    buf, width, height, bx_i - dir * static_cast<int>(6 * s), by_i - 2,
                    bx_i - dir * static_cast<int>(13 * s), by_i - static_cast<int>(9 * s),
                    bx_i - dir * static_cast<int>(10 * s), by_i + 1, gfx::Hex565(0xFF6F00));
            } else {
                gfx::FillTriangle(buf, width, height, bx_i - dir * static_cast<int>(6 * s),
                                  by_i - 2, bx_i - dir * static_cast<int>(12 * s),
                                  by_i - static_cast<int>(9 * s),
                                  bx_i - dir * static_cast<int>(10 * s), by_i - 1, wing_col);
            }

            gfx::FillEllipse(buf, width, height, bx_i, by_i - static_cast<int>(3 * s),
                             static_cast<int>(8 * s), static_cast<int>(6 * s), body_col);
            gfx::FillEllipse(buf, width, height, bx_i - dir * static_cast<int>(1 * s),
                             by_i - static_cast<int>(3 * s) + flap, static_cast<int>(5 * s),
                             static_cast<int>(3 * s), wing_col);

            int hx = bx_i + dir * static_cast<int>(6 * s);
            int hy = by_i - static_cast<int>(9 * s) + peck_dy;
            gfx::FillCircle(buf, width, height, hx, hy, static_cast<int>(4.5f * s), body_col);
            if (!is_chick) {
                int comb_r = is_rooster ? std::max(3, static_cast<int>(3.4f * s))
                                        : std::max(2, static_cast<int>(2.2f * s));
                gfx::FillCircle(buf, width, height, hx, hy - static_cast<int>(4 * s), comb_r,
                                gfx::Hex565(0xE53935));
                if (is_rooster) {
                    gfx::FillCircle(buf, width, height, hx - dir * 2, hy - static_cast<int>(3 * s),
                                    std::max(2, static_cast<int>(2.4f * s)), gfx::Hex565(0xD32F2F));
                    // Red wattle under beak
                    gfx::FillCircle(buf, width, height, hx + dir * 2, hy + static_cast<int>(3 * s),
                                    2, gfx::Hex565(0xE53935));
                }
            }
            gfx::FillTriangle(buf, width, height, hx + dir * static_cast<int>(3 * s), hy - 1,
                              hx + dir * static_cast<int>(3 * s), hy + 2,
                              hx + dir * static_cast<int>(8 * s), hy + 1, gfx::Hex565(0xFF9800));
            gfx::PutPixel(buf, width, height, hx + dir * 2, hy - 1, gfx::Hex565(0x111111));
        } else if (b.kind == BirdKind::kTurkey) {
            // Turkey: plump dark-brown body + fanned colorful tail + red snood
            gfx::DrawLine(buf, width, height, bx_i - 2, by_i, bx_i - 2 + leg_swing,
                          by_i + static_cast<int>(5 * s), gfx::Hex565(0xFF8F00), 1);
            gfx::DrawLine(buf, width, height, bx_i + 2, by_i, bx_i + 2 - leg_swing,
                          by_i + static_cast<int>(5 * s), gfx::Hex565(0xFF8F00), 1);
            // Fan tail
            gfx::FillCircle(buf, width, height, bx_i - dir * static_cast<int>(8 * s),
                            by_i - static_cast<int>(6 * s), static_cast<int>(8 * s),
                            gfx::Hex565(0x5D4037));
            gfx::DrawCircle(buf, width, height, bx_i - dir * static_cast<int>(8 * s),
                            by_i - static_cast<int>(6 * s), static_cast<int>(8 * s),
                            gfx::Hex565(0xFFAB40));
            gfx::FillEllipse(buf, width, height, bx_i, by_i - static_cast<int>(3 * s),
                             static_cast<int>(9 * s), static_cast<int>(7 * s),
                             gfx::Hex565(0x6D4C41));
            gfx::FillEllipse(buf, width, height, bx_i - dir * 1,
                             by_i - static_cast<int>(3 * s) + flap, static_cast<int>(5 * s),
                             static_cast<int>(4 * s), gfx::Hex565(0x4E342E));
            int hx = bx_i + dir * static_cast<int>(7 * s);
            int hy = by_i - static_cast<int>(9 * s) + peck_dy;
            gfx::FillCircle(buf, width, height, hx, hy, static_cast<int>(4.2f * s),
                            gfx::Hex565(0x90A4AE));
            gfx::FillCircle(buf, width, height, hx + dir * 2, hy + 2, 2, gfx::Hex565(0xE53935));
            gfx::FillTriangle(buf, width, height, hx + dir * 3, hy - 1, hx + dir * 3, hy + 2,
                              hx + dir * 8, hy + 1, gfx::Hex565(0xFF9800));
            gfx::PutPixel(buf, width, height, hx + dir * 2, hy - 1, gfx::Hex565(0x111111));
        } else {
            // Duck, Mallard, Goose
            bool mallard = (b.kind == BirdKind::kMallard);
            bool goose = (b.kind == BirdKind::kGoose);
            uint16_t body_col = mallard ? gfx::Hex565(0x8D6E63) : gfx::Hex565(0xFFFFFF);
            uint16_t head_col = mallard ? gfx::Hex565(0x2E7D32) : gfx::Hex565(0xFFFFFF);
            uint16_t wing_col = mallard ? gfx::Hex565(0x5D4037) : gfx::Hex565(0xCFD8DC);

            if (!b.in_pond) {
                gfx::DrawLine(buf, width, height, bx_i - 2, by_i, bx_i - 2 + leg_swing,
                              by_i + static_cast<int>(4 * s), gfx::Hex565(0xFF6D00), 1);
                gfx::DrawLine(buf, width, height, bx_i + 2, by_i, bx_i + 2 - leg_swing,
                              by_i + static_cast<int>(4 * s), gfx::Hex565(0xFF6D00), 1);
            }

            gfx::FillEllipse(buf, width, height, bx_i, by_i - static_cast<int>(2 * s),
                             static_cast<int>((goose ? 10.5f : 9.0f) * s),
                             static_cast<int>(5.5f * s), body_col);
            gfx::FillEllipse(buf, width, height, bx_i - dir * static_cast<int>(1 * s),
                             by_i - static_cast<int>(2 * s) + flap, static_cast<int>(5 * s),
                             static_cast<int>(3 * s), wing_col);

            int neck_h = goose ? 13 : 9;
            int hx = bx_i + dir * static_cast<int>((goose ? 8 : 7) * s);
            int hy = by_i - static_cast<int>(neck_h * s) + peck_dy;
            gfx::DrawLine(buf, width, height, bx_i + dir * static_cast<int>(5 * s),
                          by_i - static_cast<int>(4 * s), hx, hy, head_col,
                          std::max(2, static_cast<int>(4 * s)));
            gfx::FillCircle(buf, width, height, hx, hy, static_cast<int>(4.2f * s), head_col);

            gfx::FillRect(
                buf, width, height,
                b.facing_right ? (hx + static_cast<int>(2 * s)) : (hx - static_cast<int>(8 * s)),
                hy, static_cast<int>(6 * s), std::max(2, static_cast<int>(2.5f * s)),
                goose ? gfx::Hex565(0xFF5722) : gfx::Hex565(0xFF8F00));
            gfx::PutPixel(buf, width, height, hx + dir * 1, hy - 1, gfx::Hex565(0x111111));
        }

        int top_y = by_i - static_cast<int>((b.kind == BirdKind::kGoose ? 20 : 16) * s);
        if (b.happy_sec > 0.0f) {
            gfx::FillCircle(buf, width, height, bx_i - 2, top_y, 2, gfx::Hex565(0xFF4081));
            gfx::FillCircle(buf, width, height, bx_i + 2, top_y, 2, gfx::Hex565(0xFF4081));
            gfx::FillTriangle(buf, width, height, bx_i - 4, top_y + 1, bx_i + 4, top_y + 1, bx_i,
                              top_y + 5, gfx::Hex565(0xFF4081));
        } else if (b.scared_sec > 0.0f) {
            gfx::FillRect(buf, width, height, bx_i - 1, top_y - 2, 2, 5, gfx::Hex565(0xFFEB3B));
            gfx::FillRect(buf, width, height, bx_i - 1, top_y + 4, 2, 2, gfx::Hex565(0xFFEB3B));
        }
    }

    for (const auto& p : particles_) {
        if (p.life <= 0.0f)
            continue;
        uint8_t alpha =
            static_cast<uint8_t>(std::clamp(p.life / p.max_life * 230.0f, 0.0f, 230.0f));
        if (p.kind == 1) {
            int r = static_cast<int>((1.0f - p.life / p.max_life) * 26.0f + 4.0f);
            gfx::DrawCircle(buf, width, height, static_cast<int>(p.x), static_cast<int>(p.y), r,
                            p.color, alpha);
        } else if (p.kind == 2 && cfg.farm_weather == "fireflies") {
            gfx::FillCircle(buf, width, height, static_cast<int>(p.x), static_cast<int>(p.y), 2,
                            p.color, alpha);
        } else {
            gfx::FillEllipse(buf, width, height, static_cast<int>(p.x), static_cast<int>(p.y), 3, 2,
                             p.color, alpha);
        }
    }
}

}  // namespace diyfor::screensaver::lcd