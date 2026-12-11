# Projet 1 : carte de COMMANDE (B-L475E-IOT01A2) - liaison Wi-Fi

> **Version Wi-Fi (décembre 2026) : le SIM800L n'est plus utilisé.** Les données (alerte, état, confirmation, position) passent par le **Wi-Fi intégré à la carte (ISM43362)** vers le broker MQTT. Avant de flasher, règle dans `Core/Inc/app_config.h` : `WIFI_SSID`, `WIFI_PASSWORD` et `DEVICE_TAG`.
> Le SIM800L reste possible en option : `FEATURE_SIM 1` et `FEATURE_WIFI 0` (les deux sont exclusifs). Les sections « SIM800L » et « SMS » plus bas ne concernent que ce mode.

## Mode Wi-Fi : ce qui change

| Sujet | Wi-Fi (par défaut) |
|---|---|
| Réglages | `FEATURE_WIFI 1`, `FEATURE_SIM 0`, `FEATURE_MQTT 1` |
| Réseau | hotspot ou box **2,4 GHz, WPA2-PSK** (pas de 5 GHz, pas de réseau ouvert/portail captif) |
| SMS | **désactivés** automatiquement (`FEATURE_SMS` = 1 seulement avec la SIM). Tu es prévenu par MQTT (dashboard ou `mosquitto_sub`) |
| USART2 / PA2 / PA3 | non initialisés, rien à brancher |
| Wi-Fi + BLE | partagent SPI3 : géré par `hci_tl_interface.c` (reconfigure le bus à chaque transaction BLE) |
| Données envoyées en cas de vol | `.../alert` (`{"status":"BLE_LOST","since_s":N}`) toutes les 10 s dès l'ALERTE, `.../status` (retenu : INIT, NORMAL, ALERTE, SUIVI), et reçoit `.../confirm` et `.../location` |

Corrections apportées pour le mode Wi-Fi :
1. `app_config.h` : Wi-Fi par défaut, SMS coupés sans SIM (sinon le code « envoyait » des SMS qui n'étaient qu'affichés).
2. `main.c` : l'USART2 (SIM800L) n'est initialisé que si `FEATURE_SIM 1`.
3. `mqtt_app.c` : après 3 échecs de connexion de suite (hotspot coupé puis revenu), la carte **rejoint le Wi-Fi** ; avant, elle réessayait le broker sans jamais se ré-associer.
4. `hci_tl_interface.c` : la configuration SPI3 du BLE est mémorisée **une seule fois** ; si l'init BLE était refaite après le Wi-Fi, elle aurait enregistré la configuration 16 bits du Wi-Fi et cassé le BLE.
5. `net_wifi.c` : message d'avertissement si `WIFI_SSID` est resté à `MON_HOTSPOT`.

Tests Wi-Fi (à la place de T3) : au démarrage, la console doit afficher `[WIFI] module OK, MAC=...`, `[WIFI] connecte, IP=...`, `[WIFI] ping broker.hivemq.com : OK`, puis `[MQTT] connecte a broker.hivemq.com`. Ensuite T4 à T8 sont identiques (T8 : éteindre le hotspot 1 min, le rallumer : `[WIFI] connecte` puis `[MQTT] connecte` reviennent seuls).

Limite : le Wi-Fi ne marche que dans la portée du hotspot. Si la carte VÉHICULE (celle qui est volée) envoie aussi sa position par Wi-Fi, elle doit être dans la portée d'un réseau connu ; sinon il lui faut une liaison mobile.

---

## 0. Rôle de la carte

- BLE : **central**, elle se connecte à la carte anti-theft (`AT_BDADDR`) et surveille le lien.
- Lien perdu plus de `LINK_GRACE_MS` (3 s) : état **ALERTE**, publication de `.../alert` toutes les 10 s.
- `THEFT` reçu sur `.../confirm` : **SUIVI** (elle affiche la position reçue sur `.../location`). `FALSE_ALARM` : retour à **NORMAL**, sans nouvelle alerte tant que le lien n'est pas revenu.
- Pas de LED rouge sur la carte (LED1 PA5 et LED2 PB14 sont vertes) :

