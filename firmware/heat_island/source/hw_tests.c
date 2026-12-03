/*
 * hw_tests.c - Small test programs for the hardware parts, one per RUN_MODE in main.c.
 *
 *   led_test    (RUN_LED_TEST)    Shub's led.s: shows each colour for 1 s and
 *                                 prints its name, so you can compare.
 *   pit_test    (RUN_PIT_TEST)    Shub's pit_handler.s: prints every tick of
 *                                 sample_ready with the time since the last one
 *                                 (should be about SAMPLE_PERIOD_MS).
 *   sensor_test (RUN_SENSOR_TEST) DHT20: first a wiring check (line levels, pull-ups,
 *                                 I2C scan with the peripheral and bit-banged; if
 *                                 nothing answers, a multimeter wire check loop),
 *                                 then temperature and humidity every 2 s.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#include "fsl_common.h"
#include "fsl_debug_console.h"
#include "fsl_i2c.h"

#include "main.h"
#include "app.h"
#include "pit.h"
#include "led.h"
#include "dht20.h"

static void delay_ms(uint32_t ms)
{
    SDK_DelayAtLeastUs(ms * 1000U, SystemCoreClock);
}

/* Prints a value in tenths as "23.4" (also negative ones: "-0.5"). */
static void print_tenths(int v)
{
    int a = v < 0 ? -v : v;
    PRINTF("%s%d.%d", v < 0 ? "-" : "", a / 10, a % 10);
}

void led_test(void)
{
    static const struct { uint32_t color; const char *name; } steps[] = {
        {LED_OFF,                         "off"},
        {LED_RED,                         "red"},
        {LED_GREEN,                       "green"},
        {LED_BLUE,                        "blue"},
        {LED_RED | LED_GREEN,             "yellow (red + green)"},
        {LED_RED | LED_BLUE,              "magenta (red + blue)"},
        {LED_GREEN | LED_BLUE,            "cyan (green + blue)"},
        {LED_RED | LED_GREEN | LED_BLUE,  "white (all three)"},
    };

    PRINTF("\r\n=== LED test: each colour for 1 s ===\r\n");
    led_init();
    PRINTF("led_init done: the LED should be off now\r\n");
    delay_ms(1000);

    for (;;) {
        for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; i++) {
            PRINTF("led_set(%d): %s\r\n", (int)steps[i].color, steps[i].name);
            led_set(steps[i].color);
            delay_ms(1000);
        }
    }
}

void pit_test(void)
{
    static const uint32_t colors[] = {LED_RED, LED_GREEN, LED_BLUE, LED_OFF};
    uint32_t ticks = 0, last = 0, waited = 0;

    PRINTF("\r\n=== PIT test: waiting for sample_ready (period should be %d ms) ===\r\n",
           SAMPLE_PERIOD_MS);
    led_init();
    cycle_counter_init();
    PRINTF("Starting the PIT. If nothing at all prints after this line, PIT0_IRQHandler\r\n"
           "isn't clearing the flag: the interrupt fires again forever.\r\n");
    pit_init();
    last = DWT->CYCCNT;

    for (;;) {
        if (sample_ready) {
            sample_ready = 0;
            uint32_t now = DWT->CYCCNT;
            uint32_t ms  = (now - last) / (SystemCoreClock / 1000u);
            last = now;
            waited = 0;
            ticks++;
            led_set(colors[ticks % 4]);
            PRINTF("tick %d, %d ms since the last one\r\n", (int)ticks, (int)ms);
        } else if ((DWT->CYCCNT - last) / (SystemCoreClock / 1000u) > 3000u + waited) {
            waited += 3000u;
            PRINTF("no tick for %d s: does PIT0_IRQHandler set sample_ready = 1 "
                   "(strb to =sample_ready)?\r\n", (int)(waited / 1000u));
        }
    }
}

