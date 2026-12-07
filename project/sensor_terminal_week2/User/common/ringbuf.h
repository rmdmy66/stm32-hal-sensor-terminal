/*
 * ringbuf.h
 *
 *  Created on: Nov 16, 2026
 *      Author: lsyss
 */

#ifndef INC_RINGBUF_H_
#define INC_RINGBUF_H_


#include <stdint.h>

typedef struct{
	uint8_t *buf;
	uint32_t size;
	volatile uint32_t head;
	volatile uint32_t tail;
	volatile uint32_t overflow;
}ringbuf_t;

void ringbuf_init(ringbuf_t *rb,uint8_t *storage,uint32_t size);
uint32_t ringbuf_write(ringbuf_t *rb,const uint8_t *data,uint32_t len);
uint32_t ringbuf_read(ringbuf_t *rb,uint8_t *data,uint32_t len);
uint32_t ringbuf_count(const ringbuf_t *rb);
uint32_t ringbuf_space(const ringbuf_t *rb);

#if defined(__arm__)
#define RB_BARRIER() __asm volatile("dmb" ::: "memory")
#else
#define RB_BARRIER() __asm volatile("" ::: "memory")
#endif

#endif /* INC_RINGBUF_H_ */
