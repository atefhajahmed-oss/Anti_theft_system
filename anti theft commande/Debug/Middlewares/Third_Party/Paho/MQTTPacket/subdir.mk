################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (13.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../Middlewares/Third_Party/Paho/MQTTPacket/MQTTConnectClient.c \
../Middlewares/Third_Party/Paho/MQTTPacket/MQTTDeserializePublish.c \
../Middlewares/Third_Party/Paho/MQTTPacket/MQTTFormat.c \
../Middlewares/Third_Party/Paho/MQTTPacket/MQTTPacket.c \
../Middlewares/Third_Party/Paho/MQTTPacket/MQTTSerializePublish.c \
../Middlewares/Third_Party/Paho/MQTTPacket/MQTTSubscribeClient.c \
../Middlewares/Third_Party/Paho/MQTTPacket/MQTTUnsubscribeClient.c 

OBJS += \
./Middlewares/Third_Party/Paho/MQTTPacket/MQTTConnectClient.o \
./Middlewares/Third_Party/Paho/MQTTPacket/MQTTDeserializePublish.o \
./Middlewares/Third_Party/Paho/MQTTPacket/MQTTFormat.o \
./Middlewares/Third_Party/Paho/MQTTPacket/MQTTPacket.o \
./Middlewares/Third_Party/Paho/MQTTPacket/MQTTSerializePublish.o \
./Middlewares/Third_Party/Paho/MQTTPacket/MQTTSubscribeClient.o \
./Middlewares/Third_Party/Paho/MQTTPacket/MQTTUnsubscribeClient.o 

C_DEPS += \
./Middlewares/Third_Party/Paho/MQTTPacket/MQTTConnectClient.d \
./Middlewares/Third_Party/Paho/MQTTPacket/MQTTDeserializePublish.d \
./Middlewares/Third_Party/Paho/MQTTPacket/MQTTFormat.d \
./Middlewares/Third_Party/Paho/MQTTPacket/MQTTPacket.d \
./Middlewares/Third_Party/Paho/MQTTPacket/MQTTSerializePublish.d \
./Middlewares/Third_Party/Paho/MQTTPacket/MQTTSubscribeClient.d \
./Middlewares/Third_Party/Paho/MQTTPacket/MQTTUnsubscribeClient.d 


# Each subdirectory must supply rules for building sources it contributes
Middlewares/Third_Party/Paho/MQTTPacket/%.o Middlewares/Third_Party/Paho/MQTTPacket/%.su Middlewares/Third_Party/Paho/MQTTPacket/%.cyclo: ../Middlewares/Third_Party/Paho/MQTTPacket/%.c Middlewares/Third_Party/Paho/MQTTPacket/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32L475xx -c -I../Core/Inc -I../Middlewares/ST/BlueNRG-MS/hci/hci_tl_patterns/Basic -I../Middlewares/ST/BlueNRG-MS/includes -I../Middlewares/ST/BlueNRG-MS/utils -I../Middlewares/ST/ISM43362 -I../Middlewares/Third_Party/Paho/MQTTPacket -I../Drivers/STM32L4xx_HAL_Driver/Inc -I../Drivers/STM32L4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32L4xx/Include -I../Drivers/CMSIS/Include -O0 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-Middlewares-2f-Third_Party-2f-Paho-2f-MQTTPacket

clean-Middlewares-2f-Third_Party-2f-Paho-2f-MQTTPacket:
	-$(RM) ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTConnectClient.cyclo ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTConnectClient.d ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTConnectClient.o ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTConnectClient.su ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTDeserializePublish.cyclo ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTDeserializePublish.d ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTDeserializePublish.o ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTDeserializePublish.su ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTFormat.cyclo ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTFormat.d ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTFormat.o ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTFormat.su ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTPacket.cyclo ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTPacket.d ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTPacket.o ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTPacket.su ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTSerializePublish.cyclo ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTSerializePublish.d ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTSerializePublish.o ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTSerializePublish.su ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTSubscribeClient.cyclo ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTSubscribeClient.d ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTSubscribeClient.o ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTSubscribeClient.su ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTUnsubscribeClient.cyclo ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTUnsubscribeClient.d ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTUnsubscribeClient.o ./Middlewares/Third_Party/Paho/MQTTPacket/MQTTUnsubscribeClient.su

.PHONY: clean-Middlewares-2f-Third_Party-2f-Paho-2f-MQTTPacket

