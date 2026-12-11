/* hci_tl_interface.h : transport HCI (SPI) du module BLE SPBTLE-RF de la carte B-L475E-IOT01A2.
 * Remplace le hci_tl_interface.h des exemples X-CUBE-BLE1 (prevus pour NUCLEO + X-NUCLEO-IDB05A1).
 *   SPI3 : PC10 SCK, PC11 MISO, PC12 MOSI (partage avec le Wi-Fi ISM43362)
 *   CS   : PD13      IRQ : PE6 (EXTI9_5)      RESET : PA8
 */
#ifndef HCI_TL_INTERFACE_H
#define HCI_TL_INTERFACE_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32l4xx_hal.h"

#define HCI_TL_SPI_EXTI_PORT  GPIOE
#define HCI_TL_SPI_EXTI_PIN   GPIO_PIN_6
#define HCI_TL_SPI_EXTI_IRQn  EXTI9_5_IRQn

#define HCI_TL_SPI_IRQ_PORT   GPIOE
#define HCI_TL_SPI_IRQ_PIN    GPIO_PIN_6

#define HCI_TL_SPI_CS_PORT    GPIOD
#define HCI_TL_SPI_CS_PIN     GPIO_PIN_13

#define HCI_TL_RST_PORT       GPIOA
#define HCI_TL_RST_PIN        GPIO_PIN_8

int32_t HCI_TL_SPI_Init    (void *pConf);
int32_t HCI_TL_SPI_DeInit  (void);
int32_t HCI_TL_SPI_Receive (uint8_t *buffer, uint16_t size);
int32_t HCI_TL_SPI_Send    (uint8_t *buffer, uint16_t size);
int32_t HCI_TL_SPI_Reset   (void);

void hci_tl_lowlevel_init(void);   /* appelee par hci_init() */
void hci_tl_lowlevel_isr(void);    /* a appeler depuis HAL_GPIO_EXTI_Callback (PE6) */

#ifdef __cplusplus
}
#endif
#endif
