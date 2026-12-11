################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (13.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../Core/Src/app_fsm.c \
../Core/Src/app_log.c \
../Core/Src/ble_link.c \
../Core/Src/gps.c \
../Core/Src/hci_tl_interface.c \
../Core/Src/main.c \
../Core/Src/mqtt_app.c \
../Core/Src/net_wifi.c \
../Core/Src/sensors.c \
../Core/Src/stm32l4xx_hal_msp.c \
../Core/Src/stm32l4xx_it.c \
../Core/Src/syscalls.c \
../Core/Src/sysmem.c \
../Core/Src/system_stm32l4xx.c \
../Core/Src/uart_dispatch.c 

OBJS += \
./Core/Src/app_fsm.o \
./Core/Src/app_log.o \
./Core/Src/ble_link.o \
./Core/Src/gps.o \
./Core/Src/hci_tl_interface.o \
./Core/Src/main.o \
./Core/Src/mqtt_app.o \
./Core/Src/net_wifi.o \
./Core/Src/sensors.o \
./Core/Src/stm32l4xx_hal_msp.o \
./Core/Src/stm32l4xx_it.o \
./Core/Src/syscalls.o \
./Core/Src/sysmem.o \
./Core/Src/system_stm32l4xx.o \
./Core/Src/uart_dispatch.o 

C_DEPS += \
./Core/Src/app_fsm.d \
./Core/Src/app_log.d \
./Core/Src/ble_link.d \
./Core/Src/gps.d \
./Core/Src/hci_tl_interface.d \
./Core/Src/main.d \
./Core/Src/mqtt_app.d \
./Core/Src/net_wifi.d \
./Core/Src/sensors.d \
./Core/Src/stm32l4xx_hal_msp.d \
./Core/Src/stm32l4xx_it.d \
./Core/Src/syscalls.d \
./Core/Src/sysmem.d \
./Core/Src/system_stm32l4xx.d \
./Core/Src/uart_dispatch.d 


# Each subdirectory must supply rules for building sources it contributes
Core/Src/%.o Core/Src/%.su Core/Src/%.cyclo: ../Core/Src/%.c Core/Src/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32L475xx -c -I../Core/Inc -I../Middlewares/ST/BlueNRG-MS/hci/hci_tl_patterns/Basic -I../Middlewares/ST/BlueNRG-MS/includes -I../Middlewares/ST/BlueNRG-MS/utils -I../Middlewares/ST/ISM43362 -I../Middlewares/Third_Party/Paho/MQTTPacket -I../Drivers/STM32L4xx_HAL_Driver/Inc -I../Drivers/STM32L4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32L4xx/Include -I../Drivers/CMSIS/Include -O0 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-Core-2f-Src

clean-Core-2f-Src:
	-$(RM) ./Core/Src/app_fsm.cyclo ./Core/Src/app_fsm.d ./Core/Src/app_fsm.o ./Core/Src/app_fsm.su ./Core/Src/app_log.cyclo ./Core/Src/app_log.d ./Core/Src/app_log.o ./Core/Src/app_log.su ./Core/Src/ble_link.cyclo ./Core/Src/ble_link.d ./Core/Src/ble_link.o ./Core/Src/ble_link.su ./Core/Src/gps.cyclo ./Core/Src/gps.d ./Core/Src/gps.o ./Core/Src/gps.su ./Core/Src/hci_tl_interface.cyclo ./Core/Src/hci_tl_interface.d ./Core/Src/hci_tl_interface.o ./Core/Src/hci_tl_interface.su ./Core/Src/main.cyclo ./Core/Src/main.d ./Core/Src/main.o ./Core/Src/main.su ./Core/Src/mqtt_app.cyclo ./Core/Src/mqtt_app.d ./Core/Src/mqtt_app.o ./Core/Src/mqtt_app.su ./Core/Src/net_wifi.cyclo ./Core/Src/net_wifi.d ./Core/Src/net_wifi.o ./Core/Src/net_wifi.su ./Core/Src/sensors.cyclo ./Core/Src/sensors.d ./Core/Src/sensors.o ./Core/Src/sensors.su ./Core/Src/stm32l4xx_hal_msp.cyclo ./Core/Src/stm32l4xx_hal_msp.d ./Core/Src/stm32l4xx_hal_msp.o ./Core/Src/stm32l4xx_hal_msp.su ./Core/Src/stm32l4xx_it.cyclo ./Core/Src/stm32l4xx_it.d ./Core/Src/stm32l4xx_it.o ./Core/Src/stm32l4xx_it.su ./Core/Src/syscalls.cyclo ./Core/Src/syscalls.d ./Core/Src/syscalls.o ./Core/Src/syscalls.su ./Core/Src/sysmem.cyclo ./Core/Src/sysmem.d ./Core/Src/sysmem.o ./Core/Src/sysmem.su ./Core/Src/system_stm32l4xx.cyclo ./Core/Src/system_stm32l4xx.d ./Core/Src/system_stm32l4xx.o ./Core/Src/system_stm32l4xx.su ./Core/Src/uart_dispatch.cyclo ./Core/Src/uart_dispatch.d ./Core/Src/uart_dispatch.o ./Core/Src/uart_dispatch.su

.PHONY: clean-Core-2f-Src

