/*
 * app.c
 *
 *  Created on: Dec 1, 2026
 *      Author: lsyss
 */

#include "app_data.h"
#include "task.h"

#include "acq_task.h"
#include "comm_task.h"
#include "disp_task.h"
#include "sensor_task.h"
#include "proc_task.h"
#include "debug_task.h"

#include "bsp_adc.h"

app_snapshot_t snapshot;

QueueHandle_t xapp_msg_queue;
SemaphoreHandle_t xapp_snapshot_mutex;
SemaphoreHandle_t xapp_i2c_mutex;

void app_objects_init(void)
{
	xapp_msg_queue = xQueueCreate(8,sizeof(app_msg_t));
	xapp_snapshot_mutex = xSemaphoreCreateMutex();
	xapp_i2c_mutex = xSemaphoreCreateMutex();

	snapshot.adc_mv = 0u;
	snapshot.hum_x100 = 0;
	snapshot.temp_x100 = 0u;
	snapshot.online = 0;

	if(xapp_msg_queue != 0 && xapp_snapshot_mutex != 0 && xapp_i2c_mutex != 0)
	{
		TaskHandle_t xacq_handle = NULL;

		xTaskCreate(vComm_Task, "comm", 128, NULL, 2, NULL);
		xTaskCreate(vAcq_Task, "acq", 128, NULL, 4, &xacq_handle);
		xTaskCreate(vSensor_Task, "sensor", 128, NULL, 2, NULL);
		xTaskCreate(vProc_Task, "proc", 128, NULL, 2, NULL);
		xTaskCreate(vDisp_Task, "disp", 128, NULL, 2, NULL);

		bsp_adc_reg(xacq_handle);
	}

	xTaskCreate(vDebug_Task, "debug", 128, NULL, 1, NULL);
}
