/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "adc.h"
#include "dma.h"
#include "i2c.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include "bsp_uart.h"
#include "bsp_adc.h"
#include "bsp_sht30.h"
#include "bsp_oled.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
static uint32_t last_rate_tick; //上一次统计的时间
static uint32_t last_rate_samples; //上一次统计时累计采了多少个点
static uint32_t last_sht_tick; //上一次使用传感器的时间
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_DMA_Init();
  MX_ADC1_Init();
  MX_USART1_UART_Init();
  MX_TIM3_Init();
  MX_I2C1_Init();
  /* USER CODE BEGIN 2 */
  bsp_uart_init();
  bsp_adc_init();
  bsp_sht30_init();
  bsp_oled_init();

  setvbuf(stdout,NULL,_IONBF,0);
  printf("\r\nboot f103 hal\r\n");
  bsp_uart_flush();

  uint32_t last = 0;

  last_rate_tick = HAL_GetTick();
  last_rate_samples = bsp_adc_sample_count();
  last_sht_tick = HAL_GetTick();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
	  bsp_uart_poll();
	  bsp_uart_echo_poll();
	  bsp_adc_poll();

	  static uint32_t last_key = 0;
	  static uint8_t key_prev = 1;
	  uint8_t key_now = (HAL_GPIO_ReadPin(KEY_GPIO_Port, KEY_Pin) == GPIO_PIN_RESET) ? 0u : 1u;

	  if ((key_prev == 1u && key_now == 0u) && (HAL_GetTick() - last_key > 20u))
	  {
		  last_key = HAL_GetTick();
		  printf("key pressed\r\n");
	  }
	  key_prev = key_now;

	  if((HAL_GetTick() - last) >= 500u)
	  {
		  last += 500u;
		  HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
		  printf("tick = %lu\r\n",(unsigned long)HAL_GetTick());
	  }

	  if((HAL_GetTick() - last_rate_tick) >= 10000u){
		  uint32_t now = HAL_GetTick();
		  uint32_t samples = bsp_adc_sample_count();
		  uint32_t ds = samples - last_rate_samples; //新增的点数
		  uint32_t dt = now - last_rate_tick; //这期间消耗的时间
		  uint32_t hz = (ds * 1000u) /dt; //计算采样率

		  printf("adc_rate = %lu HZ,overwrite = %lu \r\n",(unsigned long)hz,(unsigned long)bsp_adc_overwrite_count());

		  last_rate_tick = now;
		  last_rate_samples = samples;
	  }

	  if((HAL_GetTick() - last_sht_tick) >= 1000u){
		  sht30_data_t d;
		  last_sht_tick += 1000u;
		  uint32_t avg_mv = bsp_adc_get_avg_mv();

		  if(bsp_sht30_read(&d)){
			  int32_t t = d.temp_x100;
			  int32_t t_abs = (t < 0) ? -t : t ;
			  printf("sht30 t = %s%ld.%02ld,Ch = %lu.%02lu %%RH\r\n",(t < 0) ? "-" : "",(long)(t_abs / 100),(long)(t_abs % 100),(unsigned long)(d.hum_x100 / 100),(unsigned long)(d.hum_x100 % 100));
		      bsp_oled_show(avg_mv, d.temp_x100, d.hum_x100);
		  }
		  else{
			  printf("sht30 0ffline err = %lu,retry = %lu,crc = %lu \r\n",(unsigned long)bsp_sht30_error_count(),(unsigned long)bsp_sht30_retry_count(),(unsigned long)bsp_sht30_crc_error_count());
		  }
	  }
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_ADC;
  PeriphClkInit.AdcClockSelection = RCC_ADCPCLK2_DIV6;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */
int _write(int file,char *ptr,int len)
{
	(void)file;
	(void)bsp_uart_write((const uint8_t *)ptr, (uint32_t)len);
	return len;
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
