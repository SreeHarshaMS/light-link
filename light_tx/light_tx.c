/*
 * light_tx: LED light transmitter for FRDM-MCXN236.
 * Repeats a short message as numbered packets of 1 ms light slots.
 * See light_packet.h for the format.
 *
 * Based on the NXP MCUXpresso SDK led_blinky example.
 * Copyright 2019 NXP
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "board.h"
#include "app.h"
#include "light_packet.h"

#define TX_MESSAGE "sreeharsha" /* 1 to 14 ASCII characters */

static lp_tx_t s_tx;

/* One slot per 1 ms tick */
void SysTick_Handler(void)
{
    GPIO_PinWrite(BOARD_LED_GPIO, BOARD_LED_GPIO_PIN, lp_tx_next(&s_tx) ? LOGIC_LED_ON : LOGIC_LED_OFF);
}

int main(void)
{
    BOARD_InitHardware();

    if ((lp_tx_start(&s_tx, TX_MESSAGE) == 0) || (SysTick_Config(SystemCoreClock / 1000U) != 0U))
    {
        while (1)
        {
        }
    }

    while (1)
    {
        __WFI();
    }
}
