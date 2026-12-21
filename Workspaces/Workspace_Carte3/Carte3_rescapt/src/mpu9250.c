#include "main.h"
#include "mpu9250.h"
#include "mpu9250_can.h"
#include "madgwick.h"

/* Reutilise les transactions synchrones bornees du pilote I2C existant.
 * Les variantes _IT de ce workspace contiennent des attentes sans limite. */
static uint8_t imu_ready;
static mpu9250_Status last_status;
static float gyro_bias[3]; /* rad/s ; calibration optionnelle, inactive par defaut. */

static mpu9250_Status result(mpu9250_Status s)
{
    last_status = s;
    return s;
}

static mpu9250_Status bus_status(int s)
{
    switch (s) {
    case HAL_OK: return result(MPU9250_OK);
    case HAL_BUSY: return result(MPU9250_ERROR_BUSY);
    case HAL_TIMEOUT: return result(MPU9250_ERROR_TIMEOUT);
    default: return result(MPU9250_ERROR_I2C);
    }
}

static mpu9250_Status read_regs(uint16_t address, uint8_t reg, uint8_t *data, int n)
{
    return bus_status(i2c1_ReadRegBuffer(address, reg, data, n));
}

static mpu9250_Status write_reg(uint16_t address, uint8_t reg, uint8_t data)
{
    return bus_status(i2c1_WriteRegBuffer(address, reg, &data, 1));
}

#define CHECK(call) do { mpu9250_Status s_ = (call); if (s_ != MPU9250_OK) return s_; } while (0)

mpu9250_Status mpu9250_GetLastStatus(void) { return last_status; }

uint8_t mpu9250_WhoAmI(void)
{
    uint8_t id = 0;
    if (read_regs(MPU9250_ADDRESS, WHO_AM_I_MPU9250, &id, 1) != MPU9250_OK) return 0;
    return id;
}

mpu9250_Status mpu9250_ResetMPU9250(void)
{
    imu_ready = 0;
    CHECK(write_reg(MPU9250_ADDRESS, PWR_MGMT_1, 0x80));
    HAL_Delay(100);
    return result(MPU9250_OK);
}

mpu9250_Status mpu9250_InitMPU9250(void)
{
    uint8_t id, check;
    unsigned i;
    /* DLPF 41 Hz, echantillonnage 100 Hz (1 kHz / (1 + 9)). */
    const uint8_t settings[][2] = {
        {PWR_MGMT_2, 0x00}, {CONFIG, BANDWITH_GYRO_41_HZ},
        {SMPLRT_DIV, 9}, {GYRO_CONFIG, GYRO_FULL_SCALE},
        {ACCEL_CONFIG, ACC_FULL_SCALE}, {ACCEL_CONFIG2, BANDWITH_ACCEL_41_Hz},
        {USER_CTRL, 0x00}, /* Desactive le maitre I2C auxiliaire. */
        {INT_PIN_CFG, 0x00} /* Pas de bypass : magnetometre hors projet. */
    };
    imu_ready = 0;
    CHECK(read_regs(MPU9250_ADDRESS, WHO_AM_I_MPU9250, &id, 1));
    if (id != 0x71) return result(MPU9250_ERROR_ID);
    CHECK(mpu9250_ResetMPU9250());
    CHECK(write_reg(MPU9250_ADDRESS, PWR_MGMT_1, 0x01));
    HAL_Delay(100);
    for (i = 0; i < sizeof(settings) / sizeof(settings[0]); ++i) {
        CHECK(write_reg(MPU9250_ADDRESS, settings[i][0], settings[i][1]));
        CHECK(read_regs(MPU9250_ADDRESS, settings[i][0], &check, 1));
        if (check != settings[i][1]) return result(MPU9250_ERROR_CONFIG);
    }
    for (i = 0; i < 3; ++i) gyro_bias[i] = 0.0f;
    HAL_Delay(20);
    imu_ready = 1;
    return result(MPU9250_OK);
}

/* Conversion explicite du complement a deux, sans decalage d'entier signe. */
static int16_t signed_word(uint8_t hi, uint8_t lo)
{
    uint16_t u = ((uint16_t)hi << 8) | lo;
    return (int16_t)(u < 0x8000u ? (int32_t)u : (int32_t)u - 65536);
}

static mpu9250_Status read_axes(uint8_t reg, int16_t *out)
{
    uint8_t data[6];
    unsigned i;
    if (!out) return result(MPU9250_ERROR_ARGUMENT);
    if (!imu_ready) return result(MPU9250_ERROR_NOT_INITIALIZED);
    CHECK(read_regs(MPU9250_ADDRESS, reg, data, 6));
    for (i = 0; i < 3; ++i) out[i] = signed_word(data[2*i], data[2*i+1]);
    return result(MPU9250_OK);
}

