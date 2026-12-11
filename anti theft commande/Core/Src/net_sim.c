/* net_sim.c : couche reseau par SIM800L (GPRS, commandes AT).
 *
 * Elle expose EXACTEMENT la meme interface que net_wifi.c (net_wifi.h) : mqtt_app.c et
 * app_fsm.c n'ont donc pas change. Ici "net_wifi_*" veut dire "liaison de donnees".
 *
 * Reception : AT+CIPHEAD=1 -> le modem prefixe chaque paquet recu par "+IPD,<n>:" ;
 * on lit ensuite exactement n octets BRUTS (jamais interpretes comme du texte), ce qui
 * est indispensable pour MQTT (octets binaires, y compris 0x0D / 0x0A).
 */
#include "main.h"
#include "app_config.h"
#include "net_wifi.h"
#include "sms_link.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#if FEATURE_SIM
#if FEATURE_WIFI
#error "FEATURE_SIM et FEATURE_WIFI sont exclusifs"
#endif

extern UART_HandleTypeDef huart2;

#define RB_SIZE   512U           /* tampon UART (ISR -> main), puissance de 2 */
#define TCP_SIZE 1024U           /* octets TCP recus, en attente de lecture   */

static volatile uint8_t  rb[RB_SIZE];
static volatile uint16_t rb_h, rb_t;
static uint8_t           rx_byte;

static uint8_t  tcp[TCP_SIZE];
static uint16_t tcp_h, tcp_t;

static char     line[96];
static uint8_t  ll;
static int      ipd_left;        /* octets bruts restant a lire apres "+IPD,n:" */
static char     resp[160];       /* lignes recues pour la commande en cours */
static uint16_t rl;

static bool     s_init_ok, s_up, s_sock;
static bool     s_net_ok;                 /* modem enregistre sur le reseau (SMS possibles meme sans GPRS) */

/* SMS recu : "+CMT: "<expediteur>",..." puis la ligne de texte */
static char     sms_from[24], sms_body[100];
static bool     sms_ready, sms_wait_body;
static uint32_t s_last_try;

/* ---------- reception UART (appelee par uart_dispatch.c) ---------- */
void sim_rx_cplt(UART_HandleTypeDef *h)
{
    if (h->Instance == USART2) {
        uint16_t n = (uint16_t)((rb_h + 1U) & (RB_SIZE - 1U));
        if (n != rb_t) { rb[rb_h] = rx_byte; rb_h = n; }
        HAL_UART_Receive_IT(&huart2, &rx_byte, 1);
    }
}
void sim_rx_error(UART_HandleTypeDef *h)
{
    if (h->Instance == USART2) HAL_UART_Receive_IT(&huart2, &rx_byte, 1);
}

/* ---------- analyse du flux ---------- */
static void tcp_push(uint8_t b)
{
    uint16_t n = (uint16_t)((tcp_h + 1U) % TCP_SIZE);
    if (n != tcp_t) { tcp[tcp_h] = b; tcp_h = n; }
}
static int tcp_avail(void) { return (int)((tcp_h + TCP_SIZE - tcp_t) % TCP_SIZE); }

static void on_line(const char *s)
{
    if (sms_wait_body) {                          /* ligne de texte du SMS : jamais melangee aux reponses AT */
        strncpy(sms_body, s, sizeof sms_body - 1U); sms_body[sizeof sms_body - 1U] = 0;
        sms_wait_body = false; sms_ready = true;
        return;
    }
    if (strncmp(s, "+CMT:", 5) == 0) {
        const char *q = strchr(s, '"');
        size_t i = 0;
        sms_from[0] = 0;
        if (q) { for (q++; *q && *q != '"' && i < sizeof sms_from - 1U; q++) sms_from[i++] = *q; sms_from[i] = 0; }
        sms_wait_body = true;
        return;
    }
    if (strcmp(s, "CLOSED") == 0)                 s_sock = false;           /* le serveur a ferme */
    else if (strncmp(s, "+PDP: DEACT", 11) == 0) { s_up = false; s_sock = false; }  /* GPRS perdu */
    size_t n = strlen(s);
    if (rl + n + 1U < sizeof resp) { memcpy(resp + rl, s, n); rl += (uint16_t)n; resp[rl++] = '\n'; resp[rl] = 0; }
}

