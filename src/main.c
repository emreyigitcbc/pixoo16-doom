#include "gd32f130.h"
#include "matrix.h"
#include "uart_input.h"
#include "doom.h"

static volatile uint32_t g_ms = 0U;
static volatile uint8_t  g_frame_tick = 0U;

void SysTick_Handler(void) {
    g_ms += 10U;
    if ((g_ms % 60U) == 0U) {
        g_frame_tick = 1U; /* ~16.6 FPS crisp DOOM feel */
    }
}

static void systick_init_10ms(void) {
    SysTick->LOAD = (72000000UL / 100UL) - 1UL;
    SysTick->VAL  = 0UL;
    SysTick->CTRL = 7UL;
}

static void fwdgt_init_1s(void) {
    FWDGT->CTL = FWDGT_KEY_UNLOCK;
    while (FWDGT->STAT & 1UL) {}
    FWDGT->PSC = 4U;
    while (FWDGT->STAT & 2UL) {}
    FWDGT->RLD = 625U;
    FWDGT->CTL = FWDGT_KEY_RELOAD;
    FWDGT->CTL = FWDGT_KEY_ENABLE;
}

int main(void) {
    systick_init_10ms();
    matrix_init();
    uart_input_init();
    doom_init();
    fwdgt_init_1s();

    while (1) {
        fwdgt_reload();
        uart_input_poll(g_ms);

        if (g_frame_tick) {
            g_frame_tick = 0U;
            doom_step(uart_input_buttons(g_ms));
            doom_render();
        }
    }
}
