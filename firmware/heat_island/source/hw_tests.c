/*
 * hw_tests.c - Small test programs for the hardware parts, one per RUN_MODE in main.c.
 *
 *   led_test    (RUN_LED_TEST)    Shub's led.s: shows each colour for 1 s and
 *                                 prints its name, so you can compare.
 *   pit_test    (RUN_PIT_TEST)    Shub's pit_handler.s: prints every tick of
 *                                 sample_ready with the time since the last one
 *                                 (should be about SAMPLE_PERIOD_MS).
 *   sensor_test (RUN_SENSOR_TEST) DHT20: prints temperature and humidity every 2 s.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#include "fsl_common.h"
#include "fsl_debug_console.h"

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

void sensor_test(void)
{
    int16_t t10, rh10;

    PRINTF("\r\n=== DHT20 test: SDA on J2 pin 18 (PTE25), SCL on J2 pin 20 (PTE24) ===\r\n");
    dht20_status_t s = dht20_init();
    PRINTF("init: %s\r\n", dht20_status_text(s));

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
