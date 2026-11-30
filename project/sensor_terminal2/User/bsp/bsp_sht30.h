/*
 * bsp_sht30.h
 *
 *  Created on: Nov 16, 2026
 *      Author: lsyss
 */

#ifndef BSP_BSP_SHT30_H_
#define BSP_BSP_SHT30_H_

#include <stdint.h>

typedef struct{
	int16_t temp_x100;
	uint16_t hum_x100;
	uint8_t online; //传感器是否在线：0 - 掉线，1 - 在线
}sht30_data_t;

void bsp_sht30_init(void);
uint8_t bsp_sht30_read(sht30_data_t *out);

uint32_t bsp_sht30_error_count(void);
uint32_t bsp_sht30_retry_count(void);
uint32_t bsp_sht30_crc_error_count(void);

#endif /* BSP_BSP_SHT30_H_ */
