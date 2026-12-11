#ifndef MQTT_APP_H
#define MQTT_APP_H
#include <stdbool.h>

typedef void (*mqtt_msg_cb_t)(const char *topic, const char *payload);

void mqtt_app_init(void);
void mqtt_app_process(void);
bool mqtt_app_is_connected(void);
bool mqtt_app_publish(const char *topic, const char *payload);            /* QoS 0, non retenu */
bool mqtt_app_publish_retained(const char *topic, const char *payload);   /* QoS 0, retenu (etats) */
void mqtt_app_set_callback(mqtt_msg_cb_t cb);
#endif
