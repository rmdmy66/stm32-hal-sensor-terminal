/*
 * bsp_adc.h
 *
 *  Created on: Nov 16, 2026
 *      Author: lsyss
 */

#ifndef BSP_BSP_ADC_H_
#define BSP_BSP_ADC_H_

#include <stdint.h>

void bsp_adc_init(void);
void bsp_adc_poll(void);

uint32_t bsp_adc_sample_count(void);
uint32_t bsp_adc_overwrite_count(void);
uint32_t bsp_adc_get_avg_mv(void); // 最近一次平均电压，单位 mV

#endif /* BSP_BSP_ADC_H_ */
