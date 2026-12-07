/*
 * disp_task.c
 *
 *  Created on: Dec 1, 2026
 *      Author: lsyss
 */

#include "app_data.h"
#include "bsp_oled.h"

static volatile uint32_t i2c_take_fail; //获取互斥锁失败计数

//@作用：从快照复制一份本地数据，拿 I2C 锁刷 OLED
void vDisp_Task(void *pvParameters){
	app_snapshot_t local;

	for(;;){
		xSemaphoreTake(xapp_snapshot_mutex,portMAX_DELAY);
		local = snapshot;
		xSemaphoreGive(xapp_snapshot_mutex);

		if(xSemaphoreTake(xapp_i2c_mutex,pdMS_TO_TICKS(200))){
			bsp_oled_show(local.adc_mv, local.temp_x100, local.hum_x100);
			xSemaphoreGive(xapp_i2c_mutex);
		}
		else{
			i2c_take_fail ++;
		}

		vTaskDelay(pdMS_TO_TICKS(500));
	}
}
