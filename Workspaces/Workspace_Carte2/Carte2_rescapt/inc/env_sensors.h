#ifndef ENV_SENSORS_H
#define ENV_SENSORS_H
#include <stdint.h>
/* 0 OK; 1 I2C; 2 ID/config/calibration; 3 aucune nouvelle mesure. */
int env_init(void);
int env_read(float *pressure,float *temperature,float *humidity);
#endif
