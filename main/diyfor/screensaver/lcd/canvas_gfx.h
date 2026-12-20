#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace diyfor::screensaver::gfx {

constexpr uint16_t Rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t Hex565(uint32_t rgb) {
    return Rgb565(static_cast<uint8_t>((rgb >> 16) & 0xFF),
                  static_cast<uint8_t>((rgb >> 8) & 0xFF),
                  static_cast<uint8_t>(rgb & 0xFF));
}

inline uint16_t Lerp565(uint16_t c0, uint16_t c1, uint8_t t) {
    if (t == 0) return c0;
    if (t == 255) return c1;
    int r0 = (c0 >> 11) & 0x1F;
    int g0 = (c0 >> 5) & 0x3F;
    int b0 = c0 & 0x1F;
    int r1 = (c1 >> 11) & 0x1F;
    int g1 = (c1 >> 5) & 0x3F;
    int b1 = c1 & 0x1F;
    int r = r0 + (((r1 - r0) * t) >> 8);
    int g = g0 + (((g1 - g0) * t) >> 8);
    int b = b0 + (((b1 - b0) * t) >> 8);
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

inline void PutPixel(uint16_t* buf, int w, int h, int x, int y, uint16_t color) {
    if (x >= 0 && x < w && y >= 0 && y < h) {
        buf[y * w + x] = color;
    }
}

inline void BlendPixel(uint16_t* buf, int w, int h, int x, int y, uint16_t color, uint8_t alpha) {
    if (x < 0 || x >= w || y < 0 || y >= h || alpha == 0) return;
    if (alpha >= 250) {
        buf[y * w + x] = color;
        return;
    }
    uint16_t& dst = buf[y * w + x];
    dst = Lerp565(dst, color, alpha);
}

inline void FillRect(uint16_t* buf, int w, int h, int x0, int y0, int rw, int rh, uint16_t color) {
    int x1 = std::min(w, x0 + rw);
    int y1 = std::min(h, y0 + rh);
    x0 = std::max(0, x0);
    y0 = std::max(0, y0);
    if (x0 >= x1 || y0 >= y1) return;
    for (int y = y0; y < y1; ++y) {
        uint16_t* row = buf + y * w;
        std::fill(row + x0, row + x1, color);
    }
}

inline void FillRectAlpha(uint16_t* buf, int w, int h, int x0, int y0, int rw, int rh,
                          uint16_t color, uint8_t alpha) {
    int x1 = std::min(w, x0 + rw);
    int y1 = std::min(h, y0 + rh);
    x0 = std::max(0, x0);
    y0 = std::max(0, y0);
    if (x0 >= x1 || y0 >= y1 || alpha == 0) return;
    for (int y = y0; y < y1; ++y) {
        uint16_t* row = buf + y * w;
        for (int x = x0; x < x1; ++x) {
            row[x] = Lerp565(row[x], color, alpha);
        }
    }
}

inline void FillGradientV(uint16_t* buf, int w, int h, int y0, int y1, uint16_t top, uint16_t bot) {
    int ys = std::max(0, y0);
    int ye = std::min(h, y1);
    int span = std::max(1, y1 - y0 - 1);
    for (int y = ys; y < ye; ++y) {
        uint8_t t = static_cast<uint8_t>(std::clamp((y - y0) * 255 / span, 0, 255));
        uint16_t c = Lerp565(top, bot, t);
        uint16_t* row = buf + y * w;
        std::fill(row, row + w, c);
    }
}

inline void FillCircle(uint16_t* buf, int w, int h, int cx, int cy, int r, uint16_t color,
                       uint8_t alpha = 255) {
    if (r <= 0) {
        BlendPixel(buf, w, h, cx, cy, color, alpha);
        return;
    }
    int r2 = r * r;
    int y0 = std::max(0, cy - r);
    int y1 = std::min(h - 1, cy + r);
    for (int y = y0; y <= y1; ++y) {
        int dy = y - cy;
        int dx_max = static_cast<int>(std::sqrt(static_cast<float>(r2 - dy * dy)));
        int x0 = std::max(0, cx - dx_max);
        int x1 = std::min(w - 1, cx + dx_max);
        if (x0 > x1) continue;  // ellipse row lies completely outside the buffer horizontally
        uint16_t* row = buf + y * w;
        if (alpha >= 250) {
            std::fill(row + x0, row + x1 + 1, color);
        } else {
            for (int x = x0; x <= x1; ++x) {
                row[x] = Lerp565(row[x], color, alpha);
            }
        }
    }
}

inline void DrawCircle(uint16_t* buf, int w, int h, int cx, int cy, int r, uint16_t color,
                       uint8_t alpha = 255) {
    if (r <= 0) {
        BlendPixel(buf, w, h, cx, cy, color, alpha);
        return;
    }
    int x = r;
    int y = 0;
    int err = 1 - x;
    while (x >= y) {
        BlendPixel(buf, w, h, cx + x, cy + y, color, alpha);
        BlendPixel(buf, w, h, cx + y, cy + x, color, alpha);
        BlendPixel(buf, w, h, cx - y, cy + x, color, alpha);
        BlendPixel(buf, w, h, cx - x, cy + y, color, alpha);
        BlendPixel(buf, w, h, cx - x, cy - y, color, alpha);
        BlendPixel(buf, w, h, cx - y, cy - x, color, alpha);
        BlendPixel(buf, w, h, cx + y, cy - x, color, alpha);
        BlendPixel(buf, w, h, cx + x, cy - y, color, alpha);
        ++y;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            --x;
            err += 2 * (y - x) + 1;
        }
    }
}

