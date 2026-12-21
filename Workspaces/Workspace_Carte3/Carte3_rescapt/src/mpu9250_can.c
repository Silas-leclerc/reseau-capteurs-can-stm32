#include "main.h"
#include "mpu9250_can.h"

static uint8_t enabled;
static uint32_t sent, failed, last_report;

int mpu9250_CAN_Init(void)
{
    HAL_StatusTypeDef status = can_TelemetryInit();
    enabled = status == HAL_OK;
    sent = failed = 0;
    last_report = HAL_GetTick();
    term_printf("CAN init=%d bitrate=500000 ID=%x\r\n", (long)status, (unsigned)CAN_BOARD_ID);
    return enabled;
}

void mpu9250_CAN_Send(uint8_t kind, uint8_t sequence, mpu9250_Status status,
                      const mpu9250_Measurement *m)
{
    CAN_Message frame = {0};
    HAL_StatusTypeDef tx_status;
    uint32_t now;
    if (!enabled) return;
    frame.id = CAN_BOARD_ID;
    frame.len = 8;
    frame.format = CANStandard;
    frame.type = CANData;
    if (!mpu9250_CAN_Encode(kind, sequence, status, m, frame.data)) return;
    tx_status = can_WriteTimeout(&frame, 10);
    if (tx_status == HAL_OK) ++sent;
    else ++failed;
    now = HAL_GetTick();
    if ((uint32_t)(now - last_report) >= 1000u) {
        last_report = now;
        term_printf("CAN tx_ok=%u tx_fail=%u last=%d ESR=%x\r\n",
                    (unsigned)sent, (unsigned)failed, (long)tx_status,
                    (unsigned)can_TelemetryError());
    }
}
