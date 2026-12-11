################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (13.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../Middlewares/ST/ISM43362/es_wifi.c \
../Middlewares/ST/ISM43362/es_wifi_io.c \
../Middlewares/ST/ISM43362/wifi.c 

OBJS += \
./Middlewares/ST/ISM43362/es_wifi.o \
./Middlewares/ST/ISM43362/es_wifi_io.o \
./Middlewares/ST/ISM43362/wifi.o 

C_DEPS += \
./Middlewares/ST/ISM43362/es_wifi.d \
./Middlewares/ST/ISM43362/es_wifi_io.d \
./Middlewares/ST/ISM43362/wifi.d 


# Each subdirectory must supply rules for building sources it contributes
Middlewares/ST/ISM43362/%.o Middlewares/ST/ISM43362/%.su Middlewares/ST/ISM43362/%.cyclo: ../Middlewares/ST/ISM43362/%.c Middlewares/ST/ISM43362/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32L475xx -c -I../Core/Inc -I../Middlewares/ST/BlueNRG-MS/hci/hci_tl_patterns/Basic -I../Middlewares/ST/BlueNRG-MS/includes -I../Middlewares/ST/BlueNRG-MS/utils -I../Middlewares/ST/ISM43362 -I../Middlewares/Third_Party/Paho/MQTTPacket -I../Drivers/STM32L4xx_HAL_Driver/Inc -I../Drivers/STM32L4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32L4xx/Include -I../Drivers/CMSIS/Include -O0 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-Middlewares-2f-ST-2f-ISM43362

clean-Middlewares-2f-ST-2f-ISM43362:
	-$(RM) ./Middlewares/ST/ISM43362/es_wifi.cyclo ./Middlewares/ST/ISM43362/es_wifi.d ./Middlewares/ST/ISM43362/es_wifi.o ./Middlewares/ST/ISM43362/es_wifi.su ./Middlewares/ST/ISM43362/es_wifi_io.cyclo ./Middlewares/ST/ISM43362/es_wifi_io.d ./Middlewares/ST/ISM43362/es_wifi_io.o ./Middlewares/ST/ISM43362/es_wifi_io.su ./Middlewares/ST/ISM43362/wifi.cyclo ./Middlewares/ST/ISM43362/wifi.d ./Middlewares/ST/ISM43362/wifi.o ./Middlewares/ST/ISM43362/wifi.su

.PHONY: clean-Middlewares-2f-ST-2f-ISM43362

