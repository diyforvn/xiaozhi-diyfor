#pragma once

#include <cstdint>
#include <string>

namespace diyfor::screensaver::pet {

// Procedural creature sprite drawn into an RGB565 canvas (ellipses / triangles only).
// (cx, base_y) is the middle of the feet / belly line; the sprite grows upwards.
// scale 1.0 ≈ 110 px tall. t = animation clock in seconds, flash = 0..1 red hit tint.
void DrawPetSprite(uint16_t* buf, int w, int h, const std::string& scene_id,
                   const std::string& species_id, uint32_t color_rgb, int cx, int base_y,
                   float scale, bool facing_right, float t, float flash = 0.0f);

}  // namespace diyfor::screensaver::pet
