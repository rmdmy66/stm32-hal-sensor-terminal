/*
 * ringbuf.c
 *
 *  Created on: Nov 16, 2026
 *      Author: lsyss
 */
#include "ringbuf.h"

#if defined(__GNUC__) && defined(__arm__)
#define RB_BARRIER() __asm volatile("dmb" ::: "memory")
#elif defined(__GNUC__)
#define RB_BARRIER() __asm volatile("" ::: "memory")
#elif defined(_MSC_VER)
#include <intrin.h>
#define RB_BARRIER() _ReadWriteBarrier()
#else
#define RB_BARRIER() ((void)0)
#endif

//@作用：初始化环形队列
//@参数：rb - 环形队列结构体，storage - 环形队列真正存数据的地方，size - 数组长度
void ringbuf_init(ringbuf_t *rb,uint8_t *storage,uint32_t size)
{
	if(rb == 0 || storage == 0 || size == 0u){
		return;
	}
	rb->buf = storage;
	rb->size = size;
	rb->head = 0; //下一次写入数据的位置
	rb->tail = 0; //下一次读出数据的位置
	rb->overflow = 0;
}

//@返回值：当前队列里还有多少个字节没被读取
uint32_t ringbuf_count(const ringbuf_t *rb)
{
	return rb->head - rb->tail;
}

//@作用：把data中的len个字节写入队列
//@返回值：实际写进去了多少个字节
uint32_t ringbuf_write(ringbuf_t *rb,const uint8_t *data,uint32_t len)
{
	uint32_t free_space;

	if(rb == 0 || data == 0 || len == 0u){
		return 0;
	}

	free_space = rb->size - (rb->head - rb->tail);
	if(len > free_space){
		rb->overflow += len - free_space;
		len = free_space;
	}

	for (uint32_t i = 0;i < len;i++){
		rb->buf[(rb->head + i) & (rb->size -1u)] = data[i];
	}

	RB_BARRIER();
	rb->head += len;
	return len;
}

//@作用：从队列读取数据到data，最多读取len个字节
//@返回值：实际读取到的字节量
uint32_t ringbuf_read(ringbuf_t *rb,uint8_t *data,uint32_t len)
{
	uint32_t available;

	if(rb == 0 || data == 0 || len == 0u){
		return 0;
	}

	available = rb->head -rb->tail;
	if(len > available){
		len = available;
	}

	for(uint32_t i = 0;i < len;i++){
		data[i] = rb->buf[(rb->tail + i) & (rb->size - 1u)];
	}

	RB_BARRIER();
	rb->tail += len;
	return len;
}


//@返回值：环形队列还有多少空闲量
uint32_t ringbuf_space(const ringbuf_t *rb)
{
	return rb->size - (rb->head - rb->tail);
}
