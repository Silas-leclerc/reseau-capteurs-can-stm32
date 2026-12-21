#include "motor_control.h"
void motor_init(MotorControl *m) { m->mode=0;m->running=0;m->threshold=100;m->velocity=140; }
void motor_command(MotorControl *m,uint8_t mode,uint16_t threshold,uint16_t velocity)
{
    if(mode>2||threshold<10||threshold>1000||velocity>200) return;
    m->mode=mode;m->threshold=threshold;m->velocity=velocity;
    if(mode!=2) m->running=mode==1;
}
void motor_update(MotorControl *m,uint16_t wind)
{
    if(m->mode!=2) { m->running=m->mode==1;return; }
    if(wind>m->threshold) m->running=1;
    else if(wind+10u<=m->threshold) m->running=0;
}
