/*
 * PixooDOOM - Bare-metal 16x16 Fixed-Point Raycasting DOOM Engine
 * Target: GigaDevice GD32F130F4P6TR (ARM Cortex-M3 @ 72 MHz, 12 KB app Flash, 4 KB SRAM)
 *
 * Features:
 *   - Q8.8 fixed-point DDA raycaster (zero floating-point, zero libm)
 *   - E1M1 Hangar-inspired 16x16 map with 4 wall materials + distance fog
 *   - Depth-buffered animated Imp / Demon enemies with hit flash & respawn
 *   - First-person shotgun viewmodel with walk bob & muzzle flash
 *   - Autonomous attract/demo AI (switches to manual on first BLE key press)
 */

#include "doom.h"
#include "matrix.h"

/* 64-entry sine table in Q8 (sin(i * 2*pi / 64) * 256) */
static const int16_t k_sin64[64] = {
       0,   25,   50,   74,   98,  121,  142,  162,
     181,  198,  213,  226,  237,  245,  251,  255,
     256,  255,  251,  245,  237,  226,  213,  198,
     181,  162,  142,  121,   98,   74,   50,   25,
       0,  -25,  -50,  -74,  -98, -121, -142, -162,
    -181, -198, -213, -226, -237, -245, -251, -255,
    -256, -255, -251, -245, -237, -226, -213, -198,
    -181, -162, -142, -121,  -98,  -74,  -50,  -25
};

static inline int16_t fp_sin(uint8_t a) { return k_sin64[a & 63U]; }
static inline int16_t fp_cos(uint8_t a) { return k_sin64[(a + 16U) & 63U]; }

/* 16x16 E1M1 Hangar-inspired map:
 *   0 = empty, 1 = grey tech wall, 2 = brown brick, 3 = moss/olive stone, 4 = red exit/lava trim
 */
static const uint8_t k_map[16][16] = {
    { 2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2 },
    { 2,0,0,0,0,0,0,1,0,0,0,0,0,0,4,2 },
    { 2,0,0,0,0,0,0,1,0,0,3,3,0,0,4,2 },
    { 2,0,0,1,0,0,0,0,0,0,0,0,0,0,0,2 },
    { 2,0,0,1,0,0,0,0,0,0,0,0,0,0,0,2 },
    { 2,0,0,0,0,0,0,0,0,3,0,0,3,0,0,2 },
    { 2,1,0,0,0,2,0,0,0,0,0,0,0,0,0,2 },
    { 2,1,0,0,0,0,0,0,0,0,0,0,0,0,0,2 },
    { 2,0,0,0,0,0,0,3,0,0,0,0,0,2,0,2 },
    { 2,0,0,2,0,0,0,3,0,0,2,0,0,2,0,2 },
    { 2,0,0,2,0,0,0,0,0,0,2,0,0,0,0,2 },
    { 2,0,0,0,0,0,0,0,0,0,0,0,0,0,0,2 },
    { 2,0,0,0,3,3,0,0,0,0,0,0,1,1,0,2 },
    { 2,0,0,0,0,0,0,0,0,0,0,0,0,0,0,2 },
    { 2,4,0,0,0,0,0,0,1,0,0,0,0,0,4,2 },
    { 2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2 },
};

typedef struct {
    int16_t x;       /* Q8.8 position */
    int16_t y;
    uint8_t hp;      /* 0 = dead / respawning */
    uint8_t hit_fx;  /* white flash frames */
    uint8_t respawn; /* frames until respawn */
    int8_t  dir_x;
    int8_t  dir_y;
} Enemy;

#define NUM_ENEMIES 4

static int16_t  s_px, s_py;      /* Player Q8.8 */
static uint8_t  s_pa;            /* Player angle 0..63 */
static uint8_t  s_muzzle;        /* Muzzle flash frames */
static uint8_t  s_cooldown;      /* Fire cooldown */
static uint8_t  s_hurt_fx;       /* Red screen flash */
static uint8_t  s_kill_fx;       /* Green screen flash */
static uint8_t  s_bob_tick;      /* Weapon walk bob */
static uint8_t  s_demo_mode;     /* 1 = attract AI, 0 = manual */
static uint16_t s_demo_timer;
static uint8_t  s_demo_turn;
static uint8_t  s_zbuf[16];      /* Column depth buffer (distance in 1/16 tile units) */
static Enemy    s_enemies[NUM_ENEMIES];

