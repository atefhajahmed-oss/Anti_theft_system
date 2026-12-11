# Projet Anti-Theft — 2 × B-L475E-IOT01A2 — version finale

Deux cartes STM32 B-L475E-IOT01A2 reliées en BLE, qui communiquent avec un broker MQTT par SIM800L (GPRS) ou par le Wi-Fi intégré, plus un tableau de bord web.

| Dossier | Contenu |
|---|---|
| `anti theft commande/anti theft commande/` | Projet STM32CubeIDE de la carte **COMMANDE** (BLE Central, SIM800L + SMS, alerte) |
| `anti theft vehivule/anti theft vehivule/` | Projet STM32CubeIDE de la carte **VÉHICULE** (BLE Peripheral, GPS NEO-6M, capteurs) |
| `DASHBOARD/dashboard_antitheft.html` | Tableau de bord MQTT sur WebSocket (à ouvrir dans un navigateur) |
| `Documentation_Complete_Projet_Anti_Theft_STM32.txt` | Document de conception d'origine |

Chaque projet a son guide détaillé (CubeMX, câblage, tests pas à pas, dépannage) : `README_CONFIG_COMMAND.md` et `README_CONFIG_VEHICLE.md`.

## 1. Ce qui a changé dans cette version

**Corrections de défauts qui empêchaient le fonctionnement**
- **Édition de liens impossible** : `msp_reference.c` redéfinissait `HAL_UART_MspInit` et `HAL_SPI_MspInit`, déjà générés par CubeMX. Fichier supprimé.
- **MQTT se déconnectait en permanence** : quand aucune donnée n'arrivait, `MQTTPacket_read` renvoyait -1 et l'ancien code le traitait comme une erreur de protocole. Résultat : une déconnexion toutes les 50 ms. La lecture ne démarre plus qu'à l'arrivée d'un premier octet (corrigé et testé).
- **Appels Wi-Fi incorrects** : `WIFI_GetHostAddress`, `WIFI_GetIP_Address`, `WIFI_GetMAC_Address` et `WIFI_Ping` étaient appelés avec une signature supposée. Ils sont maintenant conformes au pilote ST réel.
- **BLE réel non compilable** : il manquait la pile BlueNRG-MS et le transport SPI propre à cette carte.

**Ajouts**
- Bibliothèques incluses dans `Middlewares/` et déclarées dans `.cproject` : pile **BlueNRG-MS** (X-CUBE-BLE1, ST), **Paho MQTTPacket** (Eclipse), pilote Wi-Fi **ISM43362** (STM32CubeL4, ST).
- `hci_tl_interface.c` : transport SPI3 du SPBTLE-RF (CS PD13, IRQ PE6, RESET PA8). Le bus SPI3, partagé avec le Wi-Fi, est reconfiguré à chaque transaction BLE.
- **Capteurs** du véhicule (`sensors.c`) : DHT11, MQ-2 (ADC), KY-026, SW-420 (interruption), PIR. Mesures périodiques et événements publiés en MQTT.
- **Présence en ligne** : chaque carte publie son état en message retenu, avec une dernière volonté (LWT) `OFFLINE`.
- Commande `RESET` (retour à NORMAL après récupération du véhicule), commandes de test `STATUS`, `SENSORS`, `LED_AUTO`.
- **Tableau de bord** complet : états, alerte, confirmation, capteurs, carte GPS, historique.
- `app_config.h` identique sur les deux cartes. Le rôle est défini dans `app_role.h`.

## 2. Mise en route

1. Dans STM32CubeIDE : *File → Import → Existing Projects into Workspace*, puis sélectionner le dossier de chaque projet.
2. Dans `Core/Inc/app_config.h`, **sur les deux projets** (garder le même fichier) :
   - `DEVICE_TAG` : ta valeur unique (6 à 10 lettres ou chiffres), à reporter aussi dans le dashboard ;
   - `SIM_APN` : APN de ton opérateur ;
   - `SMS_NUMBER` et `SMS_CODE` (carte commande) : change le code.
3. *Project → Build* : chaque projet compile sans avertissement.
4. Flasher chaque carte (Run/Debug, ou glisser le `.bin` sur le lecteur `DIS_L4IOT`).
5. Console série : port COM virtuel ST-LINK, 115200 8N1.
6. Ouvrir `DASHBOARD/dashboard_antitheft.html`, entrer le même tag, puis cliquer sur *Connecter*.

Pour revenir à un test partiel, il suffit de passer un interrupteur à 0 :

| Interrupteur | 1 (défaut) | 0 |
|---|---|---|
| `FEATURE_SIM` | SIM800L GPRS | — (prendre `FEATURE_WIFI = 1` pour le Wi-Fi) |
| `FEATURE_MQTT` | client MQTT | les publications sont seulement affichées |
| `FEATURE_BLE_REAL` | vrai BLE | simulation par le bouton bleu PC13 |
| `FEATURE_GPS_SIM` | (0 par défaut) vrai NEO-6M | 1 = fausses coordonnées (Tunis) |
| `FEATURE_SENSORS` | capteurs actifs | capteurs ignorés |

## 3. Scénario

1. Les deux cartes démarrent. Le véhicule annonce `ATHEFT` en BLE, la commande s'y connecte. La commande passe de INIT à **NORMAL**.
2. Le BLE est coupé (véhicule éloigné ou éteint). Le contrôleur détecte la coupure en 2 s, puis la commande attend 3 s supplémentaires avant de passer en **ALERTE**. Elle publie alors `alert` toutes les 10 s et envoie un SMS (3 rappels au maximum).
3. L'utilisateur confirme sur le dashboard, ou par SMS `VOL <code>`. Les deux cartes passent en **SUIVI** : le véhicule publie sa position toutes les 5 s, et la commande la relaie par SMS toutes les 2 min (10 SMS au maximum).
4. `FALSE_ALARM` (dashboard, ou SMS `OK <code>`) ou `RESET` remet les deux cartes en **NORMAL**.
5. Pendant tout ce temps, le véhicule publie ses capteurs toutes les 15 s, ainsi que chaque événement : flamme, fumée, choc, mouvement.

