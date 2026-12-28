/*
 * Light link packet format, shared by light_tx (C) and light_rx (C++).
 * Keep the copies in both projects identical.
 *
 * Packet = 38 slots of 1 ms: sync 111000, then 16 Manchester-coded bits:
 *   4-bit index | 7-bit value | 5-bit CRC
 * Index 0-13: value is that character. Index 14: value is the message length.
 * Index 15: value is the message check.
 * The CRC catches every 1- and 2-bit error in a packet.
 */
#ifndef LIGHT_PACKET_H
#define LIGHT_PACKET_H

#include <stdint.h>

#define LP_MAX_CHARS  14
#define LP_LENGTH_INDEX 14
#define LP_CHECK_INDEX  15
#define LP_SYNC_SLOTS 6
#define LP_SLOTS      38
#define LP_MAX_SLOTS  ((LP_MAX_CHARS + 2) * LP_SLOTS)

/* CRC-5, x^5 + x^2 + 1, over the 11 index and value bits */
static inline uint8_t lp_crc5(uint16_t bits11)
{
    uint8_t crc = 0x1FU;
    for (int b = 10; b >= 0; b--)
    {
        uint8_t fb = (uint8_t)(((bits11 >> b) ^ (crc >> 4)) & 1U);
        crc = (uint8_t)((crc << 1) & 0x1FU);
        if (fb) { crc ^= 0x05U; }
    }
    return crc;
}

/* CRC-7, x^7 + x^3 + 1, over the length and all characters */
static inline uint8_t lp_message_check(const char *text, int length)
{
    uint8_t crc = 0x7FU;
    for (int i = -1; i < length; i++)
    {
        uint8_t v = (uint8_t)((i < 0) ? length : text[i]);
        for (int b = 6; b >= 0; b--)
        {
            uint8_t fb = (uint8_t)(((v >> b) ^ (crc >> 6)) & 1U);
            crc = (uint8_t)((crc << 1) & 0x7FU);
            if (fb) { crc ^= 0x09U; }
        }
    }
    return crc;
}

static inline void lp_build_packet(uint8_t index, uint8_t value, uint8_t *slots)
{
    uint16_t head = (uint16_t)(((index & 0x0FU) << 7) | (value & 0x7FU));
    uint16_t bits = (uint16_t)((head << 5) | lp_crc5(head));
    int n = 0;
    for (int i = 0; i < LP_SYNC_SLOTS; i++) { slots[n++] = (i < 3) ? 1U : 0U; }
    for (int b = 15; b >= 0; b--)
    {
        uint8_t bit = (uint8_t)((bits >> b) & 1U);
        slots[n++] = bit;
        slots[n++] = bit ^ 1U;
    }
}

/* Fills slots with the whole message. Returns the slot count, 0 if invalid. */
static inline int lp_build_message(const char *text, uint8_t *slots)
{
    int length = 0;
    while (text[length] != '\0')
    {
        if (length >= LP_MAX_CHARS || (uint8_t)text[length] > 0x7FU) { return 0; }
        length++;
    }
    if (length == 0) { return 0; }
    for (int i = 0; i < length; i++) { lp_build_packet((uint8_t)i, (uint8_t)text[i], &slots[i * LP_SLOTS]); }
    lp_build_packet(LP_LENGTH_INDEX, (uint8_t)length, &slots[length * LP_SLOTS]);
    lp_build_packet(LP_CHECK_INDEX, lp_message_check(text, length), &slots[(length + 1) * LP_SLOTS]);
    return (length + 2) * LP_SLOTS;
}

/*
 * Transmitter state. Between repeats it sends a gap of 0-37 plain flicker
 * slots whose length keeps changing, so the repeat rate cannot lock to the
 * camera's frame rate and hide the same packets every time.
 */
typedef struct
{
    uint8_t slots[LP_MAX_SLOTS];
    int count;
    int pos;
    int gap;
} lp_tx_t;

static inline int lp_tx_start(lp_tx_t *tx, const char *text)
{
    tx->count = lp_build_message(text, tx->slots);
    tx->pos = 0;
    tx->gap = 0;
    return tx->count;
}

/* Returns the LED state (1 = on) for the next slot */
static inline uint8_t lp_tx_next(lp_tx_t *tx)
{
    int p = tx->pos++;
    if (p < tx->count) { return tx->slots[p]; }
    p -= tx->count;
    if (p < tx->gap) { return (uint8_t)((p & 1) ^ 1); }
    tx->gap = (tx->gap + 13) % LP_SLOTS;
    tx->pos = 1;
    return tx->slots[0];
}

#endif
