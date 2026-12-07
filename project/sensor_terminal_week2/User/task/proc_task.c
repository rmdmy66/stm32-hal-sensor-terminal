/*
 * proc_task.c
 *
 *  Created on: Dec 1, 2026
 *      Author: lsyss
 */

#include "app_data.h"

//@作用：写快照的任务。阻塞等队列消息，按类型只更新快照对应字段
void vProc_Task(void *pvParameters)
{
	app_msg_t msg;

	for(;;){
		if(xQueueReceive(xapp_msg_queue, &msg, portMAX_DELAY) == pdPASS){
			xSemaphoreTake(xapp_snapshot_mutex,portMAX_DELAY);

			if(msg.kind == MSG_ADC){
				snapshot.adc_mv = msg.adc_mv;
			}
			else{
				snapshot.hum_x100 = msg.hum_x100;
				snapshot.temp_x100 = msg.temp_x100;
				snapshot.online = msg.online;
			}

			xSemaphoreGive(xapp_snapshot_mutex);
		}
	}
}
