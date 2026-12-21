#include "main.h"
#include "lps22hb.h"		// AJOUT : capteur de pression
#include "env_sensors.h"
#include "vl_mode_control.h"
#include <math.h>
#include "hts221.h"			// AJOUT : capteur d'humidité / température

//###################################################################
#define VL6180X_PRESS_HUM_TEMP	1
#define MPU9250	0
#define DYN_ANEMO 0
//###################################################################

//====================================================================
//			CAN ACCEPTANCE FILTER
//====================================================================
#define USE_FILTER	1
// Can accept until 4 Standard IDs
#define ID_1	0x01
#define ID_2	0x02
#define ID_3	0x03
#define ID_4	0x04

// AJOUT : identifiant CAN utilisé par CETTE carte pour envoyer ses données capteurs
// (humidité, pression, température HTS221, valeur du VL6180X, mode du VL6180X).
#define ID_CAPTEURS	0x03

// AJOUT : identifiant CAN des ORDRES envoyés par l'IHM à cette carte (choix luminosité / distance).
// C'est ID_4 : il est déjà accepté par le filtre de réception (can_Filter_list, plus bas).
#define ID_CMD_VL6180X	ID_4

// AJOUT : mêmes codes dans l'ordre reçu (1 octet) et dans le mode envoyé dans la trame capteurs
#define MODE_LUMINOSITE	0
#define MODE_DISTANCE	1
#define ORDRE_AUCUN		0xFF	// « pas d'ordre en attente »
//====================================================================
extern void systemClock_Config(void);
void uart1_Init(void);	// AJOUT : prototype manquant dans drv_uart.h (la fonction existe bien dans drv_uart.c)

void (*rxCompleteCallback) (void);
void can_callback(void);

CAN_Message      rxMsg;
CAN_Message      txMsg;
long int        counter = 0;

uint8_t* aTxBuffer[2];

extern float magCalibration[3];

void VL6180x_Init(void);
void VL6180x_Step(void);

int status;
int new_switch_state;
int switch_state = -1;

// AJOUT : valeurs lues sur le LPS22HB (pression) et le HTS221 (humidité/température)
float g_pressure         = 0.0f;
float g_temperature_lps  = 0.0f;
float g_humidity         = 0.0f;
float g_temperature_hts  = 0.0f;

// AJOUT : pour n'envoyer sur le bus CAN qu'une fois par seconde, sans bloquer le programme
uint32_t lastCanSend = 0;
static uint8_t vl_mode_changed;
static int env_state = 2;
static uint32_t last_env, last_env_ok;
static uint8_t env_have;
extern uint32_t vl_last_valid[2];
extern uint8_t vl_valid[2];

// AJOUT : le « post-it » : dernier ordre reçu de l'IHM. Il est écrit dans l'interruption CAN
// (can_callback) et lu dans la boucle principale (ChoisirMode). "volatile" car les deux se le partagent.
volatile uint8_t ordre_mode = ORDRE_AUCUN;

// AJOUT : term_printf ne supporte pas %f -> on découpe la valeur flottante
// en partie entière + 2 décimales pour l'afficher avec %d
void floatToParts(float value, int *intPart, int *decPart)
{
    *intPart = (int)value;
    float frac = value - (float)(*intPart);
    if (frac < 0) frac = -frac;
    *decPart = (int)(frac * 100.0f + 0.5f);	// arrondi à 2 décimales
}

