#ifndef MADGWICK_H
#define MADGWICK_H
typedef struct { float q[4],beta; int ready; } Madgwick;
void madgwick_init(Madgwick *s);
int madgwick_update(Madgwick *s,const float accel[3],const float gyro[3],float dt);
void madgwick_euler(const Madgwick *s,float angles_deg[3]);
#endif
