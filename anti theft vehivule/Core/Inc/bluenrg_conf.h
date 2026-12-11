/* bluenrg_conf.h : configuration de la pile BlueNRG-MS (X-CUBE-BLE1) pour ce projet. */
#ifndef BLUENRG_CONF_H
#define BLUENRG_CONF_H
#include <string.h>
#include <stdio.h>

#define HCI_READ_PACKET_SIZE      128
#define HCI_MAX_PAYLOAD_SIZE      128
#define HCI_DEFAULT_TIMEOUT_MS    1000
#define PRINT_CSV_FORMAT          0

#define BLUENRG_memcpy            memcpy
#define BLUENRG_memset            memset

#define PRINTF(...)
#define PRINT_CSV(...)
#endif
