/* main.h : version de reference. CubeMX genere le sien ; verifie que ces labels existent. */
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32l4xx_hal.h"

void Error_Handler(void);

/* LEDs et bouton */
#define LED1_Pin            GPIO_PIN_5
#define LED1_GPIO_Port      GPIOA
#define LED2_Pin            GPIO_PIN_14
#define LED2_GPIO_Port      GPIOB
#define USER_BTN_Pin        GPIO_PIN_13
#define USER_BTN_GPIO_Port  GPIOC

/* BLE SPBTLE-RF */
#define BLE_CS_Pin          GPIO_PIN_13
#define BLE_CS_GPIO_Port    GPIOD
#define BLE_IRQ_Pin         GPIO_PIN_6
#define BLE_IRQ_GPIO_Port   GPIOE
#define BLE_RST_Pin         GPIO_PIN_8
#define BLE_RST_GPIO_Port   GPIOA

/* Wi-Fi ISM43362 */
#define WIFI_CS_Pin         GPIO_PIN_0
#define WIFI_CS_GPIO_Port   GPIOE
#define WIFI_DRDY_Pin       GPIO_PIN_1
#define WIFI_DRDY_GPIO_Port GPIOE
#define WIFI_RST_Pin        GPIO_PIN_8
#define WIFI_RST_GPIO_Port  GPIOE
#define WIFI_WAKEUP_Pin     GPIO_PIN_13
#define WIFI_WAKEUP_GPIO_Port GPIOB

#ifdef __cplusplus
}
#endif
#endif
