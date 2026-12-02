/*
 * app.c - The heat-island node: the main loop (README "How it works").
 *
 * Every sample period:
 *   1. a tick arrives (Shub's PIT sets sample_ready)
 *   2. read the block temperature from the DHT20
 *   3. take the latest Pearson sample (the serial parser put it in pearson[])
 *   4. the network (Brian's nn.s) predicts the expected gap
 *   5. measured gap = block temperature - Pearson temperature
 *   6. hot spot if measured gap - expected gap > HOT_THRESHOLD10
 *   7. LED (Shub's led.s) and an 'R' result packet to the PC
 *
 * LED: blue = waiting for Pearson data, green = normal, red = hot spot,
 *      magenta (red + blue) = sensor error.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#include "fsl_device_registers.h"
#include "fsl_debug_console.h"

#include "app.h"
#include "shared.h"
#include "pit.h"
#include "led.h"
#include "dht20.h"
#include "serial.h"
#include "packet.h"
#include "nn.h"

/* ---- Shared buffers (shared.h) ------------------------------------------- */
int16_t nn_weights[NN_WEIGHTS_WORDS];
volatile int16_t pearson[5];
volatile uint8_t pearson_ready;

void cycle_counter_init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;
}

int sample_due(void)
{
#if PIT_READY
    if (sample_ready) {
        sample_ready = 0;
        return 1;
    }
    return 0;
#else
    /* No PIT yet: same period from the cycle counter (wraps after 35 s at
     * 120 MHz; unsigned subtraction handles that). */
    static uint32_t last;
    uint32_t period = SAMPLE_PERIOD_MS * (SystemCoreClock / 1000u);
    if (DWT->CYCCNT - last >= period) {
        last += period;
        return 1;
    }
    return 0;
#endif
}

static void send_result(int16_t block10, int16_t expected10, int16_t measured10, uint8_t flag)
{
    uint8_t payload[7];
    packet_put_i16(&payload[0], block10);
    packet_put_i16(&payload[2], expected10);
    packet_put_i16(&payload[4], measured10);
    payload[6] = flag;
    serial_send(PKT_RESULT, payload, sizeof payload);
}

void app_run(void)
{
    static int16_t scratch[NN_SCRATCH_LEN];
    int16_t p[5];                 /* our copy of the latest Pearson sample */
    int have_pearson = 0;

    for (int i = 0; i < NN_WEIGHTS_WORDS; i++)
        nn_weights[i] = nn_default_weights[i];

    led_init();
    led_set(LED_BLUE);
    cycle_counter_init();
    serial_init();
#if PIT_READY
    pit_init();
#endif

    PRINTF("\r\nBlock Temperature node: waiting for Pearson data (blue LED)\r\n");
#if SIMULATE_SENSOR
    dht20_status_t s = DHT20_OK;
    int sim_step = 0;
    PRINTF("SIMULATED SENSOR: block = expected -1.0 .. +3.5 C (SIMULATE_SENSOR in app.h)\r\n");
#else
    dht20_status_t s = dht20_init();
    if (s != DHT20_OK)
        PRINTF("DHT20: %s\r\n", dht20_status_text(s));
#endif

    for (;;) {
        serial_poll();

        if (pearson_ready) {      /* a new 'S' packet arrived: keep a copy */
            for (int i = 0; i < 5; i++)
                p[i] = pearson[i];
            pearson_ready = 0;
            have_pearson = 1;
        }

        if (!sample_due())
            continue;

        if (!have_pearson) {
            led_set(LED_BLUE);
            continue;
        }

        int16_t expected10 = nn_predict(nn_weights, p, scratch);

        int16_t block10, rh10;
#if SIMULATE_SENSOR
        /* Block = what the network expects, -1.0 C .. +3.5 C in 0.5 C steps: four
         * of every ten samples are more than 1.5 C too warm, so they're hot spots. */
        block10 = (int16_t)(p[0] + expected10 - 10 + (sim_step % 10) * 5);
        rh10 = 500;
        sim_step++;
        (void)rh10;
#else
        s = dht20_read(&block10, &rh10);
#endif
        if (s != DHT20_OK) {
            led_set(LED_RED | LED_BLUE);
            send_result(0, 0, 0, RESULT_SENSOR_ERR);
            PRINTF("DHT20: %s\r\n", dht20_status_text(s));
            continue;
        }

        int16_t measured10 = (int16_t)(block10 - p[0]);
        uint8_t hot = (measured10 - expected10) > HOT_THRESHOLD10;

        led_set(hot ? LED_RED : LED_GREEN);
        send_result(block10, expected10, measured10, hot ? RESULT_HOT_SPOT : RESULT_NORMAL);
    }
}