static void sim_poll(void)
{
    while (rb_t != rb_h) {
        uint8_t c = rb[rb_t];
        rb_t = (uint16_t)((rb_t + 1U) & (RB_SIZE - 1U));

        if (ipd_left > 0) { tcp_push(c); ipd_left--; continue; }        /* donnees brutes */

        if (c == '\r' || c == '\n') {
            if (ll) { line[ll] = 0; ll = 0; on_line(line); }
        } else if (c == '>' && ll == 0) {                               /* invite de CIPSEND */
            on_line(">");
        } else if (c == ':' && ll >= 6 && strncmp(line, "+IPD,", 5) == 0) {
            line[ll] = 0; ipd_left = atoi(line + 5); ll = 0;            /* debut de donnees */
        } else if (ll < sizeof line - 1U) {
            line[ll++] = (char)c;
        } else {
            ll = 0;
        }
    }
}

static bool sim_wait(const char *expect, uint32_t to)
{
    uint32_t t0 = HAL_GetTick();
    do {
        sim_poll();
        if (expect && strstr(resp, expect)) return true;
        if (strstr(resp, "ERROR") || strstr(resp, "FAIL")) return false;
    } while (HAL_GetTick() - t0 < to);
    return false;
}

static bool sim_cmd(const char *cmd, const char *expect, uint32_t to)
{
    sim_poll();                                   /* absorbe ce qui traine */
    rl = 0; resp[0] = 0;
    HAL_UART_Transmit(&huart2, (uint8_t *)cmd, (uint16_t)strlen(cmd), 500);
    HAL_UART_Transmit(&huart2, (uint8_t *)"\r", 1, 100);
    return sim_wait(expect, to);
}

static void show(const char *tag)
{
    char t[sizeof resp];
    size_t j = 0;
    for (size_t i = 0; resp[i] && j < sizeof t - 1U; i++) t[j++] = (resp[i] == '\n') ? ' ' : resp[i];
    t[j] = 0;
    printf("[SIM] %s : %s\r\n", tag, t);
}

/* ---------- mise en route : modem + reseau + GPRS ---------- */
static bool bring_up(void)
{
    char cmd[96];
    bool ok = false;
    s_net_ok = false;

    for (int i = 0; i < 10 && !ok; i++) ok = sim_cmd("AT", "OK", 500);
    if (!ok) {
        printf("[SIM] aucune reponse a AT : alimentation (4 V, 2 A) ? TX/RX ? vitesse %u ?\r\n", (unsigned)SIM_BAUD);
        return false;
    }
    sim_cmd("ATE0", "OK", 1000);                                   /* pas d'echo */
    if (!sim_cmd("AT+CPIN?", "READY", 3000)) {
        printf("[SIM] carte SIM absente, ou code PIN actif (desactive-le)\r\n");
        return false;
    }

    ok = false;
    uint32_t t0 = HAL_GetTick();
    while (HAL_GetTick() - t0 < 60000U) {                          /* attente enregistrement reseau */
        if (sim_cmd("AT+CREG?", "OK", 1000) && (strstr(resp, ",1") || strstr(resp, ",5"))) { ok = true; break; }
        HAL_Delay(1000);
    }
    if (!ok) { printf("[SIM] pas d'enregistrement reseau (antenne ? couverture 2G ?)\r\n"); return false; }
    s_net_ok = true;
#if FEATURE_SMS
    if (!sim_cmd("AT+CMGF=1", "OK", 2000))                  printf("[SMS] mode texte ECHEC\r\n");
    sim_cmd("AT+CSCS=\"GSM\"", "OK", 2000);
    if (!sim_cmd("AT+CNMI=2,2,0,0,0", "OK", 2000))          printf("[SMS] reception directe ECHEC\r\n");
    sim_cmd("AT+CMGD=1,4", "OK", 5000);                       /* vide la memoire des SMS */
    printf("[SMS] pret (envoi + reception)\r\n");
#endif

    if (sim_cmd("AT+CSQ", "OK", 1000)) show("signal CSQ (10-31 = bon, 99 = aucun)");

    sim_cmd("AT+CIPSHUT", "SHUT OK", 10000);
    if (!sim_cmd("AT+CGATT=1", "OK", 10000)) { printf("[SIM] attache GPRS ECHEC\r\n"); return false; }
    sim_cmd("AT+CIPMUX=0", "OK", 1000);                            /* une seule connexion */
    sim_cmd("AT+CIPHEAD=1", "OK", 1000);                           /* "+IPD,n:" avant les donnees */
    snprintf(cmd, sizeof cmd, "AT+CSTT=\"%s\",\"%s\",\"%s\"", SIM_APN, SIM_APN_USER, SIM_APN_PASS);
    if (!sim_cmd(cmd, "OK", 3000)) { printf("[SIM] APN refuse\r\n"); return false; }
    if (!sim_cmd("AT+CIICR", "OK", 30000)) { printf("[SIM] activation GPRS ECHEC (APN ? forfait data ?)\r\n"); return false; }
    if (!sim_cmd("AT+CIFSR", ".", 3000)) { printf("[SIM] pas d'adresse IP\r\n"); return false; }
    show("IP");
    return true;
}

