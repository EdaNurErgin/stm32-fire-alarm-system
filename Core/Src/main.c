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
#include "tim.h"
#include "usart.h"
#include "gpio.h"
/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>
/* USER CODE END Includes */
/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
typedef enum
{
    SYSTEM_NORMAL = 0,
    SYSTEM_ALARM,
    SYSTEM_FAULT
} SystemState_t;
/* USER CODE END PTD */
/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define SMOKE_THRESHOLD       2000U
#define TEMPERATURE_THRESHOLD 2500U
#define ALARM_CONFIRM_COUNT   3U
#define ADC_INVALID_VALUE     0xFFFFFFFFU
#define ADC_MAX_VALUE         4095U
#define BUTTON_DEBOUNCE_MS    50U
#define SIMULATION_MODE       1U
/* USER CODE END PD */
/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */
/* USER CODE END PM */
/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */
static uint32_t smokeValue = ADC_INVALID_VALUE;
static uint32_t temperatureValue = ADC_INVALID_VALUE;
static volatile uint8_t sensorReadFlag = 0;
static uint8_t smokeExceedCount = 0;
static uint8_t temperatureExceedCount = 0;
static uint8_t alarmLatched = 0;
static SystemState_t systemState = SYSTEM_NORMAL;
#if SIMULATION_MODE
/* Change these values in the debugger to test the state machine. */
static volatile uint32_t simulatedSmoke = 1000U;
static volatile uint32_t simulatedTemperature = 1000U;
#endif
/* USER CODE END PV */
/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static void ReadSensors(void);
static void CheckAlarm(void);
static void ActivateAlarm(void);
static void DeactivateAlarm(void);
static void EnterFault(void);
static void HandleResetButton(void);
static void SendSensorData(void);
/* USER CODE END PFP */
/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
#if !SIMULATION_MODE
static uint32_t ReadADCChannel(uint32_t channel)
{
    ADC_ChannelConfTypeDef config = {0};
    config.Channel = channel;
    config.Rank = ADC_REGULAR_RANK_1;
    config.SamplingTime = ADC_SAMPLETIME_239CYCLES_5;

    if (HAL_ADC_ConfigChannel(&hadc1, &config) != HAL_OK)
        return ADC_INVALID_VALUE;
    if (HAL_ADC_Start(&hadc1) != HAL_OK)
    {
        HAL_ADC_Stop(&hadc1);
        return ADC_INVALID_VALUE;
    }
    if (HAL_ADC_PollForConversion(&hadc1, 100U) != HAL_OK)
    {
        HAL_ADC_Stop(&hadc1);
        return ADC_INVALID_VALUE;
    }
    uint32_t value = HAL_ADC_GetValue(&hadc1);
    if (HAL_ADC_Stop(&hadc1) != HAL_OK)
        return ADC_INVALID_VALUE;
    return value;
}
#endif

static void ReadSensors(void)
{
#if SIMULATION_MODE
    smokeValue = simulatedSmoke;
    temperatureValue = simulatedTemperature;
#else
    smokeValue = ReadADCChannel(ADC_CHANNEL_0);
    temperatureValue = ReadADCChannel(ADC_CHANNEL_1);
#endif
}

static void ActivateAlarm(void)
{
    alarmLatched = 1U;
    systemState = SYSTEM_ALARM;
    HAL_GPIO_WritePin(ALARM_LED_GPIO_Port, ALARM_LED_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, GPIO_PIN_SET);
}

static void DeactivateAlarm(void)
{
    alarmLatched = 0U;
    smokeExceedCount = 0U;
    temperatureExceedCount = 0U;
    systemState = SYSTEM_NORMAL;
    HAL_GPIO_WritePin(ALARM_LED_GPIO_Port, ALARM_LED_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, GPIO_PIN_RESET);
}

static void EnterFault(void)
{
    systemState = SYSTEM_FAULT;
    HAL_GPIO_WritePin(ALARM_LED_GPIO_Port, ALARM_LED_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, GPIO_PIN_SET);
}

static uint8_t UpdateCounter(uint8_t count, uint32_t value, uint32_t threshold)
{
    if (value > ADC_MAX_VALUE || value < threshold)
        return 0U;
    return count < ALARM_CONFIRM_COUNT ? count + 1U : count;
}