## 4. Topics MQTT (préfixe `antitheft_<DEVICE_TAG>/`)

| Topic | Sens | Contenu |
|---|---|---|
| `status` | commande → | `INIT` / `NORMAL` / `ALERTE` / `SUIVI` (retenu) ; `OFFLINE` (LWT) |
| `status_veh` | véhicule → | `NORMAL` / `SUIVI` (retenu) ; `OFFLINE` (LWT) |
| `alert` | commande → | `{"status":"BLE_LOST","since_s":N}` |
| `confirm` | dashboard / commande → cartes | `THEFT` / `FALSE_ALARM` / `RESET` |
| `location` | véhicule → | `{"lat":36.806389,"lon":10.181667,"sats":8,"fix":1}` ou `{"fix":0}` |
| `sensors` | véhicule → | `{"temp":24,"hum":45,"smoke":312,"smoke_alarm":0,"flame":0,"shock":0,"pir":1}` (`temp`/`hum` = `null` si le DHT11 ne répond pas) |
| `event` | véhicule → | `{"type":"SHOCK","state":"NORMAL","smoke":312}` ; types : `FLAME`, `SMOKE`, `SHOCK`, `MOTION` |
| `cmd` | → commande | `LED_ON`, `LED_OFF`, `STATUS` |
| `cmd_veh` | → véhicule | `LED_ON`, `LED_OFF`, `LED_AUTO`, `SENSORS`, `STATUS` |

Cartes : TCP `broker.hivemq.com:1883`. Dashboard : `wss://broker.hivemq.com:8884/mqtt`.

## 5. Câblage du véhicule (connecteur Arduino, tout en 3,3 V)

| Module | Signal | Broche carte |
|---|---|---|
| SIM800L | TXD / RXD | PA3 (D4) / PA2 (D10) via diviseur 1 kΩ + 2 kΩ ; alim. dédiée 4 V ≥ 2 A + 1000 µF |
| GPS NEO-6M | TX / RX | PA1 (D0) / PA0 (D1), 3V3 |
| MQ-2 | AO | **PC0 (A5)**, via un diviseur si le module sort en 5 V (ex. 10 kΩ / 20 kΩ) |
| KY-026 | DO | **PC1 (A4)** |
| SW-420 | DO | **PC2 (A3)** |
| HC-SR501 | OUT | **PC3 (A2)** (sortie en 3,3 V) |
| DHT11 | DATA | **PC4 (A1)** + résistance de tirage 4,7–10 kΩ vers 3V3 |

Vérifie la correspondance A0–A5 ↔ PC5–PC0 dans le manuel UM2153 pour ta révision de carte. Les niveaux actifs (`SENS_*_ACTIVE`) et le seuil MQ-2 (`SENS_SMOKE_THRESHOLD`) se règlent dans `app_config.h`. Mesure la valeur brute en air propre (console ou dashboard) avant de fixer le seuil.

## 6. Ce qui a été vérifié, et ce qui reste à valider sur le matériel

**Vérifié ici**
- Compilation sans erreur ni avertissement (`-Wall -Wextra`, GCC ARM 13.2, HAL L4 1.13.6) des deux cartes dans 6 configurations : finale SIM, finale Wi-Fi, Wi-Fi sans BLE, BLE simulé, sans MQTT, banc sans réseau.
- Tests sur PC du client MQTT (connexion avec LWT, 50 sondages à vide sans déconnexion, réception d'un message, publication retenue, ping, perte de socket) et du décodeur GPS (checksum, hémisphères S/O).
- Tableau de bord testé avec un broker local et des cartes simulées : alerte, confirmation, passage en SUIVI, capteurs, position.

**À valider sur les cartes** (rien ne remplace l'essai réel)
- Connexion BLE carte à carte et délai de détection réel.
- GPRS avec ton APN et ta couverture 2G (le SIM800L ne fonctionne qu'en 2G).
- Seuils et niveaux actifs des capteurs.
- En mode Wi-Fi + BLE simultanés : partage de SPI3 entre deux configurations (16 bits / 8 bits). Le code le gère, mais c'est le point le plus délicat. Teste-le d'abord avec `FEATURE_BLE_REAL = 0`.

## 7. Sécurité et limites
- Prototype sur table : la sortie de démonstration est une LED. Rien n'est relié à un circuit de démarrage ou de freinage.
- Broker public : n'importe qui connaissant le tag peut lire les positions ou publier `THEFT`. Pour une démo privée, utiliser un broker avec identifiants (`MQTT_USER` / `MQTT_PASS`).
- Les commandes SMS ne sont acceptées que depuis `SMS_NUMBER` et avec `SMS_CODE`.
- Ne pas publier `app_config.h` rempli (APN, Wi-Fi, numéro, code) dans un dépôt public.

## 8. Licences des bibliothèques incluses
- BlueNRG-MS : STMicroelectronics (voir `Middlewares/ST/BlueNRG-MS/LICENSE.md`).
- Pilote ISM43362 : STMicroelectronics, issu de STM32CubeL4 (licence en tête de chaque fichier).
- Paho MQTTPacket : Eclipse Public License 2.0 / Eclipse Distribution License 1.0 (voir `Middlewares/Third_Party/Paho/MQTTPacket/`).
