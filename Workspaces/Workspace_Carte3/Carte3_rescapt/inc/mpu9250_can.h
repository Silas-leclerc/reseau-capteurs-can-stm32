#ifndef MPU9250_CAN_H
#define MPU9250_CAN_H
#include <stdint.h>
#include "mpu9250.h"
#include "config.h"
/* Toutes les trames de la carte portent l'ID standard CAN_BOARD_ID (0x002).
 * Le type de mesure est dans le quartet haut de l'octet 1. */
#define MPU9250_CAN_ACCEL 1u
#define MPU9250_CAN_GYRO  2u
#define MPU9250_CAN_ATTITUDE 3u
#define MPU9250_CAN_ENCODING_ERROR 10u
/* DLC=8: sequence, (type<<4)|statut, X lo/hi, Y lo/hi, Z lo/hi.
 * Entree gyro en rad/s ; transport conserve a 0.1 deg/s pour compatibilite.
 * Unites CAN: 0.001 g ; 0.1 deg/s ; 0.25 uT (MAG inactif). Axes natifs.
 * Un statut non nul invalide les 6 octets d'axes (mis a zero).
 * 1 si type/pointeurs valides, 0 sinon. Pas d'acces materiel. */
int mpu9250_CAN_Encode(uint8_t kind, uint8_t sequence, mpu9250_Status status,
                       const mpu9250_Measurement *m, uint8_t payload[8]);
/* Application: init puis envois sequentiels depuis main, jamais en ISR. */
int mpu9250_CAN_Init(void);
void mpu9250_CAN_Send(uint8_t kind, uint8_t sequence, mpu9250_Status status,
                      const mpu9250_Measurement *m);
#endif
