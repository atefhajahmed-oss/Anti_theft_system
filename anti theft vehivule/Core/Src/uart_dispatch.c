/* Un seul HAL_UART_RxCpltCallback / ErrorCallback pour tout le projet (UART4 = GPS). */
#include "main.h"
#include "app_config.h"

extern void gps_rx_cplt(UART_HandleTypeDef *huart);
extern void gps_rx_error(UART_HandleTypeDef *huart);

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)  { gps_rx_cplt(huart); }
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)   { gps_rx_error(huart); }
