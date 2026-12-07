/*
 * debug_task.c
 *
 *  Created on: Dec 1, 2026
 *      Author: lsyss
 */

#include "main.h"
#include "FreeRTOS.h"
#include "task.h"

void vDebug_Task(void *pvParameters)
{
	for(;;){
		HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
		vTaskDelay(pdMS_TO_TICKS(500));
	}
}
