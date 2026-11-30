/*
 * bsp_uart.c
 *
 *  Created on: Nov 16, 2026
 *      Author: lsyss
 */
#include "bsp_uart.h"
#include "ringbuf.h"
#include "usart.h"

#include <string.h>

#define RX_DMA_SIZE   128u
#define RX_RING_SIZE  1024u
#define TX_RING_SIZE  512u
#define TX_BUF_SIZE   128u

static uint8_t rx_dma_buf[RX_DMA_SIZE];
static uint8_t rx_ring_storage[RX_RING_SIZE];
static uint8_t tx_ring_storage[TX_RING_SIZE];
static uint8_t tx_buf[TX_BUF_SIZE];

static ringbuf_t rx_ring;
static ringbuf_t tx_ring;
static volatile uint16_t rx_last_pos; //上一次复制到环形队列的位置
static volatile uint8_t tx_busy; //表示DMA当前是否正在发送，1 - 正在发送，0 - 发送空闲
static volatile uint8_t restart_pending; //接收出错后，需要重新启动 DMA 接收
static volatile uint32_t error_count; //记录串口错误次数

//@作用：初始化环形队列
void bsp_uart_init(void)
{
    ringbuf_init(&rx_ring, rx_ring_storage, RX_RING_SIZE);
    ringbuf_init(&tx_ring, tx_ring_storage, TX_RING_SIZE);
    rx_last_pos = 0;
    tx_busy = 0;
    restart_pending = 0;
    error_count = 0;

    //启动 USART1 的 DMA 接收，数据写进 `rx_dma_buf`，最多 128 字节，并在总线空闲、半满、全满时通知回调
    if (HAL_UARTEx_ReceiveToIdle_DMA(&huart1, rx_dma_buf, RX_DMA_SIZE) != HAL_OK) {
        error_count++;
        restart_pending = 1;
    }
}

//@作用：把DMA新收到的数据，从从 `rx_dma_buf` 复制到 `rx_ring`，记住复制到了哪里
//@参数：pos - DMA当前要写到的位置，event - DMA触发回调的原因（半满/全满/其他）
static void uart_push_dma_pos(uint16_t pos, uint32_t event)
{
    uint16_t half = RX_DMA_SIZE / 2u;

    //情况1：TC - DMA写满一整圈
    if (event == HAL_UART_RXEVENT_TC) {
        pos = RX_DMA_SIZE;
        if (rx_last_pos < pos) {
            ringbuf_write(&rx_ring, &rx_dma_buf[rx_last_pos],(uint32_t)(pos - rx_last_pos));
        }
        //上一次也到了128，绕回写满
        else {
            ringbuf_write(&rx_ring, &rx_dma_buf[0], RX_DMA_SIZE);
        }
    }

    //情况2：HT - DMA写满前一半
    else if(event == HAL_UART_RXEVENT_HT){
    	pos = half;
    	if (rx_last_pos < pos){
    		ringbuf_write(&rx_ring, &rx_dma_buf[rx_last_pos],(uint32_t)(pos - rx_last_pos));
    	}
    	//先补上上一圈的后半段，再复制新一圈的前半段
    	else{
    		if(rx_last_pos < RX_DMA_SIZE){
    			ringbuf_write(&rx_ring, &rx_dma_buf[rx_last_pos], (uint32_t)(RX_DMA_SIZE - rx_last_pos));
    		}
    		ringbuf_write(&rx_ring, &rx_dma_buf[0], (uint32_t)pos);
    	}
    }

    //情况3：IDLE:不固定pos
    //pos = last，表示没有新数据，直接返回
    else{
    	if(pos == rx_last_pos){
    		return;
    	}
    	if(pos > rx_last_pos){
    		ringbuf_write(&rx_ring, &rx_dma_buf[rx_last_pos], (uint32_t)(pos - rx_last_pos));
    	}
    	else{
    		ringbuf_write(&rx_ring, &rx_dma_buf[rx_last_pos],(uint32_t)(RX_DMA_SIZE - rx_last_pos));
    		if(pos > 0u){
    			ringbuf_write(&rx_ring, &rx_dma_buf[0], (uint32_t)pos);
    		}
    	}
    }

    rx_last_pos = pos;
}

