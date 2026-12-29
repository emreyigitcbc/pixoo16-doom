#include "uart_input.h"
#include "gd32f130.h"
#include "matrix.h"

/*
 * Lightweight USART0 RX (PA10, 230400 8N1) receiver for PixooDOOM.
 * Frame format: [0xAA] [LEN_LO] [LEN_HI] [CMD] [PAYLOAD...] [0xBB]
 *   CMD 0x01 : Brightness (0..100)
 *   CMD 0x02 : Power (0/1)
 *   CMD 0x20 : DOOM input bitmask (1 byte, auto-releases after 350 ms idle)
 *   CMD 0xFE : Wireless bootloader entry ([0xA5, 0x5A, 0xDE, 0xAD])
 */

#define INPUT_TIMEOUT_MS 350U

static uint8_t  s_state = 0U;
static uint16_t s_pkt_len = 0U;
static uint16_t s_pkt_pos = 0U;
static uint8_t  s_pkt_cmd = 0U;
static uint8_t  s_buf[8];
static uint8_t  s_buttons = 0U;
static uint32_t s_last_btn_ms = 0U;

void uart_input_init(void) {
    RCU->AHBEN  |= RCU_AHBEN_PAEN;
    RCU->APB2EN |= RCU_APB2EN_USART0;
    gpio_config_af(GPIOA, 10U, 1U, 1U); /* PA10 = AF1 USART0_RX pull-up */

    USART0->CTL0 = 0U;
    USART0->CTL1 = 0U;
    USART0->CTL2 = 0U;
    USART0->BAUD = 72000000UL / 230400UL;
    USART0->CTL0 = (1UL << 2) | (1UL << 0); /* REN | UEN */
}

static void handle_cmd(uint8_t cmd, const uint8_t *data, uint16_t len, uint32_t now_ms) {
    if (cmd == 0x20U && len >= 1U) {
        s_buttons = data[0];
        s_last_btn_ms = now_ms;
    } else if (cmd == 0x01U && len >= 1U) {
        matrix_set_brightness(data[0]);
    } else if (cmd == 0x02U && len >= 1U) {
        matrix_set_power(data[0]);
    } else if (cmd == 0xFEU && len >= 4U &&
               data[0] == 0xA5U && data[1] == 0x5AU &&
               data[2] == 0xDEU && data[3] == 0xADU) {
        *((volatile uint32_t *)0x20000FF8UL) = 0xB00710ADUL;
        __asm__ volatile ("dsb");
        SCB->AIRCR = 0x05FA0004UL;
        __asm__ volatile ("dsb");
        while (1) {}
    }
}

void uart_input_poll(uint32_t now_ms) {
    while (USART0->STAT & (1UL << 5)) { /* RBNE */
        if (USART0->STAT & (1UL << 3)) {
            USART0->INTC = (1UL << 3); /* Clear ORE */
        }
        uint8_t b = (uint8_t)(USART0->RDATA & 0xFFU);
        switch (s_state) {
        case 0U: if (b == 0xAAU) s_state = 1U; break;
        case 1U: s_pkt_len = b; s_state = 2U; break;
        case 2U: s_pkt_len |= (uint16_t)b << 8; s_pkt_pos = 0U; s_state = 3U; break;
        case 3U:
            s_pkt_cmd = b;
            if (s_pkt_len > sizeof(s_buf)) s_state = 0U;
            else if (s_pkt_len == 0U) s_state = 5U;
            else s_state = 4U;
            break;
        case 4U:
            s_buf[s_pkt_pos++] = b;
            if (s_pkt_pos >= s_pkt_len) s_state = 5U;
            break;
        case 5U:
            s_state = 0U;
            if (b == 0xBBU) {
                handle_cmd(s_pkt_cmd, s_buf, s_pkt_len, now_ms);
            }
            break;
        default:
            s_state = 0U;
            break;
        }
    }
}

uint8_t uart_input_buttons(uint32_t now_ms) {
    if (s_buttons != 0U && (now_ms - s_last_btn_ms) > INPUT_TIMEOUT_MS) {
        s_buttons = 0U;
    }
    return s_buttons;
}
