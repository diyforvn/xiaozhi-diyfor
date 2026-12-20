#include "pet_sprite.h"

#include <algorithm>
#include <cmath>

#include "../lcd/canvas_gfx.h"

namespace diyfor::screensaver::pet {

namespace gfx = diyfor::screensaver::gfx;

namespace {

struct Pen {
    uint16_t* buf;
    int w, h, cx, by;
    float s;
    int f;  // +1 faces right, -1 faces left
    float flash;
    float t;

    uint16_t C(uint32_t rgb) const {
        if (flash > 0.01f) {
            int r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
            float k = flash * 0.6f;
            r = static_cast<int>(r + (255 - r) * k);
            g = static_cast<int>(g * (1 - k));
            b = static_cast<int>(b * (1 - k));
            return gfx::Rgb565(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b));
        }
        return gfx::Hex565(rgb);
    }
    int X(float dx) const { return cx + static_cast<int>(std::lround(f * dx * s)); }
    int Y(float dy) const { return by + static_cast<int>(std::lround(dy * s)); }
    int R(float r) const { return std::max(1, static_cast<int>(std::lround(r * s))); }
    void E(float dx, float dy, float rx, float ry, uint32_t col, uint8_t a = 255) const {
        gfx::FillEllipse(buf, w, h, X(dx), Y(dy), R(rx), R(ry), C(col), a);
    }
    void T(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t col) const {
        gfx::FillTriangle(buf, w, h, X(x0), Y(y0), X(x1), Y(y1), X(x2), Y(y2), C(col));
    }
    void L(float x0, float y0, float x1, float y1, uint32_t col, float th = 2) const {
        gfx::DrawLine(buf, w, h, X(x0), Y(y0), X(x1), Y(y1), C(col),
                      std::max(1, static_cast<int>(th * s)));
    }
    void Eye(float dx, float dy, float r = 4) const {
        E(dx, dy, r, r, 0xFFFFFF);
        E(dx + r * 0.3f, dy, r * 0.55f, r * 0.55f, 0x111111);
    }
};

uint32_t Shade(uint32_t rgb, int amt) {
    auto ch = [&](int v) { return static_cast<uint32_t>(std::clamp(v + amt, 0, 255)); };
    return (ch((rgb >> 16) & 255) << 16) | (ch((rgb >> 8) & 255) << 8) | ch(rgb & 255);
}

void Fish(const Pen& p, const std::string& sp, uint32_t c) {
    const float sw = std::sin(p.t * 6) * 8;
    const uint32_t dark = Shade(c, -45), light = Shade(c, 45);
    const float y = -52 + std::sin(p.t * 2) * 4;
    if (sp == "shark") {
        p.T(-42, y, -78, y - 24 + sw, -78, y + 24 + sw, 0x546E7A);
        p.T(-6, y - 24, 16, y - 62, 28, y - 22, 0x546E7A);
        p.E(0, y, 52, 26, 0x78909C);
        p.E(8, y + 10, 40, 12, 0xECEFF1);
        p.Eye(30, y - 8, 4);
        for (int i = 0; i < 5; ++i) p.L(34 + i * 3, y + 8, 37 + i * 3, y + 14, 0xFFFFFF, 1.5f);
        return;
    }
    if (sp == "puffer") {
        const float r = 34 + std::sin(p.t * 3) * 2;
        for (int i = 0; i < 14; ++i) {
            float a = i / 14.0f * 6.283f;
            p.L(std::cos(a) * r, y + std::sin(a) * r, std::cos(a) * (r + 10), y + std::sin(a) * (r + 10), dark, 2.5f);
        }
        p.E(0, y, r, r, c);
        p.E(4, y + 12, r * 0.7f, r * 0.45f, light);
        p.T(-r, y, -r - 22, y - 12 + sw, -r - 22, y + 12 + sw, dark);
        p.Eye(16, y - 10, 6);
        p.E(r - 4, y + 6, 4, 4, 0x7A4A10);
        return;
    }
    if (sp == "angelfish") {
        p.E(0, y, 30, 40, c);
        p.T(0, y - 34, 10, y - 76, 24, y - 30, dark);
        p.T(0, y + 34, 10, y + 76, 24, y + 30, dark);
        p.T(-26, y, -58, y - 22 + sw, -58, y + 22 + sw, dark);
        for (int i = -1; i <= 1; ++i) p.L(i * 9, y - 30, i * 9, y + 30, light, 2.5f);
        p.Eye(14, y - 8, 4);
        return;
    }
    p.T(-34, y, -66, y - 24 + sw, -66, y + 24 + sw, sp == "blue_tang" ? 0xFDD835 : dark);
    if (sp == "goldfish" || sp == "koi") {
        p.T(-30, y, -70, y - 30 + sw, -62, y + 4, dark);
        p.T(-30, y, -70, y + 30 + sw, -62, y - 4, dark);
    }
    p.T(-8, y - 24, 10, y - 46, 22, y - 22, dark);
    p.E(0, y, 46, 28, c);
    if (sp == "clownfish") {
        for (int i = 0; i < 3; ++i) {
            float x = -18 + i * 23;
            p.E(x, y, 4, 25 - i * 2, 0xFFFFFF);
        }
    }
    if (sp == "koi") {
        p.E(-10, y - 8, 16, 10, 0xFFFFFF);
        p.E(14, y + 8, 12, 8, 0xC62828);
    }
    if (sp == "neon") {
        p.L(-34, y - 2, 34, y - 2, 0x00E5FF, 3);
        p.L(-34, y + 5, 34, y + 5, 0xFF1744, 3);
    }
    if (sp == "blue_tang") p.L(-20, y - 12, 26, y - 6, 0x0D1B6E, 3);
    p.E(8, y + 10, 34, 10, light);
    p.Eye(26, y - 8, 5);
}

void Bird(const Pen& p, const std::string& sp, bool sky, uint32_t c) {
    const float flap = std::sin(p.t * 10);
    float y = sky ? -62 + std::sin(p.t * 3) * 6 : -34;
    const uint32_t dark = Shade(c, -45), light = Shade(c, 45);
    if (sp == "flamingo") {
        p.L(0, y + 18, 0, y + 56, 0xF06292, 3);
        p.L(14, y - 6, 22, y - 30, 0xF06292, 5);
        p.L(22, y - 30, 30, y - 56, 0xF06292, 5);
        p.E(0, y, 30, 20, c);
        p.E(32, y - 58, 9, 8, c);
        p.T(38, y - 60, 56, y - 52, 38, y - 52, 0x222222);
        p.Eye(34, y - 60, 2.5f);
        return;
    }
    if (!sky) {
        const float st = std::sin(p.t * 8) * 3;
        const uint32_t leg = (sp == "duck" || sp == "goose" || sp == "mallard") ? 0xFF9800 : 0xFB8C00;
        p.L(-6, y + 22, -6 + st, 0, leg, 3);
        p.L(8, y + 22, 8 - st, 0, leg, 3);
    }
    if (sp == "turkey") {
        static const uint32_t cols[] = {0x6D4C41, 0xA1887F, 0x8D6E63, 0xBF8040};
        for (int i = -3; i <= 3; ++i) p.E(-30 + std::abs(i) * -2, y - 8 + i * 9, 30, 8, cols[std::abs(i) % 4]);
    }
    if (sp == "rooster") {
        static const uint32_t cols[] = {0x2E7D32, 0xE65100, 0x1565C0};
        for (int i = 0; i < 3; ++i) p.L(-26, y - 4, -58 - i * 3, y - 40 + i * 12, cols[i], 4);
    }
    if (sky) {
        const float ws = sp == "swallow" ? 40 : (sp == "eagle" ? 56 : 44);
        const float wy = flap * 26;
        p.T(-6, y - 4, -30, y - wy - ws * 0.6f, 14, y - wy - ws, dark);
        p.T(-6, y + 2, -34, y + wy * 0.4f + 10, -8, y + 16, Shade(c, -25));
    }
    p.E(0, y, sp == "chick" ? 16 : (sp == "goose" ? 30 : 28), sp == "chick" ? 15 : 19, c);
    if (sp == "swallow") {
        p.T(-24, y, -56, y - 14, -40, y, dark);
        p.T(-24, y, -56, y + 14, -40, y, dark);
        p.E(8, y + 8, 16, 9, 0xFAFAFA);
    }
    p.E(8, y + 8, 18, 10, light);
    const float hx = sp == "goose" ? 26 : 20;
    const float hy = sp == "goose" ? y - 36 : y - 18;
    const float hr = sp == "chick" ? 11 : (sp == "owl" ? 16 : 13);
    if (sp == "goose") {
        p.L(18, y - 6, 30, y - 22, c, 8);
        p.L(30, y - 22, 26, y - 36, c, 8);
    }
    p.E(hx, hy, hr, hr, sp == "eagle" ? 0xFAFAFA : c);
    if (sp == "owl") {
        p.Eye(hx - 6, hy - 2, 7);
        p.Eye(hx + 8, hy - 2, 7);
        p.T(hx - 14, hy - 12, hx - 8, hy - 26, hx - 2, hy - 14, dark);
        p.T(hx + 2, hy - 14, hx + 8, hy - 26, hx + 14, hy - 12, dark);
        p.T(hx, hy + 4, hx + 4, hy + 10, hx - 4, hy + 10, 0xFFB300);
        return;
    }
    if (sp == "chicken" || sp == "rooster" || sp == "chick") {
        p.E(hx, hy - hr + 1, 5, 7, 0xE53935);
        p.E(hx + 9, hy + 7, 3, 6, 0xE53935);
    }
    if (sp == "parrot") p.T(-6, y - 4, -30, y - flap * 26 - 30, 14, y - flap * 26 - 40, 0x1E88E5);
    uint32_t beak = (sp == "duck" || sp == "mallard" || sp == "goose")
                        ? 0xFF9800
                        : (sp == "eagle" ? 0xFBC02D : (sp == "parrot" ? 0x37474F : 0xFFA000));
    p.T(hx + hr - 2, hy - 3, hx + hr + (sp == "eagle" ? 13 : 10), hy + 2, hx + hr - 2, hy + 5, beak);
    p.Eye(hx + 4, hy - 4, 3.2f);
}

void Beast(const Pen& pp, const std::string& sp, uint32_t c) {
    Pen p = pp;
    const float bob = std::sin(p.t * 5) * 1.5f, st = std::sin(p.t * 6) * 5;
    const uint32_t dark = Shade(c, -50), light = Shade(c, 50);
    const float big = sp == "elephant" ? 1.3f : (sp == "giraffe" ? 1.05f : 1.0f);
    p.s *= big;
    uint32_t leg = sp == "panda" ? 0x212121 : (sp == "zebra" ? 0xECEFF1 : (sp == "giraffe" ? 0xD9A62A : dark));
    for (int i = 0; i < 4; ++i) {
        float x = -26 + i * 17.3f;
        p.E(x, -15 + ((i % 2) ? st : -st) * 0.2f, 5, 15, leg);
    }
    if (sp == "giraffe") {
        p.E(0, -52 + bob, 38, 22, c);
        p.L(26, -60, 40, -130, c, 14);
        p.E(46, -136, 16, 11, c);
        for (int i = 0; i < 7; ++i) p.E(-24 + i * 9, -54 + (i % 2) * 8, 4, 4, 0x6D4C41);
        p.Eye(52, -139, 3);
        return;
    }
    if (sp == "monkey") p.L(-34, -48, -56, -80 + st, dark, 6);
    if (sp == "lion") p.E(30, -66 + bob, 32, 30, 0x8D4B12);
    p.E(0, -52 + bob, 40, 26, sp == "panda" ? 0xFAFAFA : c);
    if (sp == "panda") {
        p.E(-18, -44, 14, 12, 0x212121);
        p.E(18, -44, 14, 12, 0x212121);
    }
    if (sp == "tiger" || sp == "zebra") {
        uint32_t sc = sp == "tiger" ? 0x3E2723 : 0x212121;
        for (int i = -3; i <= 3; ++i) p.L(i * 10, -72 + bob, i * 10 + 4, -36 + bob, sc, 3);
    }
    const float hx = sp == "elephant" ? 44 : 40, hy = -72 + bob, hr = sp == "elephant" ? 24 : 20;
    p.E(hx, hy, hr, hr * 0.92f, sp == "panda" ? 0xFAFAFA : c);
    if (sp == "elephant") {
        p.E(hx - 18, hy + 6, 17, 22, light);
        p.L(hx + 14, hy + 8, hx + 30, hy + 30, c, 12);
        p.L(hx + 30, hy + 30, hx + 22, hy + 52 + st, c, 11);
        p.T(hx + 10, hy + 12, hx + 30, hy + 22, hx + 10, hy + 22, 0xFFF8E1);
    } else {
        uint32_t ear = sp == "panda" ? 0x212121 : dark;
        p.E(hx - 12, hy - 18, 7, 7, ear);
        p.E(hx + 12, hy - 18, 7, 7, ear);
        p.E(hx + 10, hy + 8, 12, 8, sp == "monkey" ? 0xF3C9A0 : light);
        p.E(hx + 16, hy + 4, 3, 2.4f, 0x111111);
    }
    p.Eye(hx + 6, hy - 6, 3.4f);
}

}  // namespace

void DrawPetSprite(uint16_t* buf, int w, int h, const std::string& scene_id,
                   const std::string& species_id, uint32_t color_rgb, int cx, int base_y,
                   float scale, bool facing_right, float t, float flash) {
    if (!buf) return;
    Pen p{buf, w, h, cx, base_y, scale, facing_right ? 1 : -1, flash, t};
    // soft shadow
    gfx::FillEllipse(buf, w, h, cx, base_y + 2, static_cast<int>(44 * scale), std::max(2, static_cast<int>(8 * scale)),
                     gfx::Hex565(0x000000), 90);
    if (scene_id == "aquarium") {
        Fish(p, species_id, color_rgb);
    } else if (scene_id == "zoo") {
        Beast(p, species_id, color_rgb);
    } else {
        Bird(p, species_id, scene_id == "sky", color_rgb);
    }
}

}  // namespace diyfor::screensaver::pet
