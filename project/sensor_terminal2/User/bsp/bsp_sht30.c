/*
 * bsp_sht30.c
 *
 *  Created on: Nov 16, 2026
 *      Author: lsyss
 */

#include "bsp_sht30.h"
#include "i2c.h"

#define SHT30_ADDR  0x88u   /* 7位地址 0x44 左移1位后的8位地址 */

static uint32_t error_count;
static uint32_t retry_count;
static uint32_t crc_error_count;

//@作用：CRC校验函数，用来检查数据是否出错
//@参数：data - 要校验的数据的开头地址，len - 校验多少个字节
//@返回值：计算出来的校验值，和传感器的crc比对
static uint8_t sht30_crc8(const uint8_t *data,uint32_t len)
{
	uint8_t crc = 0xFFu;

	for (uint32_t i = 0; i < len; i++) {
	    crc ^= data[i];
	    for (uint8_t b = 0; b < 8u; b++) {
	        if ((crc & 0x80u) != 0u) {
	            crc = (uint8_t)((crc << 1) ^ 0x31u);
	        }
	        else {
	            crc = (uint8_t)(crc << 1);
	        }
	    }
	}
	return crc;
}

//@作用：初始化传感器
void bsp_sht30_init(void)
{
	error_count = 0;
	retry_count = 0;
	crc_error_count = 0;
}

//@作用：读一次传感器
uint8_t bsp_sht30_read(sht30_data_t *out)
{
	uint8_t cmd[2] = {0x2C, 0x06};
	uint8_t raw[6];
	HAL_StatusTypeDef st = HAL_ERROR; //记录每次 I2C 调用的结果，先给个 “失败” 初值。

	if (out == 0){
		return 0;
	}

	for(uint32_t attempt =0;attempt < 3u;attempt++)
	{
		st = HAL_I2C_Master_Transmit(&hi2c1,SHT30_ADDR, cmd, sizeof(cmd), 20);
		if(st == HAL_OK){
			HAL_Delay(20);
			st = HAL_I2C_Master_Receive(&hi2c1, SHT30_ADDR, raw, sizeof(raw), 20);
		}

		if(st == HAL_OK){
			if(sht30_crc8(&raw[0], 2) != raw[2] || sht30_crc8(&raw[3], 2) != raw[5])
			{
				crc_error_count++;
				retry_count++;
				continue;
			}

			uint16_t t_raw = ((uint16_t)raw[0] << 8) | raw[1];
			uint16_t h_raw = ((uint16_t)raw[3] << 8) | raw[4];

			out->temp_x100 = (int16_t)(-4500 + (int32_t)((17500u * t_raw) / 65535u));
			out->hum_x100 = (uint16_t)((10000u *h_raw) / 65535u);
			out->online =1;
			return 1;
		}

		retry_count++;
	}

	error_count++;
	out->online = 0;

	//尝试重新初始化I2C外设
	HAL_I2C_DeInit(&hi2c1);
	(void)HAL_I2C_Init(&hi2c1);

	return 0;
}

//@作用：记录出错次数
uint32_t bsp_sht30_error_count(void)
{
	return error_count;
}

//@作用：记录重试次数
uint32_t bsp_sht30_retry_count(void)
{
	return retry_count;
}

//@作用：记录校验出错次数
uint32_t bsp_sht30_crc_error_count(void)
{
	return crc_error_count;
}
