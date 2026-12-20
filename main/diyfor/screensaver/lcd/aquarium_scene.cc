#include "aquarium_scene.h"

#include <algorithm>
#include <cmath>

#include <esp_random.h>

#include "canvas_gfx.h"

namespace diyfor::screensaver::lcd {

namespace {

inline float Rand01() { return static_cast<float>(esp_random() & 0xFFFF) / 65535.0f; }

inline float RandRange(float lo, float hi) { return lo + (hi - lo) * Rand01(); }

struct FishStyle {
    uint16_t body;
    uint16_t accent;
    uint16_t fin;
};

constexpr FishStyle kFishStyles[] = {
    {gfx::Hex565(0xFF6B2B), gfx::Hex565(0xFFFFFF), gfx::Hex565(0xFF9F43)},  // Clownfish
    {gfx::Hex565(0x1E88E5), gfx::Hex565(0xFFEB3B), gfx::Hex565(0x1565C0)},  // Blue Tang
    {gfx::Hex565(0xFFB300), gfx::Hex565(0xFFF3E0), gfx::Hex565(0xFF6F00)},  // Goldfish
    {gfx::Hex565(0x00BFA5), gfx::Hex565(0xFF4081), gfx::Hex565(0x80CBC4)},  // Neon
    {gfx::Hex565(0xFFFFFF), gfx::Hex565(0xEF5350), gfx::Hex565(0xFFAB91)},  // Koi
    {gfx::Hex565(0xCE93D8), gfx::Hex565(0x311B92), gfx::Hex565(0xAB47BC)},  // Angelfish
    {gfx::Hex565(0xE0B040), gfx::Hex565(0xFFF8E1), gfx::Hex565(0xB8860B)},  // Puffer
    {gfx::Hex565(0x607D8B), gfx::Hex565(0xECEFF1), gfx::Hex565(0x455A64)},  // Shark
};

}  // namespace

AquariumScene::FishKind AquariumScene::KindFromId(const std::string& id) {
    if (id == "blue_tang")
        return FishKind::kBlueTang;
    if (id == "goldfish")
        return FishKind::kGoldfish;
    if (id == "neon")
        return FishKind::kNeon;
    if (id == "koi")
        return FishKind::kKoi;
    if (id == "angelfish")
        return FishKind::kAngelfish;
    if (id == "puffer")
        return FishKind::kPuffer;
    if (id == "shark")
        return FishKind::kShark;
    return FishKind::kClownfish;
}

std::vector<std::string> AquariumScene::CurrentRoster() const {
    std::vector<std::string> out;
    out.reserve(fish_.size());
    for (const auto& f : fish_) {
        out.push_back(f.species_id);
    }
    return out;
}

AquariumScene::Palette AquariumScene::GetPalette(const std::string& wp) const {
    if (wp == "sunset_lagoon") {
        return {
            gfx::Hex565(0x3B4D80), gfx::Hex565(0x0C1A36), gfx::Hex565(0xFFAB76),
            gfx::Hex565(0xFFD194), gfx::Hex565(0xC99E67), gfx::Hex565(0x8F6B40),
            gfx::Hex565(0x524656), gfx::Hex565(0xFF6B6B), gfx::Hex565(0xF8B195),
        };
    }
    if (wp == "deep_ocean") {
        return {
            gfx::Hex565(0x093159), gfx::Hex565(0x030D1E), gfx::Hex565(0x4FC3F7),
            gfx::Hex565(0x81D4FA), gfx::Hex565(0x4A5B6E), gfx::Hex565(0x283340),
            gfx::Hex565(0x37474F), gfx::Hex565(0x7C4DFF), gfx::Hex565(0x00E5FF),
        };
    }
    if (wp == "emerald_pond") {
        return {
            gfx::Hex565(0x16695C), gfx::Hex565(0x072B27), gfx::Hex565(0x80CBC4),
            gfx::Hex565(0xB2DFDB), gfx::Hex565(0x9E8F64), gfx::Hex565(0x6D6142),
            gfx::Hex565(0x4E5D52), gfx::Hex565(0x8BC34A), gfx::Hex565(0xFF8A65),
        };
    }
    return {
        gfx::Hex565(0x178FD6), gfx::Hex565(0x073668), gfx::Hex565(0x8CE8FF),
        gfx::Hex565(0xB9F3FF), gfx::Hex565(0xE6C687), gfx::Hex565(0xB59150),
        gfx::Hex565(0x6C7A89), gfx::Hex565(0xFF5E7E), gfx::Hex565(0xFFB347),
    };
}

void AquariumScene::Init(int width, int height, const ScreensaverConfig& cfg) {
    width_ = std::max(64, width);
    height_ = std::max(64, height);
    surface_y_ = std::max(10, height_ / 15);
    sand_y_ = height_ - std::max(18, height_ / 7);
    time_sec_ = 0.0f;

    for (auto& b : bubbles_)
        b.active = false;
    for (auto& f : food_)
        f.active = false;
    for (auto& r : ripples_)
        r.active = false;

    fish_.clear();
    SyncFishRoster(cfg.aq_species);
    RebuildSeaweed(cfg.aq_seaweed_count);
}

void AquariumScene::ApplyConfig(const ScreensaverConfig& cfg) {
    SyncFishRoster(cfg.aq_species);
    if (last_seaweed_cfg_ != cfg.aq_seaweed_count) {
        RebuildSeaweed(cfg.aq_seaweed_count);
    }
}

void AquariumScene::RebuildSeaweed(int count) {
    last_seaweed_cfg_ = count;
    seaweeds_.clear();
    count = std::clamp(count, 1, 14);
    float s = std::min(width_, height_) / 240.0f;
    for (int i = 0; i < count; ++i) {
        Seaweed sw;
        float slot = static_cast<float>(width_) / (count + 1);
        sw.x = slot * (i + 1) + RandRange(-slot * 0.25f, slot * 0.25f);
        sw.height = RandRange(28.0f, 64.0f) * s;
        sw.phase = RandRange(0.0f, 6.28f);
        sw.blades = (i % 2 == 0) ? 3 : 2;
        if (i % 3 == 0) {
            sw.color_base = gfx::Hex565(0x1B5E20);
            sw.color_tip = gfx::Hex565(0x66BB6A);
        } else if (i % 3 == 1) {
            sw.color_base = gfx::Hex565(0x00695C);
            sw.color_tip = gfx::Hex565(0x4DB6AC);
        } else {
            sw.color_base = gfx::Hex565(0x33691E);
            sw.color_tip = gfx::Hex565(0x9CCC65);
        }
        seaweeds_.push_back(sw);
    }
}

void AquariumScene::SyncFishRoster(const std::vector<std::string>& roster) {
    std::vector<std::string> desired = roster;
    if (desired.empty()) {
        desired.push_back("clownfish");
    }
    if (static_cast<int>(desired.size()) > kMaxFish) {
        desired.resize(kMaxFish);
    }

    std::vector<Fish> next;
    next.reserve(desired.size());
    std::vector<bool> used(fish_.size(), false);

    for (const auto& sp : desired) {
        int match_idx = -1;
        for (size_t i = 0; i < fish_.size(); ++i) {
            if (!used[i] && fish_[i].species_id == sp) {
                match_idx = static_cast<int>(i);
                break;
            }
        }
        if (match_idx >= 0) {
            used[match_idx] = true;
            next.push_back(fish_[match_idx]);
        } else {
            fish_.swap(next);
            float sx = RandRange(width_ * 0.15f, width_ * 0.85f);
            float sy = RandRange(surface_y_ + 20.0f, sand_y_ - 22.0f);
            SpawnFish(sx, sy, sp);
            fish_.swap(next);
        }
    }
    fish_ = std::move(next);
}

void AquariumScene::SpawnFish(float x, float y, const std::string& species_id) {
    if (static_cast<int>(fish_.size()) >= kMaxFish) {
        return;
    }
    std::string sp = IsValidSpeciesForScene("aquarium", species_id) ? species_id : "clownfish";
    Fish f;
    f.species_id = sp;
    f.kind = KindFromId(sp);
    f.x = std::clamp(x, 20.0f, static_cast<float>(width_ - 20));
    f.y = std::clamp(y, static_cast<float>(surface_y_ + 16), static_cast<float>(sand_y_ - 18));
    f.facing_right = (esp_random() & 1) != 0;
    float base = RandRange(26.0f, 46.0f);
    if (f.kind == FishKind::kShark)
        base *= 1.25f;
    else if (f.kind == FishKind::kPuffer)
        base *= 0.78f;
    else if (f.kind == FishKind::kNeon)
        base *= 1.15f;
    f.base_speed = base;
    f.vx = f.facing_right ? f.base_speed : -f.base_speed;
    f.vy = RandRange(-4.0f, 4.0f);
    float sc = std::min(width_, height_) / 240.0f;
    if (f.kind == FishKind::kShark)
        f.scale = RandRange(1.15f, 1.35f) * sc;
    else if (f.kind == FishKind::kNeon)
        f.scale = RandRange(0.75f, 0.92f) * sc;
    else
        f.scale = RandRange(0.88f, 1.18f) * sc;
    f.phase = RandRange(0.0f, 6.28f);
    f.bubble_cd = RandRange(0.6f, 2.8f);
    fish_.push_back(std::move(f));
}

void AquariumScene::SpawnBubble(float x, float y, float r) {
    for (auto& b : bubbles_) {
        if (!b.active) {
            b.active = true;
            b.x = x;
            b.y = y;
            b.r = r;
            b.vy = RandRange(22.0f, 42.0f);
            b.phase = RandRange(0.0f, 6.28f);
            return;
        }
    }
}

void AquariumScene::SpawnFood(int x, int y, int count) {
    for (int i = 0; i < count; ++i) {
        for (auto& p : food_) {
            if (!p.active) {
                p.active = true;
                p.x =
                    std::clamp(x + RandRange(-14.0f, 14.0f), 8.0f, static_cast<float>(width_ - 8));
                p.y = std::clamp(y + RandRange(-6.0f, 6.0f), static_cast<float>(surface_y_ + 2),
                                 static_cast<float>(sand_y_ - 10));
                p.vy = RandRange(13.0f, 21.0f);
                p.color = (i % 2 == 0) ? gfx::Hex565(0xFFD54F) : gfx::Hex565(0xFF8A65);
                break;
            }
        }
    }
    SpawnRipple(static_cast<float>(x), static_cast<float>(y), gfx::Hex565(0xFFE082), 18.0f);
}

void AquariumScene::SpawnRipple(float x, float y, uint16_t color, float max_r) {
    for (auto& r : ripples_) {
        if (!r.active) {
            r.active = true;
            r.x = x;
            r.y = y;
            r.r = 3.0f;
            r.max_r = max_r;
            r.color = color;
            return;
        }
    }
}

void AquariumScene::TeaseAt(int x, int y) {
    SpawnRipple(static_cast<float>(x), static_cast<float>(y), gfx::Hex565(0xE0F7FA), 32.0f);
    float radius = std::min(width_, height_) * 0.42f;
    for (auto& f : fish_) {
        float dx = f.x - x;
        float dy = f.y - y;
        float dist = std::sqrt(dx * dx + dy * dy);
        if (dist < radius) {
            if (dist < 1.0f) {
                dx = (esp_random() & 1) ? 1.0f : -1.0f;
                dy = -0.3f;
                dist = 1.0f;
            }
            float nx = dx / dist;
            float ny = dy / dist;
            f.vx = nx * f.base_speed * 2.8f;
            f.vy = ny * f.base_speed * 1.9f;
            f.facing_right = (f.vx >= 0.0f);
            f.scared_sec = 1.6f;
            SpawnBubble(f.x + (f.facing_right ? 10.0f : -10.0f) * f.scale, f.y - 2.0f, 2.8f);
            SpawnBubble(f.x + (f.facing_right ? 8.0f : -8.0f) * f.scale, f.y - 6.0f, 2.0f);
        }
    }
}

bool AquariumScene::HitTestCreature(int x, int y) const {
    for (const auto& f : fish_) {
        float hit_r = 18.0f * std::max(0.75f, f.scale);
        float dx = f.x - x;
        float dy = f.y - y;
        if (dx * dx + dy * dy <= hit_r * hit_r) {
            return true;
        }
    }
    return false;
}

void AquariumScene::OnInteract(int x, int y, InteractionAction action,
                               const std::string& species_id) {
    if (action == InteractionAction::kFeed) {
        SpawnFood(x, y, 5);
    } else if (action == InteractionAction::kTease) {
        TeaseAt(x, y);
    } else if (action == InteractionAction::kRemoveEntity) {
        if (fish_.size() > 1) {
            SpawnRipple(fish_.back().x, fish_.back().y, gfx::Hex565(0xFF8A80), 20.0f);
            fish_.pop_back();
        }
    } else if (action == InteractionAction::kAddEntity) {
        if (static_cast<int>(fish_.size()) < kMaxFish) {
            std::string chosen = species_id;
            if (!IsValidSpeciesForScene("aquarium", chosen)) {
                auto cat = SupportedSpecies();
                chosen = cat[fish_.size() % cat.size()].id;
            }
            SpawnFish(static_cast<float>(x), static_cast<float>(y), chosen);
            SpawnRipple(static_cast<float>(x), static_cast<float>(y), gfx::Hex565(0x80DEEA), 24.0f);
            for (int i = 0; i < 4; ++i) {
                SpawnBubble(x + RandRange(-8.0f, 8.0f), y + RandRange(-6.0f, 6.0f),
                            RandRange(1.8f, 3.2f));
            }
        } else {
            SpawnRipple(static_cast<float>(x), static_cast<float>(y), gfx::Hex565(0x80DEEA), 22.0f);
            SpawnBubble(static_cast<float>(x), static_cast<float>(y), 3.0f);
        }
    }
}

void AquariumScene::Step(uint32_t dt_ms, const ScreensaverConfig& cfg) {
    float dt = std::clamp(dt_ms / 1000.0f, 0.005f, 0.1f);
    time_sec_ += dt;
    float speed_mul = std::clamp(cfg.aq_fish_speed, 40, 200) / 100.0f;

    for (auto& p : food_) {
        if (!p.active)
            continue;
        p.y += p.vy * dt;
        p.x += std::sinf(time_sec_ * 3.0f + p.y * 0.1f) * 6.0f * dt;
        if (p.y >= sand_y_ - 3.0f) {
            p.y = static_cast<float>(sand_y_ - 3);
            p.vy = 0.0f;
        }
    }

    if (cfg.aq_bubbles) {
        ambient_bubble_cd_ -= dt;
        if (ambient_bubble_cd_ <= 0.0f) {
            ambient_bubble_cd_ = RandRange(0.35f, 0.9f);
            float bx = (esp_random() % 2 == 0) ? (width_ * 0.18f) : (width_ * 0.82f);
            SpawnBubble(bx + RandRange(-6.0f, 6.0f), static_cast<float>(sand_y_ - 4),
                        RandRange(1.5f, 3.0f));
        }
    }

    for (auto& f : fish_) {
        f.phase += dt * (f.scared_sec > 0.0f ? 14.0f : 6.0f);
        if (f.scared_sec > 0.0f)
            f.scared_sec = std::max(0.0f, f.scared_sec - dt);
        if (f.happy_sec > 0.0f)
            f.happy_sec = std::max(0.0f, f.happy_sec - dt);

        int target_food = -1;
        float best_d2 = 1e9f;
        if (f.scared_sec <= 0.0f) {
            for (int i = 0; i < kMaxFood; ++i) {
                if (!food_[i].active)
                    continue;
                float dx = food_[i].x - f.x;
                float dy = food_[i].y - f.y;
                float d2 = dx * dx + dy * dy;
                if (d2 < best_d2) {
                    best_d2 = d2;
                    target_food = i;
                }
            }
        }

        if (target_food >= 0) {
            float dx = food_[target_food].x - f.x;
            float dy = food_[target_food].y - f.y;
            float dist = std::sqrt(best_d2);
            if (dist < 11.0f * f.scale) {
                food_[target_food].active = false;
                f.happy_sec = 1.0f;
                NotifyFed(f.species_id);
                if (cfg.aq_bubbles) {
                    SpawnBubble(f.x + (f.facing_right ? 8.0f : -8.0f) * f.scale, f.y - 3.0f, 2.2f);
                }
            } else if (dist > 1.0f) {
                float chase_spd = f.base_speed * speed_mul * 1.85f;
                float tvx = (dx / dist) * chase_spd;
                float tvy = (dy / dist) * chase_spd;
                f.vx += (tvx - f.vx) * std::min(1.0f, dt * 6.0f);
                f.vy += (tvy - f.vy) * std::min(1.0f, dt * 6.0f);
            }
        } else if (f.scared_sec <= 0.0f) {
            float target_vx = (f.facing_right ? 1.0f : -1.0f) * f.base_speed * speed_mul;
            f.vx += (target_vx - f.vx) * std::min(1.0f, dt * 2.5f);
            float target_vy = std::sinf(time_sec_ * 1.1f + f.phase * 0.3f) * 8.0f;
            f.vy += (target_vy - f.vy) * std::min(1.0f, dt * 2.5f);
        } else {
            f.vx *= (1.0f - dt * 1.1f);
            f.vy *= (1.0f - dt * 1.3f);
        }

        f.x += f.vx * dt;
        f.y += f.vy * dt;

        float margin_x = 18.0f * f.scale;
        if (f.x < margin_x) {
            f.x = margin_x;
            f.vx = std::abs(f.vx);
            f.facing_right = true;
        } else if (f.x > width_ - margin_x) {
            f.x = width_ - margin_x;
            f.vx = -std::abs(f.vx);
            f.facing_right = false;
        } else if (std::abs(f.vx) > 4.0f) {
            f.facing_right = (f.vx >= 0.0f);
        }

        float min_y = surface_y_ + 14.0f * f.scale;
        float max_y = sand_y_ - 16.0f * f.scale;
        if (f.y < min_y) {
            f.y = min_y;
            f.vy = std::abs(f.vy);
        } else if (f.y > max_y) {
            f.y = max_y;
            f.vy = -std::abs(f.vy);
        }

        if (cfg.aq_bubbles) {
            f.bubble_cd -= dt;
            if (f.bubble_cd <= 0.0f) {
                f.bubble_cd = RandRange(1.4f, 3.8f);
                float mouth_x = f.x + (f.facing_right ? 11.0f : -11.0f) * f.scale;
                SpawnBubble(mouth_x, f.y - 1.0f, RandRange(1.5f, 2.8f));
            }
        }
    }

    for (auto& b : bubbles_) {
        if (!b.active)
            continue;
        b.y -= b.vy * dt;
        b.x += std::sinf(time_sec_ * 4.0f + b.phase) * 9.0f * dt;
        if (b.y <= surface_y_ + 2) {
            b.active = false;
        }
    }

    for (auto& r : ripples_) {
        if (!r.active)
            continue;
        r.r += 52.0f * dt;
        if (r.r >= r.max_r) {
            r.active = false;
        }
    }
}

void AquariumScene::Render(uint16_t* buf, int width, int height, const ScreensaverConfig& cfg) {
    const Palette pal = GetPalette(cfg.aq_wallpaper);

    gfx::FillGradientV(buf, width, height, 0, sand_y_, pal.water_top, pal.water_bot);
    gfx::FillGradientV(buf, width, height, sand_y_, height, pal.sand_top, pal.sand_bot);

    for (int x = 0; x < width; ++x) {
        int wy = surface_y_ + static_cast<int>(std::sinf(x * 0.06f + time_sec_ * 2.4f) * 2.0f);
        gfx::BlendPixel(buf, width, height, x, wy, pal.surface_line, 210);
        gfx::BlendPixel(buf, width, height, x, wy + 1, pal.surface_line, 110);
    }

    if (cfg.aq_light_rays) {
        for (int r = 0; r < 3; ++r) {
            float base_x = width * (0.22f + r * 0.28f) + std::sinf(time_sec_ * 0.6f + r) * 14.0f;
            int ray_h = static_cast<int>((sand_y_ - surface_y_) * 0.72f);
            for (int dy = 0; dy < ray_h; dy += 2) {
                int y = surface_y_ + 2 + dy;
                int x_center = static_cast<int>(base_x + dy * 0.28f);
                int half_w = 4 + dy / 9;
                uint8_t alpha =
                    static_cast<uint8_t>(std::max(4, 34 - (dy * 30 / std::max(1, ray_h))));
                gfx::FillRectAlpha(buf, width, height, x_center - half_w, y, half_w * 2, 2,
                                   pal.ray_color, alpha);
            }
        }
    }

    float sc = std::min(width, height) / 240.0f;
    gfx::FillEllipse(buf, width, height, static_cast<int>(width * 0.16f), sand_y_ + 3,
                     static_cast<int>(16 * sc), static_cast<int>(9 * sc), pal.rock_color);
    gfx::FillEllipse(buf, width, height, static_cast<int>(width * 0.84f), sand_y_ + 4,
                     static_cast<int>(18 * sc), static_cast<int>(10 * sc), pal.rock_color);
    int cx1 = static_cast<int>(width * 0.76f);
    gfx::DrawLine(buf, width, height, cx1, sand_y_ + 2, cx1 - 6,
                  sand_y_ - static_cast<int>(16 * sc), pal.coral_a,
                  std::max(2, static_cast<int>(4 * sc)));
    gfx::DrawLine(buf, width, height, cx1, sand_y_ + 2, cx1 + 7,
                  sand_y_ - static_cast<int>(14 * sc), pal.coral_a,
                  std::max(2, static_cast<int>(4 * sc)));
    int cx2 = static_cast<int>(width * 0.25f);
    gfx::DrawLine(buf, width, height, cx2, sand_y_ + 2, cx2 + 4,
                  sand_y_ - static_cast<int>(13 * sc), pal.coral_b,
                  std::max(2, static_cast<int>(3 * sc)));

    for (const auto& sw : seaweeds_) {
        for (int b = 0; b < sw.blades; ++b) {
            float bx = sw.x + (b - 1) * 5.0f * sc;
            float bh = sw.height * (b == 1 ? 1.0f : 0.76f);
            int segs = 7;
            int px = static_cast<int>(bx);
            int py = sand_y_ + 2;
            for (int s = 1; s <= segs; ++s) {
                float t = static_cast<float>(s) / segs;
                float sway =
                    std::sinf(time_sec_ * 2.1f + sw.phase + b * 0.9f + t * 2.6f) * (6.5f * t * sc);
                int nx = static_cast<int>(bx + sway);
                int ny = static_cast<int>(sand_y_ + 2 - bh * t);
                uint16_t col =
                    gfx::Lerp565(sw.color_base, sw.color_tip, static_cast<uint8_t>(t * 240));
                int thick = std::max(2, static_cast<int>((4.0f - 2.2f * t) * sc));
                gfx::DrawLine(buf, width, height, px, py, nx, ny, col, thick);
                px = nx;
                py = ny;
            }
        }
    }

    for (const auto& p : food_) {
        if (!p.active)
            continue;
        int pr = std::max(2, static_cast<int>(2.5f * sc));
        gfx::FillCircle(buf, width, height, static_cast<int>(p.x), static_cast<int>(p.y), pr,
                        p.color);
    }

    for (const auto& f : fish_) {
        const auto& st = kFishStyles[static_cast<int>(f.kind)];
        int dir = f.facing_right ? 1 : -1;
        int fx = static_cast<int>(f.x);
        int fy = static_cast<int>(f.y);
        int rx = std::max(6, static_cast<int>(12 * f.scale));
        int ry = std::max(4, static_cast<int>(7 * f.scale));
        int wag = static_cast<int>(std::sinf(f.phase) * 3.0f * f.scale);

        if (f.kind == FishKind::kShark) {
            rx = std::max(9, static_cast<int>(16 * f.scale));
            ry = std::max(4, static_cast<int>(6 * f.scale));
            int tail_base_x = fx - dir * (rx - 2);
            int tail_tip_x = fx - dir * (rx + std::max(6, static_cast<int>(10 * f.scale)));
            gfx::FillTriangle(buf, width, height, tail_base_x, fy, tail_tip_x, fy - ry - 3 + wag,
                              tail_tip_x + dir * 3, fy + wag, st.fin);
            gfx::FillTriangle(buf, width, height, tail_base_x, fy, tail_tip_x + dir * 2,
                              fy + ry + 1 + wag, tail_tip_x + dir * 3, fy + wag, st.fin);
            // Tall shark dorsal fin
            gfx::FillTriangle(buf, width, height, fx - dir * 2, fy - ry + 1, fx + dir * 3,
                              fy - ry + 1, fx - dir * 5,
                              fy - ry - std::max(6, static_cast<int>(8 * f.scale)), st.fin);
            gfx::FillEllipse(buf, width, height, fx, fy, rx, ry, st.body);
            // White underbelly
            gfx::FillEllipse(buf, width, height, fx + dir * 2, fy + ry / 2, rx - 3,
                             std::max(2, ry / 2), st.accent);
        } else if (f.kind == FishKind::kPuffer) {
            float puff = (f.scared_sec > 0.0f) ? 1.42f : 1.0f;
            rx = std::max(6, static_cast<int>(9 * f.scale * puff));
            ry = std::max(6, static_cast<int>(8 * f.scale * puff));
            int tail_base_x = fx - dir * (rx - 1);
            int tail_tip_x = fx - dir * (rx + std::max(4, static_cast<int>(6 * f.scale)));
            gfx::FillTriangle(buf, width, height, tail_base_x, fy, tail_tip_x, fy - 4 + wag,
                              tail_tip_x, fy + 4 + wag, st.fin);
            if (f.scared_sec > 0.0f) {
                for (int sp = 0; sp < 8; ++sp) {
                    float ang = sp * 0.785f;
                    int sx = fx + static_cast<int>(std::cosf(ang) * (rx + 4));
                    int sy = fy + static_cast<int>(std::sinf(ang) * (ry + 4));
                    gfx::DrawLine(buf, width, height, fx, fy, sx, sy, gfx::Hex565(0xFFE082), 1);
                }
            }
            gfx::FillEllipse(buf, width, height, fx, fy, rx, ry, st.body);
            gfx::FillEllipse(buf, width, height, fx, fy + ry / 3, rx - 2, std::max(2, ry / 2),
                             st.accent);
        } else if (f.kind == FishKind::kAngelfish) {
            rx = std::max(5, static_cast<int>(8 * f.scale));
            ry = std::max(6, static_cast<int>(10 * f.scale));
            int tail_base_x = fx - dir * (rx - 1);
            int tail_tip_x = fx - dir * (rx + std::max(5, static_cast<int>(7 * f.scale)));
            gfx::FillTriangle(buf, width, height, tail_base_x, fy, tail_tip_x, fy - ry / 2 + wag,
                              tail_tip_x, fy + ry / 2 + wag, st.fin);
            // Tall top & bottom angel fins
            gfx::FillTriangle(buf, width, height, fx - 3, fy - ry + 2, fx + 3, fy - ry + 2,
                              fx - dir * 6, fy - ry - std::max(5, static_cast<int>(7 * f.scale)),
                              st.fin);
            gfx::FillTriangle(buf, width, height, fx - 3, fy + ry - 2, fx + 3, fy + ry - 2,
                              fx - dir * 6, fy + ry + std::max(5, static_cast<int>(7 * f.scale)),
                              st.fin);
            gfx::FillEllipse(buf, width, height, fx, fy, rx, ry, st.body);
            gfx::FillRect(buf, width, height, fx - 2, fy - ry + 2, 3, ry * 2 - 4, st.accent);
        } else if (f.kind == FishKind::kGoldfish) {
            int tail_base_x = fx - dir * (rx - 2);
            int tail_tip_x = fx - dir * (rx + std::max(7, static_cast<int>(11 * f.scale)));
            // Flowing fan tail
            gfx::FillTriangle(buf, width, height, tail_base_x, fy, tail_tip_x, fy - ry - 3 + wag,
                              tail_tip_x, fy + wag, st.fin);
            gfx::FillTriangle(buf, width, height, tail_base_x, fy, tail_tip_x, fy + wag, tail_tip_x,
                              fy + ry + 3 + wag, st.accent);
            gfx::FillTriangle(buf, width, height, fx - dir * 3, fy - ry + 1, fx + dir * 2,
                              fy - ry + 1, fx - dir * 4,
                              fy - ry - std::max(3, static_cast<int>(4 * f.scale)), st.fin);
            gfx::FillEllipse(buf, width, height, fx, fy, rx, ry, st.body);
        } else {
            // Clownfish, BlueTang, Neon, Koi
            int tail_base_x = fx - dir * (rx - 2);
            int tail_tip_x = fx - dir * (rx + std::max(5, static_cast<int>(8 * f.scale)));
            gfx::FillTriangle(buf, width, height, tail_base_x, fy, tail_tip_x, fy - ry + wag,
                              tail_tip_x, fy + ry + wag, st.fin);
            gfx::FillTriangle(buf, width, height, fx - dir * 3, fy - ry + 1, fx + dir * 2,
                              fy - ry + 1, fx - dir * 4,
                              fy - ry - std::max(3, static_cast<int>(4 * f.scale)), st.fin);
            gfx::FillEllipse(buf, width, height, fx, fy, rx, ry, st.body);
            if (f.kind == FishKind::kNeon) {
                gfx::FillRect(buf, width, height, fx - rx / 2, fy - 1, rx, std::max(2, ry / 3),
                              st.accent);
            } else if (f.kind == FishKind::kKoi) {
                gfx::FillCircle(buf, width, height, fx - dir * 3, fy - 2, std::max(2, ry / 2),
                                st.accent);
                gfx::FillCircle(buf, width, height, fx + dir * 3, fy + 1, std::max(2, ry / 3),
                                gfx::Hex565(0x212121));
            } else {
                gfx::FillRect(buf, width, height, fx - std::max(1, rx / 5), fy - ry + 2,
                              std::max(2, rx / 4), ry * 2 - 4, st.accent);
            }
            gfx::FillTriangle(buf, width, height, fx, fy + 1, fx - dir * 4, fy + ry + 2,
                              fx - dir * 2, fy + 1, st.fin);
        }

        // Eye
        int eye_x = fx + dir * (rx / 2);
        int eye_y = fy - std::max(1, ry / 4);
        int eye_r = std::max(2, static_cast<int>(2.3f * f.scale));
        gfx::FillCircle(buf, width, height, eye_x, eye_y, eye_r, gfx::Hex565(0xFFFFFF));
        gfx::FillCircle(buf, width, height, eye_x + dir, eye_y, std::max(1, eye_r / 2),
                        gfx::Hex565(0x111111));

        // Mood indicators
        if (f.happy_sec > 0.0f) {
            int hy = fy - ry - 7;
            gfx::FillCircle(buf, width, height, fx - 2, hy, 2, gfx::Hex565(0xFF4081));
            gfx::FillCircle(buf, width, height, fx + 2, hy, 2, gfx::Hex565(0xFF4081));
            gfx::FillTriangle(buf, width, height, fx - 4, hy + 1, fx + 4, hy + 1, fx, hy + 5,
                              gfx::Hex565(0xFF4081));
        } else if (f.scared_sec > 0.0f) {
            int ey = fy - ry - 9;
            gfx::FillRect(buf, width, height, fx - 1, ey, 2, 5, gfx::Hex565(0xFFEB3B));
            gfx::FillRect(buf, width, height, fx - 1, ey + 6, 2, 2, gfx::Hex565(0xFFEB3B));
        }
    }

    if (cfg.aq_bubbles) {
        uint16_t b_ring = gfx::Hex565(0xE0F7FA);
        uint16_t b_glint = gfx::Hex565(0xFFFFFF);
        for (const auto& b : bubbles_) {
            if (!b.active)
                continue;
            int bx = static_cast<int>(b.x);
            int by = static_cast<int>(b.y);
            int br = std::max(1, static_cast<int>(b.r * sc));
            gfx::FillCircle(buf, width, height, bx, by, br, b_ring, 70);
            gfx::DrawCircle(buf, width, height, bx, by, br, b_ring, 200);
            if (br >= 2) {
                gfx::PutPixel(buf, width, height, bx - br / 2, by - br / 2, b_glint);
            }
        }
    }

    for (const auto& r : ripples_) {
        if (!r.active)
            continue;
        float t = r.r / std::max(1.0f, r.max_r);
        uint8_t alpha = static_cast<uint8_t>(std::clamp((1.0f - t) * 230.0f, 0.0f, 230.0f));
        gfx::DrawCircle(buf, width, height, static_cast<int>(r.x), static_cast<int>(r.y),
                        static_cast<int>(r.r), r.color, alpha);
    }
}

}  // namespace diyfor::screensaver::lcd