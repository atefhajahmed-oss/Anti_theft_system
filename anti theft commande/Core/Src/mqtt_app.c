/* mqtt_app.c : client MQTT 3.1.1 minimal (Paho MQTTPacket) au-dessus de net_wifi.h
 * (SIM800L par net_sim.c, ou Wi-Fi ISM43362 par net_wifi.c).
 *
 * - QoS 0, une connexion, reconnexion automatique toutes les MQTT_RETRY_MS.
 * - Last Will : si la carte disparait, le broker publie "OFFLINE" (retenu) sur son topic d'etat.
 * - Lecture non bloquante : on ne lance le decodage d'un paquet que si un 1er octet est arrive
 *   (l'ancienne version interpretait "aucune donnee" comme une erreur et se deconnectait).
 */
#include "main.h"
#include "app_config.h"
#include "mqtt_app.h"
#include <stdio.h>
#include <string.h>

static mqtt_msg_cb_t s_cb;
void mqtt_app_set_callback(mqtt_msg_cb_t cb) { s_cb = cb; }

#if FEATURE_MQTT
#include "net_wifi.h"
#include "MQTTPacket.h"

#if defined(ROLE_COMMAND)
static const char *const k_sub[] = { TOPIC_CMD, TOPIC_CONFIRM, TOPIC_LOCATION };
#else
static const char *const k_sub[] = { TOPIC_CMD, TOPIC_CONFIRM };
#endif
#define N_SUB ((int)(sizeof(k_sub) / sizeof(k_sub[0])))

static uint8_t  txbuf[320], rxbuf[320];
static bool     s_up, s_ping_pending;
static uint16_t s_pid = 1;
static uint32_t s_last_try, s_last_poll, s_last_tx, s_ping_t;
static int      s_pre = -1;                  /* 1er octet deja lu par read_packet() */
static uint8_t  s_fails;                     /* echecs de connexion consecutifs */

/* Lecture pour MQTTPacket_read : rend exactement count octets (ou moins si delai depasse) */
static int rd(unsigned char *buf, int count)
{
    int got = 0;
    uint32_t t0 = HAL_GetTick();
    if (count > 0 && s_pre >= 0) { buf[0] = (unsigned char)s_pre; s_pre = -1; got = 1; }
    while (got < count && (HAL_GetTick() - t0) < 3000U) {
        int n = net_tcp_recv(buf + got, count - got, 100);
        if (n < 0) return -1;
        got += n;
    }
    return got;
}

/* 0 = rien recu, > 0 = type du paquet, -1 = socket fermee, -2 = paquet invalide */
static int read_packet(uint32_t first_byte_timeout_ms)
{
    uint8_t b;
    int n = net_tcp_recv(&b, 1, first_byte_timeout_ms);
    if (n <= 0) return n;
    s_pre = b;
    int t = MQTTPacket_read(rxbuf, sizeof rxbuf, rd);
    s_pre = -1;
    return (t > 0) ? t : -2;
}

static bool wait_packet(int type, uint32_t timeout_ms)
{
    uint32_t t0 = HAL_GetTick();
    while (HAL_GetTick() - t0 < timeout_ms) {
        int t = read_packet(200);
        if (t == type) return true;
        if (t < 0) return false;
    }
    return false;
}

static void drop(const char *why)
{
    printf("[MQTT] deconnecte (%s)\r\n", why);
    net_tcp_close();
    s_up = false;
    s_last_try = HAL_GetTick();
}

static bool connect_sequence(void)
{
    int len;
    if (!net_tcp_open(MQTT_BROKER_HOST, MQTT_BROKER_PORT)) return false;

    MQTTPacket_connectData d = MQTTPacket_connectData_initializer;
    d.MQTTVersion         = 4;                      /* MQTT 3.1.1 */
    d.clientID.cstring    = MQTT_CLIENT_ID;
    d.keepAliveInterval   = MQTT_KEEPALIVE_S;
    d.cleansession        = 1;
    d.willFlag            = 1;                      /* derniere volonte : "OFFLINE" retenu */
    d.will.topicName.cstring = TOPIC_STATUS;
    d.will.message.cstring   = "OFFLINE";
    d.will.retained       = 1;
    d.will.qos            = 0;
#ifdef MQTT_USER
    d.username.cstring    = MQTT_USER;
    d.password.cstring    = MQTT_PASS;
#endif
    len = MQTTSerialize_connect(txbuf, sizeof txbuf, &d);
    if (len <= 0 || net_tcp_send(txbuf, len) != len) goto fail;
    if (!wait_packet(CONNACK, 10000)) goto fail;
    {
        unsigned char sp, rc;
        if (MQTTDeserialize_connack(&sp, &rc, rxbuf, sizeof rxbuf) != 1 || rc != 0) {
            printf("[MQTT] CONNACK refuse (code %u)\r\n", (unsigned)rc);
            goto fail;
        }
    }

    MQTTString tf[N_SUB]; int qos[N_SUB];
    for (int i = 0; i < N_SUB; i++) {
        tf[i] = (MQTTString)MQTTString_initializer;
        tf[i].cstring = (char *)k_sub[i];
        qos[i] = 0;
    }
    len = MQTTSerialize_subscribe(txbuf, sizeof txbuf, 0, s_pid++, N_SUB, tf, qos);
    if (len <= 0 || net_tcp_send(txbuf, len) != len) goto fail;
    if (!wait_packet(SUBACK, 10000)) goto fail;
    {
        unsigned short pid; int cnt = 0; int granted[N_SUB];
        if (MQTTDeserialize_suback(&pid, N_SUB, &cnt, granted, rxbuf, sizeof rxbuf) != 1) goto fail;
        for (int i = 0; i < cnt; i++) if (granted[i] == 0x80) goto fail;
    }
    s_up = true; s_ping_pending = false; s_fails = 0;
    s_last_tx = s_last_poll = HAL_GetTick();
    printf("[MQTT] connecte a %s:%d, %d topics abonnes\r\n", MQTT_BROKER_HOST, MQTT_BROKER_PORT, N_SUB);
    return true;
fail:
    net_tcp_close();
    printf("[MQTT] echec de connexion\r\n");
    return false;
}