static uint8_t map_at(int16_t qx, int16_t qy) {
    int ix = qx >> 8;
    int iy = qy >> 8;
    if (ix < 0 || ix >= 16 || iy < 0 || iy >= 16) {
        return 2U;
    }
    return k_map[iy][ix];
}

static void reset_enemies(void) {
    s_enemies[0] = (Enemy){ (6 << 8) + 128, (3 << 8) + 128, 2U, 0U, 0U,  1,  0 };
    s_enemies[1] = (Enemy){ (11 << 8) + 128, (4 << 8) + 128, 2U, 0U, 0U,  0,  1 };
    s_enemies[2] = (Enemy){ (4 << 8) + 128, (11 << 8) + 128, 2U, 0U, 0U,  1, -1 };
    s_enemies[3] = (Enemy){ (12 << 8) + 128, (10 << 8) + 128, 2U, 0U, 0U, -1,  0 };
}

void doom_init(void) {
    s_px = (2 << 8) + 128;
    s_py = (2 << 8) + 128;
    s_pa = 4U;
    s_muzzle = 0U;
    s_cooldown = 0U;
    s_hurt_fx = 0U;
    s_kill_fx = 0U;
    s_bob_tick = 0U;
    s_demo_mode = 1U;
    s_demo_timer = 0U;
    s_demo_turn = 1U;
    reset_enemies();
}

static void try_move(int16_t dx, int16_t dy) {
    int16_t nx = (int16_t)(s_px + dx);
    int16_t ny = (int16_t)(s_py + dy);
    int16_t pad_x = (dx > 0) ? 72 : -72;
    int16_t pad_y = (dy > 0) ? 72 : -72;

    if (map_at((int16_t)(nx + pad_x), s_py) == 0U) {
        s_px = nx;
    }
    if (map_at(s_px, (int16_t)(ny + pad_y)) == 0U) {
        s_py = ny;
    }
}

static void fire_shotgun(void) {
    if (s_cooldown > 0U) {
        return;
    }
    s_muzzle = 3U;
    s_cooldown = 7U;

    int16_t fx = fp_cos(s_pa);
    int16_t fy = fp_sin(s_pa);

    /* Hitscan cone check against alive enemies */
    for (uint8_t i = 0U; i < NUM_ENEMIES; i++) {
        Enemy *e = &s_enemies[i];
        if (e->hp == 0U) continue;
        int32_t dx = (int32_t)e->x - (int32_t)s_px;
        int32_t dy = (int32_t)e->y - (int32_t)s_py;
        int32_t fwd = (dx * fx + dy * fy) >> 8;
        int32_t side = (dx * (-fy) + dy * fx) >> 8;
        if (fwd > 64 && fwd < 1600) {
            int32_t abs_side = (side < 0) ? -side : side;
            if (abs_side < (fwd >> 2) + 80) {
                e->hit_fx = 3U;
                e->hp--;
                if (e->hp == 0U) {
                    e->respawn = 90U;
                    s_kill_fx = 3U;
                }
            }
        }
    }
}

