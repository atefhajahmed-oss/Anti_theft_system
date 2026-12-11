# Projet 2 : carte ANTI-THEFT (véhicule) : B-L475E-IOT01A2 + Wi-Fi intégré + GPS NEO-6M + capteurs

> **Version finale (décembre 2026).** Le projet compile tel quel dans STM32CubeIDE (bibliothèques BLE, MQTT et Wi-Fi incluses dans `Middlewares/`). Toutes les fonctions sont actives par défaut dans `Core/Inc/app_config.h` : avant de flasher, règle au minimum `WIFI_SSID`, `WIFI_PASSWORD` et `DEVICE_TAG`. Les tests pas à pas (§8) restent valables : il suffit de remettre temporairement un `FEATURE_*` à 0 ou 1.


Version complète et à jour, avec toute la configuration CubeMX. Liaison de données : **Wi-Fi intégré (ISM43362)**. Le SIM800L a été retiré du projet (plus de `net_sim.c`, `sms_link.h`, USART2, SIM/SMS dans `app_config.h`).

## 0. Rôle de la carte

- BLE : **périphérique**. Elle se rend visible sous le nom `ATHEFT` (adresse `AT_BDADDR`) et la carte de commande vient s'y connecter.
- Elle s'abonne par MQTT à `.../confirm` : elle reçoit `THEFT` / `FALSE_ALARM` **directement**, même quand le BLE est coupé.
- `THEFT` : état **SUIVI**. Elle lit le GPS et publie `{"lat":..,"lon":..,"sats":..}` sur `.../location` toutes les 5 s (`{"fix":false}` s'il n'y a pas de fix). `FALSE_ALARM` : retour à **NORMAL**.
- LED (les LED de la carte sont vertes) :

| État | LED1 (PA5) | LED2 (PB14) |
|---|---|---|
| NORMAL | allumée si le BLE est connecté | flash court 1 fois par seconde |
| SUIVI | idem | clignotement rapide |

## 1. Fichiers du projet (tous dans ce dossier)

| `Core/Inc` | `Core/Src` |
|---|---|
| `app_config.h` (réglages, **identique sur les 2 cartes**), `app_role.h` (rôle de ce projet) | `main.c`, `app_fsm.c` (machine à états), `app_log.c` (printf + horloges) |
| `ble_link.h`, `hci_tl_interface.h`, `bluenrg_conf.h`, `ble_list_utils.h` | `ble_link.c` (BLE réel ou simulation), `hci_tl_interface.c` (SPI3 du SPBTLE-RF) |
| `net_wifi.h`, `es_wifi_conf.h` | `net_wifi.c` (Wi-Fi ISM43362) |
| `mqtt_app.h` | `mqtt_app.c` (MQTT 3.1.1, LWT, reconnexion) |
| `gps.h`, `sensors.h` | `gps.c` (NMEA), `sensors.c` (capteurs, ADC, EXTI2) |
| | `uart_dispatch.c` (callback UART unique), `stm32l4xx_it.c` (handlers Wi-Fi en USER CODE 1) |

`Middlewares/` : `ST/BlueNRG-MS` (pile BLE de X-CUBE-BLE1, ST), `Third_Party/Paho/MQTTPacket` (Eclipse Paho), `ST/ISM43362` (pilote Wi-Fi de STM32CubeL4). Les chemins sont déjà déclarés dans `.cproject`.

`msp_reference.c` a été **supprimé** : il redéfinissait `HAL_UART_MspInit` / `HAL_SPI_MspInit` déjà générés par CubeMX (`stm32l4xx_hal_msp.c`) et empêchait l'édition de liens.

## 2. Fréquences (à vérifier avant tout)

| Paramètre | Valeur | Calcul |
|---|---|---|
| Source | MSI 4 MHz (HSE désactivé : pas de quartz sur la carte) | |
| PLL | M=1, N=40, R=2 | VCO 160 MHz (plage 64–344), **SYSCLK 80 MHz** |
| HCLK / PCLK1 / PCLK2 | 80 / 80 / 80 MHz | diviseurs /1 |
| Tension et Flash | Range 1, **4 wait states** | obligatoire au-dessus de 26 MHz |
| SysTick | LOAD = 79 999 | tick 1 ms |
| USART1 (log) 115200 | BRR = **694** | 80 000 000 / 115 200 = 694,4, erreur +0,06 % |
| **UART4 (GPS) 9600** | BRR = **8333** | idem |
| SPI3 (BLE) | /16 | 5 MHz (limite du module BLE : 8 MHz) |

À l'exécution : `app_log_clock_report()` relit les registres (SYSCLK, source PLL, latence, SysTick, BRR USART1). `gps.c` celui de l'UART4 (en vrai GPS). Chronomètre : 12 rapports d'état en 60 s.

## 3. Configuration CubeMX pas à pas

