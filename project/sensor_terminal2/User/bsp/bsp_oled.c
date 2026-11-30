/*
 * bsp_oled.c
 *
 *  Created on: Nov 30, 2026
 *      Author: lsyss
 */

#include "bsp_oled.h"
#include "i2c.h"
#include <stdio.h>
#include <string.h>

#define OLED_ADDR 0x78u

/* 帧缓冲：128列 x 8页(64行/8) = 1024字节，每个字节管8个像素 */
static uint8_t fb[1024];

/* 发命令（0x00前缀表示命令） */
static void oled_cmd(uint8_t c)
{
	uint8_t buf[2] = {0x00,c};
	HAL_I2C_Master_Transmit(&hi2c1, OLED_ADDR, buf,2,50);
}

//@作用：初始化序列
void bsp_oled_init(void)
{
	HAL_Delay(100);
	oled_cmd(0xAE);        /* 关显示 */
	oled_cmd(0xD5); oled_cmd(0x80);
	oled_cmd(0xA8); oled_cmd(0x3F);
	oled_cmd(0xD3); oled_cmd(0x00);
	oled_cmd(0x40);
	oled_cmd(0x8D); oled_cmd(0x14);
	oled_cmd(0xA1);
	oled_cmd(0xC8);
	oled_cmd(0xDA); oled_cmd(0x12);
	oled_cmd(0x81); oled_cmd(0xCF);
	oled_cmd(0xD9); oled_cmd(0xF1);
	oled_cmd(0xDB); oled_cmd(0x40);
	oled_cmd(0xA4);
	oled_cmd(0xA6);
	oled_cmd(0xAF);        /* 开显示 */
}

/* 5x8 点阵字体，只做数字和少数字符（够用） */
static const uint8_t font[][5] = {
    {0x3E,0x51,0x49,0x45,0x3E},  /* 0 */
    {0x00,0x42,0x7F,0x40,0x00},  /* 1 */
    {0x42,0x61,0x51,0x49,0x46},  /* 2 */
    {0x21,0x41,0x45,0x4B,0x31},  /* 3 */
    {0x18,0x14,0x12,0x7F,0x10},  /* 4 */
    {0x27,0x45,0x45,0x45,0x39},  /* 5 */
    {0x3C,0x4A,0x49,0x49,0x30},  /* 6 */
    {0x01,0x71,0x09,0x05,0x03},  /* 7 */
    {0x36,0x49,0x49,0x49,0x36},  /* 8 */
    {0x06,0x49,0x49,0x29,0x1E},  /* 9 */
    {0x00,0x36,0x36,0x00,0x00},  /* .  (index 10) */
    {0x40,0x7E,0x40,0x40,0x00},  /* T  简化 */
    {0x7F,0x48,0x48,0x48,0x30},  /* H  简化 */
    {0x7F,0x09,0x09,0x09,0x06},  /* P  简化，用作 % 占位 */
};

/* 在页模式写一个字符到 (x, y页) */
static void oled_char(uint8_t x, uint8_t page, uint8_t idx)
{
    uint32_t pos = (uint32_t)page * 128u + x;
    for (uint8_t i = 0; i < 5u; i++) {
        if (pos + i < 1024u) fb[pos + i] = font[idx][i];
    }
}

/* 把整数拆成数字字符显示 */
static void oled_num(uint8_t x, uint8_t page, int32_t v)
{
    char s[8];
    snprintf(s, sizeof(s), "%ld", (long)v);
    uint8_t px = x;
    for (uint8_t i = 0; s[i] && px < 123; i++) {
        if (s[i] >= '0' && s[i] <= '9') {
            oled_char(px, page, (uint8_t)(s[i] - '0'));
        } else if (s[i] == '.') {
            oled_char(px, page, 10);
        } else if (s[i] == '-') {
            fb[(uint32_t)page * 128u + px]     = 0x08;
            fb[(uint32_t)page * 128u + px + 1] = 0x08;
            fb[(uint32_t)page * 128u + px + 2] = 0x08;
            px += 3; continue;
        }
        px += 6;
    }
}

/* 把帧缓冲整屏推给 OLED（1024字节+1控制字节） */
static void oled_flush(void)
{
    uint8_t buf[1 + 128];
    buf[0] = 0x40;   /* 0x40 前缀表示"接下来都是显示数据" */

    oled_cmd(0x21); oled_cmd(0); oled_cmd(127);   /* 列范围 */
    oled_cmd(0x22); oled_cmd(0); oled_cmd(7);     /* 页范围 */

    for (uint8_t p = 0; p < 8; p++) {
        memcpy(&buf[1], &fb[p * 128], 128);
        HAL_I2C_Master_Transmit(&hi2c1, OLED_ADDR, buf, 129, 100);
    }
}

void bsp_oled_clear(void)
{
    memset(fb, 0, sizeof(fb));
    oled_flush();
}

//@作用：显示：ADC电压 + 温度 + 湿度
//@参数：mv - ADC电压，temp_x100 - 温度，hum_x100 - 湿度
void bsp_oled_show(uint32_t mv,int16_t temp_x100,uint16_t hum_x100)
{
	memset(fb,0,sizeof(fb));

	/* 第0页：电压 */
	oled_num(0, 0, (int32_t)mv);

	/* 第2页：温度 */
	int32_t t = temp_x100;
	if(t < 0){
		fb[2 * 128] = 0x08; fb[2*128+1] = 0x08; fb[2*128+2] = 0x08;
		t = -t;
		oled_num(4, 2, t / 100);
    }
	else {
		oled_num(0, 2, t / 100);
	}

	/* 第4页：湿度 */
	oled_num(0, 4, (int32_t)(hum_x100 / 100));

	oled_flush();
}
