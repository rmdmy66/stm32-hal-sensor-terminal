/*
 * bsp_oled.h
 *
 *  Created on: Nov 30, 2026
 *      Author: lsyss
 */

#ifndef BSP_BSP_OLED_H_
#define BSP_BSP_OLED_H_

#include <stdint.h>

void bsp_oled_init(void);
void bsp_oled_clear(void);
void bsp_oled_show(uint32_t mv,int16_t temp_x100,uint16_t hum_x100);

#endif /* BSP_BSP_OLED_H_ */
