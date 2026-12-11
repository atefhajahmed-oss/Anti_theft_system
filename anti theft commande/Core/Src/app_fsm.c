#include "main.h"
#include "app_config.h"
#include "app_fsm.h"
#include "ble_link.h"
#include "mqtt_app.h"
#include "net_wifi.h"
#include "sms_link.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>

typedef enum { ST_INIT = 0, ST_NORMAL, ST_ALERTE, ST_SUIVI } state_t;
static const char *const k_names[] = { "INIT", "NORMAL", "ALERTE", "SUIVI" };

static state_t  s_state;
static bool     s_lost, s_muted, s_status_dirty, s_prev_mqtt, s_manual_led, s_manual_val;
static uint32_t s_lost_at, s_next_alert, s_last_print, s_last_status_try;

/* confirmation recue par SMS a re-publier sur MQTT pour que la carte du vehicule la recoive */
static const char *s_pub_confirm;
static uint32_t    s_pub_next;
static uint8_t     s_pub_tries;

#if FEATURE_SMS
#define SMSQ_N   4
#define SMS_LEN  120
static char     s_q[SMSQ_N][SMS_LEN];
static uint8_t  s_q_n, s_q_fail;
static uint32_t s_sms_retry_at, s_next_sms_alert, s_next_sms_loc;
static uint8_t  s_sms_alert_count, s_sms_loc_count;

/* Met un SMS en file (le plus ancien est ecrase si la file est pleine) */
static void sms_enqueue(const char *txt)
{
    if (s_q_n == SMSQ_N) { memmove(s_q[0], s_q[1], (SMSQ_N - 1) * SMS_LEN); s_q_n--; }
    strncpy(s_q[s_q_n], txt, SMS_LEN - 1); s_q[s_q_n][SMS_LEN - 1] = 0;
    s_q_n++;
}

static void sms_flush(uint32_t now)
{
    if (!s_q_n || (int32_t)(now - s_sms_retry_at) < 0) return;
    if (sms_send(SMS_NUMBER, s_q[0])) {
        s_q_fail = 0;
    } else if (++s_q_fail < 3) {
        s_sms_retry_at = now + SMS_RETRY_MS;                 /* on reessaie plus tard */
        return;
    } else {
        printf("[SMS] abandon apres 3 echecs\r\n"); s_q_fail = 0;
    }
    memmove(s_q[0], s_q[1], (SMSQ_N - 1) * SMS_LEN); s_q_n--;
}
#else
#define sms_enqueue(t) ((void)0)
#endif