### 3.1 Création
*File → New → STM32 Project → Board Selector* : `B-L475E-IOT01A2`. Nom `antitheft_vehicle`, C, Executable. « Initialize all peripherals with their default mode ? » → **No**. Accepte le firmware package.
(Raccourci : copie ton projet 1 qui marche, renomme-le, puis ajoute seulement **UART4** : tout le reste est identique.)

### 3.2 System Core
- **RCC** : HSE = Disable, LSE = Disable.
- **SYS** : Debug = **Serial Wire**, Timebase Source = **SysTick**.

### 3.3 Clock Configuration
Source PLL = **MSI**, MSI = **4 MHz** (range 6), tape **80** dans HCLK et valide. Contrôle : PLLM /1, PLLN ×40, PLLR /2, SYSCLK 80, AHB /1, APB1 /1, APB2 /1. Dans *RCC → Parameter Settings* : Power Regulator Voltage Scale = **Scale 1**, latence Flash **4 WS**.

### 3.4 GPIO

| Broche | Mode | Détail | Label |
|---|---|---|---|
| PA5 | GPIO_Output | Push-pull, No pull, Low | `LED1` |
| PB14 | GPIO_Output | Push-pull, No pull, Low | `LED2` |
| PC13 | GPIO_Input | **Pull-up** (appui = niveau bas) | `USER_BTN` |
| PD13 | GPIO_Output | **niveau initial High**, vitesse Very High | `BLE_CS` |
| PA8 | GPIO_Output | Low | `BLE_RST` |
| PE6 | GPIO_EXTI6 | front **montant**, **Pull-down** | `BLE_IRQ` |
| PE0 | GPIO_Output | **niveau initial High** (Wi-Fi non utilisé : CS inactif) | `WIFI_CS` |
| PE8 | GPIO_Output | **niveau initial Low** (module Wi-Fi maintenu en reset) | `WIFI_RST` |

Les labels `LED1`, `LED2`, `USER_BTN` sont indispensables (le code utilise `LED1_Pin`, `USER_BTN_GPIO_Port`...). Le module Wi-Fi de la carte partage le bus SPI3 avec le BLE : PE0 à 1 et PE8 à 0 l'empêchent de le perturber (le code le refait aussi au démarrage).

### 3.5 Connectivity

**USART1** (log vers le PC) : Asynchronous, broches **PB6 (TX) / PB7 (RX)**, 115200, 8 bits, Parity None, Stop 1, Oversampling 16, pas de contrôle de flux. Pas d'interruption.


**UART4** (GPS NEO-6M) : Asynchronous, broches **PA0 (TX) / PA1 (RX)**, **9600**, 8N1, Oversampling 16. *NVIC Settings* : coche **UART4 global interrupt**.

**SPI3** (BLE) : Full-Duplex Master, broches **PC10 (SCK) / PC11 (MISO) / PC12 (MOSI)**, 8 bits, MSB first, CPOL Low, CPHA 1 Edge, NSS Software, Prescaler **16** (Baud Rate affiché 5 MBits/s).

Vérifie PA0/PA1 (Arduino D1/D0) et PA2/PA3 (D10/D4) dans le manuel UM2153 : sur la vue Pinout, les broches doivent afficher un label `ARD.Dx`.

### 3.6 NVIC (System Core → NVIC)

| Interruption | Priorité |
|---|---|
| **System tick timer** | **0** (CubeMX met 15 par défaut) |
| UART4 global interrupt | 5 |
| EXTI line[9:5] interrupts (BLE IRQ) | 5 |

### 3.7 Software Packs
**Aucun pack à ajouter** : la pile BLE (BlueNRG-MS) et le pilote Wi-Fi sont déjà dans `Middlewares/`. Garde SPI3 et les broches BLE comme à l’étape 3.4/3.5. Si tu régénères le code avec CubeMX, active aussi **ADC1 → IN1 Single-ended** (PC0) pour que CubeMX conserve le pilote HAL ADC utilisé par `sensors.c`, et ne déclare PAS PC1-PC4 ni EXTI2 (configurés par `sensors.c`).

### 3.8 Project Manager
Heap **0x1000**, Stack **0x1000**. « Keep User Code when re-generating » = oui. Puis **Ctrl+S** pour générer.

## 4. Après génération : contrôles

