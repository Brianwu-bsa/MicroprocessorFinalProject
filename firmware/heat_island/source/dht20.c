/*
 * dht20.c - DHT20 temperature and humidity sensor over I2C0 (SDK fsl_i2c driver).
 *
 * Sensor protocol (Aosong DHT20 datasheet, section 7.4):
 *   1. After power-on, wait at least 100 ms.
 *   2. Read the status byte. If (status & 0x18) != 0x18, reset registers 0x1B,
 *      0x1C and 0x1E (the datasheet's sample-code procedure).
 *   3. Send 0xAC 0x33 0x00 to start a measurement, wait 80 ms.
 *   4. Read 7 bytes: status, 20-bit humidity, 20-bit temperature, CRC-8.
 *      Status bit 7 = 1 means still busy.
 *   RH % = raw / 2^20 * 100,   T C = raw / 2^20 * 200 - 50
 *
 * The pins are set up here in code (not in ConfigTools), so ConfigTools can't
 * undo them.
 *
 * References: Aosong DHT20 datasheet; NXP SDK fsl_i2c / fsl_port API;
 * FRDM-K64F schematic (I2C0 on PTE24/PTE25).
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#include "fsl_common.h"
#include "fsl_clock.h"
#include "fsl_port.h"
#include "fsl_i2c.h"

#include "dht20.h"

#define DHT20_I2C     I2C0
#define DHT20_ADDR    0x38U
#define DHT20_BAUD    100000U   /* 100 kHz standard mode */

static status_t i2c_write(const uint8_t *data, size_t n)
{
    i2c_master_transfer_t xfer = {0};
    xfer.slaveAddress = DHT20_ADDR;
    xfer.direction    = kI2C_Write;
    xfer.data         = (uint8_t *)data;
    xfer.dataSize     = n;
    xfer.flags        = kI2C_TransferDefaultFlag;
    return I2C_MasterTransferBlocking(DHT20_I2C, &xfer);
}

static status_t i2c_read(uint8_t *data, size_t n)
{
    i2c_master_transfer_t xfer = {0};
    xfer.slaveAddress = DHT20_ADDR;
    xfer.direction    = kI2C_Read;
    xfer.data         = data;
    xfer.dataSize     = n;
    xfer.flags        = kI2C_TransferDefaultFlag;
    return I2C_MasterTransferBlocking(DHT20_I2C, &xfer);
}

static void delay_ms(uint32_t ms)
{
    SDK_DelayAtLeastUs(ms * 1000U, SystemCoreClock);
}

/* CRC-8, polynomial 0x31 (x^8 + x^5 + x^4 + 1), start value 0xFF (datasheet 7.4). */
static uint8_t crc8(const uint8_t *data, int n)
{
    uint8_t crc = 0xFF;
    for (int i = 0; i < n; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++)
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
    }
    return crc;
}

/* Datasheet sample-code register reset, only needed if the status says so. */
static status_t reset_register(uint8_t reg)
{
    uint8_t cmd[3] = {reg, 0x00, 0x00};
    uint8_t back[3];
    status_t s = i2c_write(cmd, 3);
    if (s != kStatus_Success) return s;
    delay_ms(5);
    s = i2c_read(back, 3);
    if (s != kStatus_Success) return s;
    delay_ms(10);
    cmd[0] = (uint8_t)(0xB0 | reg);
    cmd[1] = back[1];
    cmd[2] = back[2];
    return i2c_write(cmd, 3);
}

dht20_status_t dht20_init(void)
{
    /* PTE24 = I2C0_SCL, PTE25 = I2C0_SDA (mux ALT5), open drain, pull-up on. */
    const port_pin_config_t pin = {
        .pullSelect          = kPORT_PullUp,
        .slewRate            = kPORT_FastSlewRate,
        .passiveFilterEnable = kPORT_PassiveFilterDisable,
        .openDrainEnable     = kPORT_OpenDrainEnable,
        .driveStrength       = kPORT_LowDriveStrength,
        .mux                 = kPORT_MuxAlt5,
        .lockRegister        = kPORT_UnlockRegister,
    };
    CLOCK_EnableClock(kCLOCK_PortE);
    PORT_SetPinConfig(PORTE, 24U, &pin);
    PORT_SetPinConfig(PORTE, 25U, &pin);

    i2c_master_config_t cfg;
    I2C_MasterGetDefaultConfig(&cfg);
    cfg.baudRate_Bps = DHT20_BAUD;
    I2C_MasterInit(DHT20_I2C, &cfg, CLOCK_GetFreq(I2C0_CLK_SRC));

    delay_ms(100);                       /* step 1: power-up time */

    uint8_t status;
    if (i2c_read(&status, 1) != kStatus_Success)
        return DHT20_ERR_I2C;
    if ((status & 0x18) != 0x18) {       /* step 2: not calibrated, reset registers */
        if (reset_register(0x1B) != kStatus_Success ||
            reset_register(0x1C) != kStatus_Success ||
            reset_register(0x1E) != kStatus_Success)
            return DHT20_ERR_I2C;
        delay_ms(10);
    }
    return DHT20_OK;
}

dht20_status_t dht20_read(int16_t *temp10, int16_t *rh10)
{
    static const uint8_t trigger[3] = {0xAC, 0x33, 0x00};
    uint8_t d[7];

    if (i2c_write(trigger, 3) != kStatus_Success)    /* step 3 */
        return DHT20_ERR_I2C;
    delay_ms(80);
    if (i2c_read(d, 7) != kStatus_Success)           /* step 4 */
        return DHT20_ERR_I2C;
    if (d[0] & 0x80)
        return DHT20_ERR_BUSY;
    if (crc8(d, 6) != d[6])
        return DHT20_ERR_CRC;

    uint32_t raw_rh = ((uint32_t)d[1] << 12) | ((uint32_t)d[2] << 4) | (d[3] >> 4);
    uint32_t raw_t  = (((uint32_t)d[3] & 0x0F) << 16) | ((uint32_t)d[4] << 8) | d[5];

    /* raw < 2^20, so raw * 2000 < 2^31: fits in 32 bits. + 2^19 rounds to nearest. */
    *rh10   = (int16_t)((raw_rh * 1000U + (1U << 19)) >> 20);
    *temp10 = (int16_t)((int32_t)((raw_t * 2000U + (1U << 19)) >> 20) - 500);
    return DHT20_OK;
}

const char *dht20_status_text(dht20_status_t s)
{
    switch (s) {
    case DHT20_OK:       return "ok";
    case DHT20_ERR_I2C:  return "no answer on I2C (check wiring, 3.3 V, pull-ups)";
    case DHT20_ERR_BUSY: return "sensor still busy";
    case DHT20_ERR_CRC:  return "CRC mismatch (noisy wires?)";
    }
    return "?";
}
