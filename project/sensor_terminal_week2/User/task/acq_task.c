/*
 * acq_task.c
 *
 *  Created on: Dec 1, 2026
 *      Author: lsyss
 */

#include "main.h"
#include "app_data.h"
#include "bsp_adc.h"

/* 队列满导致的消息丢弃次数 */
static volatile uint32_t adc_q_drop;

uint32_t acq_drop(void)
{
	return adc_q_drop;
}

//@作用：处理 DMA 半满 / 全满事件，取最近平均电压，打包成 ADC 消息发进队列
void vAcq_Task(void *pvParameters)
{
	app_msg_t msg;
	uint32_t mv;

	for(;;)
	{
		ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

		while (bsp_adc_poll(&mv,NULL) != 0u)
		{
			msg.kind = MSG_ADC;
			msg.adc_mv = mv;
			msg.hum_x100 = 0;
			msg.online = 1u;
			msg.temp_x100 = 0;

			if(xQueueSend(xapp_msg_queue,&msg,0) != pdPASS){
				adc_q_drop ++;
			}
		}
	}
}