/* Le module Wi-Fi ISM43362 de la carte n'est pas utilise ici, mais il partage le bus SPI3 avec
   le BLE. On le DESELECTIONNE (CS = 1) et on le maintient en RESET (RST = 0) : sa sortie MISO
   reste alors en haute impedance et ne perturbe pas le BLE.
   (Reset du module = niveau bas, a verifier dans UM2153 si le BLE est instable.) */
static void park_wifi_module(void)
{
    GPIO_InitTypeDef g = {0};
    __HAL_RCC_GPIOE_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_0, GPIO_PIN_SET);      /* PE0 : CS Wi-Fi  -> inactif */
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_8, GPIO_PIN_RESET);    /* PE8 : RST Wi-Fi -> en reset */
    g.Pin = GPIO_PIN_0 | GPIO_PIN_8; g.Mode = GPIO_MODE_OUTPUT_PP;
    g.Pull = GPIO_NOPULL; g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOE, &g);
}

/* ---------- interface identique a net_wifi.h ---------- */
bool net_wifi_init(void)
{
    park_wifi_module();
    printf("[SIM] USART2 baud=%lu BRR=%lu (attendu 9600 / 8333)\r\n",
           (unsigned long)huart2.Init.BaudRate, (unsigned long)huart2.Instance->BRR);
    HAL_UART_Receive_IT(&huart2, &rx_byte, 1);
    s_init_ok  = true;
    s_last_try = HAL_GetTick() - SIM_RETRY_MS;                     /* 1er essai immediat */
    return true;
}

void net_wifi_process(void)
{
    if (!s_init_ok) return;
    sim_poll();
    if (s_up) return;
    if (HAL_GetTick() - s_last_try < SIM_RETRY_MS) return;
    s_last_try = HAL_GetTick();
    printf("[SIM] initialisation modem + GPRS (bloquant, jusqu'a ~1 min)...\r\n");
    if (bring_up()) { s_up = true; printf("[SIM] GPRS actif\r\n"); }
    else            { printf("[SIM] echec, nouvel essai dans %u s\r\n", (unsigned)(SIM_RETRY_MS / 1000U)); }
}

bool net_wifi_is_up(void)     { return s_up; }
void net_wifi_mark_down(void) { s_up = false; s_sock = false; s_last_try = HAL_GetTick(); }