void mqtt_app_init(void)
{
    s_up = false;
    s_last_try = HAL_GetTick() - MQTT_RETRY_MS;
}

bool mqtt_app_is_connected(void) { return s_up; }

static bool publish(const char *topic, const char *payload, int retained)
{
    if (!s_up) return false;
    MQTTString t = MQTTString_initializer;
    t.cstring = (char *)topic;
    int len = MQTTSerialize_publish(txbuf, sizeof txbuf, 0, 0, (unsigned char)retained, 0, t,
                                    (unsigned char *)payload, (int)strlen(payload));
    if (len <= 0) { printf("[MQTT] message trop long pour %s\r\n", topic); return false; }
    if (net_tcp_send(txbuf, len) != len) { drop("envoi"); return false; }
    s_last_tx = HAL_GetTick();
    printf("[MQTT] >> %s = %s\r\n", topic, payload);
    return true;
}

bool mqtt_app_publish(const char *topic, const char *payload)          { return publish(topic, payload, 0); }
bool mqtt_app_publish_retained(const char *topic, const char *payload) { return publish(topic, payload, 1); }

static void poll_incoming(void)
{
    for (int k = 0; k < 4 && s_up; k++) {               /* au plus 4 paquets par passage */
        int t = read_packet(5);
        if (t == 0) return;                              /* rien en attente */
        if (t == PUBLISH) {
            unsigned char dup, retained; int qos, plen; unsigned short pid;
            MQTTString tn; unsigned char *pl;
            if (MQTTDeserialize_publish(&dup, &qos, &retained, &pid, &tn, &pl, &plen,
                                        rxbuf, sizeof rxbuf) == 1) {
                char topic[64], payload[128];
                int tl = tn.lenstring.len; if (tl > (int)sizeof topic - 1) tl = (int)sizeof topic - 1;
                int pl2 = plen;            if (pl2 > (int)sizeof payload - 1) pl2 = (int)sizeof payload - 1;
                memcpy(topic, tn.lenstring.data, (size_t)tl);  topic[tl] = 0;
                memcpy(payload, pl, (size_t)pl2);              payload[pl2] = 0;
                printf("[MQTT] << %s = %s%s\r\n", topic, payload, retained ? " (retenu)" : "");
                if (s_cb) s_cb(topic, payload);
            }
        } else if (t == PINGRESP) {
            s_ping_pending = false;
        } else if (t == -1) {
            drop("socket fermee");
        } else if (t < 0) {
            drop("paquet invalide");
        }
    }
}

void mqtt_app_process(void)
{
    uint32_t now = HAL_GetTick();
    if (!s_up) {
        if (!net_wifi_is_up()) return;
        if (now - s_last_try >= MQTT_RETRY_MS) {
            s_last_try = now;
            if (!connect_sequence() && ++s_fails >= WIFI_REJOIN_AFTER_FAILS) {
                /* Hotspot coupe puis revenu : le module Wi-Fi ne se re-associe pas tout seul. */
                s_fails = 0;
                printf("[MQTT] %d echecs de suite : on rejoint le Wi-Fi\r\n", WIFI_REJOIN_AFTER_FAILS);
                net_wifi_mark_down();
            }
        }
        return;
    }
    if (!net_wifi_is_up()) { drop("liaison perdue"); return; }
    if (now - s_last_poll >= MQTT_POLL_MS) { s_last_poll = now; poll_incoming(); }
    if (!s_up) return;

    if (!s_ping_pending && now - s_last_tx >= (MQTT_KEEPALIVE_S * 1000U) / 2U) {
        int len = MQTTSerialize_pingreq(txbuf, sizeof txbuf);
        if (len > 0 && net_tcp_send(txbuf, len) == len) {
            s_last_tx = now; s_ping_pending = true; s_ping_t = now;
        } else { drop("ping"); }
    } else if (s_ping_pending && now - s_ping_t > 15000U) {
        drop("pas de PINGRESP");
        net_wifi_mark_down();                      /* force aussi la reconnexion reseau */
    }
}

#else  /* MQTT desactive : les publications sont simplement affichees */
void mqtt_app_init(void) {}
void mqtt_app_process(void) {}
bool mqtt_app_is_connected(void) { return false; }
bool mqtt_app_publish(const char *topic, const char *payload)
{
    printf("[MQTT-OFF] %s = %s\r\n", topic, payload);
    return true;
}
bool mqtt_app_publish_retained(const char *topic, const char *payload) { return mqtt_app_publish(topic, payload); }
#endif
