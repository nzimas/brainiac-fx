/* The BRAINS board: pins, clocks, screen, lights. Taken from BRAINIAC (firmware/brains/main.c); see docs/wiring.md
 * SPDX-License-Identifier: MIT */
#pragma once
#include <stdint.h>
#ifdef SIM_HOST
extern volatile uint32_t *reg(uint32_t a);
void sim_set(uint32_t a, uint32_t v);
#define WR(a, v) sim_set(a, v)
#define RD(a) (*reg(a))
static void pause_(uint32_t n) { (void)n; }
#else
#define WR(a, v) (*(volatile uint32_t *)(a) = (v))
#define RD(a) (*(volatile uint32_t *)(a))
static void pause_(uint32_t n) { while (n--) __asm__ volatile("nop"); }
#endif
#define GPIOB 0x58020400u
#define GPIOD 0x58020C00u
#define BSRR 0x18u
#define HI(p, n) WR((p) + BSRR, 1u << (n))
#define LO(p, n) WR((p) + BSRR, 1u << ((n) + 16))

static void pin(uint32_t port, uint32_t n, uint32_t out)
{
    WR(port + 0x04, RD(port + 0x04) & ~(1u << n));                                        /* push-pull */
    WR(port + 0x0C, (RD(port + 0x0C) & ~(3u << (2 * n))) | ((out ? 0u : 1u) << (2 * n))); /* pull-up on inputs */
    WR(port + 0x00, (RD(port + 0x00) & ~(3u << (2 * n))) | (out << (2 * n)));             /* direction */
}

static void send(uint32_t data, uint8_t b)
{
    if (data) HI(GPIOB, 14); else LO(GPIOB, 14);
    LO(GPIOB, 12);
    for (int i = 7; i >= 0; i--) {
        if ((b >> i) & 1) HI(GPIOB, 15); else LO(GPIOB, 15);
        pause_(20);
        HI(GPIOB, 13);
        pause_(20);
        LO(GPIOB, 13);
    }
    pause_(20);
    HI(GPIOB, 12);
}

#define RCC 0x58024400u
#define PWR 0x58024800u
#define SPI3 0x40003C00u
#define DMA2 0x40020400u
#define GPIOA 0x58020000u
#define GPIOC 0x58020800u
#define GPIOE 0x58021000u
static int until(uint32_t a, uint32_t mask, uint32_t want)
{
    for (uint32_t n = 0; n < 2000000; n++) if ((RD(a) & mask) == want) return 1;
    return 0;
}

