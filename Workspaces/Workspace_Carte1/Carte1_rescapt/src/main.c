#include "main.h"
#include "anemo.h"
#include "motor_control.h"
void (*rxCompleteCallback)(void);
extern void systemClock_Config(void);
extern void uart1_Init(void);
static volatile uint8_t pending, request[8];
void can_callback(void)
{
    CAN_Message m; can_Read(&m);
    if(m.format!=CANStandard||m.type!=CANData||m.id!=1||m.len!=8) return;
    uint16_t t=m.data[2]|((uint16_t)m.data[3]<<8),v=m.data[4]|((uint16_t)m.data[5]<<8);
    if(m.data[0]>2||m.data[1]!=1||t<10||t>1000||v>200) return;
    for(unsigned i=0;i<8;++i) request[i]=m.data[i];
    pending=1;
}
int main(void)
{
    MotorControl control; motor_init(&control);
    HAL_Init(); systemClock_Config(); uart2_Init(); uart1_Init(); anemo_Timer1Init();
    can_Init(); can_SetFreq(CAN_BAUDRATE);
    can_Filter_list((1u<<21)|(1u<<5),(1u<<21)|(1u<<5),CANStandard,0);
    can_IrqSet(can_callback); can_IrqInit();
    dxl_torque(1,TORQUE_OFF); dxl_setOperatingMode(1,VELOCITY_MODE);
    dxl_torque(1,TORQUE_ON); dxl_setGoalVelocity(1,0);
    uint32_t measured=HAL_GetTick(),received=measured;
    uint16_t previous=(uint16_t)anemo_GetCount(),wind=0;
    uint8_t sequence=0; int applied=0;
    while(1) {
        uint32_t now=HAL_GetTick();
        if(pending) {
            uint8_t c[8]; uint32_t mask=__get_PRIMASK(); __disable_irq();
            for(unsigned i=0;i<8;++i) c[i]=request[i];
            pending=0; __set_PRIMASK(mask);
            motor_command(&control,c[0],c[2]|((uint16_t)c[3]<<8),c[4]|((uint16_t)c[5]<<8));
            received=now;
        }
        /* Perte du renouvellement PC pendant 3 s: arret. */
        if((uint32_t)(now-received)>3000u) motor_command(&control,0,control.threshold,control.velocity);
        if((uint32_t)(now-measured)>=1000u) {
            uint16_t count=(uint16_t)anemo_GetCount(),pulses=(uint16_t)(count-previous); previous=count;
            /* Courbe Somfy: f[Hz] = v[km/h]. Compteur libre, aucun reset perdant des fronts. */
            uint32_t value=(uint32_t)pulses*10000u/(now-measured);
            wind=value>65535u?65535u:(uint16_t)value; measured=now;
            motor_update(&control,wind);
            CAN_Message m={0}; m.id=0x10; m.len=8; m.format=CANStandard; m.type=CANData;
            m.data[0]=sequence++; m.data[1]=control.mode;
            m.data[2]=(uint8_t)wind; m.data[3]=(uint8_t)(wind>>8);
            m.data[4]=control.running; m.data[5]=1; /* consigne, pas retour mecanique */
            m.data[6]=(uint8_t)control.threshold; m.data[7]=(uint8_t)(control.threshold>>8);
            can_Write(m);
        }
        int goal=control.running?control.velocity:0;
        if(goal!=applied) { dxl_setGoalVelocity(1,goal); applied=goal; }
    }
}
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { (void)h; }
