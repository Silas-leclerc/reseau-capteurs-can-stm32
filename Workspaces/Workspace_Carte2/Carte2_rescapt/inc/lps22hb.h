
/*
 * lps22hb.h
 *
 *  Created on: Nov 17, 2017
 *      Author: kerhoas
 */

#ifndef INC_LPS22HB_H_
#define INC_LPS22HB_H_


#include "drv_i2c.h"


uint8_t lps22hb_whoAmI();
void lps22hb_setup();
float lps22hb_getPressure();
float lps22hb_getTemperature();


#endif /* INC_LPS22HB_H_ */
