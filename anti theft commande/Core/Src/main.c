/* main.c : carte de COMMANDE (B-L475E-IOT01A2) - version finale.
 *
 * Si tu utilises le main.c genere par CubeMX, ne copie que ce qui est entre les balises
 * USER CODE (includes, USER CODE 2, USER CODE 3, USER CODE 4). Le reste doit etre
 * identique a ce que CubeMX genere (compare surtout SystemClock_Config et MX_SPI3_Init).
 */
#include "main.h"

/* USER CODE BEGIN Includes */
#include "app_config.h"
#include "app_log.h"
#include "net_wifi.h"
#include "mqtt_app.h"
#include "ble_link.h"
#include "app_fsm.h"
#if FEATURE_BLE_REAL
#include "hci_tl_interface.h"
#endif
#if FEATURE_WIFI
#include "es_wifi_io.h"
#endif
/* USER CODE END Includes */

UART_HandleTypeDef huart1;
UART_HandleTypeDef huart2;      /* SIM800L */
SPI_HandleTypeDef  hspi3;

void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART1_UART_Init(void);
#if FEATURE_SIM
static void MX_USART2_UART_Init(void);
#endif
static void MX_SPI3_Init(void);

int main(void)
{
  HAL_Init();
  SystemClock_Config();
  HAL_NVIC_SetPriority(SysTick_IRQn, 0, 0);     /* HAL_Delay utilisable depuis les EXTI */

  MX_GPIO_Init();
  MX_USART1_UART_Init();
#if FEATURE_SIM
  MX_USART2_UART_Init();                        /* SIM800L : inutile en mode Wi-Fi */
#endif
  MX_SPI3_Init();

  /* USER CODE BEGIN 2 */
  app_log_init();
  app_log_clock_report();   /* verifie les frequences reelles */
  ble_link_init();          /* AVANT le Wi-Fi : memorise la config SPI3 du BLE (bus partage) */
  net_wifi_init();          /* liaison de donnees : Wi-Fi ISM43362 (FEATURE_WIFI) ou SIM800L (FEATURE_SIM) */
  mqtt_app_init();
  app_fsm_init();
  /* USER CODE END 2 */

  while (1)
  {
    /* USER CODE BEGIN 3 */
    net_wifi_process();
    mqtt_app_process();
    ble_link_process();
    app_fsm_process();
    /* USER CODE END 3 */
  }
}

/* ===== Horloge : MSI 4 MHz -> PLL x40 /2 = 80 MHz, Range 1, 4 wait states ===== */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1) != HAL_OK) Error_Handler();

  RCC_OscInitStruct.OscillatorType      = RCC_OSCILLATORTYPE_MSI;
  RCC_OscInitStruct.MSIState            = RCC_MSI_ON;
  RCC_OscInitStruct.MSICalibrationValue = RCC_MSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.MSIClockRange       = RCC_MSIRANGE_6;          /* 4 MHz */
  RCC_OscInitStruct.PLL.PLLState        = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource       = RCC_PLLSOURCE_MSI;
  RCC_OscInitStruct.PLL.PLLM            = 1;                       /* VCO in  = 4 MHz   */
  RCC_OscInitStruct.PLL.PLLN            = 40;                      /* VCO out = 160 MHz */
  RCC_OscInitStruct.PLL.PLLP            = RCC_PLLP_DIV7;           /* non utilise */
  RCC_OscInitStruct.PLL.PLLQ            = RCC_PLLQ_DIV2;           /* non utilise */
  RCC_OscInitStruct.PLL.PLLR            = RCC_PLLR_DIV2;           /* SYSCLK = 80 MHz */
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) Error_Handler();

  RCC_ClkInitStruct.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK |
                                     RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider  = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_4) != HAL_OK) Error_Handler();
}

/* ===== USART1 : 115200 8N1 -> ST-LINK VCP (PB6 TX, PB7 RX) ===== */
static void MX_USART1_UART_Init(void)
{
  huart1.Instance                    = USART1;
  huart1.Init.BaudRate               = 115200;
  huart1.Init.WordLength             = UART_WORDLENGTH_8B;
  huart1.Init.StopBits               = UART_STOPBITS_1;
  huart1.Init.Parity                 = UART_PARITY_NONE;
  huart1.Init.Mode                   = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl              = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling           = UART_OVERSAMPLING_16;
  huart1.Init.OneBitSampling         = UART_ONE_BIT_SAMPLE_DISABLE;
  huart1.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart1) != HAL_OK) Error_Handler();
}

/* ===== USART2 : SIM800L, SIM_BAUD 8N1 (PA2 TX, PA3 RX) ; 80 MHz / 9600 -> BRR = 8333 ===== */
#if FEATURE_SIM
static void MX_USART2_UART_Init(void)
{
  huart2.Instance                    = USART2;
  huart2.Init.BaudRate               = SIM_BAUD;
  huart2.Init.WordLength             = UART_WORDLENGTH_8B;
  huart2.Init.StopBits               = UART_STOPBITS_1;
  huart2.Init.Parity                 = UART_PARITY_NONE;
  huart2.Init.Mode                   = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl              = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling           = UART_OVERSAMPLING_16;
  huart2.Init.OneBitSampling         = UART_ONE_BIT_SAMPLE_DISABLE;
  huart2.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart2) != HAL_OK) Error_Handler();
  HAL_NVIC_SetPriority(USART2_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(USART2_IRQn);
}
#endif

