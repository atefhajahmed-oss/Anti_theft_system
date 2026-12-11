/* ble_link.c : liaison BLE locale entre les deux cartes (module SPBTLE-RF, pile BlueNRG-MS).
 *
 *   COMMANDE  = Central     : se connecte a l'adresse publique AT_BDADDR, reconnecte apres coupure.
 *   VEHICULE  = Peripheral  : se rend visible sous le nom BLE_DEVICE_NAME, redevient visible apres
 *                             une deconnexion.
 * La perte de liaison est detectee par le controleur BLE lui-meme (supervision timeout
 * = BLE_SUPERVISION_X10MS x 10 ms), puis la machine a etats applique LINK_GRACE_MS.
 *
 * FEATURE_BLE_REAL = 0 : simulation par le bouton bleu PC13 (appui = bascule connecte / coupe).
 */
#include "main.h"
#include "app_config.h"
#include "ble_link.h"
#include <stdio.h>

#if FEATURE_BLE_REAL
#include "hci.h"
#include "hci_le.h"
#include "hci_tl.h"
#include "hci_const.h"
#include "bluenrg_aci_const.h"
#include "bluenrg_gap.h"
#include "bluenrg_gap_aci.h"
#include "bluenrg_gatt_aci.h"
#include "bluenrg_hal_aci.h"
#include "bluenrg_utils.h"

static volatile bool s_connected;
static volatile bool s_need_start;       /* relancer connexion (central) ou publicite (peripheral) */
static volatile bool s_pending;          /* central : demande de connexion en cours */
static bool          s_init_ok;
static uint32_t      s_t_try;

#if defined(ROLE_COMMAND)
static uint8_t s_own[6]  = CMD_BDADDR;
static uint8_t s_peer[6] = AT_BDADDR;
#define GAP_ROLE  GAP_CENTRAL_ROLE_IDB05A1
#define ROLE_TXT  "central"
#else
static uint8_t s_own[6]  = AT_BDADDR;
#define GAP_ROLE  GAP_PERIPHERAL_ROLE_IDB05A1
#define ROLE_TXT  "peripheral"
#endif

static void start(void)
{
    tBleStatus r;
#if defined(ROLE_COMMAND)
    /* balayage 100 ms / 100 ms ; intervalle 30-50 ms ; latence 0 ; supervision BLE_SUPERVISION_X10MS */
    r = aci_gap_create_connection(0x00A0, 0x00A0, PUBLIC_ADDR, s_peer, PUBLIC_ADDR,
                                  24, 40, 0, BLE_SUPERVISION_X10MS, 0x0000, 0x03E8);
    printf("[BLE] demande de connexion -> 0x%02X\r\n", (unsigned)r);
    s_pending = (r == BLE_STATUS_SUCCESS);
#else
    static const char name[] = { AD_TYPE_COMPLETE_LOCAL_NAME, 'A','T','H','E','F','T' };
    (void)hci_le_set_scan_resp_data(0, NULL);
    r = aci_gap_set_discoverable(ADV_IND, 0x00A0, 0x0140, PUBLIC_ADDR, NO_WHITE_LIST_USE,
                                 sizeof(name), name, 0, NULL, 0, 0);
    printf("[BLE] advertising -> 0x%02X\r\n", (unsigned)r);
#endif
    s_need_start = (r != BLE_STATUS_SUCCESS);
    s_t_try = HAL_GetTick();
}

/* Appelee par hci_user_evt_proc() (programme principal) pour chaque evenement HCI */
static void user_notify(void *pData)
{
    hci_uart_pckt *pkt = (hci_uart_pckt *)pData;
    if (pkt->type != HCI_EVENT_PKT) return;
    hci_event_pckt *ev = (hci_event_pckt *)pkt->data;

    switch (ev->evt) {
    case EVT_DISCONN_COMPLETE: {
        evt_disconn_complete *d = (evt_disconn_complete *)ev->data;
        s_connected = false; s_pending = false;
        s_need_start = true; s_t_try = HAL_GetTick();
        printf("[BLE] DECONNECTE (raison 0x%02X)\r\n", (unsigned)d->reason);
        break; }
    case EVT_LE_META_EVENT: {
        evt_le_meta_event *m = (evt_le_meta_event *)ev->data;
        if (m->subevent == EVT_LE_CONN_COMPLETE) {
            evt_le_connection_complete *c = (evt_le_connection_complete *)m->data;
            s_pending = false;
            if (c->status == 0) {
                s_connected = true;
                printf("[BLE] CONNECTE (handle 0x%04X)\r\n", (unsigned)c->handle);
            } else {
                s_need_start = true; s_t_try = HAL_GetTick();
                printf("[BLE] echec connexion (0x%02X)\r\n", (unsigned)c->status);
            }
        }
        break; }
    default: break;
    }
}