static uint8_t compute_demo_input(void) {
    s_demo_timer++;
    uint8_t btn = 0U;

    /* Probe wall ~1.1 tiles ahead */
    int16_t px = (int16_t)(s_px + ((fp_cos(s_pa) * 280) >> 8));
    int16_t py = (int16_t)(s_py + ((fp_sin(s_pa) * 280) >> 8));
    if (map_at(px, py) != 0U) {
        btn |= s_demo_turn ? DOOM_BTN_RIGHT : DOOM_BTN_LEFT;
    } else {
        btn |= DOOM_BTN_FWD;
        if ((s_demo_timer & 0x3FU) == 0U) {
            s_demo_turn ^= 1U;
        }
        if ((s_demo_timer & 0x1FU) < 6U) {
            btn |= s_demo_turn ? DOOM_BTN_LEFT : DOOM_BTN_RIGHT;
        }
    }

    /* Auto-fire when an enemy is roughly ahead */
    int16_t fx = fp_cos(s_pa);
    int16_t fy = fp_sin(s_pa);
    for (uint8_t i = 0U; i < NUM_ENEMIES; i++) {
        Enemy *e = &s_enemies[i];
        if (e->hp == 0U) continue;
        int32_t dx = (int32_t)e->x - (int32_t)s_px;
        int32_t dy = (int32_t)e->y - (int32_t)s_py;
        int32_t fwd = (dx * fx + dy * fy) >> 8;
        int32_t side = (dx * (-fy) + dy * fx) >> 8;
        if (fwd > 128 && fwd < 1200 && side > -180 && side < 180) {
            btn |= DOOM_BTN_FIRE;
            break;
        }
    }
    return btn;
}

void doom_step(uint8_t buttons) {
    static uint8_t s_prev_btn = 0U;
    uint8_t pressed = (uint8_t)(buttons & ~s_prev_btn);
    s_prev_btn = buttons;

    if (pressed & DOOM_BTN_RESET) {
        doom_init();
        return;
    }
    if (pressed & DOOM_BTN_DEMO) {
        s_demo_mode ^= 1U;
    } else if (buttons & (DOOM_BTN_FWD | DOOM_BTN_BACK | DOOM_BTN_LEFT | DOOM_BTN_RIGHT | DOOM_BTN_FIRE)) {
        s_demo_mode = 0U;
    }

    uint8_t act = s_demo_mode ? compute_demo_input() : buttons;

    if (act & DOOM_BTN_LEFT)  s_pa = (uint8_t)((s_pa - 2U) & 63U);
    if (act & DOOM_BTN_RIGHT) s_pa = (uint8_t)((s_pa + 2U) & 63U);

    int16_t step_x = (int16_t)(fp_cos(s_pa) >> 3); /* ~0.125 tile/frame */
    int16_t step_y = (int16_t)(fp_sin(s_pa) >> 3);
    if (act & DOOM_BTN_FWD) {
        try_move(step_x, step_y);
        s_bob_tick++;
    }
    if (act & DOOM_BTN_BACK) {
        try_move((int16_t)-step_x, (int16_t)-step_y);
        s_bob_tick++;
    }
    if (act & DOOM_BTN_FIRE) {
        fire_shotgun();
    }

    if (s_muzzle > 0U)   s_muzzle--;
    if (s_cooldown > 0U) s_cooldown--;
    if (s_hurt_fx > 0U)  s_hurt_fx--;
    if (s_kill_fx > 0U)  s_kill_fx--;

    /* Update enemies (patrol + occasional attack flash) */
    for (uint8_t i = 0U; i < NUM_ENEMIES; i++) {
        Enemy *e = &s_enemies[i];
        if (e->hit_fx > 0U) e->hit_fx--;
        if (e->hp == 0U) {
            if (e->respawn > 0U) {
                e->respawn--;
            } else {
                e->hp = 2U;
            }
            continue;
        }
        int16_t nx = (int16_t)(e->x + (e->dir_x * 6));
        int16_t ny = (int16_t)(e->y + (e->dir_y * 6));
        if (map_at(nx, ny) == 0U) {
            e->x = nx;
            e->y = ny;
        } else {
            e->dir_x = (int8_t)-e->dir_x;
            e->dir_y = (int8_t)-e->dir_y;
        }
        /* Subtle red damage pulse if player walks straight into enemy */
        int32_t dx = (int32_t)e->x - (int32_t)s_px;
        int32_t dy = (int32_t)e->y - (int32_t)s_py;
        if (dx > -160 && dx < 160 && dy > -160 && dy < 160 && s_hurt_fx == 0U) {
            s_hurt_fx = 4U;
        }
    }
}

