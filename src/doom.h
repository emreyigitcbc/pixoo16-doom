#ifndef DOOM_H
#define DOOM_H

#include <stdint.h>

/* Input bitmask (matches BLE CMD 0x20 payload byte) */
#define DOOM_BTN_FWD    (1U << 0)
#define DOOM_BTN_BACK   (1U << 1)
#define DOOM_BTN_LEFT   (1U << 2)
#define DOOM_BTN_RIGHT  (1U << 3)
#define DOOM_BTN_FIRE   (1U << 4)
#define DOOM_BTN_DEMO   (1U << 5)
#define DOOM_BTN_RESET  (1U << 6)

void doom_init(void);
void doom_step(uint8_t buttons);
void doom_render(void);

#endif /* DOOM_H */
