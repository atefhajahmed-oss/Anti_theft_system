/* app_fsm.c : machine a etats de la carte VEHICULE.
 *
 *   NORMAL : au repos. Publie l'etat (retenu), les mesures capteurs (TOPIC_SENSORS) toutes les
 *            SENS_PERIOD_MS et chaque evenement capteur (TOPIC_EVENT) des qu'il survient.
 *   SUIVI  : vol confirme (TOPIC_CONFIRM = THEFT). En plus, publie la position GPS toutes les
 *            LOC_PERIOD_MS : {"lat":..,"lon":..,"sats":..,"fix":1} ou {"fix":0} sans fix valide.
 *   Retour a NORMAL : TOPIC_CONFIRM = FALSE_ALARM ou RESET.
 *
 * La carte vehicule ne decide pas seule d'un vol : c'est la commande qui detecte la perte BLE,
 * et l'utilisateur qui confirme. Cette carte recoit la confirmation directement par MQTT.
 */
#include "main.h"
#include "app_config.h"
#include "app_fsm.h"
#include "ble_link.h"
#include "gps.h"
#include "sensors.h"
#include "mqtt_app.h"
#include "net_wifi.h"
#include <stdio.h>
#include <string.h>

typedef enum { ST_NORMAL = 0, ST_SUIVI } state_t;
static const char *const k_names[] = { "NORMAL", "SUIVI" };

static state_t  s_state;
static bool     s_status_dirty, s_prev_link, s_prev_mqtt, s_manual_led1, s_manual_val, s_sens_now;
static uint32_t s_next_loc, s_next_sens, s_last_print, s_last_status_try;
static uint8_t  s_evt_pending;

