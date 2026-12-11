/* Un seul HAL_UART_RxCpltCallback / ErrorCallback pour tout le projet :
   chaque module (SIM800L, GPS) reconnait son UART et ignore les autres. */
#include "main.h"
#include "app_config.h"

extern void sim_rx_cplt(UART_HandleTypeDef *huart);
extern void sim_rx_error(UART_HandleTypeDef *huart);
#if defined(ROLE_ANTITHEFT)
extern void gps_rx_cplt(UART_HandleTypeDef *huart);
extern void gps_rx_error(UART_HandleTypeDef *huart);
#endif

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    sim_rx_cplt(huart);
#if defined(ROLE_ANTITHEFT)
    gps_rx_cplt(huart);
#endif
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    sim_rx_error(huart);
#if defined(ROLE_ANTITHEFT)
    gps_rx_error(huart);
#endif
}