/* ===== SPI3 : maitre, mode 0, 80 MHz / 16 = 5 MHz (partage BLE + Wi-Fi) ===== */
static void MX_SPI3_Init(void)
{
  hspi3.Instance               = SPI3;
  hspi3.Init.Mode              = SPI_MODE_MASTER;
  hspi3.Init.Direction         = SPI_DIRECTION_2LINES;
  hspi3.Init.DataSize          = SPI_DATASIZE_8BIT;
  hspi3.Init.CLKPolarity       = SPI_POLARITY_LOW;
  hspi3.Init.CLKPhase          = SPI_PHASE_1EDGE;
  hspi3.Init.NSS               = SPI_NSS_SOFT;
  hspi3.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16;
  hspi3.Init.FirstBit          = SPI_FIRSTBIT_MSB;
  hspi3.Init.TIMode            = SPI_TIMODE_DISABLE;
  hspi3.Init.CRCCalculation    = SPI_CRCCALCULATION_DISABLE;
  hspi3.Init.CRCPolynomial     = 7;
  hspi3.Init.CRCLength         = SPI_CRC_LENGTH_DATASIZE;
  hspi3.Init.NSSPMode          = SPI_NSS_PULSE_DISABLE;
  if (HAL_SPI_Init(&hspi3) != HAL_OK) Error_Handler();
}

/* ===== GPIO ===== */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef g = {0};

  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOE_CLK_ENABLE();

  /* niveaux initiaux AVANT de passer en sortie : CS a 1 (inactifs), le reste a 0 */
  HAL_GPIO_WritePin(GPIOA, LED1_Pin | BLE_RST_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(GPIOB, LED2_Pin | WIFI_WAKEUP_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(BLE_CS_GPIO_Port,  BLE_CS_Pin,  GPIO_PIN_SET);
  HAL_GPIO_WritePin(WIFI_CS_GPIO_Port, WIFI_CS_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(WIFI_RST_GPIO_Port, WIFI_RST_Pin, GPIO_PIN_RESET);

  /* sorties push-pull */
  g.Mode = GPIO_MODE_OUTPUT_PP; g.Pull = GPIO_NOPULL; g.Speed = GPIO_SPEED_FREQ_LOW;
  g.Pin = LED1_Pin | BLE_RST_Pin;          HAL_GPIO_Init(GPIOA, &g);
  g.Pin = LED2_Pin | WIFI_WAKEUP_Pin;      HAL_GPIO_Init(GPIOB, &g);
  g.Pin = WIFI_RST_Pin;                    HAL_GPIO_Init(GPIOE, &g);
  g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  g.Pin = BLE_CS_Pin;                      HAL_GPIO_Init(GPIOD, &g);
  g.Pin = WIFI_CS_Pin;                     HAL_GPIO_Init(GPIOE, &g);

  /* bouton PC13 : entree, pull-up (appui = niveau bas) */
  g.Mode = GPIO_MODE_INPUT; g.Pull = GPIO_PULLUP;
  g.Pin = USER_BTN_Pin;                    HAL_GPIO_Init(GPIOC, &g);

  /* interruptions BLE IRQ (PE6) et Wi-Fi DRDY (PE1) : front montant, pull-down */
  g.Mode = GPIO_MODE_IT_RISING; g.Pull = GPIO_PULLDOWN;
  g.Pin = BLE_IRQ_Pin;                     HAL_GPIO_Init(GPIOE, &g);
  HAL_NVIC_SetPriority(EXTI9_5_IRQn, 5, 0); HAL_NVIC_EnableIRQ(EXTI9_5_IRQn);

#if FEATURE_WIFI                            /* DRDY Wi-Fi : seulement si le Wi-Fi est utilise */
  g.Pin = WIFI_DRDY_Pin;                   HAL_GPIO_Init(GPIOE, &g);
  HAL_NVIC_SetPriority(EXTI1_IRQn, 5, 0);   HAL_NVIC_EnableIRQ(EXTI1_IRQn);
#endif
}

/* USER CODE BEGIN 4 */
/* Un SEUL HAL_GPIO_EXTI_Callback pour tout le projet :
   PE6 = IRQ du BLE (hci_tl_interface.c), PE1 = DRDY du Wi-Fi (es_wifi_io.c). */

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  switch (GPIO_Pin) {
#if FEATURE_WIFI
    case WIFI_DRDY_Pin: SPI_WIFI_ISR();        break;
#endif
#if FEATURE_BLE_REAL
    case BLE_IRQ_Pin:   hci_tl_lowlevel_isr(); break;
#endif
    default: break;
  }
}
/* USER CODE END 4 */

void Error_Handler(void)
{
  __disable_irq();
  while (1) {
    HAL_GPIO_TogglePin(LED1_GPIO_Port, LED1_Pin);     /* LED1 rapide = erreur fatale */
    for (volatile uint32_t i = 0; i < 400000; i++) { __NOP(); }
  }
}