| État | LED1 | LED2 |
|---|---|---|
| INIT (attend l'anti-theft) | éteinte | clignote vite |
| NORMAL | éteinte | flash court 1 fois par seconde |
| ALERTE | alternée | alternée (5 Hz) |
| SUIVI | fixe | fixe |

## 1. Fichiers du projet (tous dans ce dossier)

| `Core/Inc` | `Core/Src` |
|---|---|
| `app_config.h` (réglages, **identique sur les 2 cartes**), `app_role.h` (rôle de ce projet) | `main.c`, `app_fsm.c` (machine à états), `app_log.c` (printf + horloges) |
| `ble_link.h`, `hci_tl_interface.h`, `bluenrg_conf.h`, `ble_list_utils.h` | `ble_link.c` (BLE réel ou simulation), `hci_tl_interface.c` (SPI3 du SPBTLE-RF) |
| `net_wifi.h`, `sms_link.h`, `es_wifi_conf.h` | `net_sim.c` (SIM800L + SMS), `net_wifi.c` (Wi-Fi ISM43362, option) |
| `mqtt_app.h` | `mqtt_app.c` (MQTT 3.1.1, LWT, reconnexion) |
| | `uart_dispatch.c` (callback UART unique), `stm32l4xx_it.c` (handlers Wi-Fi en USER CODE 1) |

`Middlewares/` : `ST/BlueNRG-MS` (pile BLE de X-CUBE-BLE1, ST), `Third_Party/Paho/MQTTPacket` (Eclipse Paho), `ST/ISM43362` (pilote Wi-Fi de STM32CubeL4). Les chemins sont déjà déclarés dans `.cproject`.

`msp_reference.c` a été **supprimé** : il redéfinissait `HAL_UART_MspInit` / `HAL_SPI_MspInit` déjà générés par CubeMX (`stm32l4xx_hal_msp.c`) et empêchait l'édition de liens.

## 2. Horloges (inchangé, à vérifier en premier)

| Paramètre | Valeur | Calcul |
|---|---|---|
| Source | MSI 4 MHz (HSE désactivé : pas de quartz sur la carte) | |
| PLL | M=1, N=40, R=2 | VCO 160 MHz (plage 64–344), **SYSCLK 80 MHz** |
| HCLK / PCLK1 / PCLK2 | 80 / 80 / 80 MHz | diviseurs /1 |
| Tension et Flash | Range 1, **4 wait states** | obligatoire au-dessus de 26 MHz |
| SysTick | LOAD = 79 999 | tick 1 ms |
| USART1 (log) 115200 | BRR = **694** | erreur +0,06 % |
| **USART2 (SIM800L) 9600** | BRR = **8333** | 80 000 000 / 9600 = 8333,3, erreur +0,004 % |
| SPI3 (BLE) | /16 | 5 MHz (limite du module BLE : 8 MHz) |

`SystemClock_Config()` doit contenir : `PLLM = 1`, `PLLN = 40`, `PLLR = RCC_PLLR_DIV2`, `PLLSource = RCC_PLLSOURCE_MSI`, `MSIClockRange = RCC_MSIRANGE_6`, `SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK`, diviseurs `DIV1`, `FLASH_LATENCY_4`, `PWR_REGULATOR_VOLTAGE_SCALE1`.

À l'exécution, `app_log_clock_report()` relit les registres. Le texte lisible à 115200 et 12 rapports d'état en 60 s (chronomètre) confirment la vraie fréquence.

## 3. CubeMX : périphériques

| Fonction | Broche | Réglage | Label |
|---|---|---|---|
| LED1 | PA5 | GPIO_Output | `LED1` |
| LED2 | PB14 | GPIO_Output | `LED2` |
| Bouton | PC13 | GPIO_Input, **Pull-up** (appui = bas) | `USER_BTN` |
| USART1 (ST-LINK) | PB6 TX / PB7 RX | Async, 115200, 8N1 | |
| **USART2 (SIM800L)** | **PA2 TX / PA3 RX** | Async, **9600**, 8N1, oversampling 16 | |
| SPI3 (BLE) | PC10 / PC11 / PC12 | maître, mode 0, prescaler 16 | |
| BLE CS / IRQ / RESET | PD13 (High au départ) / PE6 (EXTI front montant, pull-down) / PA8 | | |

**Wi-Fi de la carte :** il partage le bus SPI3 avec le BLE. Broches : CS PE0 (High au départ), DRDY PE1 (EXTI front montant), RESET PE8 (Low au départ), WAKEUP PB13. En mode SIM800L, le module Wi-Fi est maintenu en reset (PE0 = 1, PE8 = 0) pour ne pas perturber le BLE.

**NVIC :**

| Interruption | Priorité |
|---|---|
| **SysTick** | **0** (CubeMX met 15 par défaut) |
| **USART2 global interrupt** | **5** (obligatoire, sans elle le modem ne répond jamais) |
| EXTI lines 5 to 9 (BLE IRQ) | 5 |

Vérifie les broches PA2/PA3 dans UM2153 (Arduino D10 et D4) : sur la vue Pinout elles doivent afficher `ARD.D10` / `ARD.D4`.

**Software Packs :** aucun à ajouter, la pile BLE et le pilote Wi-Fi sont déjà dans `Middlewares/`.
**Project Manager :** Heap `0x1000`, Stack `0x1000`. Garde « Keep User Code when re-generating ».

## 4. Après génération : contrôles

1. `main.h` contient `LED1_Pin`, `LED2_Pin`, `USER_BTN_Pin` (+ `_GPIO_Port`). Ne les écris pas à la main en plus.
2. `main.c` : `huart1`, `huart2`, init de l'USART2 et de l'SPI3 présents ; `SystemClock_Config` conforme au §2.
3. `stm32l4xx_it.c` : `USART2_IRQHandler` appelle `HAL_UART_IRQHandler(&huart2)`.
4. Supprime tout ancien `_write` de `main.c` (il est dans `app_log.c`), et tout `HAL_UART_RxCpltCallback` (il est dans `uart_dispatch.c`).
5. Le `main.c` fourni est complet. Si CubeMX le régénère, vérifie que les blocs USER CODE (Includes, 2, 3, 4) sont bien ceux du zip.

## 5. Matériel : SIM800L (uniquement si `FEATURE_SIM 1`)

| SIM800L | Carte |
|---|---|
| VCC | **4,0 V**, alimentation dédiée **≥ 2 A**, condensateur 1000–2200 µF près du module (jamais le 3V3 de la carte) |
| GND | GND commun |
| TXD | PA3 |
| RXD | PA2, via **1 kΩ en série + 2 kΩ vers la masse** (module en 2,8 V) |

Antenne branchée, micro-SIM avec forfait data, **code PIN désactivé**. Réseau **2G** requis.

## 6. Réglages `app_config.h` (fichier commun aux deux cartes)

```c
#define DEVICE_TAG        "x7k2m9"              // TA valeur unique, identique sur les 2 cartes et le dashboard
#define FEATURE_SIM       1                     // SIM800L (GPRS)          } un seul des deux
#define FEATURE_WIFI      0                     // Wi-Fi ISM43362 intégré  }
#define FEATURE_MQTT      1
#define FEATURE_BLE_REAL  1                     // 0 = simulation par le bouton bleu PC13
#define FEATURE_GPS_SIM   0                     // véhicule : 1 = fausses coordonnées
#define FEATURE_SENSORS   1                     // véhicule : DHT11, MQ-2, KY-026, SW-420, PIR
#define SIM_APN           "APN_DE_TON_OPERATEUR"
#define MQTT_BROKER_HOST  "broker.hivemq.com"   // PUBLIC : n'importe qui peut lire. Voir DEVICE_TAG
```
Le rôle n'est plus choisi dans `app_config.h` mais dans `app_role.h` (déjà correct dans chaque projet).

## 7. Bibliothèques

Déjà incluses, rien à télécharger : Paho MQTTPacket (client), pile BlueNRG-MS, pilote ISM43362. Ne pas ajouter X-CUBE-BLE1 par CubeMX en plus (définitions en double).

## 8. Tests (cumulatifs : on ne passe pas à la suite si ça échoue)

Remplace `TAG` par ton `DEVICE_TAG`. Sur le PC, écoute : `mosquitto_sub -h broker.hivemq.com -t "antitheft_TAG/#" -v`.

| Test | Réglage | Résultat attendu |
|---|---|---|
| **T1** horloges, LED, série | tous à 0 | `[CLK]` : 80000000 partout, PLL, latence 4, SysTick 80000, BRR 694. LED2 clignote vite |
| **T2** logique par simulation | tous à 0 | PC13 : `CONNECTE` puis NORMAL. Coupure + 3 s : ALERTE, `[MQTT-OFF] .../alert`, répétée toutes les 10 s. Coupure + reconnexion en moins de 3 s : **pas** d'alerte |
| **T2b** modem seul (facultatif) | SIM800L + adaptateur USB-TTL sur PC | `AT` OK, `AT+CPIN?` READY, `AT+CREG?` `0,1`, `AT+CSQ`, puis GPRS jusqu'à `CONNECT OK` sur le broker |
| **T3** SIM800L | `FEATURE_SIM 1` | `USART2 baud=9600 BRR=8333`, `signal CSQ : +CSQ: nn` (10–31), `IP : x.x.x.x`, `GPRS actif`. Refaire T1 et T2 |
| **T4** MQTT publication | `FEATURE_MQTT 1` | `[MQTT] connecte a broker.hivemq.com`. Le PC reçoit `status = INIT`, puis `NORMAL` après PC13 |
| **T5** MQTT réception | idem | `mosquitto_pub -h broker.hivemq.com -t antitheft_TAG/cmd -m LED_ON` allume LED1 ; `LED_OFF` l'éteint |
| **T6** alerte et confirmation | idem | alerte reçue sur le PC. `-t antitheft_TAG/confirm -m FALSE_ALARM` : NORMAL. Nouvelle alerte, puis `THEFT` : SUIVI (LED fixes). `-t antitheft_TAG/location -m '{"lat":36.8,"lon":10.1}'` : la carte affiche la position |
| **T7** BLE réel | `FEATURE_BLE_REAL 1` + carte anti-theft | `[BLE] CONNECTE` ; éteindre l'anti-theft : ALERTE après ~2 s (supervision) + 3 s (grâce) |
| **T8** robustesse | | couper l'alimentation du SIM800L : `aucune reponse a AT`, puis reprise automatique ; arrêter puis relancer l'écoute côté PC ; laisser tourner 10 min |

Après chaque test réussi : `git commit` puis `git tag`.

## 9. Dépannage

| Symptôme | Cause probable |
|---|---|
| Erreurs `LED1_Pin` / `USER_BTN_Pin` non déclarés | labels CubeMX manquants |
| `multiple definition of _write` ou `HAL_UART_RxCpltCallback` | ancien code resté dans `main.c` |
| `aucune reponse a AT` | alimentation du SIM800L, TX/RX inversés, interruption USART2 non cochée, vitesse du module ≠ 9600 |
| Le modem redémarre en boucle | alimentation (pointes de 2 A) |
| `carte SIM absente, ou code PIN actif` | SIM mal insérée ou PIN actif |
| `pas d'enregistrement reseau` | antenne, couverture 2G |
| `activation GPRS ECHEC` | mauvais APN, forfait sans data |
| `connexion TCP ... ECHEC` | broker injoignable ou mal écrit |
| BLE instable | module Wi-Fi de la carte non maintenu en reset : vérifie PE0 = 1 et PE8 = 0 |
| Blocage dans `HAL_Delay` | priorité de SysTick non mise à 0 |

## 10. SMS vers ton téléphone (uniquement si `FEATURE_SIM 1`) (+216 56 852 634) : SIM avec crédit

**Répartition des deux SIM (choix fait pour ce projet) :**
- **SIM avec data + crédit : dans la carte de COMMANDE.** C'est elle qui détecte la coupure BLE, reçoit la position du véhicule par MQTT et reçoit tes ordres. Elle est donc la « passerelle SMS » vers ton téléphone.
- **SIM avec data seulement : dans la carte du VÉHICULE.** Elle n'a besoin que de MQTT (confirmation reçue, position envoyée). `FEATURE_SMS` y vaut 0.

**Fichiers ajoutés / modifiés :** `Inc/sms_link.h` (nouveau), `Src/net_sim.c` (envoi et réception SMS), `Src/app_fsm.c` (réécrit), `Inc/app_config.h` (réglages SMS). Rien à changer dans CubeMX.

**Ce que fait la carte (FEATURE_SMS = 1) :**

| Événement | SMS envoyé à `SMS_NUMBER` |
|---|---|
| Passage en ALERTE | `ALERTE ANTI-VOL: lien BLE perdu avec le vehicule. Repondre VOL 7391 si vol, OK 7391 si fausse alarme.` Puis 3 rappels au plus, toutes les 5 min, tant que tu n'as pas répondu |
| Vol confirmé (SUIVI) | `VOL CONFIRME: suivi GPS actif. La position arrive bientot.` |
| Position reçue du véhicule | `VOL: position du vehicule https://maps.google.com/?q=lat,lon`, **au plus toutes les 2 min, 10 SMS maximum** par suivi (pour protéger ton crédit) |
| Fausse alarme | `Fausse alarme enregistree. Systeme NORMAL.` |

**Commandes que tu peux envoyer par SMS à la SIM de la carte de commande** (depuis +216 56 852 634 uniquement) :

| Texte | Effet |
|---|---|
| `VOL 7391` (ou `THEFT 7391`) | passe en SUIVI et republie `THEFT` sur MQTT pour que la carte du véhicule le reçoive. Renvoyé pendant un suivi, il redonne 10 SMS de position |
| `OK 7391` (ou `FALSE_ALARM 7391`, `FAUSSE 7391`) | fausse alarme, retour à NORMAL |
| `ETAT 7391` | te répond avec l'état, le lien BLE et MQTT |

Les majuscules ne comptent pas. L'expéditeur est reconnu par ses 8 derniers chiffres (`+21656852634`, `0021656852634` et `56852634` sont équivalents). Un SMS d'un autre numéro est ignoré. Un mauvais code reçoit « Code incorrect ».

**Sécurité :** le code `7391` est un exemple, change `SMS_CODE`. Le numéro d'expéditeur d'un SMS peut être falsifié, c'est pourquoi le code est obligatoire. Pour un vrai usage, utilise un code plus long.

**Réglages à connaître (`app_config.h`)**

```c
#define SMS_NUMBER           "+21656852634"
#define SMS_CODE             "7391"
#define SMS_ALERT_REPEAT_MS  300000U   // 5 min
#define SMS_ALERT_MAX        3
#define SMS_LOC_PERIOD_MS    120000U   // 2 min
#define SMS_LOC_MAX          10
```

**Le SMS marche même si le GPRS tombe** (le modem est enregistré sur le réseau). Seule l'alerte MQTT et le relais de position en dépendent.

**Tests**

| Test | Résultat attendu |
|---|---|
| **T9** démarrage SMS | après `GPRS actif`, `[SMS] pret (envoi + reception)` |
| **T10** alerte par SMS | simulation BLE : connecte, coupe, +3 s : ton téléphone reçoit le SMS d'alerte. Terminal : `[SMS] vers +21656852634 : envoye` |
| **T11** commande par SMS | depuis ton téléphone, envoie `ETAT 7391` : réponse reçue. Puis `VOL 7391` : la carte passe en SUIVI, et sur le PC `mosquitto_sub` voit `confirm = THEFT` |
| **T12** position par SMS | avec la carte du véhicule en SUIVI : un SMS avec le lien Google Maps arrive environ toutes les 2 minutes |
| **T13** protection | envoie `VOL 0000` : « Code incorrect ». Un SMS d'un autre numéro : ignoré (`[SMS] ignore` dans le terminal) |

**Dépannage SMS**

| Symptôme | Cause probable |
|---|---|
| `[SMS] ... ECHEC (pas d'invite)` | modem non enregistré, ou SIM sans service SMS |
| `[SMS] ... ECHEC (credit ? SMSC ?)` | crédit épuisé, ou centre de messages (SMSC) non configuré : lire `AT+CSCA?` sur le modem et le régler avec `AT+CSCA="numéro"` (numéro fourni par l'opérateur) |
| Aucun SMS reçu par la carte | `[SMS] reception directe ECHEC` au démarrage ; vérifie aussi que l'envoi part bien de +216 56 852 634 |
| Le SMS arrive en retard de plusieurs minutes | délai normal du réseau, pas du code |