/* ---- Bit-banged I2C probe: drives PTE24/PTE25 as plain GPIO, so it tests the
   wires and the sensor without the I2C0 peripheral. Open drain by hand:
   "low" = output 0, "release" = input (the board's pull-up makes it 1). ---- */
static uint32_t BB_SCL = 24U;
static uint32_t BB_SDA = 25U;
static void bb_low(uint32_t pin)     { GPIOE->PDOR &= ~(1U << pin); GPIOE->PDDR |= (1U << pin); }
static void bb_release(uint32_t pin) { GPIOE->PDDR &= ~(1U << pin); }
static int  bb_read(uint32_t pin)    { return (int)((GPIOE->PDIR >> pin) & 1U); }
static void bb_wait(void)            { SDK_DelayAtLeastUs(20U, SystemCoreClock); }

/* Sends START + (addr << 1 | write) and returns 1 if the device pulled SDA low (ACK). */
static int bb_ack(uint8_t addr)
{
    uint8_t byte = (uint8_t)(addr << 1);
    bb_release(BB_SDA); bb_release(BB_SCL); bb_wait();
    bb_low(BB_SDA); bb_wait(); bb_low(BB_SCL); bb_wait();          /* START */
    for (int i = 7; i >= 0; i--) {
        if (byte & (1U << i)) bb_release(BB_SDA); else bb_low(BB_SDA);
        bb_wait(); bb_release(BB_SCL); bb_wait(); bb_low(BB_SCL); bb_wait();
    }
    bb_release(BB_SDA); bb_wait(); bb_release(BB_SCL); bb_wait();  /* 9th clock */
    int ack = (bb_read(BB_SDA) == 0);
    bb_low(BB_SCL); bb_wait();
    bb_low(BB_SDA); bb_wait(); bb_release(BB_SCL); bb_wait(); bb_release(BB_SDA); bb_wait(); /* STOP */
    return ack;
}

static void bitbang_probe(void)
{
    PORTE->PCR[BB_SCL] = PORT_PCR_MUX(1) | PORT_PCR_PE_MASK | PORT_PCR_PS_MASK;
    PORTE->PCR[BB_SDA] = PORT_PCR_MUX(1) | PORT_PCR_PE_MASK | PORT_PCR_PS_MASK;
    bb_low(BB_SCL); bb_low(BB_SDA); bb_wait();
    PRINTF("bit-bang: pins driven low read SDA = %d, SCL = %d (should be 0)\r\n",
           bb_read(BB_SDA), bb_read(BB_SCL));
    bb_release(BB_SCL); bb_release(BB_SDA); bb_wait();
    PRINTF("bit-bang: pins released read SDA = %d, SCL = %d (should be 1)\r\n",
           bb_read(BB_SDA), bb_read(BB_SCL));
    PRINTF("bit-bang scan:");
    int found = 0;
    for (uint8_t a = 0x08; a < 0x78; a++)
        if (bb_ack(a)) { PRINTF(" 0x%x", a); found++; }
    PRINTF(found ? "\r\n" : " nothing answered\r\n");

    /* Same scan with the two wires swapped (SCL on PTE25, SDA on PTE24). */
    BB_SCL = 25U; BB_SDA = 24U;
    PRINTF("bit-bang scan, SDA/SCL swapped:");
    int found2 = 0;
    for (uint8_t a = 0x08; a < 0x78; a++)
        if (bb_ack(a)) { PRINTF(" 0x%x", a); found2++; }
    PRINTF(found2 ? "\r\n" : " nothing answered\r\n");
    BB_SCL = 24U; BB_SDA = 25U;

    if (found || found2)
        return;

    /* Wire check with a multimeter (black probe on GND, red on a sensor pin):
       each line is pulled to 0 V for 5 s in turn, forever. */
    PRINTF("wire check: measure sensor pin 2 (SDA) and pin 4 (SCL) to GND\r\n");
    for (;;) {
        bb_low(BB_SDA);
        PRINTF("  SDA (E25) at 0 V, SCL (E24) at 3.3 V\r\n");
        delay_ms(5000);
        bb_release(BB_SDA);
        bb_low(BB_SCL);
        PRINTF("  SDA (E25) at 3.3 V, SCL (E24) at 0 V\r\n");
        delay_ms(5000);
        bb_release(BB_SCL);
    }
}

