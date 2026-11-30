/*
 * bsp_adc.c
 *
 *  Created on: Nov 16, 2026
 *      Author: lsyss
 */

#include "bsp_adc.h"
#include "adc.h"
#include "tim.h"

#include <stdio.h>

#define ADC_BUF_LEN 256u
#define ADC_HALF_LEN (ADC_BUF_LEN / 2u)

static uint16_t adc_buf[ADC_BUF_LEN];
static volatile uint32_t half_events; //半满中断的次数
static volatile uint32_t full_events; //全满中断的次数
static volatile uint32_t sample_count; //一共采集的点数
static volatile uint32_t overwrite_count; //有多少次没有处理的数据
static volatile uint32_t latest_avg_mv; //最近一次处理得到的平均电压，单位 mV

//记录上次处理到第几次通知
static uint32_t half_seen;
static uint32_t full_seen;

//@作用：把原始值换算成电压
//@参数：p - 统计数据的起始地址, n - 这段数据的元素个数
static void adc_report(const uint16_t *p,uint32_t n)
{
	uint32_t min_mv = 0xFFFFFFFFu;
	uint32_t max_mv = 0;
	uint32_t sum_mv = 0;
	uint32_t avg_mv = 0;

	for (uint32_t i = 0 ;i < n;i++)
	{
		//换算式
		uint32_t mv = ((uint32_t)p[i] * 3300u + 2047u) / 4095u;
		if (mv < min_mv){
			min_mv = mv;
		}
		if (mv > max_mv){
			max_mv = mv;
		}
		sum_mv += mv;
	}

	avg_mv = sum_mv / n;
	latest_avg_mv = avg_mv;
	printf("adc min = %lu max = %lu avg = %lu mV\r\n",(unsigned long)min_mv,(unsigned long)max_mv,(unsigned long)avg_mv);
}

//@作用：初始化ADC采集
void bsp_adc_init(void)
{
	half_events = 0;
	full_events = 0;
	sample_count = 0;
	overwrite_count = 0;
	latest_avg_mv = 0;
	half_seen = 0;
	full_seen = 0;

	//@作用：ADC自校准
	(void)HAL_ADCEx_Calibration_Start(&hadc1);

	//@作用：启动DMA采集
	//@参数：adc - 哪个adc，pdata - 数据存到哪块内存，length - 搬运多少个单元
	(void)HAL_ADC_Start_DMA(&hadc1,(uint32_t *)adc_buf,ADC_BUF_LEN);

	//@作用：输出方波和触发ADC
	(void)HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1);
}

//@作用：半满时自动回调，增加半满次数，累计采样点
void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *hadc)
{
	if (hadc->Instance == ADC1){
		half_events ++;
		sample_count += ADC_HALF_LEN;
	}
}

//@作用：全满时自动回调
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
	if (hadc->Instance == ADC1){
		full_events ++;
		sample_count += ADC_HALF_LEN;
	}
}

//@作用：负责接收中断记录下来的ADC数据，用来换算并打印
void bsp_adc_poll(void)
{
	uint32_t h = half_events;
	uint32_t f = full_events;

	if(h != half_seen){
		if( (h - half_seen) > 1u){
			overwrite_count += (h - half_seen - 1u);
		}
		half_seen = h;
		adc_report(&adc_buf[0], ADC_HALF_LEN);
	}

	if (f != full_seen){
		if ((f - full_seen) > 1u){
			overwrite_count += (f - full_seen - 1u);
		}
		full_seen = f;
		adc_report(&adc_buf[ADC_HALF_LEN], ADC_HALF_LEN);
	}
}

//@返回值：一共采集了多少个点
uint32_t bsp_adc_sample_count(void)
{
	return sample_count;
}

//@返回值：一共有多少次事件的数据被覆盖掉
uint32_t bsp_adc_overwrite_count(void)
{
	return overwrite_count;
}

// 返回最近一次处理的平均电压，单位 mV；首次处理前返回 0
uint32_t bsp_adc_get_avg_mv(void)
{
	return latest_avg_mv;
}