//@作用：HAL 在 IDLE、半传输、传输完成时都会调用这个回调
//@参数：huart - 哪个串口触发的事件 , SIZE - DMA当前位置：IDLE - 当前位置， HT/TC - 半/全长度
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart,uint16_t Size)
{
	if (huart->Instance == USART1){
		uart_push_dma_pos(Size, (uint32_t)HAL_UARTEx_GetRxEventType(huart));
	}
}

//@作用：HAL在串口出故障时调用的急救程序
void HAL_UART_Errorcallback(UART_HandleTypeDef *huart)
{
	if(huart->Instance != USART1){
		return;
	}

	error_count++;
	rx_last_pos = 0;

	//TX 错误时 HAL 可能已经中止发送，清掉 busy 让主循环重新泵队列
	if(huart->gState == HAL_UART_STATE_READY){
		tx_busy = 0;
	}

	//接收是否需要重启
	if (huart->RxState == HAL_UART_STATE_READY){
		if(HAL_UARTEx_ReceiveToIdle_DMA(&huart1, rx_dma_buf, RX_DMA_SIZE) != HAL_OK){
			restart_pending = 1;
		}
	}
	else{
		restart_pending = 1;
	}
}

//@作用：发送完回调函数，通知可以发下一批
void HAL_UART_TxCpltcallback(UART_HandleTypeDef *huart)
{
	if (huart->Instance == USART1){
		tx_busy = 0;
	}
}

//@作用：检查接收队列是否需要重启，发送队列是否需要发送
void bsp_uart_poll(void)
{
	if (restart_pending){
		if (HAL_UARTEx_ReceiveToIdle_DMA(&huart1, rx_dma_buf, RX_DMA_SIZE) == HAL_OK){
			restart_pending = 0;
		}
	}

	if(!tx_busy){
		uint32_t n = ringbuf_read(&tx_ring,tx_buf,TX_BUF_SIZE);
		if(n > 0u){
			tx_busy = 1;
			if (HAL_UARTEx_ReceiveToIdle_DMA(&huart1, tx_buf, (uint16_t)n) != HAL_OK){
				tx_busy = 0;
				error_count++;
			}
		}
	}
}

//@作用：测试所用的回显函数
void bsp_uart_echo_poll(void)
{
	uint8_t buf[64];
	uint32_t n = ringbuf_read(&rx_ring,buf,sizeof(buf));
	if(n > 0u){
		(void)bsp_uart_write(buf, n);
	}
}

//@作用：把数据放到发送队列
//@参数：data - 要发送的数据，len - 数据长度
uint32_t bsp_uart_write(const uint8_t *data,uint32_t len)
{
	return ringbuf_write(&tx_ring,data,len);
}

//@作用：等待数据发完
void bsp_uart_flush(void)
{
	uint32_t start = HAL_GetTick();

	while ((ringbuf_count(&tx_ring) > 0u || tx_busy) && (HAL_GetTick() -start < 1000u)){
		bsp_uart_poll();
	}
}

//@作用：从队列里接收数据
uint32_t bsp_uart_read(uint8_t *dst,uint32_t len)
{
	return ringbuf_read(&rx_ring, dst, len);
}

//@作用：查看还有多少数据没搬运
uint32_t bsp_uart_available(void)
{
	return ringbuf_count(&rx_ring);
}

//@作用：查看接收丢失了多少数据
uint32_t bsp_uart_rx_overflow_count(void)
{
	return rx_ring.overflow;
}

//@作用：查看发送丢失了多少数据
uint32_t bsp_uart_tx_overflow_count(void)
{
	return tx_ring.overflow;
}

//@作用：查看硬件错了多少次
uint32_t bsp_uart_error_count(void)
{
	return error_count;
}