mpu9250_Status mpu9250_ReadAccelData(int16_t *out) { return read_axes(ACCEL_XOUT_H, out); }
mpu9250_Status mpu9250_ReadGyroData(int16_t *out) { return read_axes(GYRO_XOUT_H, out); }

mpu9250_Status mpu9250_ReadAccel(mpu9250_Measurement *out)
{
    mpu9250_Measurement m;
    unsigned i;
    if (!out) return result(MPU9250_ERROR_ARGUMENT);
    CHECK(mpu9250_ReadAccelData(m.raw));
    for (i = 0; i < 3; ++i) m.value[i] = m.raw[i] / (float)ACCEL_SENSITIVITY;
    *out = m;
    return result(MPU9250_OK);
}

mpu9250_Status mpu9250_ReadGyro(mpu9250_Measurement *out)
{
    mpu9250_Measurement m;
    unsigned i;
    if (!out) return result(MPU9250_ERROR_ARGUMENT);
    CHECK(mpu9250_ReadGyroData(m.raw));
    for (i = 0; i < 3; ++i) m.value[i] = m.raw[i] * GYRO_RAD_PER_LSB - gyro_bias[i];
    *out = m;
    return result(MPU9250_OK);
}

int16_t mpu9250_ReadTempData(void)
{
    uint8_t data[2];
    if (!imu_ready) { result(MPU9250_ERROR_NOT_INITIALIZED); return 0; }
    if (read_regs(MPU9250_ADDRESS, TEMP_OUT_H, data, 2) != MPU9250_OK) return 0;
    return signed_word(data[0], data[1]);
}

mpu9250_Status mpu9250_CalibrateMPU9250(void)
{
    int32_t sum[3] = {0, 0, 0};
    int16_t raw[3];
    unsigned n, i;
    /* L'appelant doit maintenir le capteur immobile. Ne retire pas la gravite. */
    for (n = 0; n < 100; ++n) {
        CHECK(mpu9250_ReadGyroData(raw));
        for (i = 0; i < 3; ++i) sum[i] += raw[i];
        HAL_Delay(20);
    }
    for (i = 0; i < 3; ++i) gyro_bias[i] = (sum[i] / 100.0f) * GYRO_RAD_PER_LSB;
    return result(MPU9250_OK);
}

static void print_measurement(char *name, mpu9250_Status s, const mpu9250_Measurement *m)
{
    if (s != MPU9250_OK) {
        term_printf("%s status=%d\r\n", name, (long)s);
        return;
    }
    /* Entiers milli-unites : evite le formateur flottant artisanal du projet. */
    term_printf("%s raw=%d,%d,%d milli=%d,%d,%d\r\n", name,
        (long)m->raw[0], (long)m->raw[1], (long)m->raw[2],
        (long)(m->value[0]*1000.0f), (long)(m->value[1]*1000.0f), (long)(m->value[2]*1000.0f));
}

void mpu9250_Step(void)
{
    static uint32_t previous, transmitted, reported;
    static uint8_t sequence;
    static Madgwick filter;
    static int started;
    mpu9250_Measurement accel, gyro, angles = {{0},{0}};
    mpu9250_Status sa, sg, orientation;
    uint32_t now = HAL_GetTick();
    if (!started) { madgwick_init(&filter); previous=now; started=1; return; }
    uint32_t elapsed = now - previous;
    if (elapsed < 10u) return;
    previous = now;
    sa=mpu9250_ReadAccel(&accel); sg=mpu9250_ReadGyro(&gyro);
    orientation = sa != MPU9250_OK ? sa : sg;
    if (orientation == MPU9250_OK) {
        if (!madgwick_update(&filter,accel.value,gyro.value,elapsed*.001f))
            orientation=MPU9250_NOT_READY;
        else madgwick_euler(&filter,angles.value);
    }
    /* Trou d'acquisition >100ms: ne pas integrer une vitesse sur un intervalle inconnu. */
    if(elapsed>100u) madgwick_init(&filter);
    if((uint32_t)(now-transmitted)>=50u) {
        transmitted=now;
        mpu9250_CAN_Send(MPU9250_CAN_ACCEL,sequence,sa,sa==MPU9250_OK?&accel:NULL);
        mpu9250_CAN_Send(MPU9250_CAN_GYRO,sequence,sg,sg==MPU9250_OK?&gyro:NULL);
        mpu9250_CAN_Send(MPU9250_CAN_ATTITUDE,sequence,orientation,
                         orientation==MPU9250_OK?&angles:NULL);
        ++sequence;
    }
    if((uint32_t)(now-reported)>=1000u) {
        reported=now; print_measurement("ACC[g]",sa,&accel);
        print_measurement("GYR[rad/s]",sg,&gyro);
    }
}
