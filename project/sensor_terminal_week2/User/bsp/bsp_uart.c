/*
 * bsp_uart.c
 *
 *  Created on: Nov 16, 2026
 *      Author: lsyss
 */
#include "bsp_uart.h"
#include "ringbuf.h"
#include "usart.h"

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
static volatile uint16_t tx_len; //tx中待发的字节量 0=空闲，>0=正在发的字节数
static volatile uint32_t tx_err; //发送失败/整帧拒绝的总次数

//@作用：初始化环形队列
void bsp_uart_init(void)
{
    ringbuf_init(&rx_ring, rx_ring_storage, RX_RING_SIZE);
    ringbuf_init(&tx_ring, tx_ring_storage, TX_RING_SIZE);

    rx_last_pos = 0;
    tx_len = 0u;
    tx_err = 0u;

    //启动 USART1 的 DMA 接收，数据写进 `rx_dma_buf`，最多 128 字节
    (void)HAL_UARTEx_ReceiveToIdle_DMA(&huart1, rx_dma_buf, RX_DMA_SIZE);
}

//@作用：把DMA新收到的数据，从从 `rx_dma_buf` 复制到 `rx_ring`，记住复制到了哪里
//@参数：pos - DMA当前要写到的位置，event - DMA触发回调的原因（半满/全满/其他）
static void uart_rx_copy(uint16_t pos)
{
    if (pos == rx_last_pos)  return;

    if (pos > rx_last_pos)
    {
    	ringbuf_write(&rx_ring,&rx_dma_buf[rx_last_pos], (uint32_t)(pos - rx_last_pos));
    }
    else{
    	ringbuf_write(&rx_ring, &rx_dma_buf[rx_last_pos], (uint32_t)(RX_DMA_SIZE - rx_last_pos));
    	if(pos > 0){
    		ringbuf_write(&rx_ring, &rx_dma_buf[0], (uint32_t)pos);
    	}
    }
    rx_last_pos = pos;
}

//@作用：HAL 在 IDLE、半传输、传输完成时都会调用这个回调
//@参数：huart - 哪个串口触发的事件 , SIZE - DMA当前位置：IDLE - 当前位置， HT/TC - 半/全长度
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
	if (huart->Instance == USART1)
	{
		uart_rx_copy(Size);
	}
}

//@作用：HAL在串口出故障时调用的急救程序
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
	if(huart->Instance != USART1) return;

	rx_last_pos = 0u; /* 位置不可信，重新对齐 */

	//TX 错误时 HAL 可能已经中止发送，放行重发
	if(huart->gState == HAL_UART_STATE_READY){
		tx_len = 0u;
		tx_err ++;
	}
}

//@作用：发送完回调函数，通知可以发下一批
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
	if (huart->Instance == USART1){
		tx_len = 0u; /* 发完了，等下一批 */
	}
}

//@作用：检查接收队列是否需要重启，发送队列是否需要发送
void bsp_uart_poll(void)
{
	// 1.RX 不在接收状态就重启；正常时一直是 BUSY_RX，不会重复启动
	if(huart1.RxState != HAL_UART_STATE_BUSY_RX){
		(void)HAL_UARTEx_ReceiveToIdle_DMA(&huart1, rx_dma_buf, RX_DMA_SIZE);
	}

	// 2. tx_len > 0 说明上一批还没发完
	if (tx_len > 0u) return;

	// 3.取一批，发送期间 tx_buf 不会被改写
	tx_len = (uint16_t)ringbuf_read(&tx_ring, tx_buf, TX_BUF_SIZE);
	if(tx_len == 0u) return;

	// 4. 启动 DMA，失败就明确丢弃并计数
	if(HAL_UART_Transmit_DMA(&huart1, tx_buf, tx_len) != HAL_OK)
	{
		tx_len = 0u;
		tx_err++;
	}
}

//@作用：整帧入队：空间不够整帧拒绝
uint32_t bsp_uart_write_frame(const uint8_t *frame,uint16_t len)
{
	if((frame == NULL) || (len == 0u)) return 0u;

	if(ringbuf_space(&tx_ring) < (uint32_t)len)
	{
		tx_err++;
		return 0u;
	}

	if(ringbuf_write(&tx_ring, frame, (uint32_t)len) != (uint32_t)len)
	{
		tx_err++;
		return 0u;
	}
	return len;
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

//@作用：查看硬件错了多少次
uint32_t bsp_uart_err_count(void)
{
	return tx_err;
}
