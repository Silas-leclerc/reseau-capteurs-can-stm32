/* Gradient gravite J^T f et integration quaternion: equations Madgwick IMU.
 * Cours: https://web.enib.fr/~kerhoas/iot/reseau-de-capteurs/carte-imu-mpu9250/
 * Implementation propre; gyro rad/s, accel g, dt mesure en secondes. */
#include "madgwick.h"
#include <math.h>
#define PI 3.14159265358979323846f
void madgwick_init(Madgwick *s)
{ s->q[0]=1;s->q[1]=s->q[2]=s->q[3]=0;s->beta=.02f;s->ready=0; }
int madgwick_update(Madgwick *s,const float a[3],const float g[3],float dt)
{
    if(!isfinite(dt)||dt<=0||dt>.1f) return 0;
    for(int i=0;i<3;++i) if(!isfinite(a[i])||!isfinite(g[i])) return 0;
    float an=sqrtf(a[0]*a[0]+a[1]*a[1]+a[2]*a[2]); if(an<1e-6f) return 0;
    float ax=a[0]/an,ay=a[1]/an,az=a[2]/an;
    if(!s->ready) {
        if(an<.75f||an>1.25f) return 0;
        /* Initialisation gravite, y compris demarrage carte retournee. */
        float r=atan2f(ay,az),p=atan2f(-ax,sqrtf(ay*ay+az*az));
        float cr=cosf(r/2),sr=sinf(r/2),cp=cosf(p/2),sp=sinf(p/2);
        s->q[0]=cr*cp;s->q[1]=sr*cp;s->q[2]=cr*sp;s->q[3]=-sr*sp;s->ready=1;
    }
    float w=s->q[0],x=s->q[1],y=s->q[2],z=s->q[3];
    float d[4]={-.5f*(x*g[0]+y*g[1]+z*g[2]),.5f*(w*g[0]+y*g[2]-z*g[1]),
        .5f*(w*g[1]-x*g[2]+z*g[0]),.5f*(w*g[2]+x*g[1]-y*g[0])};
    if(an>.75f&&an<1.25f) {
        float f[3]={2*(x*z-w*y)-ax,2*(w*x+y*z)-ay,1-2*(x*x+y*y)-az};
        float grad[4]={-2*y*f[0]+2*x*f[1],2*z*f[0]+2*w*f[1]-4*x*f[2],
            -2*w*f[0]+2*z*f[1]-4*y*f[2],2*x*f[0]+2*y*f[1]};
        float n=sqrtf(grad[0]*grad[0]+grad[1]*grad[1]+grad[2]*grad[2]+grad[3]*grad[3]);
        if(n>1e-6f) for(int i=0;i<4;++i) d[i]-=s->beta*grad[i]/n;
    }
    float q[4],n=0;for(int i=0;i<4;++i) { q[i]=s->q[i]+d[i]*dt;n+=q[i]*q[i]; }
    n=sqrtf(n);if(!isfinite(n)||n<1e-6f) return 0;
    for(int i=0;i<4;++i) s->q[i]=q[i]/n;
    return 1;
}
void madgwick_euler(const Madgwick *s,float out[3])
{
    float w=s->q[0],x=s->q[1],y=s->q[2],z=s->q[3];
    float p=fmaxf(-1,fminf(1,2*(w*y-z*x)));
    out[0]=atan2f(2*(w*x+y*z),1-2*(x*x+y*y))*180/PI;
    out[1]=asinf(p)*180/PI;
    out[2]=atan2f(2*(w*z+x*y),1-2*(y*y+z*z))*180/PI;
}
