#pragma once

// Default screensaver configuration values.
// You can replace this file with the one exported from
// main/diyfor/screensaver/web/screensaver_studio.html to change firmware defaults.

#define DIYFOR_SS_DEFAULT_ENABLED true
#define DIYFOR_SS_DEFAULT_LCD_SCENE "aquarium"
#define DIYFOR_SS_DEFAULT_OLED_SCENE "none"
#define DIYFOR_SS_DEFAULT_IDLE_TIMEOUT_SEC 10
#define DIYFOR_SS_DEFAULT_FPS 24
#define DIYFOR_SS_DEFAULT_SHOW_CLOCK true
#define DIYFOR_SS_DEFAULT_SHOW_HUD true
#define DIYFOR_SS_DEFAULT_TOUCH_TO_WAKE false

// Network identity (Step 2: two boards on one LAN must not share "xiaozhi.local")
#define DIYFOR_SS_DEFAULT_MDNS_HOSTNAME "xiaozhi"
#define DIYFOR_SS_DEFAULT_BOARD_NAME "XiaoZhi"

// Aquarium defaults
#define DIYFOR_SS_DEFAULT_AQ_WALLPAPER "tropical_reef"
#define DIYFOR_SS_DEFAULT_AQ_FISH_COUNT 3
#define DIYFOR_SS_DEFAULT_AQ_FISH_SPEED 100
#define DIYFOR_SS_DEFAULT_AQ_SEAWEED_COUNT 6
#define DIYFOR_SS_DEFAULT_AQ_BUBBLES true
#define DIYFOR_SS_DEFAULT_AQ_LIGHT_RAYS true
#define DIYFOR_SS_DEFAULT_AQ_SPECIES "clownfish,blue_tang,goldfish"

// Farm defaults
#define DIYFOR_SS_DEFAULT_FARM_WALLPAPER "sunny_meadow"
#define DIYFOR_SS_DEFAULT_FARM_CHICKEN_COUNT 3
#define DIYFOR_SS_DEFAULT_FARM_DUCK_COUNT 2
#define DIYFOR_SS_DEFAULT_FARM_SPEED 100
#define DIYFOR_SS_DEFAULT_FARM_SHOW_POND true
#define DIYFOR_SS_DEFAULT_FARM_WEATHER "breeze"
#define DIYFOR_SS_DEFAULT_FARM_SPECIES "chicken,rooster,chick,duck,mallard"

// Zoo defaults
#define DIYFOR_SS_DEFAULT_ZOO_WALLPAPER "safari_savanna"
#define DIYFOR_SS_DEFAULT_ZOO_SPEED 100
#define DIYFOR_SS_DEFAULT_ZOO_SHOW_TREES true
#define DIYFOR_SS_DEFAULT_ZOO_WEATHER "breeze"
#define DIYFOR_SS_DEFAULT_ZOO_SPECIES "lion,elephant,giraffe,panda"

// Sky defaults
#define DIYFOR_SS_DEFAULT_SKY_WALLPAPER "blue_sky"
#define DIYFOR_SS_DEFAULT_SKY_SPEED 100
#define DIYFOR_SS_DEFAULT_SKY_SHOW_CLOUDS true
#define DIYFOR_SS_DEFAULT_SKY_WEATHER "breeze"
#define DIYFOR_SS_DEFAULT_SKY_SPECIES "eagle,parrot,swallow,dove"
