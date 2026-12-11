#include "main.h"
#include "app_config.h"
#include "app_log.h"
#include <stdio.h>

extern UART_HandleTypeDef huart1;
#ifdef HAL_SPI_MODULE_ENABLED
extern SPI_HandleTypeDef hspi3;
#endif

/* printf -> USART1 -> ST-LINK (port COM virtuel). Timeout 100 ms : ne bloque jamais. */
int _write(int file, char *ptr, int len)
{
    (void)file;
    HAL_UART_Transmit(&huart1, (uint8_t *)ptr, (uint16_t)len, 100);
    return len;
}

void app_log_init(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);   /* sinon printf attend un tampon plein */
    printf("\r\n=== %s : demarrage ===\r\n", ROLE_NAME);
}

/* Relit les registres REELS (et pas seulement les valeurs de CubeMX). */
void app_log_clock_report(void)
{
    printf("[CLK] SYSCLK=%lu HCLK=%lu PCLK1=%lu PCLK2=%lu (attendu 80000000 partout)\r\n",
           (unsigned long)HAL_RCC_GetSysClockFreq(), (unsigned long)HAL_RCC_GetHCLKFreq(),
           (unsigned long)HAL_RCC_GetPCLK1Freq(),    (unsigned long)HAL_RCC_GetPCLK2Freq());
    printf("[CLK] source SYSCLK=%s (attendu PLL) | FLASH latency=%lu WS (attendu 4)\r\n",
           (__HAL_RCC_GET_SYSCLK_SOURCE() == RCC_SYSCLKSOURCE_STATUS_PLLCLK) ? "PLL" : "AUTRE !",
           (unsigned long)__HAL_FLASH_GET_LATENCY());
    printf("[CLK] SysTick reload+1=%lu (attendu 80000) | USART1 BRR=%lu (attendu 694)\r\n",
           (unsigned long)(SysTick->LOAD + 1U), (unsigned long)huart1.Instance->BRR);
#ifdef HAL_SPI_MODULE_ENABLED
    {
        uint32_t br  = (hspi3.Instance->CR1 >> 3) & 0x7U;
        uint32_t div = 2U << br;
        printf("[CLK] SPI3 = %lu Hz (diviseur /%lu ; attendu 5000000 = /16)\r\n",
               (unsigned long)(HAL_RCC_GetPCLK1Freq() / div), (unsigned long)div);
    }
#endif
}
