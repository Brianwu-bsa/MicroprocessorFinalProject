/*
 * dht20.h - DHT20 temperature and humidity sensor over I2C0.
 *
 * Wiring (FRDM-K64F Arduino header J2, same I2C bus as the on-board accelerometer):
 *   DHT20 SDA -> J2 pin 18 (PTE25, I2C0_SDA)
 *   DHT20 SCL -> J2 pin 20 (PTE24, I2C0_SCL)
 *   DHT20 VDD -> 3.3 V,  GND -> GND
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#ifndef DHT20_H
#define DHT20_H

#include <stdint.h>

typedef enum {
    DHT20_OK = 0,
    DHT20_ERR_I2C,      /* no ACK: check wiring, power and pull-ups */
    DHT20_ERR_BUSY,     /* measurement still running after the wait */
    DHT20_ERR_CRC,      /* data arrived damaged */
} dht20_status_t;

/* Set up the pins and I2C0, wait for the sensor to power up, check its status. */
dht20_status_t dht20_init(void);

/* One measurement (blocks about 80 ms). Results in tenths: 23.4 C -> 234. */
dht20_status_t dht20_read(int16_t *temp10, int16_t *rh10);

/* Short text for a status, for printing. */
const char *dht20_status_text(dht20_status_t s);

#endif /* DHT20_H */