bool net_tcp_open(const char *host, uint16_t port)
{
    char cmd[96];
    if (!s_up) return false;
    if (s_sock) { sim_cmd("AT+CIPCLOSE", "CLOSE OK", 3000); s_sock = false; }
    tcp_h = tcp_t = 0; ipd_left = 0;
    snprintf(cmd, sizeof cmd, "AT+CIPSTART=\"TCP\",\"%s\",\"%u\"", host, (unsigned)port);
    s_sock = sim_cmd(cmd, "CONNECT OK", 20000);
    if (!s_sock) printf("[NET] connexion TCP %s:%u ECHEC\r\n", host, (unsigned)port);
    return s_sock;
}

void net_tcp_close(void)
{
    if (!s_sock) return;
    sim_cmd("AT+CIPCLOSE", "CLOSE OK", 3000);
    s_sock = false;
}

int net_tcp_send(const uint8_t *d, int len)
{
    char cmd[32];
    if (!s_sock || len <= 0 || len > 1400) return -1;
    snprintf(cmd, sizeof cmd, "AT+CIPSEND=%d", len);
    if (!sim_cmd(cmd, ">", 5000)) return -1;
    rl = 0; resp[0] = 0;
    HAL_UART_Transmit(&huart2, (uint8_t *)d, (uint16_t)len, 2000);
    return sim_wait("SEND OK", 10000) ? len : -1;
}

int net_tcp_recv(uint8_t *buf, int len, uint32_t timeout_ms)
{
    uint32_t t0 = HAL_GetTick();
    do {
        sim_poll();
        int n = tcp_avail();
        if (n > 0) {
            if (n > len) n = len;
            for (int i = 0; i < n; i++) { buf[i] = tcp[tcp_t]; tcp_t = (uint16_t)((tcp_t + 1U) % TCP_SIZE); }
            return n;
        }
        if (!s_sock) return -1;                                    /* serveur ferme / GPRS perdu */
    } while (HAL_GetTick() - t0 < timeout_ms);
    return 0;
}

/* ---------- SMS ---------- */
bool sms_send(const char *number, const char *text)
{
    char cmd[48];
    bool ok;
    if (!s_net_ok) return false;
    snprintf(cmd, sizeof cmd, "AT+CMGS=\"%s\"", number);
    if (!sim_cmd(cmd, ">", 5000)) {
        uint8_t esc = 0x1B;                                        /* annule la saisie */
        HAL_UART_Transmit(&huart2, &esc, 1, 100);
        printf("[SMS] vers %s : ECHEC (pas d'invite)\r\n", number);
        return false;
    }
    rl = 0; resp[0] = 0;
    HAL_UART_Transmit(&huart2, (uint8_t *)text, (uint16_t)strlen(text), 1000);
    {
        uint8_t z = 0x1A;                                          /* Ctrl+Z : fin du message */
        HAL_UART_Transmit(&huart2, &z, 1, 100);
    }
    ok = sim_wait("+CMGS:", 30000);
    printf("[SMS] vers %s : %s\r\n", number, ok ? "envoye" : "ECHEC (credit ? SMSC ?)");
    return ok;
}

bool sms_receive(char *from, int from_size, char *text, int text_size)
{
    sim_poll();
    if (!sms_ready) return false;
    strncpy(from, sms_from, (size_t)from_size - 1U); from[from_size - 1] = 0;
    strncpy(text, sms_body, (size_t)text_size - 1U); text[text_size - 1] = 0;
    sms_ready = false;
    return true;
}

#else   /* FEATURE_SIM = 0 : remplacants vides (pour que uart_dispatch.c compile toujours) */
bool sms_send(const char *number, const char *text) { printf("[SMS-OFF] %s : %s\r\n", number, text); return true; }
bool sms_receive(char *f, int fs, char *t, int ts) { (void)f; (void)fs; (void)t; (void)ts; return false; }
void sim_rx_cplt(UART_HandleTypeDef *h)  { (void)h; }
void sim_rx_error(UART_HandleTypeDef *h) { (void)h; }
#endif
