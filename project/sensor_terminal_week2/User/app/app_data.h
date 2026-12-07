/*
 * app_data.h
 *
 *  Created on: Dec 1, 2026
 *      Author: lsyss
 */

#ifndef APP_APP_DATA_H_
#define APP_APP_DATA_H_

#include <stdint.h>
#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"

/* 消息类型：区分消息来自ADC还是SHT30 */
typedef enum{
	MSG_ADC = 0,
	MSG_SHT30
}app_msg_kind_t;

/* 任务间通过队列传递的一条消息 */
typedef struct{
	app_msg_kind_t kind;
	uint32_t adc_mv;
	int16_t temp_x100;
	uint16_t hum_x100;
	uint8_t online;
}app_msg_t;

/* 供显示、通信读取的最新数据快照 */
typedef struct{
	uint32_t adc_mv;
	int16_t temp_x100;
	uint16_t hum_x100;
	uint8_t online;
}app_snapshot_t;

extern app_snapshot_t snapshot;
/* 队列和两把互斥量的句柄，实体定义在 app.c */
extern QueueHandle_t xapp_msg_queue;
extern SemaphoreHandle_t xapp_snapshot_mutex;
extern SemaphoreHandle_t xapp_i2c_mutex;

/* 创建队列、互斥量和全部任务，调度器启动前调用 */
void app_objects_init(void);

#endif /* APP_APP_DATA_H_ */
