/* app_config.h : configuration COMMUNE aux deux cartes (B-L475E-IOT01A2).
 *
 * Le MEME fichier est utilise dans les deux projets. Seul le role par defaut change :
 *   - projet "anti theft commande" : ROLE_COMMAND   (defini plus bas par APP_DEFAULT_ROLE_*)
 *   - projet "anti theft vehivule" : ROLE_ANTITHEFT
 * Tout ce qui est partage (DEVICE_TAG, topics, broker, adresses BLE) DOIT etre identique
 * sur les deux cartes et dans le dashboard (DASHBOARD/dashboard_antitheft.html).
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include <stdint.h>
#include <stdbool.h>
#include "app_role.h"          /* fichier propre a chaque projet : choisit le role par defaut */

/* ======================================================================
 * 1. Identifiant unique (OBLIGATOIRE sur un broker public)
 *    6 a 10 lettres/chiffres. Meme valeur sur les 2 cartes et dans le dashboard.
 * ====================================================================== */
#define DEVICE_TAG         "x7k2m9"

/* ======================================================================
 * 2. Interrupteurs : version finale = tout actif.
 *    Pour depanner, repasser une fonction a 0 (simulation ou desactivation).
 * ====================================================================== */
#ifndef FEATURE_SIM
#define FEATURE_SIM        0   /* SIM800L (GPRS) sur USART2 : NON utilise (liaison = Wi-Fi) */
#endif
#ifndef FEATURE_WIFI
#define FEATURE_WIFI       1   /* liaison de donnees Wi-Fi ISM43362 integre (exclusif SIM) */
#endif
#ifndef FEATURE_MQTT
#define FEATURE_MQTT       1   /* client MQTT (necessite SIM ou WIFI)                    */
#endif
#ifndef FEATURE_BLE_REAL
#define FEATURE_BLE_REAL   1   /* 1 = vrai BLE SPBTLE-RF ; 0 = simulation bouton PC13     */
#endif
#ifndef FEATURE_GPS_SIM
#define FEATURE_GPS_SIM    0   /* vehicule : 1 = fausses coordonnees ; 0 = NEO-6M UART4  */
#endif
#ifndef FEATURE_SENSORS
#define FEATURE_SENSORS    1   /* vehicule : DHT11, MQ-2, KY-026, SW-420, PIR            */
#endif

#if FEATURE_SIM && FEATURE_WIFI
  #error "FEATURE_SIM et FEATURE_WIFI sont exclusifs : choisir une seule liaison de donnees"
#endif
#if FEATURE_MQTT && !(FEATURE_SIM || FEATURE_WIFI)
  #error "FEATURE_MQTT necessite FEATURE_SIM = 1 ou FEATURE_WIFI = 1"
#endif

/* ======================================================================
 * 3. Role et topics MQTT
 * ====================================================================== */
#if !defined(ROLE_COMMAND) && !defined(ROLE_ANTITHEFT)
  #error "Aucun role : definir ROLE_COMMAND ou ROLE_ANTITHEFT dans app_role.h"
#endif

#define TOPIC_PREFIX       "antitheft_" DEVICE_TAG "/"
#define TOPIC_ALERT        TOPIC_PREFIX "alert"       /* commande -> dashboard : {"status":"BLE_LOST"}        */
#define TOPIC_CONFIRM      TOPIC_PREFIX "confirm"     /* dashboard/SMS -> cartes : THEFT | FALSE_ALARM | RESET */
#define TOPIC_LOCATION     TOPIC_PREFIX "location"    /* vehicule -> tous : {"lat":..,"lon":..,"sats":..,"fix":1} */
#define TOPIC_SENSORS      TOPIC_PREFIX "sensors"     /* vehicule -> dashboard : mesures capteurs              */
#define TOPIC_EVENT        TOPIC_PREFIX "event"       /* vehicule -> dashboard : {"type":"SHOCK",...}          */
#define TOPIC_STATUS_CMD   TOPIC_PREFIX "status"      /* etat carte commande (retenu, LWT "OFFLINE")          */
#define TOPIC_STATUS_VEH   TOPIC_PREFIX "status_veh"  /* etat carte vehicule (retenu, LWT "OFFLINE")          */

#if defined(ROLE_COMMAND)
  #define ROLE_NAME        "COMMAND"
  #define MQTT_CLIENT_ID   "atcmd-" DEVICE_TAG        /* DOIT etre different sur l'autre carte */
  #define TOPIC_CMD        TOPIC_PREFIX "cmd"         /* test : LED_ON / LED_OFF */
  #define TOPIC_STATUS     TOPIC_STATUS_CMD
#else
  #define ROLE_NAME        "ANTI-THEFT"
  #define MQTT_CLIENT_ID   "atveh-" DEVICE_TAG
  #define TOPIC_CMD        TOPIC_PREFIX "cmd_veh"     /* test : LED_ON / LED_OFF / SENSORS */
  #define TOPIC_STATUS     TOPIC_STATUS_VEH
#endif

/* ======================================================================
 * 4. SIM800L / GPRS (USART2 : PA2 TX, PA3 RX)
 * ====================================================================== */
#define SIM_BAUD           9600
#define SIM_APN            "APN_DE_TON_OPERATEUR"   /* ex. Ooredoo TN "internet.ooredoo.tn", Orange TN "weborange" : a verifier */
#define SIM_APN_USER       ""
#define SIM_APN_PASS       ""
#define SIM_RETRY_MS       15000U

/* SMS : seule la carte dont la SIM a du credit envoie des SMS (la commande) */
#if defined(ROLE_COMMAND) && FEATURE_SIM      /* pas de SIM800L = pas de SMS */
  #define FEATURE_SMS      1