static void wall_color(uint8_t tile, uint8_t side, uint8_t dist_step, uint8_t *r, uint8_t *g, uint8_t *b) {
    uint8_t br = 0U, bg = 0U, bb = 0U;
    switch (tile) {
    case 1U: br = 120U; bg = 130U; bb = 148U; break; /* Tech grey-blue */
    case 2U: br = 165U; bg = 98U;  bb = 54U;  break; /* Classic brown brick */
    case 3U: br = 90U;  bg = 140U; bb = 72U;  break; /* Mossy green stone */
    default: br = 220U; bg = 42U;  bb = 24U;  break; /* Red hell / exit trim */
    }
    if (side) {
        br = (uint8_t)((br * 3U) >> 2);
        bg = (uint8_t)((bg * 3U) >> 2);
        bb = (uint8_t)((bb * 3U) >> 2);
    }
    /* Distance attenuation (fog) */
    uint16_t shade = (dist_step >= 120U) ? 28U : (uint16_t)(255U - dist_step * 2U);
    if (s_muzzle > 0U && shade < 230U) {
        shade = (uint16_t)(shade + 35U);
        if (shade > 255U) shade = 255U;
    }
    *r = (uint8_t)((br * shade) >> 8);
    *g = (uint8_t)((bg * shade) >> 8);
    *b = (uint8_t)((bb * shade) >> 8);
}

