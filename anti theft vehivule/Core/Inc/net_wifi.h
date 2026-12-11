#ifndef NET_WIFI_H
#define NET_WIFI_H
#include <stdbool.h>
#include <stdint.h>

bool net_wifi_init(void);               /* initialise le module ISM43362 */
void net_wifi_process(void);            /* (re)connexion au hotspot */
bool net_wifi_is_up(void);

bool net_tcp_open(const char *host, uint16_t port);
void net_tcp_close(void);
int  net_tcp_send(const uint8_t *data, int len);                   /* len ou -1 */
int  net_tcp_recv(uint8_t *buf, int len, uint32_t timeout_ms);     /* nb d'octets (0 si rien) */
void net_wifi_mark_down(void);
#endif