inline void FillEllipse(uint16_t* buf, int w, int h, int cx, int cy, int rx, int ry, uint16_t color,
                        uint8_t alpha = 255) {
    if (rx <= 0 || ry <= 0) return;
    int y0 = std::max(0, cy - ry);
    int y1 = std::min(h - 1, cy + ry);
    float rx2 = static_cast<float>(rx * rx);
    float ry2 = static_cast<float>(ry * ry);
    for (int y = y0; y <= y1; ++y) {
        float dy = static_cast<float>(y - cy);
        float inside = 1.0f - (dy * dy) / ry2;
        if (inside < 0.0f) continue;
        int dx_max = static_cast<int>(std::sqrt(rx2 * inside));
        int x0 = std::max(0, cx - dx_max);
        int x1 = std::min(w - 1, cx + dx_max);
        if (x0 > x1) continue;  // row lies completely outside the buffer horizontally
        uint16_t* row = buf + y * w;
        if (alpha >= 250) {
            std::fill(row + x0, row + x1 + 1, color);
        } else {
            for (int x = x0; x <= x1; ++x) {
                row[x] = Lerp565(row[x], color, alpha);
            }
        }
    }
}

inline void FillTriangle(uint16_t* buf, int w, int h, int x0, int y0, int x1, int y1, int x2,
                         int y2, uint16_t color, uint8_t alpha = 255) {
    if (y0 > y1) {
        std::swap(x0, x1);
        std::swap(y0, y1);
    }
    if (y0 > y2) {
        std::swap(x0, x2);
        std::swap(y0, y2);
    }
    if (y1 > y2) {
        std::swap(x1, x2);
        std::swap(y1, y2);
    }
    if (y2 == y0) return;

    auto draw_span = [&](int y, int xa, int xb) {
        if (y < 0 || y >= h) return;
        if (xa > xb) std::swap(xa, xb);
        xa = std::max(0, xa);
        xb = std::min(w - 1, xb);
        if (xa > xb) return;
        uint16_t* row = buf + y * w;
        if (alpha >= 250) {
            std::fill(row + xa, row + xb + 1, color);
        } else {
            for (int x = xa; x <= xb; ++x) {
                row[x] = Lerp565(row[x], color, alpha);
            }
        }
    };

    int total_h = y2 - y0;
    for (int y = std::max(0, y0); y <= std::min(h - 1, y2); ++y) {
        bool second_half = (y > y1) || (y1 == y0);
        int seg_h = second_half ? (y2 - y1) : (y1 - y0);
        if (seg_h <= 0) seg_h = 1;
        int xa = x0 + (x2 - x0) * (y - y0) / total_h;
        int xb = second_half ? (x1 + (x2 - x1) * (y - y1) / seg_h)
                             : (x0 + (x1 - x0) * (y - y0) / seg_h);
        draw_span(y, xa, xb);
    }
}

inline void DrawLine(uint16_t* buf, int w, int h, int x0, int y0, int x1, int y1, uint16_t color,
                     int thickness = 1, uint8_t alpha = 255) {
    int dx = std::abs(x1 - x0);
    int sx = x0 < x1 ? 1 : -1;
    int dy = -std::abs(y1 - y0);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    int r = std::max(0, (thickness - 1) / 2);

    while (true) {
        if (r == 0) {
            BlendPixel(buf, w, h, x0, y0, color, alpha);
        } else {
            FillCircle(buf, w, h, x0, y0, r, color, alpha);
        }
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

}  // namespace diyfor::screensaver::gfx