void doom_render(void) {
    int16_t dir_x = fp_cos(s_pa);
    int16_t dir_y = fp_sin(s_pa);
    /* Camera plane (~66 deg FOV: 0.66 * perp) */
    int16_t plane_x = (int16_t)((-dir_y * 170) >> 8);
    int16_t plane_y = (int16_t)(( dir_x * 170) >> 8);

    /* 1. Raycast all 16 vertical columns */
    for (uint8_t x = 0U; x < 16U; x++) {
        /* cam_x in Q8: -256 .. +256 */
        int16_t cam_x = (int16_t)(((int16_t)x * 2 - 15) * 16);
        int16_t rx = (int16_t)(dir_x + ((plane_x * cam_x) >> 8));
        int16_t ry = (int16_t)(dir_y + ((plane_y * cam_x) >> 8));

        int16_t cx = s_px;
        int16_t cy = s_py;
        int16_t sx = (int16_t)(rx >> 3); /* ~1/8 tile per step */
        int16_t sy = (int16_t)(ry >> 3);

        uint8_t tile = 2U;
        uint8_t step = 1U;
        for (; step < 96U; step++) {
            cx = (int16_t)(cx + sx);
            cy = (int16_t)(cy + sy);
            tile = map_at(cx, cy);
            if (tile != 0U) {
                break;
            }
        }
        /* Store depth in Z-buffer */
        s_zbuf[x] = step;

        /* Rough side shading from fractional hit coordinate */
        uint8_t fx = (uint8_t)(cx & 0xFF);
        uint8_t fy = (uint8_t)(cy & 0xFF);
        uint8_t side = ((fx < 32U || fx > 224U) && (fy >= 32U && fy <= 224U)) ? 1U : 0U;

        /* Projected column height (0..16) */
        int h = (step > 0U) ? (192 / (int)step) : 16;
        if (h > 16) h = 16;
        if (h < 2)  h = 2;
        int top = 8 - (h >> 1);
        int bot = top + h;

        uint8_t wr, wg, wb;
        wall_color(tile, side, step, &wr, &wg, &wb);

        for (uint8_t y = 0U; y < 16U; y++) {
            if ((int)y < top) {
                /* Ceiling: deep dark blue-grey */
                matrix_set_pixel(x, y, 10U, 10U, 24U);
            } else if ((int)y >= bot) {
                /* Floor: warm dark brown with slight distance gradient */
                uint8_t fy_s = (uint8_t)((y - 8U) * 10U);
                matrix_set_pixel(x, y, (uint8_t)(18U + fy_s), (uint8_t)(10U + (fy_s >> 1)), 6U);
            } else {
                matrix_set_pixel(x, y, wr, wg, wb);
            }
        }
    }

    /* 2. Draw alive Imp/Demon sprites with Z-buffer occlusion */
    int32_t det = (int32_t)plane_x * dir_y - (int32_t)dir_x * plane_y;
    if (det != 0) {
        for (uint8_t i = 0U; i < NUM_ENEMIES; i++) {
            const Enemy *e = &s_enemies[i];
            if (e->hp == 0U) continue;
            int32_t sx = (int32_t)e->x - (int32_t)s_px;
            int32_t sy = (int32_t)e->y - (int32_t)s_py;

            int32_t tx = ((int32_t)dir_y * sx - (int32_t)dir_x * sy) * 256 / det;
            int32_t ty = ((int32_t)(-plane_y) * sx + (int32_t)plane_x * sy) * 256 / det;
            if (ty <= 96 || ty > 2400) continue;

            int screen_x = 8 + (int)((tx * 8) / ty);
            int spr_h = 2048 / (int)ty;
            if (spr_h < 2) spr_h = 2;
            if (spr_h > 10) spr_h = 10;
            uint8_t spr_step = (uint8_t)(ty >> 5);

            int y0 = 8 - (spr_h >> 1);
            int y1 = y0 + spr_h;
            int x0 = screen_x - (spr_h >> 2);
            int x1 = screen_x + (spr_h >> 2) + 1;

            for (int px = x0; px < x1; px++) {
                if (px < 0 || px >= 16) continue;
                if (spr_step >= s_zbuf[px]) continue;
                for (int py = y0; py < y1; py++) {
                    if (py < 0 || py >= 16) continue;
                    if (e->hit_fx > 0U) {
                        matrix_set_pixel((uint8_t)px, (uint8_t)py, 255U, 255U, 255U);
                    } else if (py == y0 + 1 && px == screen_x) {
                        /* Glowing yellow demon eyes */
                        matrix_set_pixel((uint8_t)px, (uint8_t)py, 255U, 220U, 0U);
                    } else {
                        /* Crimson Imp body */
                        matrix_set_pixel((uint8_t)px, (uint8_t)py, 210U, 30U, 20U);
                    }
                }
            }
        }
    }

    /* 3. Bottom-center Shotgun viewmodel + muzzle flash */
    uint8_t bob = (uint8_t)((s_bob_tick >> 2) & 1U);
    uint8_t gx = (uint8_t)(7U + bob);
    if (s_muzzle > 0U) {
        matrix_set_pixel(gx,     11U, 255U, 240U, 120U);
        matrix_set_pixel((uint8_t)(gx + 1U), 11U, 255U, 200U, 60U);
        matrix_set_pixel(gx,     12U, 255U, 120U, 10U);
        matrix_set_pixel((uint8_t)(gx + 1U), 12U, 255U, 120U, 10U);
    }
    matrix_set_pixel(gx,                 13U, 95U, 95U, 105U);
    matrix_set_pixel((uint8_t)(gx + 1U), 13U, 95U, 95U, 105U);
    matrix_set_pixel(gx,                 14U, 140U, 140U, 150U);
    matrix_set_pixel((uint8_t)(gx + 1U), 14U, 140U, 140U, 150U);
    matrix_set_pixel(gx,                 15U, 110U, 72U, 38U);
    matrix_set_pixel((uint8_t)(gx + 1U), 15U, 110U, 72U, 38U);

    /* 4. Screen tint on hurt (red) or kill (green) */
    if (s_hurt_fx > 0U || s_kill_fx > 0U) {
        for (uint16_t i = 0U; i < MATRIX_PIXELS; i++) {
            if (s_hurt_fx > 0U) {
                uint16_t rr = (uint16_t)g_framebuffer[i][0] + 90U;
                g_framebuffer[i][0] = (rr > 255U) ? 255U : (uint8_t)rr;
            } else {
                uint16_t gg = (uint16_t)g_framebuffer[i][1] + 60U;
                g_framebuffer[i][1] = (gg > 255U) ? 255U : (uint8_t)gg;
            }
        }
    }

    matrix_push_frame();
}
