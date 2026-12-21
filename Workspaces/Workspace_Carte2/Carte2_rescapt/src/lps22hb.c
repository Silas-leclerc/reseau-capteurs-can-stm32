/*
 * lps22hb.c
 *
 * Driver pour le capteur de pression LPS22HB (I2C)
 * Projet capteur - bus CAN, 3 cartes
 * Registres et formules vérifiés sur le datasheet LPS22HB (DocID027083 Rev 6)
 */

#include "lps22hb.h"

//========================================================================
//			CAPTEUR DE PRESSION LPS22HB
//========================================================================

// Adresse I2C sur 8 bits (déjà décalée, comme attendu par i2c1_ReadRegBuffer/WriteRegBuffer)
// SA0 = 1 (VDD) -> 0xBA   |   SA0 = 0 (GND) -> 0xB8   (Table 11 du datasheet)
// A VERIFIER selon le câblage de cette carte : si lps22hb_whoAmI() ne renvoie pas 0xB1,
// essayer l'autre valeur.
#define LPS22HB_I2C_ADDRESS		0xBA

// Si le LPS22HB de cette carte n'est pas câblé sur le bus I2C1, remplacer le préfixe
// "i2c1_" par celui du bus utilisé (i2c2_, i2c3_, ...) dans toutes les fonctions ci-dessous.

//=======================================================
//			ADRESSES DES REGISTRES (Table 16 du datasheet LPS22HB)
//=======================================================

#define	INTERRUPT_CFG	0x0B
#define	THS_P_L			0x0C
#define	THS_P_H			0x0D
#define	WHO_AM_I		0x0F
#define	CTRL_REG1		0x10
#define	CTRL_REG2		0x11
#define	CTRL_REG3		0x12
#define	FIFO_CTRL		0x14
#define	REF_P_XL		0x15
#define	REF_P_L			0x16
#define	REF_P_H			0x17
#define	RPDS_L			0x18
#define	RPDS_H			0x19
#define	RES_CONF		0x1A
#define	INT_SOURCE		0x25
#define	FIFO_STATUS		0x26
#define	STATUS_REG		0x27
#define	PRESS_OUT_XL	0x28
#define	PRESS_OUT_L		0x29
#define	PRESS_OUT_H		0x2A
#define	TEMP_OUT_L		0x2B
#define	TEMP_OUT_H		0x2C

//========================================================================
//			WHO AM I
//========================================================================
// Valeur attendue pour le LPS22HB : 0xB1 = 10110001b (§9.4)
// (different du LPS25HB qui renvoie 0xBD)
uint8_t lps22hb_whoAmI(void)
{
	uint8_t id;
	i2c1_ReadRegBuffer(LPS22HB_I2C_ADDRESS, WHO_AM_I, &id, 1);
	return id;
}

//========================================================================
//			CONFIGURATION
//========================================================================
void lps22hb_setup(void)
{
	uint8_t data;

	// CTRL_REG1 (§9.5) : sur le LPS22HB le bit7 est RESERVE (doit rester à 0) ;
	// il n'y a plus de bit PD séparé comme sur le LPS25HB. La mise en marche se fait
	// uniquement via ODR[2:0] (Table 17) : 000 = power-down/one-shot, 001 = 1 Hz, etc.
	// Ici : ODR=001 (1 Hz), EN_LPFP=0, BDU=0 (mise à jour continue), SIM=0
	data = 0x10;	// 0001 0000
	i2c1_WriteRegBuffer(LPS22HB_I2C_ADDRESS, CTRL_REG1, &data, 1);

	// RES_CONF (§9.14) : registre complètement différent de celui du LPS25HB.
	// Il n'y a plus d'AVGT/AVGP (moyennage) ; seul le bit0 (LC_EN, mode basse conso)
	// est utilisable, tout le reste doit rester à 0.
	data = 0x00;	// LC_EN=0 -> mode normal (bruit le plus faible)
	i2c1_WriteRegBuffer(LPS22HB_I2C_ADDRESS, RES_CONF, &data, 1);
}

//========================================================================
//			LECTURE PRESSION
//========================================================================
float lps22hb_getPressure(void)
{
	uint8_t data[3];
	float press;

	// Bit 0x80 sur l'adresse = auto-incrément -> les 3 octets en une seule transaction I2C
	// Psens = 4096 LSB/hPa (Table 3) -> Pression(hPa) = valeur brute / 4096 (Equation 2, §4.4)
	i2c1_ReadRegBuffer(LPS22HB_I2C_ADDRESS, (PRESS_OUT_XL | 0x80), data, 3);
	press = ((data[2] * 65536) + (data[1] * 256) + data[0]) / 4096.0f;

	return press;
}

//========================================================================
//			LECTURE TEMPERATURE
//========================================================================
float lps22hb_getTemperature(void)
{
	uint8_t data[2];
	int16_t raw;
	float temperature;

	// Les 2 octets sont lus en une seule transaction (auto-incrément)
	i2c1_ReadRegBuffer(LPS22HB_I2C_ADDRESS, (TEMP_OUT_L | 0x80), data, 2);

	raw = ((int16_t)data[1] << 8) | data[0];

	// Tsens = 100 LSB/°C (Table 3) -> T(°C) = valeur brute / 100
	// PAS de décalage de +42.5°C ici : cette formule était spécifique au LPS25HB.
	temperature = (float)raw / 100.0f;

	return temperature;
}
