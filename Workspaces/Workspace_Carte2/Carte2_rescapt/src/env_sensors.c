#include "drv_i2c.h"
#include "env_sensors.h"
static uint16_t pressure_address;
static float h0,h1,t0,t1;
static int16_t ho0,ho1,to0,to1;
static int ready;
static int rd(uint16_t a,uint8_t r,uint8_t *b,int n) { return i2c1_ReadRegBuffer(a,r,b,n)==0; }
static int wr(uint16_t a,uint8_t r,uint8_t v) { return i2c1_WriteRegBuffer(a,r,&v,1)==0; }
static int16_t word(const uint8_t *b)
{ unsigned v=b[0]|((unsigned)b[1]<<8);return (int16_t)(v<32768?v:(int)v-65536); }
int env_init(void)
{
    uint8_t id=0,c[16];ready=0;pressure_address=0;
    if(rd(0xBA,0x0F,&id,1)&&id==0xB1) pressure_address=0xBA;
    else if(rd(0xB8,0x0F,&id,1)&&id==0xB1) pressure_address=0xB8;
    if(!pressure_address) return 2;
    if(!rd(0xBE,0x0F,&id,1)) return 1;
    if(id!=0xBC) return 2;
    /* LPS22HB: BDU et ODR 1Hz; IF_ADD_INC dans CTRL_REG2. */
    if(!wr(pressure_address,0x10,0x12)||!wr(pressure_address,0x11,0x10)||
       !wr(0xBE,0x20,0x85)||!rd(0xBE,0xB0,c,16)) return 1;
    h0=c[0]*.5f;h1=c[1]*.5f;
    t0=(c[2]|((c[5]&3)<<8))*.125f;t1=(c[3]|((c[5]&12)<<6))*.125f;
    ho0=word(c+6);ho1=word(c+10);to0=word(c+12);to1=word(c+14);
    if(ho0==ho1||to0==to1||h0>=h1||t0>=t1) return 2;
    ready=1;return 0;
}
int env_read(float *pressure,float *temperature,float *humidity)
{
    uint8_t ps,hs,p[3],h[4];if(!ready) return 2;
    if(!rd(pressure_address,0x27,&ps,1)||!rd(0xBE,0x27,&hs,1)) return 1;
    if(!(ps&1)||(hs&3)!=3) return 3;
    if(!rd(pressure_address,0x28,p,3)||!rd(0xBE,0xA8,h,4)) return 1;
    float v=word(h)*((h1-h0)/(ho1-ho0))+h0-ho0*((h1-h0)/(ho1-ho0));
    *humidity=v<0?0:(v>100?100:v);
    *temperature=t0+(word(h+2)-to0)*((t1-t0)/(to1-to0));
    *pressure=(p[0]+p[1]*256u+p[2]*65536u)/4096.0f;
    return 0;
}