//====================================================================
// >>>>>>>>>>>>>>>>>>>>>>>>>> MAIN <<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<
//====================================================================
int main(void)
{
	HAL_Init();
	systemClock_Config();
    SysTick_Config(HAL_RCC_GetHCLKFreq() / 1000); //SysTick end of count event each 1ms
	uart2_Init();
	uart1_Init();
	i2c1_Init();

#if DYN_ANEMO
    anemo_Timer1Init();
#endif

	HAL_Delay(1000); // Wait

#if VL6180X_PRESS_HUM_TEMP
    VL6180x_Init();

    // AJOUT : initialisation du capteur de pression LPS22HB
    env_state = env_init();

    // AJOUT : initialisation du capteur d'humidité/température HTS221
    /* configuration HTS221 effectuee par env_init */
    /* calibration effectuee par env_init */	// obligatoire avant la première lecture (coefficients d'étalonnage)
#endif

#if MPU9250
    mpu9250_InitMPU9250();
    mpu9250_CalibrateMPU9250();
#if USE_MAGNETOMETER
    mpu9250_InitAK8963(magCalibration);
#endif
    uint8_t response=0;
	response =  mpu9250_WhoAmI();
	term_printf("%d",response);
#endif


    can_Init();
    can_SetFreq(CAN_BAUDRATE); // 500 kbit/s
#if USE_FILTER
    can_Filter_list((ID_1<<21)|(ID_2<<5) , (ID_3<<21)|(ID_4<<5) , CANStandard, 0); // Accept until 4 Standard IDs
#else
    can_Filter_disable(); // Accept everybody
#endif
    can_IrqInit();
    can_IrqSet(&can_callback);

    // Décommenter pour utiliser ce Timer ; permet de déclencher une interruption toutes les N ms
    // tickTimer_Init(200); // period in ms

#if DYN_ANEMO
   // TEST MOTEUR
    dxl_LED(1, LED_ON);
    HAL_Delay(500);
    dxl_LED(1, LED_OFF);
    HAL_Delay(500);

    dxl_torque(1, TORQUE_OFF);
    dxl_setOperatingMode(1, VELOCITY_MODE);
    dxl_torque(1, TORQUE_ON);
    dxl_setGoalVelocity(1, 140);
    HAL_Delay(5000);
    dxl_setGoalVelocity(1, 0);
#endif


    while (1) {



#if DYN_ANEMO

#endif

#if VL6180X_PRESS_HUM_TEMP
    VL6180x_Step();

    uint32_t now = HAL_GetTick();
    if ((uint32_t)(now-last_env)>=200u) {
        last_env=now;
        if(env_state==2) env_state=env_init();
        int result=env_read(&g_pressure,&g_temperature_hts,&g_humidity);
        if(result==0) { env_state=0; last_env_ok=now; env_have=1; }
        else if(result!=3) { env_state=result; env_have=0; }
    }

    // AJOUT : envoi sur le bus CAN, au maximum 1 fois par seconde. 8 octets :
    //   0 : humidite (%)          1-2 : pression (hPa)        3-4 : temperature x10 (HTS221)
    //   5-6 : valeur du VL6180X (lux OU mm, selon le mode)    7 : mode (MODE_LUMINOSITE / MODE_DISTANCE)
    // La luminosite et la distance ne sont jamais mesurees en meme temps : on envoie celle qui est
    // "vivante" et on dit laquelle dans l'octet 7, pour que l'IHM sache quoi afficher.
    if ((uint32_t)(now-lastCanSend)>=1000u ||
        (vl_mode_changed && (uint32_t)(now-lastCanSend)>=100u)) {
        lastCanSend = HAL_GetTick();

        int16_t  temp = (int16_t)(g_temperature_hts * 10.0f);	// dixiemes de degres C
        int16_t  pres = (int16_t)(g_pressure);					// hPa entier
        int      hu   = (int)(g_humidity);						// % entier
        int      mode_vl = (switch_state == SWITCH_VAL_RANGING) ? MODE_DISTANCE : MODE_LUMINOSITE;
        uint16_t valeur_vl = (mode_vl == MODE_DISTANCE) ? (uint16_t)range : (uint16_t)Als.lux;

        txMsg.id      = ID_CAPTEURS;
        txMsg.len     = 8;
        int valid_env=env_have && env_state==0 && (uint32_t)(now-last_env_ok)<2500u;
        int valid_vl=vl_valid[mode_vl] && (uint32_t)(now-vl_last_valid[mode_vl])<2500u;
        if(!valid_env) { hu=255;pres=-1;temp=-32768; }
        if(!valid_vl) valeur_vl=65535;
        txMsg.data[0] = hu;
        txMsg.data[1] = pres;
        txMsg.data[2] = ((pres & 0xFF00) >> 8);
        txMsg.data[3] = temp;
        txMsg.data[4] = ((temp & 0xFF00) >> 8);
        txMsg.data[5] = valeur_vl & 0xFF;
        txMsg.data[6] = (valeur_vl >> 8) & 0xFF;
        txMsg.data[7] = mode_vl | (valid_env?0:2) | (valid_vl?0:4);
        txMsg.format  = CANStandard;
        txMsg.type    = CANData;

        if (can_Write(txMsg)) vl_mode_changed=0;
    }

#endif



#if MPU9250

#endif

    }
	return 0;
}


//====================================================================
//			CAN CALLBACK RECEPT
//====================================================================

void can_callback(void)
{
	CAN_Message msg_rcv;

	can_Read(&msg_rcv);

	// AJOUT : ordre de l'IHM (choix luminosite / distance). On le note sur le "post-it" et c'est tout :
	// la boucle principale (ChoisirMode) s'en occupera. On ne fait jamais de travail lourd dans une
	// interruption. Un octet different de 0 ou 1 est ignore.
	// (L'ecoute du modele d'origine, qui renvoyait chaque trame +1 sur l'identifiant 0x55, a ete retiree :
	//  avec plusieurs cartes et l'IHM sur le bus, elle ajouterait des trames inutiles.)
	if (msg_rcv.format == CANStandard && msg_rcv.type == CANData && msg_rcv.id == ID_CMD_VL6180X && msg_rcv.len == 1 && msg_rcv.data[0] <= MODE_DISTANCE) {
		ordre_mode = msg_rcv.data[0];
	}
}
//====================================================================
//			TIMER CALLBACK PERIOD
//====================================================================

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
	//term_printf("from timer interrupt\n\r");
}
//====================================================================