#if !FEATURE_WIFI
/* Wi-Fi non utilise : le module ISM43362 partage SPI3. On le deselectionne (CS PE0 = 1)
   et on le maintient en reset (PE8 = 0) pour que sa sortie MISO ne perturbe pas le BLE. */
static void park_wifi_module(void)
{
    GPIO_InitTypeDef g = {0};
    __HAL_RCC_GPIOE_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_0, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_8, GPIO_PIN_RESET);
    g.Pin = GPIO_PIN_0 | GPIO_PIN_8; g.Mode = GPIO_MODE_OUTPUT_PP;
    g.Pull = GPIO_NOPULL; g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOE, &g);
}
#endif

bool ble_link_init(void)
{
    uint16_t sh, dh, ah;
    uint8_t  hw = 0; uint16_t fw = 0;
#if !FEATURE_WIFI
    park_wifi_module();
#endif
    hci_init(user_notify, NULL);           /* enregistre le transport et fait le reset materiel */
    if (getBlueNRGVersion(&hw, &fw) == BLE_STATUS_SUCCESS)
        printf("[BLE] BlueNRG-MS hw=0x%02X fw=0x%04X\r\n", (unsigned)hw, (unsigned)fw);
    else
        printf("[BLE] module muet (SPI3 ? CS PD13 ? IRQ PE6 ? RESET PA8 ?)\r\n");
    hci_reset();
    HAL_Delay(100);
    if (aci_hal_write_config_data(CONFIG_DATA_PUBADDR_OFFSET, CONFIG_DATA_PUBADDR_LEN, s_own)) goto err;
    if (aci_gatt_init()) goto err;
    if (aci_gap_init_IDB05A1(GAP_ROLE, 0, sizeof(BLE_DEVICE_NAME) - 1U, &sh, &dh, &ah)) goto err;
    (void)aci_gatt_update_char_value(sh, dh, 0, sizeof(BLE_DEVICE_NAME) - 1U, (const uint8_t *)BLE_DEVICE_NAME);
    (void)aci_hal_set_tx_power_level(1, 4);  /* puissance haute, ~0 dBm */
    printf("[BLE] init OK (%s), adresse %02X:%02X:%02X:%02X:%02X:%02X\r\n", ROLE_TXT,
           s_own[5], s_own[4], s_own[3], s_own[2], s_own[1], s_own[0]);
    s_init_ok = true;
    start();
    return true;
err:
    printf("[BLE] init ERREUR : nouvel essai dans 5 s\r\n");
    s_init_ok = false;
    s_t_try = HAL_GetTick();
    return false;
}

void ble_link_process(void)
{
    if (!s_init_ok) {
        if (HAL_GetTick() - s_t_try >= 5000U) (void)ble_link_init();
        return;
    }
    hci_user_evt_proc();
    if (s_need_start && !s_connected && !s_pending && HAL_GetTick() - s_t_try >= BLE_RETRY_MS) {
        s_need_start = false;
        start();
    }
}

bool ble_link_is_connected(void) { return s_connected; }

#else
/* ======================= SIMULATION : bouton utilisateur PC13 ======================= */
static bool     s_connected, s_prev_pressed;
static uint32_t s_t_debounce;

bool ble_link_init(void)
{
    printf("[BLE-SIM] bouton PC13 : bascule connecte / coupe\r\n");
    return true;
}

void ble_link_process(void)
{
    bool pressed = (HAL_GPIO_ReadPin(USER_BTN_GPIO_Port, USER_BTN_Pin) == GPIO_PIN_RESET);
    if (pressed && !s_prev_pressed && HAL_GetTick() - s_t_debounce > 200U) {
        s_t_debounce = HAL_GetTick();
        s_connected = !s_connected;
        printf("[BLE-SIM] lien %s\r\n", s_connected ? "CONNECTE" : "COUPE");
    }
    s_prev_pressed = pressed;
}

bool ble_link_is_connected(void) { return s_connected; }
#endif
