#ifndef BLE_LINK_H
#define BLE_LINK_H
#include <stdbool.h>

bool ble_link_init(void);
void ble_link_process(void);
bool ble_link_is_connected(void);
#endif
