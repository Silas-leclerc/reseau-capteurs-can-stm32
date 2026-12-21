#ifndef MOTOR_CONTROL_H
#define MOTOR_CONTROL_H
#include <stdint.h>
typedef struct { uint8_t mode,running; uint16_t threshold,velocity; } MotorControl;
void motor_init(MotorControl *m);
void motor_command(MotorControl *m,uint8_t mode,uint16_t threshold,uint16_t velocity);
void motor_update(MotorControl *m,uint16_t wind);
#endif