static void led(GPIO_TypeDef *port, uint16_t pin, bool on)
{
    HAL_GPIO_WritePin(port, pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void set_state(state_t s)
{
    s_state = s;
    s_status_dirty = true;
    s_next_loc = HAL_GetTick();                 /* 1re position tout de suite en SUIVI */
    printf("[FSM] -> %s\r\n", k_names[s]);
}

static void on_msg(const char *topic, const char *payload)
{
    if (strcmp(topic, TOPIC_CMD) == 0) {                         /* commandes de test */
        if (strcmp(payload, "LED_ON") == 0)  { s_manual_led1 = true; s_manual_val = true; }
        if (strcmp(payload, "LED_OFF") == 0) { s_manual_led1 = true; s_manual_val = false; }
        if (strcmp(payload, "LED_AUTO") == 0) s_manual_led1 = false;
        if (strcmp(payload, "SENSORS") == 0)  s_sens_now = true;
        if (strcmp(payload, "STATUS") == 0)   s_status_dirty = true;
    } else if (strcmp(topic, TOPIC_CONFIRM) == 0) {
        if (strcmp(payload, "THEFT") == 0 && s_state != ST_SUIVI) set_state(ST_SUIVI);
        else if ((strcmp(payload, "FALSE_ALARM") == 0 || strcmp(payload, "RESET") == 0) && s_state == ST_SUIVI)
            set_state(ST_NORMAL);
    }
}

void app_fsm_init(void)
{
    mqtt_app_set_callback(on_msg);
    set_state(ST_NORMAL);
    s_next_sens = HAL_GetTick() + 5000U;
}

static const char *evt_name(uint8_t bit)
{
    switch (bit) {
    case SENS_EVT_FLAME: return "FLAME";
    case SENS_EVT_SMOKE: return "SMOKE";
    case SENS_EVT_SHOCK: return "SHOCK";
    case SENS_EVT_PIR:   return "MOTION";
    default:             return "?";
    }
}

static void publish_events(void)
{
    s_evt_pending |= sensors_take_events();
    for (uint8_t bit = 1; bit && s_evt_pending; bit <<= 1) {
        if (!(s_evt_pending & bit)) continue;
        char js[96];
        sensors_data_t d;
        sensors_get(&d);
        snprintf(js, sizeof js, "{\"type\":\"%s\",\"state\":\"%s\",\"smoke\":%u}",
                 evt_name(bit), k_names[s_state], (unsigned)d.smoke_raw);
        printf("[SENS] evenement %s\r\n", evt_name(bit));
        if (mqtt_app_publish(TOPIC_EVENT, js) || !mqtt_app_is_connected())
            s_evt_pending &= (uint8_t)~bit;        /* hors ligne : affiche puis oublie */
        else
            break;                                  /* envoi rate : on reessaie au prochain tour */
    }
}

void app_fsm_process(void)
{
    uint32_t now  = HAL_GetTick();
    bool     link = ble_link_is_connected();

    if (link != s_prev_link) {
        s_prev_link = link;
        printf("[FSM] lien BLE %s\r\n", link ? "CONNECTE" : "COUPE");
    }

    /* (re)connexion MQTT : republier l'etat (le broker a pu publier "OFFLINE") */
    {
        bool m = mqtt_app_is_connected();
        if (m && !s_prev_mqtt) { s_status_dirty = true; s_sens_now = true; }
        s_prev_mqtt = m;
    }

    /* SUIVI : publier la position periodiquement */
    if (s_state == ST_SUIVI && (int32_t)(now - s_next_loc) >= 0) {
        char json[112];
        gps_fix_t f;
        if (!(gps_get_fix(&f) && gps_format_json(json, sizeof json, &f)))
            strcpy(json, "{\"fix\":0}");
        s_next_loc = mqtt_app_publish(TOPIC_LOCATION, json) ? now + LOC_PERIOD_MS : now + 1000U;
    }

    /* capteurs : evenements immediats + mesures periodiques */
    publish_events();
    if (FEATURE_SENSORS && (s_sens_now || (int32_t)(now - s_next_sens) >= 0)) {
        char json[160];
        sensors_data_t d;
        sensors_get(&d);
        if (sensors_format_json(json, sizeof json, &d) && mqtt_app_publish(TOPIC_SENSORS, json)) {
            sensors_clear_latched();
            s_next_sens = now + SENS_PERIOD_MS;
        } else {
            s_next_sens = now + 2000U;
        }
        s_sens_now = false;
    }

    /* publication de l'etat (retenu) quand MQTT est disponible */
    if (s_status_dirty && now - s_last_status_try >= 500U) {
        s_last_status_try = now;
        if (mqtt_app_publish_retained(TOPIC_STATUS, k_names[s_state])) s_status_dirty = false;
    }

    /* LEDs : LED1 = lien BLE (ou commande manuelle de test), LED2 = etat */
    led(LED1_GPIO_Port, LED1_Pin, s_manual_led1 ? s_manual_val : link);
    if (s_state == ST_NORMAL) led(LED2_GPIO_Port, LED2_Pin, (now % 1000U) < 100U);
    else                      led(LED2_GPIO_Port, LED2_Pin, (now / 125U) & 1U);

    if (now - s_last_print >= STATUS_PRINT_MS) {
        s_last_print = now;
        gps_fix_t f;
        sensors_data_t d;
        bool fix = gps_get_fix(&f);
        sensors_get(&d);
        printf("[%s] etat=%s ble=%d net=%d mqtt=%d gps=%s sats=%u nmea=%lu bad=%lu | T=%d H=%u mq2=%u flam=%d choc=%d pir=%d\r\n",
               ROLE_NAME, k_names[s_state], (int)link, (int)net_wifi_is_up(),
               (int)mqtt_app_is_connected(), fix ? "FIX" : "nofix", fix ? (unsigned)f.sats : 0U,
               (unsigned long)gps_nmea_count(), (unsigned long)gps_bad_count(),
               d.dht_ok ? (int)d.temp_c : -99, d.dht_ok ? (unsigned)d.hum_pct : 0U,
               (unsigned)d.smoke_raw, (int)d.flame, (int)d.shock, (int)d.pir);
    }
}
