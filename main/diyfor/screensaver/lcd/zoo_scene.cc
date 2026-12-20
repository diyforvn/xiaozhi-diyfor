#include "zoo_scene.h"

#include <algorithm>
#include <cmath>

#include <esp_random.h>

#include "canvas_gfx.h"

namespace diyfor::screensaver::lcd {

namespace {

inline float Rand01() { return static_cast<float>(esp_random() & 0xFFFF) / 65535.0f; }

inline float RandRange(float lo, float hi) { return lo + (hi - lo) * Rand01(); }

}  // namespace

ZooScene::AnimalKind ZooScene::KindFromId(const std::string& id) {
    if (id == "tiger")
        return AnimalKind::kTiger;
    if (id == "elephant")
        return AnimalKind::kElephant;
    if (id == "giraffe")
        return AnimalKind::kGiraffe;
    if (id == "panda")
        return AnimalKind::kPanda;
    if (id == "monkey")
        return AnimalKind::kMonkey;
    if (id == "zebra")
        return AnimalKind::kZebra;
    return AnimalKind::kLion;
}

std::vector<std::string> ZooScene::CurrentRoster() const {
    std::vector<std::string> out;
    out.reserve(animals_.size());
    for (const auto& a : animals_) {
        out.push_back(a.species_id);
    }
    return out;
}

ZooScene::Palette ZooScene::GetPalette(const std::string& wp) const {
    if (wp == "bamboo_forest") {
        return {
            gfx::Hex565(0x64B5F6), gfx::Hex565(0xC8E6C9),
            gfx::Hex565(0xFFF59D), gfx::Hex565(0x4CAF50),
            gfx::Hex565(0x66BB6A), gfx::Hex565(0x2E7D32),
            gfx::Hex565(0x388E3C), gfx::Hex565(0x81C784),
            gfx::Hex565(0x4FC3F7), false,
        };
    }
    if (wp == "tropical_jungle") {
        return {
            gfx::Hex565(0x26A69A), gfx::Hex565(0xB2DFDB),
            gfx::Hex565(0xFFE082), gfx::Hex565(0x1B5E20),
            gfx::Hex565(0x43A047), gfx::Hex565(0x1B5E20),
            gfx::Hex565(0x5D4037), gfx::Hex565(0x2E7D32),
            gfx::Hex565(0x29B6F6), false,
        };
    }
    if (wp == "moonlit_safari") {
        return {
            gfx::Hex565(0x0B132B), gfx::Hex565(0x1C2541),
            gfx::Hex565(0xFFFDE7), gfx::Hex565(0x283845),
            gfx::Hex565(0x3A5A40), gfx::Hex565(0x1F3623),
            gfx::Hex565(0x4A3B32), gfx::Hex565(0x2D4F37),
            gfx::Hex565(0x1D4E89), true,
        };
    }
    // safari_savanna
    return {
        gfx::Hex565(0x38BDF8), gfx::Hex565(0xFDE68A),
        gfx::Hex565(0xFACC15), gfx::Hex565(0xA3A352),
        gfx::Hex565(0xC5A85C), gfx::Hex565(0x8F7232),
        gfx::Hex565(0x6D4C41), gfx::Hex565(0x558B2F),
        gfx::Hex565(0x38BDF8), false,
    };
}

void ZooScene::Init(int width, int height, const ScreensaverConfig& cfg) {
    width_ = std::max(64, width);
    height_ = std::max(64, height);
    horizon_y_ = static_cast<int>(height_ * 0.38f);
    time_sec_ = 0.0f;

    for (auto& t : treats_)
        t.active = false;
    for (auto& p : particles_)
        p.life = 0.0f;

    animals_.clear();
    SyncRoster(cfg.zoo_species);
}

void ZooScene::ApplyConfig(const ScreensaverConfig& cfg) { SyncRoster(cfg.zoo_species); }

void ZooScene::SyncRoster(const std::vector<std::string>& roster) {
    std::vector<std::string> desired = roster;
    if (desired.empty()) {
        desired.push_back("lion");
    }
    if (static_cast<int>(desired.size()) > kMaxAnimals) {
        desired.resize(kMaxAnimals);
    }

    std::vector<Animal> next;
    next.reserve(desired.size());
    std::vector<bool> used(animals_.size(), false);

    for (const auto& sp : desired) {
        int match_idx = -1;
        for (size_t i = 0; i < animals_.size(); ++i) {
            if (!used[i] && animals_[i].species_id == sp) {
                match_idx = static_cast<int>(i);
                break;
            }
        }
        if (match_idx >= 0) {
            used[match_idx] = true;
            next.push_back(animals_[match_idx]);
        } else {
            animals_.swap(next);
            float sx = RandRange(width_ * 0.14f, width_ * 0.86f);
            float sy = RandRange(horizon_y_ + 26.0f, height_ - 26.0f);
            SpawnAnimal(sp, sx, sy);
            animals_.swap(next);
        }
    }
    animals_ = std::move(next);
}

void ZooScene::SpawnAnimal(const std::string& species_id, float x, float y) {
    if (static_cast<int>(animals_.size()) >= kMaxAnimals) {
        return;
    }
    std::string sp = IsValidSpeciesForScene("zoo", species_id) ? species_id : "lion";
    Animal a;
    a.species_id = sp;
    a.kind = KindFromId(sp);
    a.x = std::clamp(x, 22.0f, static_cast<float>(width_ - 22));
    a.y = std::clamp(y, static_cast<float>(horizon_y_ + 24), static_cast<float>(height_ - 22));
    a.target_x = RandRange(24.0f, static_cast<float>(width_ - 24));
    a.target_y = RandRange(static_cast<float>(horizon_y_ + 24), static_cast<float>(height_ - 22));
    float sc = std::min(width_, height_) / 240.0f;
    if (a.kind == AnimalKind::kElephant)
        a.scale = RandRange(1.08f, 1.22f) * sc;
    else if (a.kind == AnimalKind::kMonkey)
        a.scale = RandRange(0.82f, 0.96f) * sc;
    else
        a.scale = RandRange(0.92f, 1.12f) * sc;
    a.walk_phase = RandRange(0.0f, 6.28f);
    a.wait_sec = RandRange(0.2f, 1.4f);
    a.facing_right = (a.target_x >= a.x);
    animals_.push_back(std::move(a));
}

void ZooScene::SpawnTreats(int x, int y, int count) {
    int gy_min = horizon_y_ + 18;
    for (int i = 0; i < count; ++i) {
        for (auto& t : treats_) {
            if (!t.active) {
                t.active = true;
                t.x = std::clamp(x + RandRange(-18.0f, 18.0f), 12.0f,
                                 static_cast<float>(width_ - 12));
                t.y = std::clamp(y + RandRange(-10.0f, 12.0f), static_cast<float>(gy_min),
                                 static_cast<float>(height_ - 14));
                t.shape = i % 3;
                t.color = (t.shape == 0)
                              ? gfx::Hex565(0xEF4444)
                              : (t.shape == 1 ? gfx::Hex565(0xFACC15) : gfx::Hex565(0x4ADE80));
                break;
            }
        }
    }
    SpawnParticle(static_cast<float>(x), static_cast<float>(y), 0.0f, 0.0f, 0.45f,
                  gfx::Hex565(0xFFF59D), 1);
}

void ZooScene::SpawnParticle(float x, float y, float vx, float vy, float life, uint16_t color,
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

void ZooScene::TeaseAt(int x, int y) {
    SpawnParticle(static_cast<float>(x), static_cast<float>(y), 0.0f, 0.0f, 0.5f,
                  gfx::Hex565(0xFFFFFF), 1);
    float radius = std::min(width_, height_) * 0.45f;
    for (auto& a : animals_) {
        float dx = a.x - x;
        float dy = a.y - y;
        float dist = std::sqrt(dx * dx + dy * dy);
        if (dist < radius) {
            if (dist < 1.0f) {
                dx = (esp_random() & 1) ? 1.0f : -1.0f;
                dy = 0.2f;
                dist = 1.0f;
            }
            a.vx = (dx / dist) * 78.0f;
            a.vy = (dy / dist) * 44.0f;
            a.facing_right = (a.vx >= 0.0f);
            a.jump_vy = (a.kind == AnimalKind::kMonkey) ? -115.0f : -85.0f;
            a.scared_sec = 1.5f;
            a.wait_sec = 0.0f;
            for (int i = 0; i < 3; ++i) {
                SpawnParticle(a.x, a.y - 4.0f, RandRange(-22.0f, 22.0f), RandRange(-28.0f, -8.0f),
                              0.8f, gfx::Hex565(0xFDE68A), 0);
            }
        }
    }
}

bool ZooScene::HitTestCreature(int x, int y) const {
    for (const auto& a : animals_) {
        float hit_r = 22.0f * std::max(0.8f, a.scale);
        float dx = a.x - x;
        float dy = (a.y - 8.0f) - y;
        if (dx * dx + dy * dy <= hit_r * hit_r) {
            return true;
        }
    }
    return false;
}

void ZooScene::OnInteract(int x, int y, InteractionAction action, const std::string& species_id) {
    if (action == InteractionAction::kFeed) {
        SpawnTreats(x, y, 5);
    } else if (action == InteractionAction::kTease) {
        TeaseAt(x, y);
    } else if (action == InteractionAction::kRemoveEntity) {
        if (animals_.size() > 1) {
            SpawnParticle(animals_.back().x, animals_.back().y - 8.0f, 0.0f, -18.0f, 0.6f,
                          gfx::Hex565(0xFF8A80), 0);
            animals_.pop_back();
        }
    } else if (action == InteractionAction::kAddEntity) {
        if (static_cast<int>(animals_.size()) < kMaxAnimals) {
            std::string chosen = species_id;
            if (!IsValidSpeciesForScene("zoo", chosen)) {
                auto cat = SupportedSpecies();
                chosen = cat[animals_.size() % cat.size()].id;
            }
            SpawnAnimal(chosen, static_cast<float>(x), static_cast<float>(y));
            SpawnParticle(static_cast<float>(x), static_cast<float>(y), 0.0f, 0.0f, 0.55f,
                          gfx::Hex565(0xFDE047), 1);
        } else {
            SpawnParticle(static_cast<float>(x), static_cast<float>(y), 0.0f, 0.0f, 0.5f,
                          gfx::Hex565(0xFFFFFF), 1);
        }
    }
}

void ZooScene::Step(uint32_t dt_ms, const ScreensaverConfig& cfg) {
    float dt = std::clamp(dt_ms / 1000.0f, 0.005f, 0.1f);
    time_sec_ += dt;
    float speed_mul = std::clamp(cfg.zoo_speed, 40, 200) / 100.0f;

    if (cfg.zoo_weather != "clear") {
        ambient_cd_ -= dt;
        if (ambient_cd_ <= 0.0f) {
            if (cfg.zoo_weather == "fireflies") {
                ambient_cd_ = 0.35f;
                SpawnParticle(RandRange(10.0f, width_ - 10.0f),
                              RandRange(horizon_y_ - 10.0f, height_ - 20.0f),
                              RandRange(-10.0f, 10.0f), RandRange(-8.0f, 6.0f), 2.2f,
                              gfx::Hex565(0xEEFF41), 2);
            } else if (cfg.zoo_weather == "petals") {
                ambient_cd_ = 0.32f;
                SpawnParticle(RandRange(0.0f, width_ * 0.85f), RandRange(4.0f, 30.0f),
                              RandRange(14.0f, 26.0f), RandRange(12.0f, 22.0f), 3.0f,
                              gfx::Hex565(0xFF80AB), 2);
            } else {
                ambient_cd_ = 0.55f;
                SpawnParticle(0.0f, RandRange(12.0f, horizon_y_ + 40.0f), RandRange(28.0f, 44.0f),
                              RandRange(4.0f, 10.0f), 2.8f, gfx::Hex565(0xAED581), 2);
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
            p.vy += 32.0f * dt;
        }
    }

    for (auto& a : animals_) {
        if (a.scared_sec > 0.0f)
            a.scared_sec = std::max(0.0f, a.scared_sec - dt);
        if (a.happy_sec > 0.0f)
            a.happy_sec = std::max(0.0f, a.happy_sec - dt);
        if (a.eat_sec > 0.0f)
            a.eat_sec = std::max(0.0f, a.eat_sec - dt);

        if (a.jump_y < 0.0f || a.jump_vy < 0.0f) {
            a.jump_y += a.jump_vy * dt;
            a.jump_vy += 320.0f * dt;
            if (a.jump_y >= 0.0f) {
                a.jump_y = 0.0f;
                a.jump_vy = 0.0f;
            }
        }

        int target_treat = -1;
        float best_d2 = 1e9f;
        if (a.scared_sec <= 0.0f) {
            for (int i = 0; i < kMaxTreats; ++i) {
                if (!treats_[i].active)
                    continue;
                float dx = treats_[i].x - a.x;
                float dy = treats_[i].y - a.y;
                float d2 = dx * dx + dy * dy;
                if (d2 < best_d2) {
                    best_d2 = d2;
                    target_treat = i;
                }
            }
        }

        float base_walk = 22.0f;
        if (a.kind == AnimalKind::kTiger || a.kind == AnimalKind::kMonkey)
            base_walk = 28.0f;
        else if (a.kind == AnimalKind::kElephant)
            base_walk = 16.0f;

        if (a.scared_sec > 0.0f) {
            a.walk_phase += dt * 16.0f;
            a.x += a.vx * dt;
            a.y += a.vy * dt;
            a.vx *= (1.0f - dt * 1.4f);
            a.vy *= (1.0f - dt * 1.4f);
        } else if (target_treat >= 0) {
            float dx = treats_[target_treat].x - a.x;
            float dy = treats_[target_treat].y - a.y;
            float dist = std::sqrt(best_d2);
            if (dist < 13.0f * a.scale) {
                treats_[target_treat].active = false;
                a.eat_sec = 0.55f;
                a.happy_sec = 1.0f;
                NotifyFed(a.species_id);
            } else {
                float spd = base_walk * 1.75f * speed_mul;
                a.vx = (dx / dist) * spd;
                a.vy = (dy / dist) * spd;
                a.facing_right = (a.vx >= 0.0f);
                a.walk_phase += dt * 12.0f;
                a.x += a.vx * dt;
                a.y += a.vy * dt;
            }
        } else if (a.wait_sec > 0.0f) {
            a.wait_sec -= dt;
            if (a.wait_sec <= 0.0f) {
                a.target_x = RandRange(24.0f, static_cast<float>(width_ - 24));
                a.target_y = RandRange(static_cast<float>(horizon_y_ + 22),
                                       static_cast<float>(height_ - 22));
            }
        } else {
            float dx = a.target_x - a.x;
            float dy = a.target_y - a.y;
            float dist = std::sqrt(dx * dx + dy * dy);
            if (dist < 7.0f) {
                a.wait_sec = RandRange(0.9f, 2.6f);
                a.vx = 0.0f;
                a.vy = 0.0f;
            } else {
                float spd = base_walk * speed_mul;
                a.vx = (dx / dist) * spd;
                a.vy = (dy / dist) * spd;
                a.facing_right = (a.vx >= 0.0f);
                a.walk_phase += dt * 8.5f;
                a.x += a.vx * dt;
                a.y += a.vy * dt;
                if (a.kind == AnimalKind::kMonkey && a.jump_y == 0.0f && (esp_random() % 90 == 0)) {
                    a.jump_vy = -70.0f;
                }
            }
        }

        a.x = std::clamp(a.x, 18.0f, static_cast<float>(width_ - 18));
        a.y =
            std::clamp(a.y, static_cast<float>(horizon_y_ + 20), static_cast<float>(height_ - 18));
    }
}

void ZooScene::Render(uint16_t* buf, int width, int height, const ScreensaverConfig& cfg) {
    const Palette pal = GetPalette(cfg.zoo_wallpaper);
    float sc = std::min(width, height) / 240.0f;

    // 1. Sky & Ground
    gfx::FillGradientV(buf, width, height, 0, horizon_y_, pal.sky_top, pal.sky_bot);
    gfx::FillGradientV(buf, width, height, horizon_y_, height, pal.ground_top, pal.ground_bot);

    if (pal.is_night) {
        for (int i = 0; i < 20; ++i) {
            int sx = (i * 47 + 13) % width;
            int sy = (i * 23 + 5) % std::max(10, horizon_y_ - 14);
            uint8_t tw = static_cast<uint8_t>(140 + 110 * std::sinf(time_sec_ * 2.2f + i));
            gfx::BlendPixel(buf, width, height, sx, sy, gfx::Hex565(0xFFFDE7), tw);
        }
    }

    // Sun/Moon
    int sun_x = static_cast<int>(width * 0.80f);
    int sun_y = static_cast<int>(horizon_y_ * 0.32f);
    int sun_r = std::max(8, static_cast<int>(13 * sc));
    gfx::FillCircle(buf, width, height, sun_x, sun_y, sun_r + 5, pal.sun_moon, 50);
    gfx::FillCircle(buf, width, height, sun_x, sun_y, sun_r, pal.sun_moon);

    // Distant hills
    gfx::FillEllipse(buf, width, height, static_cast<int>(width * 0.25f), horizon_y_ + 4,
                     static_cast<int>(width * 0.36f), static_cast<int>(20 * sc), pal.hill_far);
    gfx::FillEllipse(buf, width, height, static_cast<int>(width * 0.76f), horizon_y_ + 6,
                     static_cast<int>(width * 0.34f), static_cast<int>(17 * sc), pal.hill_far);
    gfx::FillGradientV(buf, width, height, horizon_y_, height, pal.ground_top, pal.ground_bot);

    // Trees / Bamboo / Waterhole
    if (cfg.zoo_show_trees) {
        if (cfg.zoo_wallpaper == "bamboo_forest") {
            for (int b = 0; b < 5; ++b) {
                int bx = static_cast<int>(width * (0.08f + b * 0.06f));
                if (b > 2)
                    bx = static_cast<int>(width * (0.76f + (b - 3) * 0.07f));
                int bh = static_cast<int>((42 + (b % 2) * 14) * sc);
                gfx::DrawLine(buf, width, height, bx, horizon_y_ + 4, bx, horizon_y_ - bh,
                              pal.trunk, std::max(2, static_cast<int>(4 * sc)));
                gfx::FillEllipse(buf, width, height, bx + 5, horizon_y_ - bh + 8,
                                 static_cast<int>(8 * sc), static_cast<int>(3 * sc), pal.foliage);
            }
        } else {
            // Acacia / Jungle trees
            int tx = static_cast<int>(width * 0.14f);
            int ty = horizon_y_ + 5;
            gfx::DrawLine(buf, width, height, tx, ty, tx, ty - static_cast<int>(32 * sc), pal.trunk,
                          std::max(3, static_cast<int>(5 * sc)));
            gfx::FillEllipse(buf, width, height, tx, ty - static_cast<int>(34 * sc),
                             static_cast<int>(22 * sc), static_cast<int>(8 * sc), pal.foliage);
            int tx2 = static_cast<int>(width * 0.87f);
            gfx::DrawLine(buf, width, height, tx2, ty + 2, tx2, ty - static_cast<int>(24 * sc),
                          pal.trunk, std::max(2, static_cast<int>(4 * sc)));
            gfx::FillEllipse(buf, width, height, tx2, ty - static_cast<int>(26 * sc),
                             static_cast<int>(16 * sc), static_cast<int>(7 * sc), pal.foliage);
        }

        // Small oasis / watering hole on right
        int wx = static_cast<int>(width * 0.78f);
        int wy = static_cast<int>(height * 0.78f);
        gfx::FillEllipse(buf, width, height, wx, wy, static_cast<int>(28 * sc),
                         static_cast<int>(12 * sc), pal.water_pool, 200);
        gfx::DrawCircle(buf, width, height, wx - 4, wy, static_cast<int>(6 * sc),
                        gfx::Hex565(0xE0F7FA), 110);
    }

    // Wooden zoo fence along horizon
    int fy = horizon_y_ - 2;
    gfx::FillRect(buf, width, height, 0, fy + 4, width, 2, pal.trunk);
    for (int fx = 10; fx < width; fx += std::max(18, static_cast<int>(26 * sc))) {
        gfx::FillRect(buf, width, height, fx, fy, 3, 10, pal.trunk);
    }

    // Treats (fruits & bamboo)
    for (const auto& t : treats_) {
        if (!t.active)
            continue;
        int tx = static_cast<int>(t.x);
        int ty = static_cast<int>(t.y);
        if (t.shape == 2) {
            gfx::FillRect(buf, width, height, tx - 3, ty - 2, 6, 3, t.color);
        } else {
            gfx::FillCircle(buf, width, height, tx, ty, std::max(2, static_cast<int>(2.8f * sc)),
                            t.color);
        }
    }

    // Sort animals by Y
    std::vector<const Animal*> sorted;
    sorted.reserve(animals_.size());
    for (const auto& a : animals_)
        sorted.push_back(&a);
    std::sort(sorted.begin(), sorted.end(),
              [](const Animal* a, const Animal* b) { return a->y < b->y; });

    for (const Animal* ap : sorted) {
        const Animal& a = *ap;
        int dir = a.facing_right ? 1 : -1;
        int ax = static_cast<int>(a.x);
        int ay = static_cast<int>(a.y + a.jump_y);
        float s = a.scale;
        int leg_sw = (std::abs(a.vx) > 2.0f || std::abs(a.vy) > 2.0f)
                         ? static_cast<int>(std::sinf(a.walk_phase) * 3.0f * s)
                         : 0;
        int eat_dy = (a.eat_sec > 0.0f)
                         ? static_cast<int>(std::abs(std::sinf(time_sec_ * 14.0f)) * 4.0f * s)
                         : 0;

        // Ground shadow
        gfx::FillEllipse(buf, width, height, ax, static_cast<int>(a.y + 5 * s),
                         static_cast<int>(11 * s), static_cast<int>(3.5f * s),
                         gfx::Hex565(0x1B2E1B), 105);

        if (a.kind == AnimalKind::kElephant) {
            uint16_t gray = gfx::Hex565(0x78909C);
            uint16_t dark = gfx::Hex565(0x546E7A);
            // Legs
            gfx::FillRect(buf, width, height, ax - static_cast<int>(8 * s) + leg_sw / 2, ay,
                          std::max(3, static_cast<int>(4 * s)), static_cast<int>(7 * s), dark);
            gfx::FillRect(buf, width, height, ax + static_cast<int>(4 * s) - leg_sw / 2, ay,
                          std::max(3, static_cast<int>(4 * s)), static_cast<int>(7 * s), dark);
            // Body
            gfx::FillEllipse(buf, width, height, ax, ay - static_cast<int>(4 * s),
                             static_cast<int>(13 * s), static_cast<int>(9 * s), gray);
            // Head
            int hx = ax + dir * static_cast<int>(10 * s);
            int hy = ay - static_cast<int>(8 * s) + eat_dy;
            gfx::FillCircle(buf, width, height, hx, hy, static_cast<int>(6.5f * s), gray);
            // Big ear
            gfx::FillEllipse(buf, width, height, hx - dir * static_cast<int>(3 * s), hy,
                             static_cast<int>(4 * s), static_cast<int>(5.5f * s), dark);
            // Trunk
            int trunk_up = (a.happy_sec > 0.0f || a.scared_sec > 0.0f) ? -7 : 5;
            gfx::DrawLine(buf, width, height, hx + dir * static_cast<int>(5 * s), hy + 1,
                          hx + dir * static_cast<int>(10 * s), hy + trunk_up, gray,
                          std::max(2, static_cast<int>(3 * s)));
            // White tusk
            gfx::DrawLine(buf, width, height, hx + dir * static_cast<int>(4 * s), hy + 3,
                          hx + dir * static_cast<int>(8 * s), hy + 4, gfx::Hex565(0xFFFFFF), 1);
            gfx::PutPixel(buf, width, height, hx + dir * 2, hy - 2, gfx::Hex565(0x111111));
        } else if (a.kind == AnimalKind::kGiraffe) {
            uint16_t tan = gfx::Hex565(0xFBBF24);
            uint16_t spot = gfx::Hex565(0x92400E);
            // Long legs
            gfx::DrawLine(buf, width, height, ax - 5, ay - 2, ax - 5 + leg_sw,
                          ay + static_cast<int>(7 * s), tan, 2);
            gfx::DrawLine(buf, width, height, ax + 5, ay - 2, ax + 5 - leg_sw,
                          ay + static_cast<int>(7 * s), tan, 2);
            // Body
            gfx::FillEllipse(buf, width, height, ax, ay - static_cast<int>(4 * s),
                             static_cast<int>(9 * s), static_cast<int>(5.5f * s), tan);
            gfx::FillCircle(buf, width, height, ax - 2, ay - static_cast<int>(4 * s), 2, spot);
            gfx::FillCircle(buf, width, height, ax + 3, ay - static_cast<int>(5 * s), 2, spot);
            // Very long neck
            int hx = ax + dir * static_cast<int>(8 * s);
            int hy = ay - static_cast<int>(21 * s) + eat_dy;
            gfx::DrawLine(buf, width, height, ax + dir * static_cast<int>(5 * s),
                          ay - static_cast<int>(6 * s), hx, hy, tan,
                          std::max(3, static_cast<int>(4 * s)));
            gfx::FillEllipse(buf, width, height, hx + dir * 2, hy, static_cast<int>(5 * s),
                             static_cast<int>(3.2f * s), tan);
            // Ossicones
            gfx::DrawLine(buf, width, height, hx, hy - 2, hx - dir, hy - 6, spot, 1);
            gfx::PutPixel(buf, width, height, hx + dir * 2, hy - 1, gfx::Hex565(0x111111));
        } else if (a.kind == AnimalKind::kPanda) {
            uint16_t white = gfx::Hex565(0xF8FAFC);
            uint16_t black = gfx::Hex565(0x1E293B);
            gfx::FillRect(buf, width, height, ax - 6 + leg_sw / 2, ay - 1, 4,
                          static_cast<int>(6 * s), black);
            gfx::FillRect(buf, width, height, ax + 2 - leg_sw / 2, ay - 1, 4,
                          static_cast<int>(6 * s), black);
            gfx::FillEllipse(buf, width, height, ax, ay - static_cast<int>(4 * s),
                             static_cast<int>(10 * s), static_cast<int>(7 * s), white);
            gfx::FillRect(buf, width, height, ax + dir * 2 - 2, ay - static_cast<int>(9 * s), 4,
                          static_cast<int>(9 * s), black);
            int hx = ax + dir * static_cast<int>(7 * s);
            int hy = ay - static_cast<int>(9 * s) + eat_dy;
            gfx::FillCircle(buf, width, height, hx - 3, hy - 4,
                            std::max(2, static_cast<int>(2.5f * s)), black);
            gfx::FillCircle(buf, width, height, hx + 3, hy - 4,
                            std::max(2, static_cast<int>(2.5f * s)), black);
            gfx::FillCircle(buf, width, height, hx, hy, static_cast<int>(5.5f * s), white);
            gfx::FillCircle(buf, width, height, hx + dir * 2, hy - 1, 2, black);
            gfx::PutPixel(buf, width, height, hx + dir * 2, hy - 1, gfx::Hex565(0xFFFFFF));
        } else if (a.kind == AnimalKind::kMonkey) {
            uint16_t brown = gfx::Hex565(0x92400E);
            uint16_t face = gfx::Hex565(0xFDE68A);
            // Curled tail
            gfx::DrawLine(buf, width, height, ax - dir * 6, ay - 4, ax - dir * 13, ay - 12, brown,
                          2);
            gfx::DrawLine(buf, width, height, ax - dir * 13, ay - 12, ax - dir * 10, ay - 15, brown,
                          2);
            gfx::DrawLine(buf, width, height, ax - 3, ay, ax - 3 + leg_sw, ay + 5, brown, 2);
            gfx::DrawLine(buf, width, height, ax + 3, ay, ax + 3 - leg_sw, ay + 5, brown, 2);
            gfx::FillEllipse(buf, width, height, ax, ay - 4, static_cast<int>(7 * s),
                             static_cast<int>(5 * s), brown);
            int hx = ax + dir * static_cast<int>(6 * s);
            int hy = ay - static_cast<int>(9 * s) + eat_dy;
            gfx::FillCircle(buf, width, height, hx - dir * 3, hy, 2, face);
            gfx::FillCircle(buf, width, height, hx, hy, static_cast<int>(4.5f * s), brown);
            gfx::FillCircle(buf, width, height, hx + dir * 1, hy + 1, static_cast<int>(3 * s),
                            face);
            gfx::PutPixel(buf, width, height, hx + dir * 2, hy - 1, gfx::Hex565(0x111111));
        } else {
            // Lion, Tiger, Zebra
            bool is_lion = (a.kind == AnimalKind::kLion);
            bool is_tiger = (a.kind == AnimalKind::kTiger);
            uint16_t body_col = is_lion
                                    ? gfx::Hex565(0xF59E0B)
                                    : (is_tiger ? gfx::Hex565(0xEA580C) : gfx::Hex565(0xF8FAFC));
            uint16_t stripe_col = is_lion ? gfx::Hex565(0x92400E) : gfx::Hex565(0x1E293B);

            gfx::DrawLine(buf, width, height, ax - dir * 9, ay - 4, ax - dir * 14, ay - 8, body_col,
                          1);
            if (is_lion) {
                gfx::FillCircle(buf, width, height, ax - dir * 14, ay - 8, 2, stripe_col);
            }
            gfx::DrawLine(buf, width, height, ax - 5, ay - 1, ax - 5 + leg_sw,
                          ay + static_cast<int>(6 * s), body_col, 2);
            gfx::DrawLine(buf, width, height, ax + 5, ay - 1, ax + 5 - leg_sw,
                          ay + static_cast<int>(6 * s), body_col, 2);

            gfx::FillEllipse(buf, width, height, ax, ay - static_cast<int>(4 * s),
                             static_cast<int>(10 * s), static_cast<int>(6 * s), body_col);
            if (!is_lion) {
                // Tiger or Zebra stripes
                for (int st = -4; st <= 4; st += 4) {
                    gfx::DrawLine(buf, width, height, ax + st, ay - static_cast<int>(9 * s),
                                  ax + st, ay - static_cast<int>(2 * s), stripe_col, 1);
                }
            }

            int hx = ax + dir * static_cast<int>(8 * s);
            int hy = ay - static_cast<int>(8 * s) + eat_dy;
            if (is_lion) {
                gfx::FillCircle(buf, width, height, hx, hy, static_cast<int>(7.0f * s), stripe_col);
            }
            gfx::FillCircle(buf, width, height, hx + dir * 1, hy, static_cast<int>(4.8f * s),
                            body_col);
            gfx::PutPixel(buf, width, height, hx + dir * 3, hy - 1, gfx::Hex565(0x111111));
        }

        int top_y = ay - static_cast<int>((a.kind == AnimalKind::kGiraffe ? 28 : 18) * s);
        if (a.happy_sec > 0.0f) {
            gfx::FillCircle(buf, width, height, ax - 2, top_y, 2, gfx::Hex565(0xFF4081));
            gfx::FillCircle(buf, width, height, ax + 2, top_y, 2, gfx::Hex565(0xFF4081));
            gfx::FillTriangle(buf, width, height, ax - 4, top_y + 1, ax + 4, top_y + 1, ax,
                              top_y + 5, gfx::Hex565(0xFF4081));
        } else if (a.scared_sec > 0.0f) {
            gfx::FillRect(buf, width, height, ax - 1, top_y - 2, 2, 5, gfx::Hex565(0xFFEB3B));
            gfx::FillRect(buf, width, height, ax - 1, top_y + 4, 2, 2, gfx::Hex565(0xFFEB3B));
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
        } else if (p.kind == 2 && cfg.zoo_weather == "fireflies") {
            gfx::FillCircle(buf, width, height, static_cast<int>(p.x), static_cast<int>(p.y), 2,
                            p.color, alpha);
        } else {
            gfx::FillEllipse(buf, width, height, static_cast<int>(p.x), static_cast<int>(p.y), 3, 2,
                             p.color, alpha);
        }
    }
}

}  // namespace diyfor::screensaver::lcd