void sensor_test(void)
{
    int16_t t10, rh10;

    PRINTF("\r\n=== DHT20 test: SDA on J2 pin 18 (PTE25), SCL on J2 pin 20 (PTE24) ===\r\n");
    dht20_status_t s = dht20_init();
    PRINTF("init: %s\r\n", dht20_status_text(s));

    /* Wiring check: idle I2C lines must read high (1), then list every address
       that answers. The DHT20 is 0x38; the onboard accelerometer is 0x1D. */
    PRINTF("line levels: SDA (PTE25) = %d, SCL (PTE24) = %d (both should be 1)\r\n",
           (int)((GPIOE->PDIR >> 25) & 1U), (int)((GPIOE->PDIR >> 24) & 1U));
    PRINTF("bus clock %u Hz, I2C0 F=0x%x C1=0x%x, PCR24=0x%x PCR25=0x%x, SCGC4=0x%x\r\n",
           (unsigned)CLOCK_GetFreq(kCLOCK_BusClk), I2C0->F, I2C0->C1,
           (unsigned)PORTE->PCR[24], (unsigned)PORTE->PCR[25], (unsigned)SIM->SCGC4);
    /* External pull-up check: switch the chip's own pull-ups to pull-downs for a
       moment. A line that still reads 1 has a resistor to 3.3 V on the board. */
    PORTE->PCR[24] &= ~PORT_PCR_PS_MASK;
    PORTE->PCR[25] &= ~PORT_PCR_PS_MASK;
    delay_ms(2);
    PRINTF("with internal pull-DOWN: SDA = %d, SCL = %d (1 = board has its own pull-up)\r\n",
           (int)((GPIOE->PDIR >> 25) & 1U), (int)((GPIOE->PDIR >> 24) & 1U));
    PORTE->PCR[24] |= PORT_PCR_PS_MASK;
    PORTE->PCR[25] |= PORT_PCR_PS_MASK;
    delay_ms(2);

    static const uint32_t speeds[2] = {100000U, 10000U};
    for (int k = 0; k < 2; k++) {
        I2C_MasterSetBaudRate(I2C0, speeds[k], CLOCK_GetFreq(I2C0_CLK_SRC));
        PRINTF("I2C scan at %u Hz:", (unsigned)speeds[k]);
        int found = 0;
        for (uint8_t addr = 0x08; addr < 0x78; addr++) {
            uint8_t b;
            i2c_master_transfer_t x = {0};
            x.slaveAddress = addr;
            x.direction    = kI2C_Read;
            x.data         = &b;
            x.dataSize     = 1;
            status_t st = I2C_MasterTransferBlocking(I2C0, &x);
            if (st == kStatus_Success) {
                PRINTF(" 0x%x", addr);
                found++;
            } else if (addr == 0x1D || addr == 0x38) {
                PRINTF(" [0x%x: status %d]", addr, (int)st);
            }
        }
        PRINTF(found ? "\r\n" : " nothing answered\r\n");
    }
    I2C_MasterSetBaudRate(I2C0, 100000U, CLOCK_GetFreq(I2C0_CLK_SRC));

    bitbang_probe();
    dht20_init();   /* give the pins back to I2C0 */

    for (;;) {
        s = dht20_read(&t10, &rh10);
        if (s == DHT20_OK) {
            PRINTF("temperature ");
            print_tenths(t10);
            PRINTF(" C, humidity ");
            print_tenths(rh10);
            PRINTF(" %s\r\n", "%");   /* "%%" is not certain to work in the SDK PRINTF */
        } else {
            PRINTF("read: %s\r\n", dht20_status_text(s));
        }
        delay_ms(2000);
    }
}
