/*
 * comm_task.c
 *
 *  Created on: Dec 1, 2026
 *      Author: lsyss
 */
#include "main.h"
#include "app_data.h"
#include "bsp_uart.h"
#include "frame.h"

#define CMD_HEARTBEAT 0X01u //PC→MCU 心跳，MCU 回同序号
#define CMD_DATA 0X02u //MCU→PC 数据上报
#define DATA_LEN 12u //上报负载固定 12 字节
#define REPORT_MS 1000u //上报周期 1 秒

static uint8_t seq_out; //MCU 主动上报时用的序号，从 0 开始，每发一帧加 1，加到 255 后自动回 0

//@作用：按小端把 16 位拆成两字节写入 p[0]、p[1]
static void put_u16(uint8_t *p,uint16_t v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}

//@作用：加锁复制一份快照，把 5 个字段拼成 12 字节小端负载
//@参数：p - 12 字节缓冲，函数只往里写
static void build_payload(uint8_t *p)
{
	app_snapshot_t s; //快照的副本
	uint32_t tick; //当前毫秒数
	uint16_t flags; //状态位

	xSemaphoreTake(xapp_snapshot_mutex,portMAX_DELAY);
	s = snapshot;
	xSemaphoreGive(xapp_snapshot_mutex);

	tick = HAL_GetTick();
	flags = s.online ? 0x0001u : 0x0000u;

	put_u16(p + 0,(uint16_t)tick);
	put_u16(p + 2,(uint16_t)(tick >> 16));
	put_u16(p + 4,(uint16_t)s.adc_mv);
	put_u16(p + 6,(uint16_t)s.temp_x100);
	put_u16(p + 8,s.hum_x100);
	put_u16(p + 10,flags);
}

//@作用：在栈上开 73 字节缓冲，调 `frame_build` 组帧，成功后整帧塞进 TX 环形队列
//@参数：cmd - 命令字（0x01 心跳 / 0x02 上报）, seq - 序号，pl - 负载指针，心跳时传NULL，len - 负载长度，心跳时传0
static void send_frame(uint8_t cmd,uint8_t seq,const uint8_t *pl,uint8_t len)
{
	uint8_t buf[FRAME_OVERHEAD + FRAME_MAX_PAYLOAD];
	size_t n = frame_build(buf, sizeof(buf), cmd, seq, pl, len); //实际写了多少字节
	if(n > 0u)
	{
		(void) bsp_uart_write_frame(buf, (uint16_t)n);
	}
}

//@作用：串口收发
void vComm_Task(void *pvParameters)
{
	static frame_parser_t parser; //解析状态机，记住现在收到第几个字节了
	uint8_t rx[32]; //一次从串口取多少
	uint8_t pl[DATA_LEN]; //上报负载缓冲
	frame_t f; //解析出来的一帧存放处
	uint32_t last; //上次上报时候

	frame_parser_init(&parser);
	last = HAL_GetTick();

	for(;;){
		bsp_uart_poll(); //TX 队列里待发数据泵给 DMA，出错时重启 RX DMA
		uint32_t n = bsp_uart_read(rx, sizeof(rx));
		for(uint32_t i = 0u; i < n;i++)
		{
			if(frame_parser_feed(&parser, rx[i], &f) != FRAME_EVENT_OK)
			{
				continue;
			}
			if((f.cmd == CMD_HEARTBEAT) && (f.len == 0u))
			{
				send_frame(CMD_HEARTBEAT,f.seq,NULL,0u);
			}
		}
		if((HAL_GetTick() - last) >= REPORT_MS)
		{
			last += REPORT_MS;
			build_payload(pl);
			send_frame(CMD_DATA,seq_out++,pl,DATA_LEN);
		}
		vTaskDelay(pdMS_TO_TICKS(5));
	}
}

