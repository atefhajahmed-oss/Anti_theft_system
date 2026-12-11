#include "main.h"
#include "app_config.h"
#include "net_wifi.h"
#include <stdio.h>

#if FEATURE_WIFI
#include <string.h>
#include "wifi.h"            /* pilote ISM43362 ST (Middlewares/ST/ISM43362, STM32CubeL4) */

#define SOCK 0

/* Le BLE (SPI3, interruption PE6) et le Wi-Fi (SPI3) partagent le meme bus.
   On masque l'IRQ BLE pendant une transaction Wi-Fi pour eviter qu'une lecture BLE
   en interruption ne coupe un transfert Wi-Fi en cours. */
#if FEATURE_BLE_REAL
  #define GUARD_BEGIN()  NVIC_DisableIRQ(EXTI9_5_IRQn)
  #define GUARD_END()    NVIC_EnableIRQ(EXTI9_5_IRQn)
#else
  #define GUARD_BEGIN()  ((void)0)
  #define GUARD_END()    ((void)0)
#endif

static bool     s_init_ok, s_up, s_sock_open;
static uint32_t s_last_try;
static uint8_t  s_ip[4];

static bool resolve(const char *host, uint8_t ip[4])
{
    unsigned a, b, c, d;
    if (sscanf(host, "%u.%u.%u.%u", &a, &b, &c, &d) == 4) {
        ip[0] = (uint8_t)a; ip[1] = (uint8_t)b; ip[2] = (uint8_t)c; ip[3] = (uint8_t)d;
        return true;
    }
    GUARD_BEGIN();
    WIFI_Status_t st = WIFI_GetHostAddress(host, ip, 4);
    GUARD_END();
    return st == WIFI_STATUS_OK;
}

bool net_wifi_init(void)
{
    uint8_t mac[6] = {0};
    GUARD_BEGIN();
    WIFI_Status_t st = WIFI_Init();
    if (st == WIFI_STATUS_OK) { WIFI_GetMAC_Address(mac, sizeof mac); }
    GUARD_END();
    if (st != WIFI_STATUS_OK) { printf("[WIFI] init ERREUR (%d)\r\n", (int)st); return false; }
    printf("[WIFI] module OK, MAC=%02X:%02X:%02X:%02X:%02X:%02X\r\n",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    s_init_ok  = true;
    s_last_try = HAL_GetTick() - WIFI_RETRY_MS;     /* 1ere connexion immediate */
    return true;
}

void net_wifi_process(void)
{
    if (!s_init_ok || s_up) return;
    if (HAL_GetTick() - s_last_try < WIFI_RETRY_MS) return;
    s_last_try = HAL_GetTick();

    if (strcmp(WIFI_SSID, "MON_HOTSPOT") == 0)
        printf("[WIFI] ATTENTION : WIFI_SSID / WIFI_PASSWORD de app_config.h ne sont pas renseignes\r\n");
    printf("[WIFI] connexion a '%s' (bloquant quelques secondes)...\r\n", WIFI_SSID);
    GUARD_BEGIN();
    WIFI_Status_t st = WIFI_Connect(WIFI_SSID, WIFI_PASSWORD, WIFI_ECN_WPA2_PSK);
    if (st == WIFI_STATUS_OK) st = WIFI_GetIP_Address(s_ip, sizeof s_ip);
    GUARD_END();

    if (st != WIFI_STATUS_OK) { printf("[WIFI] echec connexion\r\n"); return; }
    s_up = true;
    printf("[WIFI] connecte, IP=%u.%u.%u.%u\r\n", s_ip[0], s_ip[1], s_ip[2], s_ip[3]);

    uint8_t bip[4];                                   /* test de ping vers le broker */
    if (resolve(MQTT_BROKER_HOST, bip)) {
        int32_t rtt[3];
        GUARD_BEGIN();
        st = WIFI_Ping(bip, 3, 200, rtt);
        GUARD_END();
        printf("[WIFI] ping %s : %s\r\n", MQTT_BROKER_HOST, st == WIFI_STATUS_OK ? "OK" : "ECHEC");
    }
}

bool net_wifi_is_up(void)     { return s_up; }
void net_wifi_mark_down(void) { s_up = false; s_sock_open = false; s_last_try = HAL_GetTick(); }

bool net_tcp_open(const char *host, uint16_t port)
{
    uint8_t ip[4];
    net_tcp_close();
    if (!resolve(host, ip)) { printf("[NET] DNS/IP invalide\r\n"); return false; }
    GUARD_BEGIN();
    WIFI_Status_t st = WIFI_OpenClientConnection(SOCK, WIFI_TCP_PROTOCOL, "mqtt", ip, port, 0);
    GUARD_END();
    s_sock_open = (st == WIFI_STATUS_OK);
    if (!s_sock_open) printf("[NET] connexion TCP %s:%u ECHEC\r\n", host, (unsigned)port);
    return s_sock_open;
}

void net_tcp_close(void)
{
    if (!s_sock_open) return;
    GUARD_BEGIN();
    WIFI_CloseClientConnection(SOCK);
    GUARD_END();
    s_sock_open = false;
}

int net_tcp_send(const uint8_t *data, int len)
{
    uint16_t sent = 0;
    if (!s_sock_open) return -1;
    GUARD_BEGIN();
    WIFI_Status_t st = WIFI_SendData(SOCK, (uint8_t *)data, (uint16_t)len, &sent, 2000);
    GUARD_END();
    return (st == WIFI_STATUS_OK && sent == (uint16_t)len) ? len : -1;
}

int net_tcp_recv(uint8_t *buf, int len, uint32_t timeout_ms)
{
    uint16_t got = 0;
    if (!s_sock_open) return 0;
    GUARD_BEGIN();
    WIFI_Status_t st = WIFI_ReceiveData(SOCK, buf, (uint16_t)len, &got, timeout_ms);
    GUARD_END();
    return (st == WIFI_STATUS_OK) ? (int)got : 0;     /* socket morte detectee par le keepalive MQTT */
}

#elif !FEATURE_SIM   /* ni Wi-Fi ni SIM : remplacants vides */
bool net_wifi_init(void)    { return false; }
void net_wifi_process(void) {}
bool net_wifi_is_up(void)   { return false; }
void net_wifi_mark_down(void) {}
bool net_tcp_open(const char *h, uint16_t p) { (void)h; (void)p; return false; }
void net_tcp_close(void) {}
int  net_tcp_send(const uint8_t *d, int l)   { (void)d; (void)l; return -1; }
int  net_tcp_recv(uint8_t *b, int l, uint32_t t) { (void)b; (void)l; (void)t; return 0; }
#endif