1. `main.h` : `LED1_Pin`, `LED2_Pin`, `USER_BTN_Pin` et leurs `_GPIO_Port` (ne les écris pas en double à la main).
2. `main.c` : `huart1`, `huart2`, `huart4`, `hspi3` et leurs init. `SystemClock_Config` : `PLLM=1`, `PLLN=40`, `PLLR=DIV2`, `PLLSource=MSI`, `MSIClockRange=RCC_MSIRANGE_6`, `SYSCLKSource=PLLCLK`, `FLASH_LATENCY_4`, `VOLTAGE_SCALE1`.
3. `stm32l4xx_it.c` : `UART4_IRQHandler` appelle `HAL_UART_IRQHandler(&huart4)`.
4. Supprime de `main.c` tout `_write` et tout `HAL_UART_RxCpltCallback` (ils sont dans `app_log.c` et `uart_dispatch.c`).
5. Le `main.c` fourni est complet. Si CubeMX le régénère, vérifie que les blocs USER CODE (Includes, 2, 3, 4) sont bien ceux du zip.

## 5. Câblage

| Module | Broche module | Carte |
|---|---|---|
| **GPS NEO-6M** | VCC | 3V3 |
| | GND | GND |
| | **TX** | **PA1 (D0)** |
| | **RX** | **PA0 (D1)** |

TX et RX se croisent. GPS : antenne céramique côté ciel.

## 6. Réglages `app_config.h` (fichier commun aux deux cartes)

```c
#define DEVICE_TAG        "x7k2m9"              // TA valeur unique, identique sur les 2 cartes et le dashboard
#define FEATURE_WIFI      1                     // Wi-Fi ISM43362 intégré
#define FEATURE_MQTT      1
#define FEATURE_BLE_REAL  1                     // 0 = simulation par le bouton bleu PC13
#define FEATURE_GPS_SIM   0                     // véhicule : 1 = fausses coordonnées
#define FEATURE_SENSORS   1                     // véhicule : DHT11, MQ-2, KY-026, SW-420, PIR
#define WIFI_SSID         "MON_HOTSPOT"         // 2,4 GHz, WPA2
#define WIFI_PASSWORD     "MON_MOT_DE_PASSE"
#define MQTT_BROKER_HOST  "broker.hivemq.com"   // PUBLIC : n'importe qui peut lire. Voir DEVICE_TAG
```
Le rôle n'est plus choisi dans `app_config.h` mais dans `app_role.h` (déjà correct dans chaque projet).

## 7. Bibliothèques

Déjà incluses, rien à télécharger : Paho MQTTPacket (client), pile BlueNRG-MS, pilote ISM43362. Ne pas ajouter X-CUBE-BLE1 par CubeMX en plus (définitions en double).

## 8. Tests (cumulatifs : on ne passe pas à la suite si ça échoue)

Remplace `TAG` par ton `DEVICE_TAG`. Écoute sur le PC : `mosquitto_sub -h broker.hivemq.com -t "antitheft_TAG/#" -v`.

| Test | Réglage | Résultat attendu |
|---|---|---|
| **V1** horloges, série | `GPS_SIM 1`, `MQTT 0`, `BLE_REAL 0` | `=== ANTI-THEFT : demarrage ===`, `[CLK]` : 80000000 partout, PLL, latence 4, SysTick 80000, BRR 694 ; `[GPS-SIM]` ; LED2 flash 1 fois par seconde |
| **V2** logique par simulation | idem | PC13 : `lien BLE CONNECTE` (LED1 allumée) / `COUPE`. Rapport d'état toutes les 5 s : `etat=NORMAL` |
| **V3** GPS : câblage | `GPS_SIM 0` | `[GPS] UART4 baud=9600 BRR=8333`, puis `nmea=` **augmente** (même sans fix). Si `nmea=0` : TX/RX inversés, mauvaise broche ou interruption UART4 non cochée. Si `bad=` monte : vitesse ou masse |
| **V4** GPS : fix | dehors ou près d'une fenêtre | `gps=FIX sats=N` (30 s à quelques minutes la 1ʳᵉ fois). Compare avec Google Maps |
| **V6** MQTT | `FEATURE_MQTT 1` | `[MQTT] connecte ..., 2 topics abonnes`. Le PC reçoit `status_veh = NORMAL`. `mosquitto_pub -h broker.hivemq.com -t antitheft_TAG/cmd_veh -m LED_ON` allume LED1 |
| **V7** SUIVI | idem | `-t antitheft_TAG/confirm -m THEFT` : `[FSM] -> SUIVI`, puis `.../location` reçoit `{"lat":36.806389,"lon":10.181667,"sats":8}` toutes les 5 s (position réelle si `GPS_SIM 0` avec fix ; `{"fix":false}` sans fix). `FALSE_ALARM` : retour NORMAL, les envois s'arrêtent |
| **V8** BLE périphérique | `FEATURE_BLE_REAL 1` | `[BLE] init OK (peripheral)`, `advertising -> 0x00`. Avec **nRF Connect** (téléphone) : `ATHEFT` apparaît (adresse `A7:22:33:44:55:66`, à vérifier). Connexion : `[BLE] CONNECTE` ; déconnexion : `DECONNECTE` puis nouvelle publicité |
| **V9** BLE carte à carte | commande **et** véhicule en `BLE_REAL 1` | `[BLE] CONNECTE` sur les deux, LED1 du véhicule allumée. Éteins le véhicule : la commande passe en ALERTE (~2 s + 3 s) |
| **V10** scénario complet | tout à 1, `GPS_SIM 0` dehors | 1) les deux en NORMAL ; 2) coupure BLE, `.../alert` arrive ; 3) tu envoies `THEFT` : **les deux** cartes passent en SUIVI ; 4) la position réelle arrive et s'affiche sur la commande ; 5) `FALSE_ALARM` : retour NORMAL |
| **V11** robustesse | | coupe puis rétablis le Wi-Fi (box ou hotspot) : la carte se reconnecte seule ; débranche le GPS : `{"fix":false}` ; laisse tourner 10 min |