#else
  #define FEATURE_SMS      0
#endif
#define SMS_NUMBER           "+21656852634"       /* ton telephone (format international) */
#define SMS_CODE             "7391"               /* code secret des commandes SMS : CHANGE-LE */
#define SMS_ALERT_REPEAT_MS  300000U              /* rappel d'alerte toutes les 5 min ... */
#define SMS_ALERT_MAX        3                    /* ... 3 rappels au maximum */
#define SMS_LOC_PERIOD_MS    120000U              /* position par SMS toutes les 2 min */
#define SMS_LOC_MAX          10                   /* 10 SMS de position au maximum par suivi */
#define SMS_RETRY_MS         30000U               /* nouvel essai apres un echec d'envoi */

/* ======================================================================
 * 5. Wi-Fi (seulement si FEATURE_WIFI = 1)
 *    Ne pas publier ces identifiants dans un depot partage.
 * ====================================================================== */
#define WIFI_SSID          "atef"          /* reseau 2,4 GHz, WPA2-PSK (le module ISM43362 ne fait pas le 5 GHz) */
#define WIFI_PASSWORD      "atef1234"
#define WIFI_RETRY_MS      10000U
#define WIFI_REJOIN_AFTER_FAILS 3   /* echecs TCP/MQTT consecutifs avant de rejoindre le Wi-Fi */

/* ======================================================================
 * 6. Broker MQTT (TCP 1883 pour les cartes ; le dashboard utilise WSS 8884)
 * ====================================================================== */
#define MQTT_BROKER_HOST   "192.168.43.41"   /* broker public de test (ou ton VPS) */
#define MQTT_BROKER_PORT   1883
/* #define MQTT_USER       "login"  */            /* a activer avec un broker prive */
/* #define MQTT_PASS       "mot_de_passe" */
#define MQTT_KEEPALIVE_S   60
#define MQTT_RETRY_MS      5000U
#define MQTT_POLL_MS       100U

/* ======================================================================
 * 7. BLE (adresses publiques, octet de poids faible en premier)
 *    AT_BDADDR = adresse du vehicule, que la commande vise.
 * ====================================================================== */
#define CMD_BDADDR         {0x11,0x22,0x33,0x44,0x55,0xC0}
#define AT_BDADDR          {0x66,0x55,0x44,0x33,0x22,0xA7}
#define BLE_DEVICE_NAME    "ATHEFT"
#define BLE_SUPERVISION_X10MS  200    /* 2 s : delai de detection d'une coupure par le controleur */
#define BLE_RETRY_MS       1000U

/* ======================================================================
 * 8. GPS (vehicule, UART4 : PA0 TX, PA1 RX)
 * ====================================================================== */
#define GPS_BAUD           9600
#define GPS_FIX_MAX_AGE_MS 5000U
#define LOC_PERIOD_MS      5000U      /* periode de publication de la position en SUIVI */

/* ======================================================================
 * 9. Capteurs (vehicule) - connecteur Arduino de la carte
 *    A verifier sur ta carte (UM2153) : A5=PC0, A4=PC1, A3=PC2, A2=PC3, A1=PC4.
 *    TOUTES les sorties des modules doivent etre en 3,3 V (diviseur pour un module en 5 V).
 * ====================================================================== */
#define SENS_MQ2_PORT       GPIOC     /* MQ-2 AO  -> A5 / PC0 (ADC1_IN1), via diviseur si 5 V */
#define SENS_MQ2_PIN        GPIO_PIN_0
#define SENS_MQ2_ADC_CH     ADC_CHANNEL_1
#define SENS_FLAME_PORT     GPIOC     /* KY-026 DO -> A4 / PC1 */
#define SENS_FLAME_PIN      GPIO_PIN_1
#define SENS_SHOCK_PORT     GPIOC     /* SW-420 DO -> A3 / PC2 */
#define SENS_SHOCK_PIN      GPIO_PIN_2
#define SENS_PIR_PORT       GPIOC     /* HC-SR501 OUT -> A2 / PC3 */
#define SENS_PIR_PIN        GPIO_PIN_3
#define SENS_DHT_PORT       GPIOC     /* DHT11 DATA -> A1 / PC4 (pull-up 4,7-10 kOhm vers 3V3) */
#define SENS_DHT_PIN        GPIO_PIN_4

/* niveau logique qui signifie "detection" (a verifier sur TES modules, LED du module) */
#define SENS_FLAME_ACTIVE   0         /* KY-026 : DO bas = flamme (la plupart des modules) */
#define SENS_SHOCK_ACTIVE   1         /* SW-420 : DO haut = vibration */
#define SENS_PIR_ACTIVE     1         /* HC-SR501 : OUT haut = mouvement */

#define SENS_SMOKE_THRESHOLD   2000U  /* valeur ADC brute 0..4095 : a CALIBRER en air propre */
#define SENS_PERIOD_MS         15000U /* publication des mesures (GPRS : pas trop souvent) */
#define SENS_DHT_PERIOD_MS     3000U  /* le DHT11 ne supporte pas plus d'1 lecture / 2 s */
#define SENS_EVENT_HOLDOFF_MS  10000U /* un meme evenement n'est pas republie avant ce delai */

/* ======================================================================
 * 10. Logique anti-vol
 * ====================================================================== */
#define LINK_GRACE_MS      3000U      /* perte BLE toleree avant ALERTE */
#define ALERT_REPEAT_MS    10000U     /* republication de l'alerte MQTT */
#define STATUS_PRINT_MS    5000U      /* rapport sur la console */

#endif
