/*
 * test_ringbuf.c
 *
 *  Created on: Nov 16, 2026
 *      Author: lsyss
 */

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "ringbuf.h"

static void test_basic(void)
{
	uint8_t storage[8];
	ringbuf_t rb;
	uint8_t out[8];

	ringbuf_init(&rb, storage, sizeof(storage));
	assert(ringbuf_count(&rb) == 0);
	assert(ringbuf_write(&rb, (const uint8_t *)"abc", 3) == 3);
	assert(ringbuf_count(&rb) == 3);
	memset(out,0,sizeof(out));
	assert(ringbuf_read(&rb, out, sizeof(out))==3);
	assert(memcmp(out,"abc",3) == 0);
	assert(ringbuf_count(&rb) == 0);
}

static void test_wrap(void)
{
	uint8_t storage[8];
	ringbuf_t rb;
	uint8_t out[8];
	uint8_t in[8] = {0,1,2,3,4,5,6,7};

	ringbuf_init(&rb, storage, sizeof(storage));
	assert(ringbuf_write(&rb, in, 6) == 6);
	assert(ringbuf_read(&rb, out, 6) == 6);
	assert(ringbuf_write(&rb, in, 6) == 6);
	assert(ringbuf_read(&rb, out, 6) == 6);
	assert(memcmp(out,in,6) == 0);
}

static void test_full_and_overflow(void)
{
	uint8_t storage[8];
	ringbuf_t rb;
	uint8_t out[8];
	uint8_t in[10] = {0};

	ringbuf_init(&rb, storage, sizeof(storage));
	assert(ringbuf_write(&rb, in, 8) == 8);
	assert(ringbuf_write(&rb, in, 1) == 0);
	assert(rb.overflow == 1);
	assert(ringbuf_read(&rb, out, sizeof(out)) == 8);
	assert(ringbuf_count(&rb) == 0);
}

int main(void)
{
	test_basic();
	test_wrap();
	test_full_and_overflow();
	printf("ALL RINGBUF TESTS PASSED\n");
	return 0;
}
