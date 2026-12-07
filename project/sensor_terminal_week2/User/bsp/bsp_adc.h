/*
 * bsp_adc.h
 *
 *  Created on: Nov 16, 2026
 *      Author: lsyss
 */

#ifndef BSP_BSP_ADC_H_
#define BSP_BSP_ADC_H_

#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"

/* 初始化：只做自校准和清零，不启动采集 */
void bsp_adc_init(void);

/* 注册采集任务句柄，必须在创建任务之后、启动采集之前调用 */
void bsp_adc_reg(TaskHandle_t handle);

/*启动DMA采集和TIM3触发*/
void bsp_adc_start(void);

/* 取一个有效结果：返回 1 表示取到，0 表示无新数据或数据已失效 */
uint8_t bsp_adc_poll(uint32_t *p_mv, uint32_t *p_tick);


/* 累计采样点数，用于算采样率 */
uint32_t bsp_adc_samples(void);

/* 事件积压丢失次数 */
uint32_t bsp_adc_overwrites(void);

/* 样本级丢弃次数：超时、处理前被覆盖、处理中被覆盖 */
uint32_t bsp_adc_discards(void);

#endif /* BSP_BSP_ADC_H_ */
