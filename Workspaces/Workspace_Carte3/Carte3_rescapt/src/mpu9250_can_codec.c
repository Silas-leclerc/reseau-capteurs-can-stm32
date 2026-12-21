#include "mpu9250_can.h"
#include <math.h>
#include <string.h>

int mpu9250_CAN_Encode(uint8_t kind, uint8_t sequence, mpu9250_Status status,
                       const mpu9250_Measurement *m, uint8_t payload[8])
{
    float scale;
    uint8_t data[8] = {0};
    unsigned i;
    if (!payload) return 0;
    switch (kind) {
    case MPU9250_CAN_ACCEL: scale = 1000.0f; break;
    case MPU9250_CAN_ATTITUDE: scale = 100.0f; break;
    case MPU9250_CAN_GYRO: scale = 10.0f * (180.0f / MPU9250_PI); /* rad/s -> pas CAN de 0.1 deg/s */ break;
    default: return 0;
    }
    data[0] = sequence;
    data[1] = (unsigned)status <= MPU9250_ERROR_CONFIG ? (uint8_t)status : MPU9250_CAN_ENCODING_ERROR;
    if (status == MPU9250_OK) {
        if (!m) return 0;
        for (i = 0; i < 3; ++i) {
            float scaled = m->value[i] * scale;
            int32_t rounded;
            uint16_t bits;
            if (!isfinite(scaled) || scaled < -32768.0f || scaled > 32767.0f) {
                data[1] = MPU9250_CAN_ENCODING_ERROR;
                memset(data + 2, 0, 6);
                break;
            }
            /* Arrondi au plus proche, demi-unites eloignees de zero. */
            rounded = (int32_t)(scaled + (scaled < 0 ? -0.5f : 0.5f));
            bits = (uint16_t)rounded;
            data[2 + 2*i] = (uint8_t)bits;
            data[3 + 2*i] = (uint8_t)(bits >> 8);
        }
    }
    data[1] |= (uint8_t)(kind << 4);
    memcpy(payload, data, sizeof data);
    return 1;
}