#if VL6180X_PRESS_HUM_TEMP
void VL6180x_Init(void)
{
	uint8_t id;
	State.mode = 1;

    XNUCLEO6180XA1_Init();
    HAL_Delay(500); // Wait
    // RESET
    XNUCLEO6180XA1_Reset(0);
    HAL_Delay(10);
    XNUCLEO6180XA1_Reset(1);
    HAL_Delay(1);

    HAL_Delay(10);
    VL6180x_WaitDeviceBooted(theVL6180xDev);
    id=VL6180x_Identification(theVL6180xDev);
    term_printf("id=%d, should be 180 (0xB4) \n\r", id);
    VL6180x_InitData(theVL6180xDev);

    State.InitScale=VL6180x_UpscaleGetScaling(theVL6180xDev);
    State.FilterEn=VL6180x_FilterGetState(theVL6180xDev);

     // Enable Dmax calculation only if value is displayed (to save computation power)
    VL6180x_DMaxSetState(theVL6180xDev, DMaxDispTime>0);

    switch_state=-1 ; // force what read from switch to set new working mode
    State.mode = AlrmStart;
}
//====================================================================
// AJOUT : decide du mode voulu pour le VL6180X, au format de l'interrupteur
// (SWITCH_VAL_RANGING = distance, l'autre valeur = luminosite). Regle "le dernier qui parle gagne" :
//   - l'interrupteur physique vient de bouger  -> on le suit ;
//   - un nouvel ordre de l'IHM est arrive      -> on le suit ;
//   - sinon on garde le dernier mode demande (ou l'interrupteur, si l'IHM n'a jamais rien demande).
// Sans aucun ordre de l'IHM, le comportement est exactement celui d'origine.
int ChoisirMode(void)
{
    static VLModeControl control;
    int raw = XNUCLEO6180XA1_GetSwitch();
    uint8_t physical = raw == SWITCH_VAL_RANGING ? MODE_DISTANCE : MODE_LUMINOSITE;
    uint32_t mask=__get_PRIMASK(); __disable_irq();
    uint8_t command=ordre_mode; ordre_mode=ORDRE_AUCUN; __set_PRIMASK(mask);
    uint8_t selected=vl_mode_update(&control,physical,command,HAL_GetTick());
    return selected == MODE_DISTANCE ? SWITCH_VAL_RANGING : !SWITCH_VAL_RANGING;
}
//====================================================================
void VL6180x_Step(void)
{
    DISP_ExecLoopBody();

    new_switch_state = ChoisirMode();	// AJOUT : interrupteur physique OU ordre de l'IHM (etait : XNUCLEO6180XA1_GetSwitch())
    if (new_switch_state != switch_state) {
        vl_mode_changed=1;
        vl_valid[0]=vl_valid[1]=0;
        switch_state=new_switch_state;
        status = VL6180x_Prepare(theVL6180xDev);
        // Increase convergence time to the max (this is because proximity config of API is used)
        VL6180x_RangeSetMaxConvergenceTime(theVL6180xDev, 63);
        if (status) {
            AbortErr("ErIn");
        }
        else{
            if (switch_state == SWITCH_VAL_RANGING) {
                VL6180x_SetupGPIO1(theVL6180xDev, GPIOx_SELECT_GPIO_INTERRUPT_OUTPUT, INTR_POL_HIGH);
                VL6180x_ClearAllInterrupt(theVL6180xDev);
                State.ScaleSwapCnt=0;
                DoScalingSwap( State.InitScale);
            } else {
                 State.mode = RunAlsPoll;
                 InitAlsMode();
            }
        }
    }

    switch (State.mode) {
    case RunRangePoll:
        RangeState();
        break;

    case RunAlsPoll:
        AlsState();
        break;

    case InitErr:
        TimeStarted = g_TickCnt;
        State.mode = WaitForReset;
        break;

    case AlrmStart:
       GoToAlaramState();
       break;

    case AlrmRun:
        AlarmState();
        break;

    case FromSwitch:
        // force reading swicth as re-init selected mode
        switch_state=!XNUCLEO6180XA1_GetSwitch();
        break;

    case ScaleSwap:

        if (g_TickCnt - TimeStarted >= ScaleDispTime) {
            State.mode = RunRangePoll;
            TimeStarted=g_TickCnt; /* reset as used for --- to er display */
        }
        else
        {
        	DISP_ExecLoopBody();
        }
        break;

    default: {
    	 DISP_ExecLoopBody();
          if (g_TickCnt - TimeStarted >= 5000) {
              NVIC_SystemReset();
          }
    }
    }
}
#endif
//====================================================================