static void CheckAlarm(void)
{
    smokeExceedCount = UpdateCounter(smokeExceedCount, smokeValue, SMOKE_THRESHOLD);
    temperatureExceedCount = UpdateCounter(temperatureExceedCount, temperatureValue, TEMPERATURE_THRESHOLD);

    if (smokeExceedCount >= ALARM_CONFIRM_COUNT ||
        temperatureExceedCount >= ALARM_CONFIRM_COUNT)
        alarmLatched = 1U;

    if (smokeValue > ADC_MAX_VALUE || temperatureValue > ADC_MAX_VALUE)
    {
        EnterFault();
        return;
    }
    if (alarmLatched && systemState != SYSTEM_FAULT)
        ActivateAlarm();
    /* FAULT remains latched until a safe manual reset. */
}

static void HandleResetButton(void)
{
    static GPIO_PinState lastRaw = GPIO_PIN_SET;
    static GPIO_PinState stable = GPIO_PIN_SET;
    static uint32_t changedAt = 0U;
    GPIO_PinState raw = HAL_GPIO_ReadPin(RESET_BUTTON_GPIO_Port, RESET_BUTTON_Pin);
    uint32_t now = HAL_GetTick();

    if (raw != lastRaw)
    {
        lastRaw = raw;
        changedAt = now;
    }
    if (raw != stable && (uint32_t)(now - changedAt) >= BUTTON_DEBOUNCE_MS)
    {
        stable = raw;
        if (stable == GPIO_PIN_RESET && systemState != SYSTEM_NORMAL)
        {
            /* Take fresh measurements before allowing reset. */
            ReadSensors();
            if (smokeValue < SMOKE_THRESHOLD && temperatureValue < TEMPERATURE_THRESHOLD)
                DeactivateAlarm();
            else if (smokeValue > ADC_MAX_VALUE || temperatureValue > ADC_MAX_VALUE)
                EnterFault();
        }
    }
}

static void SendSensorData(void)
{
    char message[128];
    char smokeText[16], temperatureText[16];
    const char *stateText = "UNKNOWN";
    switch (systemState)
    {
        case SYSTEM_NORMAL: stateText = "NORMAL"; break;
        case SYSTEM_ALARM: stateText = "ALARM"; break;
        case SYSTEM_FAULT: stateText = "FAULT"; break;
        default: break;
    }
    if (smokeValue > ADC_MAX_VALUE)
        snprintf(smokeText, sizeof(smokeText), "INVALID");
    else
        snprintf(smokeText, sizeof(smokeText), "%lu", (unsigned long)smokeValue);
    if (temperatureValue > ADC_MAX_VALUE)
        snprintf(temperatureText, sizeof(temperatureText), "INVALID");
    else
        snprintf(temperatureText, sizeof(temperatureText), "%lu", (unsigned long)temperatureValue);
    int length = snprintf(message, sizeof(message),
                          "Smoke: %s | Temperature: %s | State: %s\r\n",
                          smokeText, temperatureText, stateText);
    if (length > 0 && (size_t)length < sizeof(message))
        HAL_UART_Transmit(&huart1, (uint8_t *)message, (uint16_t)length, 100U);
}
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
  MX_ADC1_Init();
  MX_TIM2_Init();
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */
#if !SIMULATION_MODE
    if (HAL_ADCEx_Calibration_Start(&hadc1) != HAL_OK)
    {
        EnterFault();
        Error_Handler();
    }
#endif
    __HAL_TIM_CLEAR_FLAG(&htim2, TIM_FLAG_UPDATE);
    if (HAL_TIM_Base_Start_IT(&htim2) != HAL_OK)
    {
        EnterFault();
        Error_Handler();
    }
/* USER CODE END 2 */
  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */
    /* USER CODE BEGIN 3 */
    __disable_irq();
    uint8_t readPending = sensorReadFlag;
    sensorReadFlag = 0U;
    __enable_irq();
    if (readPending)
    {
        ReadSensors();
        CheckAlarm();
        SendSensorData();
    }
    HandleResetButton();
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
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM2)
    {
        sensorReadFlag = 1;
    }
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
