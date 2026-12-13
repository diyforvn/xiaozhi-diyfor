#pragma once

namespace diyfor_board {

// Initializes optional LCD touch controller configured in Kconfig for diyfor_xz_m
// and registers it as an LVGL pointer input device. Safe to call when no touch
// hardware is attached (logs warning instead of aborting).
void InitializeLcdTouch(int width, int height, bool swap_xy, bool mirror_x, bool mirror_y);

}  // namespace diyfor_board