static void led(GPIO_TypeDef *port, uint16_t pin, bool on)
{
    HAL_GPIO_WritePin(port, pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void set_state(state_t s)
{
    s_state = s;
    s_status_dirty = true;
    s_next_alert = 0;
    printf("[FSM] -> %s\r\n", k_names[s]);
#if FEATURE_SMS
    uint32_t now = HAL_GetTick();
    if (s == ST_ALERTE) {
        s_sms_alert_count = 0; s_next_sms_alert = now + SMS_ALERT_REPEAT_MS;
        sms_enqueue("ALERTE ANTI-VOL: lien BLE perdu avec le vehicule. "
                    "Repondre VOL " SMS_CODE " si vol, OK " SMS_CODE " si fausse alarme.");
    } else if (s == ST_SUIVI) {
        s_sms_loc_count = 0; s_next_sms_loc = 0;
        sms_enqueue("VOL CONFIRME: suivi GPS actif. La position arrive bientot.");
    }
#endif
}

/* Confirmation de l'utilisateur (MQTT ou SMS). from_sms : on la re-publie aussi sur MQTT. */
static void apply_confirm(bool theft, bool from_sms)
{
    if (theft) {
        if (s_state != ST_SUIVI) set_state(ST_SUIVI);
#if FEATURE_SMS
        else if (from_sms) { s_sms_loc_count = 0; s_next_sms_loc = 0; }   /* "VOL" renvoye : rearme les SMS de position */
#endif
    } else if (s_state == ST_ALERTE || s_state == ST_SUIVI) {
        s_muted = s_lost;                    /* pas de nouvelle alerte tant que le lien n'est pas revenu */
        led(LED1_GPIO_Port, LED1_Pin, false);
        set_state(ST_NORMAL);
        sms_enqueue("Fausse alarme enregistree. Systeme NORMAL.");
    }
    if (from_sms) { s_pub_confirm = theft ? "THEFT" : "FALSE_ALARM"; s_pub_next = 0; s_pub_tries = 0; }
}

#if FEATURE_SMS
/* extrait la valeur de "key": dans un JSON tres simple */
static bool json_val(const char *p, const char *key, char *out, size_t n)
{
    char pat[16];
    snprintf(pat, sizeof pat, "\"%s\":", key);
    const char *s = strstr(p, pat);
    size_t i = 0;
    if (!s) return false;
    for (s += strlen(pat); *s && *s != ',' && *s != '}' && i < n - 1U; s++) out[i++] = *s;
    out[i] = 0;
    return i > 0;
}

static void forward_location_by_sms(const char *payload)
{
    uint32_t now = HAL_GetTick();
    char lat[16], lon[16], msg[SMS_LEN];
    if (s_state != ST_SUIVI || s_sms_loc_count >= SMS_LOC_MAX || (int32_t)(now - s_next_sms_loc) < 0) return;
    s_next_sms_loc = now + SMS_LOC_PERIOD_MS;
    s_sms_loc_count++;
    if (json_val(payload, "lat", lat, sizeof lat) && json_val(payload, "lon", lon, sizeof lon))
        snprintf(msg, sizeof msg, "VOL: position du vehicule https://maps.google.com/?q=%s,%s", lat, lon);
    else
        snprintf(msg, sizeof msg, "VOL: position GPS indisponible (pas de fix). Nouvel essai bientot.");
    sms_enqueue(msg);
}

/* compare deux numeros sur leurs 8 derniers chiffres (+21656852634, 0021656852634, 56852634 ...) */
static bool same_number(const char *a, const char *b)
{
    char da[24], db[24]; size_t na = 0, nb = 0;
    for (; *a && na < sizeof da - 1U; a++) if (isdigit((unsigned char)*a)) da[na++] = *a;
    for (; *b && nb < sizeof db - 1U; b++) if (isdigit((unsigned char)*b)) db[nb++] = *b;
    if (na < 8 || nb < 8) return false;
    return memcmp(da + na - 8, db + nb - 8, 8) == 0;
}

static void handle_sms(const char *from, const char *text)
{
    char w1[20] = {0}, w2[20] = {0};
    int n;
    if (!same_number(from, SMS_NUMBER)) { printf("[SMS] ignore (expediteur inconnu %s)\r\n", from); return; }
    n = sscanf(text, "%19s %19s", w1, w2);
    for (char *p = w1; *p; p++) *p = (char)toupper((unsigned char)*p);
    printf("[SMS] recu de %s : %s\r\n", from, w1);
    if (n < 1) return;
    if (SMS_CODE[0] && strcmp(w2, SMS_CODE) != 0) { sms_enqueue("Code incorrect."); return; }

    if (!strcmp(w1, "VOL") || !strcmp(w1, "THEFT"))                                   apply_confirm(true, true);
    else if (!strcmp(w1, "OK") || !strcmp(w1, "FALSE_ALARM") || !strcmp(w1, "FAUSSE")) apply_confirm(false, true);
    else if (!strcmp(w1, "ETAT") || !strcmp(w1, "STATUS")) {
        char msg[SMS_LEN];
        snprintf(msg, sizeof msg, "Etat: %s. BLE: %s. MQTT: %s.", k_names[s_state],
                 ble_link_is_connected() ? "connecte" : "coupe", mqtt_app_is_connected() ? "ok" : "hors ligne");
        sms_enqueue(msg);
    } else {
        sms_enqueue("Commande inconnue. Envoyer: VOL " SMS_CODE ", OK " SMS_CODE " ou ETAT " SMS_CODE ".");
    }
}
#endif

/* Messages MQTT recus */
static void on_msg(const char *topic, const char *payload)
{
    if (strcmp(topic, TOPIC_CMD) == 0) {                         /* test : LED1 (hors ALERTE/SUIVI) */
        if (strcmp(payload, "LED_ON") == 0)  { s_manual_led = true; s_manual_val = true; }
        if (strcmp(payload, "LED_OFF") == 0) { s_manual_led = true; s_manual_val = false; }
        if (strcmp(payload, "STATUS") == 0)  s_status_dirty = true;
    } else if (strcmp(topic, TOPIC_CONFIRM) == 0) {
        if (strcmp(payload, "THEFT") == 0)                                      apply_confirm(true, false);
        else if (strcmp(payload, "FALSE_ALARM") == 0 || strcmp(payload, "RESET") == 0) apply_confirm(false, false);
    } else if (strcmp(topic, TOPIC_LOCATION) == 0) {
        printf("[FSM] position anti-theft : %s\r\n", payload);
#if FEATURE_SMS
        forward_location_by_sms(payload);                        /* relais par SMS vers ton telephone */
#endif
    }
}

void app_fsm_init(void)
{
    mqtt_app_set_callback(on_msg);
    set_state(ST_INIT);
}

static void update_leds(uint32_t now)
{
    switch (s_state) {
    case ST_INIT:   led(LED2_GPIO_Port, LED2_Pin, (now / 125U) & 1U);       /* clignote vite */
                    led(LED1_GPIO_Port, LED1_Pin, s_manual_led && s_manual_val);
                    break;
    case ST_NORMAL: led(LED2_GPIO_Port, LED2_Pin, (now % 1000U) < 100U);    /* flash court / s */
                    led(LED1_GPIO_Port, LED1_Pin, s_manual_led ? s_manual_val : ble_link_is_connected());
                    break;
    case ST_ALERTE: { bool b = (now / 100U) & 1U;                            /* 2 LED alternees */
                      led(LED1_GPIO_Port, LED1_Pin, b); led(LED2_GPIO_Port, LED2_Pin, !b); }
                    break;
    case ST_SUIVI:  led(LED1_GPIO_Port, LED1_Pin, true);                     /* 2 LED fixes */
                    led(LED2_GPIO_Port, LED2_Pin, true);
                    break;
    }
}

void app_fsm_process(void)
{
    uint32_t now  = HAL_GetTick();
    bool     link = ble_link_is_connected();

#if FEATURE_SMS
    {   /* commandes recues par SMS */
        char from[24], txt[100];
        if (sms_receive(from, sizeof from, txt, sizeof txt)) handle_sms(from, txt);
    }
#endif

    /* suivi de la perte de lien */
    if (link) { s_lost = false; s_muted = false; }
    else if (s_state != ST_INIT && !s_lost) { s_lost = true; s_lost_at = now; printf("[FSM] lien BLE perdu\r\n"); }

    switch (s_state) {
    case ST_INIT:
        if (link) set_state(ST_NORMAL);
        break;
    case ST_NORMAL:
        if (s_lost && !s_muted && now - s_lost_at >= LINK_GRACE_MS) set_state(ST_ALERTE);
        break;
    case ST_ALERTE:
        if ((int32_t)(now - s_next_alert) >= 0) {
            char a[64];
        snprintf(a, sizeof a, "{\"status\":\"BLE_LOST\",\"since_s\":%lu}", (unsigned long)((now - s_lost_at) / 1000U));
        if (mqtt_app_publish(TOPIC_ALERT, a))
                s_next_alert = now + ALERT_REPEAT_MS;
            else
                s_next_alert = now + 1000U;                 /* MQTT indisponible : reessai 1 s */
        }
#if FEATURE_SMS
        if (s_sms_alert_count < SMS_ALERT_MAX && (int32_t)(now - s_next_sms_alert) >= 0) {
            s_sms_alert_count++; s_next_sms_alert = now + SMS_ALERT_REPEAT_MS;
            sms_enqueue("RAPPEL ALERTE ANTI-VOL: lien BLE toujours perdu. "
                        "Repondre VOL " SMS_CODE " ou OK " SMS_CODE ".");
        }
#endif
        break;
    case ST_SUIVI:
        break;
    }

    /* confirmation recue par SMS : la republier sur MQTT jusqu'a ce que ca passe (30 essais max) */
    if (s_pub_confirm && (int32_t)(now - s_pub_next) >= 0) {
        if (mqtt_app_publish(TOPIC_CONFIRM, s_pub_confirm) || ++s_pub_tries >= 30) s_pub_confirm = NULL;
        else s_pub_next = now + 2000U;
    }

    /* (re)connexion MQTT : republier l'etat (le broker a pu publier "OFFLINE") */
    {
        bool m = mqtt_app_is_connected();
        if (m && !s_prev_mqtt) s_status_dirty = true;
        s_prev_mqtt = m;
    }

    /* publication de l'etat (retenu) quand MQTT est disponible */
    if (s_status_dirty && now - s_last_status_try >= 500U) {
        s_last_status_try = now;
        if (mqtt_app_publish_retained(TOPIC_STATUS, k_names[s_state])) s_status_dirty = false;
    }

    update_leds(now);

    if (now - s_last_print >= STATUS_PRINT_MS) {
        s_last_print = now;
        printf("[%s] etat=%s ble=%d net=%d mqtt=%d\r\n", ROLE_NAME, k_names[s_state],
               (int)link, (int)net_wifi_is_up(), (int)mqtt_app_is_connected());
    }

#if FEATURE_SMS
    sms_flush(now);                  /* en dernier : l'envoi d'un SMS peut prendre plusieurs secondes */
#endif
}
