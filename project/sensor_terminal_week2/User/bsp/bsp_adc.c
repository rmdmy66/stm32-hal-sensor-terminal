/*
 * bsp_adc.c
 *
 *  Created on: Nov 16, 2026
 *      Author: lsyss
 */

#include "bsp_adc.h"
#include "adc.h"
#include "tim.h"

#define ADC_BUF_LEN 256u                   /* DMA 缓冲区总点数 */
#define ADC_HALF_LEN (ADC_BUF_LEN / 2u)    /* 半区点数 = 128 */

/* 半区编号，避免代码里出现裸 0/1 */
#define ADC_SECT_A 0u                         /* 前半区 [0,128) */
#define ADC_SECT_B 1u                         /* 后半区 [128,256) */
#define ADC_TIMEOUT_MS 130u                   /* 半区128ms，多给2ms防止tick抖动 */

/* 一个半区从"写完通知"到"被 DMA 回头覆盖"的时间 */
#define ADC_SECT_MS    128u
#define ADC_TIMEOUT_MS (ADC_SECT_MS + 2u)     /* 留 2 ms 给 HAL tick 抖动 */

/* DMA 写入的内存，只在本文件可见，外部拿不到指针 */
static uint16_t adc_buf[ADC_BUF_LEN];

/* ---------- 中断侧记录 ---------- */
static volatile uint32_t sample_count;  /* 累计采样点数，每半区 +128 */
static volatile uint8_t  evt_sect;      /* 最新事件刚写完的是哪个半区 */
static volatile uint32_t evt_tick;      /* 最新事件发生的时刻 */
static volatile uint32_t evt_seq;       /* 事件总序号，每来一次 +1 */

/* ---------- 任务侧记录 ---------- */
static volatile uint32_t overwrite_count;  /* 积压导致的事件丢失次数 */
static volatile uint32_t discard_count;    /* 超时/被覆盖导致的样本丢弃次数 */
static uint32_t evt_done;                  /* 已处理到的事件序号 */

/*采集任务句柄*/
static TaskHandle_t xadc_task_handle;

//
//@作用：把 n 个原始采样换算成电压,同时更新最近一次的最小 / 最大值，供调试观察
//@参数：p - 统计数据的起始地址, n - 这段数据的元素个数
//@返回值：平均值（mV）
//
static uint32_t adc_avg(const uint16_t *p,uint32_t n)
{
	uint32_t sum = 0u;

	for (uint32_t i = 0u; i < n; i++)
	{
		/* 12 位原始值 → 0~3300 mV，加 2047 做四舍五入 */
		sum += ((uint32_t)p[i] * 3300u + 2047u) / 4095u;
	}
	return sum / n;
}

//
//@作用：查询 DMA 当前正在写哪个半区，查询 DMA 当前正在写哪个半区
//
static uint8_t adc_dma_sect(void)
{
	uint32_t cnt = __HAL_DMA_GET_COUNTER(hadc1.DMA_Handle); //返回的是还有多少字节没有写
	return (cnt > ADC_HALF_LEN) ? ADC_SECT_A : ADC_SECT_B;
}

//
//@作用：中断里的公共动作：登记事件 + 唤醒采集任务
//@参数：写哪个半区
//
static void adc_evt(uint8_t sect)
{
	evt_sect = sect;
	evt_tick = HAL_GetTick();

	sample_count += ADC_HALF_LEN;

	evt_seq ++;

	if(xadc_task_handle != NULL){
		BaseType_t xHigherPriorityTaskWoken = pdFALSE;
		vTaskNotifyGiveFromISR(xadc_task_handle, &xHigherPriorityTaskWoken);
		portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
	}
}

//
//@作用：初始化：清零所有状态 + ADC校准
//
void bsp_adc_init(void)
{
	sample_count = 0u;
	evt_sect = ADC_SECT_A;
	evt_tick = 0u;
	evt_seq = 0u;

	overwrite_count = 0u;
	discard_count =0u;
	evt_done = 0u;

	xadc_task_handle = NULL;

	/* ADC 自校准，必须在启动转换前完成 */
	(void) HAL_ADCEx_Calibration_Start(&hadc1);
}

//
//@作用：注册采集任务句柄
//
void bsp_adc_reg(TaskHandle_t handle)
{
	xadc_task_handle = handle;
}

//
//@作用：启动采集：先开 DMA（准备好接收），再开 TIM3 产生触发
//
void bsp_adc_start(void)
{
	(void)HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_buf, ADC_BUF_LEN);
	(void)HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1);
}

//
//@作用：前半区回调函数
//
void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *hadc)
{
	if (hadc->Instance == ADC1) adc_evt(ADC_SECT_A);
}

//
//@作用：后半区回调函数
//
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
	if (hadc->Instance == ADC1) adc_evt(ADC_SECT_B);
}

//
//@作用：取一个有效结果
//@返回值： 1 - p_mv有效 ， 0 - 无数据或本次数据丢失
//
uint8_t bsp_adc_poll(uint32_t *p_mv, uint32_t *p_tick)
{
	uint32_t seq,tick;
	uint8_t sect;
	uint32_t mv;

	/* 一次关中断把三个字段整体读出来，否则可能读到"新序号 + 旧半区"的错位组合 */
	taskENTER_CRITICAL();
	seq = evt_seq;
	sect = evt_sect;
	tick = evt_tick;
	taskEXIT_CRITICAL();

	if(seq == evt_done) return 0u;

	if((seq - evt_done) > 1u)
	{
		overwrite_count += (seq - evt_done - 1u);
	}

	/* 超时检测 */
	if ((HAL_GetTick() - tick) > ADC_TIMEOUT_MS) goto drop;
	/* 处理前已覆盖：DMA正在写这个半区 */
	if (adc_dma_sect() == sect) goto drop;

	/* 读取并换算 */
	mv = adc_avg(&adc_buf[(sect == ADC_SECT_B) ? ADC_HALF_LEN : 0u], ADC_HALF_LEN);

	/* 处理中被覆盖：读的过程中有没有新事件、有没有被绕回来覆盖 */
	if((evt_seq != seq) || (adc_dma_sect() ==sect)) goto drop;

	/* 全部校验通过，标记已处理并输出 */
	evt_done = seq;
	if(p_mv != NULL) *p_mv = mv;
	if(p_tick != NULL) *p_tick = tick;
	return 1u;

drop:
    discard_count ++;
    evt_done = seq;
    return 0u;
}

/* 累计采样点数，用于算采样率 */
uint32_t bsp_adc_samples(void){
	return sample_count;
}

/* 事件积压丢失次数 */
uint32_t bsp_adc_overwrites(void){
	return overwrite_count;
}

/* 样本级丢弃次数：超时、处理前被覆盖、处理中被覆盖 */
uint32_t bsp_adc_discards(void){
	return discard_count;
}