/* ------------------------------------------------------------ screen --- */
static uint8_t fb[1024];
static const char LET[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789%-.+";
static const uint8_t F[][5] = {   /* 5 columns, bit 0 at the top */
    {0x7E,0x09,0x09,0x09,0x7E},
    {0x7F,0x49,0x49,0x49,0x36},
    {0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x41,0x3E},
    {0x7F,0x49,0x49,0x49,0x41},
    {0x7F,0x09,0x09,0x09,0x01},
    {0x3E,0x41,0x49,0x49,0x7A},
    {0x7F,0x08,0x08,0x08,0x7F},
    {0x00,0x41,0x7F,0x41,0x00},
    {0x20,0x40,0x41,0x3F,0x01},
    {0x7F,0x08,0x14,0x22,0x41},
    {0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x0C,0x02,0x7F},
    {0x7F,0x04,0x08,0x10,0x7F},
    {0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06},
    {0x3E,0x41,0x51,0x21,0x5E},
    {0x7F,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31},
    {0x01,0x01,0x7F,0x01,0x01},
    {0x3F,0x40,0x40,0x40,0x3F},
    {0x1F,0x20,0x40,0x20,0x1F},
    {0x3F,0x40,0x38,0x40,0x3F},
    {0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07},
    {0x61,0x51,0x49,0x45,0x43},
    {0x3E,0x51,0x49,0x45,0x3E},
    {0x00,0x42,0x7F,0x40,0x00},
    {0x62,0x51,0x49,0x49,0x46},
    {0x22,0x41,0x49,0x49,0x36},
    {0x18,0x14,0x12,0x7F,0x10},
    {0x27,0x45,0x45,0x45,0x39},
    {0x3E,0x49,0x49,0x49,0x32},
    {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36},
    {0x26,0x49,0x49,0x49,0x3E},
    {0x23,0x13,0x08,0x64,0x62},
    {0x08,0x08,0x08,0x08,0x08},
    {0x00,0x60,0x60,0x00,0x00},
    {0x08,0x08,0x3E,0x08,0x08}};
static void flush(void)
{
    for (int p = 0; p < 8; p++) {
        send(0, (uint8_t)(0xB0 + p)); send(0, 0x10); send(0, 0x02);
        for (int k = 0; k < 128; k++) send(1, fb[p * 128 + k]);
    }
}
static const uint8_t INIT[] = {0xAE,0x00,0x10,0x40,0x81,0x80,0xA1,0xC8,0xA6,0xA8,0x3F,0xD3,0x01,0xD5,0x80,
                               0xD9,0xF1,0xDA,0x12,0xDB,0x40,0x20,0x10,0x8D,0x14,0xA4,0xA6,0xAF};


static int clocks(void)
{
    WR(RCC, RD(RCC) | 1u);                                    /* internal 64 MHz clock while the rest is set */
    if (!until(RCC, 1u << 2, 1u << 2)) return 1;
    WR(RCC + 0x10, RD(RCC + 0x10) & ~7u);
    if (!until(RCC + 0x10, 7u << 3, 0)) return 1;
    WR(RCC, RD(RCC) & ~(3u << 3));
    WR(RCC, RD(RCC) & ~((1u << 24) | (1u << 26) | (1u << 28)));
    if (!until(RCC, (1u << 25) | (1u << 27) | (1u << 29), 0)) return 1;
    WR(PWR + 0x0C, RD(PWR + 0x0C) & ~4u);                     /* as stock: core voltage for 400 MHz */
    WR(PWR + 0x18, RD(PWR + 0x18) | (3u << 14));
    if (!until(PWR + 0x18, 1u << 13, 1u << 13)) return 2;
    WR(RCC, RD(RCC) | (1u << 16));                            /* 8 MHz crystal */
    if (!until(RCC, 1u << 17, 1u << 17)) return 3;
    WR(RCC + 0x28, (RD(RCC + 0x28) & ~(3u | (0x3Fu << 4) | (0x3Fu << 12))) | 2u | (4u << 4) | (2u << 12));
    WR(RCC + 0x2C, RD(RCC + 0x2C) & ~((1u << 0) | (1u << 4)));
    WR(RCC + 0x3C, 2595u << 3);                               /* PLL2 fraction */
    WR(RCC + 0x2C, (RD(RCC + 0x2C) & ~0xFFu) | (1u << 2) | (1u << 4) | (2u << 6) | (1u << 16) | (1u << 19));
    WR(RCC + 0x30, 399u | (1u << 9) | (1u << 16) | (1u << 24)); /* 2 MHz x 400 / 2 = 400 MHz */
    WR(RCC + 0x38, 89u | (3u << 9) | (1u << 16) | (1u << 24));  /* 4 MHz x 90.3168 / 4 = 90.317 MHz: 88.2 kHz x 1024 */
    WR(RCC, RD(RCC) | (1u << 24) | (1u << 26));
    if (!until(RCC, (1u << 25) | (1u << 27), (1u << 25) | (1u << 27))) return 4;
    WR(RCC + 0x18, 0x48u); WR(RCC + 0x1C, 0x440u); WR(RCC + 0x20, 0x40u);   /* buses 200 MHz, peripherals 100 */
    (void)RD(RCC + 0x20);
    WR(RCC + 0x10, (RD(RCC + 0x10) & ~7u) | 3u);
    if (!until(RCC + 0x10, 7u << 3, 3u << 3)) return 5;
    WR(RCC + 0x58, RD(RCC + 0x58) & ~(3u << 16));              /* the ADCs and the timer that starts them: from PLL2 too, */
    WR(RCC + 0x54, (RD(RCC + 0x54) & ~(7u << 28)) | (1u << 28)); /* .. so they keep step with the DAC for ever */
    WR(RCC + 0x50, (RD(RCC + 0x50) & ~(7u << 12)) | (1u << 12)); /* SPI1/2/3 from PLL2 */
    WR(RCC + 0xE0, RD(RCC + 0xE0) | 0x1Fu);                    /* ports A-E */
    WR(RCC + 0xD8, RD(RCC + 0xD8) | (1u << 1) | (1u << 5));    /* DMA2, ADC1/2 */
    WR(RCC + 0xE8, RD(RCC + 0xE8) | (1u << 15) | (1u << 9));   /* SPI3, LPTIM1 */
    WR(RCC + 0xF4, RD(RCC + 0xF4) | (1u << 1));                /* SYSCFG */
    (void)RD(RCC + 0xF4);
    return 0;
}

static void lights(uint32_t w)              /* 24 bits; the top four are the button rings */
{
    LO(GPIOE, 4);
    for (int i = 23; i >= 0; i--) {
        if ((w >> i) & 1) HI(GPIOE, 6); else LO(GPIOE, 6);
        pause_(100); HI(GPIOE, 12); pause_(100); LO(GPIOE, 12);
    }
    pause_(100); HI(GPIOE, 4); LO(GPIOE, 11);
}

static void af6(uint32_t port, uint32_t n)
{
    uint32_t r = port + (n < 8 ? 0x20u : 0x24u), s = 4 * (n & 7);
    WR(r, (RD(r) & ~(15u << s)) | (6u << s));
    pin(port, n, 2);
}