Test intermédiaire utile avant le BLE : les deux cartes en simulation BLE, SIM + MQTT activés. Sur la commande, PC13 (connecte, coupe), attends 3 s : alerte. Envoie `THEFT` : les deux passent en SUIVI et la commande affiche la position du véhicule.

Après chaque test réussi : `git commit` puis `git tag`.

## 9. Dépannage

| Symptôme | Cause probable |
|---|---|
| `LED1_Pin` / `USER_BTN_Pin` non déclarés | labels CubeMX manquants |
| `multiple definition of _write` ou `HAL_UART_RxCpltCallback` | ancien code resté dans `main.c` |
| `nmea=0` | GPS : TX/RX non croisés, PA0/PA1 pas en UART4, interruption UART4 non cochée |
| `bad=` qui monte | GPS : vitesse ≠ 9600 ou masse non commune |
| Jamais de `FIX` | pas de vue du ciel ; attends quelques minutes |
| `carte SIM absente, ou code PIN actif` | SIM mal insérée ou PIN actif |
| `activation GPRS ECHEC` | mauvais APN, forfait sans data |
| Les deux cartes se déconnectent du broker en boucle | même `MQTT_CLIENT_ID` (laisse les préfixes `atcmd-` / `atveh-`) |
| Le BLE ne se connecte jamais | `AT_BDADDR` ≠ adresse visée par la commande ; pas de `advertising -> 0x00` |
| BLE instable | module Wi-Fi de la carte non maintenu en reset : vérifie PE0 = 1 et PE8 = 0 |
| Blocage dans `HAL_Delay` | priorité de SysTick non mise à 0 |

## 10. Wi-Fi + capteurs (configuration actuelle)

La carte envoie tout au broker MQTT par son **Wi-Fi intégré (ISM43362)** ; le SIM800L n'existe plus dans ce projet. Il faut modifier `WIFI_SSID` et `WIFI_PASSWORD` (réseau 2,4 GHz, WPA2) avant de flasher. Si tu changes `MQTT_BROKER_HOST`, le dashboard doit utiliser le même broker.

Capteurs (connecteur Arduino, **sorties en 3,3 V max**) :

| Capteur | Signal | Broche | Niveau actif | Remarque |
|---|---|---|---|---|
| DHT11 | DATA | PC4 (A1) | - | résistance de tirage 4,7-10 kΩ vers 3V3 |
| KY-026 (flamme) | DO | PC1 (A4) | bas (`SENS_FLAME_ACTIVE 0`) | régler le potentiomètre du module |
| SW-420 (choc) | DO | PC2 (A3) | haut (`SENS_SHOCK_ACTIVE 1`) | interruption EXTI2 |
| HC-SR501 (PIR) | OUT | PC3 (A2) | haut (`SENS_PIR_ACTIVE 1`) | ignoré les 30 premières secondes |
| MQ-2 (option) | AO | PC0 (A5) | seuil `SENS_SMOKE_THRESHOLD` | à calibrer ; diviseur si module en 5 V |

Publications MQTT (préfixe `antitheft_<DEVICE_TAG>/`) :
- `sensors` toutes les `SENS_PERIOD_MS` (15 s) : `{"temp":24,"hum":45,"smoke":312,"smoke_alarm":0,"flame":0,"shock":0,"pir":1}`
- `event` immédiatement à chaque détection : `{"type":"FLAME|SHOCK|MOTION|SMOKE","state":"NORMAL","smoke":312}`
- Commande de test `antitheft_<TAG>/cmd_veh` = `SENSORS` : force une publication immédiate.
- Test PC : `mosquitto_sub -h broker.hivemq.com -t "antitheft_x7k2m9/#" -v`

Le projet a été compilé et lié avec arm-none-eabi-gcc 14.2 dans cette configuration (aucune erreur) ; il n'a pas pu être testé sur la carte.


Note CubeMX : si tu régénères le code depuis le `.ioc`, désactive USART2 (PA2/PA3) : il n'est plus utilisé. Le `main.c` fourni ne l'initialise plus.
