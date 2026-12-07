/*
 * sensor_task.c
 *
 *  Created on: Dec 1, 2026
 *      Author: lsyss
 */
#include "main.h"
#include "app_data.h"
#include "bsp_sht30.h"

static volatile uint32_t sht_q_drop; //消息入队失败计数
static volatile uint32_t i2c_take_fail; //获取互斥锁失败计数

//@作用：每秒读一次 SHT30，读之前先拿 I2C 总线锁，结果打包成温湿度消息入队
void vSensor_Task (void *pvParameters)
{
	sht30_data_t d;
	app_msg_t msg;

	for(;;)
	{
		msg.kind = MSG_SHT30;
		msg.adc_mv = 0;
		msg.hum_x100 = 0;
		msg.online = 0;
		msg.temp_x100 = 0;

		//获取互斥锁，读取温湿度，传感器状态
		if (xSemaphoreTake(xapp_i2c_mutex,pdMS_TO_TICKS(200)) == pdPASS){
			if(bsp_sht30_read(&d)){
				msg.hum_x100 = d.hum_x100;
				msg.temp_x100 = d.temp_x100;
				msg.online = 1u;
			}
			xSemaphoreGive(xapp_i2c_mutex);
		}
		else{
			i2c_take_fail ++;
		}

		//把消息放入队列
		if(xQueueSend(xapp_msg_queue,&msg,0) != pdPASS){
			sht_q_drop ++;
		}

		vTaskDelay(pdMS_TO_TICKS(1000));
	}
}
