# Carte 2 — environnement et VL6180X avec switch synchronisé

## 1. Rôle et capteurs réellement nécessaires

Cette carte centralise pression, température, humidité et une mesure sélectionnée entre luminosité et distance. Elle synchronise le mode du VL6180X avec le switch physique RANGE/ALS et le sélecteur de l'IHM. La cible est une **Nucleo-F103RB / STM32F103RB**.

| Matériel | Fonction |
|---|---|
| X-NUCLEO-6180XA1, carte fille bleue | VL6180X, switch RANGE/ALS, afficheur et expandeur |
| VL6180X | Mesure de distance par temps de vol ou lumière ambiante |
| LPS22HB | Pression atmosphérique |
| HTS221 | Humidité relative et température utilisées par l'IHM |
| Transceiver CAN du support | Conversion CAN TX/RX logique vers CAN-H/CAN-L |

**La carte fille bleue seule ne fournit pas la pression, la température HTS221 ni l'humidité.** Les deux capteurs environnementaux doivent être réellement présents et raccordés. Leur absence entraîne des valeurs invalides dans la télémétrie ; elle n'est pas remplacée par des valeurs simulées dans le firmware.

Les mesures luminosité et distance sont multiplexées : une seule fonctionne à la fois. Le firmware n'affirme pas une mesure simultanée de ces deux grandeurs ni une plage garantie sur tous les objets. Les paramètres d'échelle et les erreurs du VL6180X proviennent de la bibliothèque ST.

## 2. Environnement et interfaces

Le projet `Carte2_rescapt` utilise C, STM32CubeIDE, GNU ARM, HAL STM32F1 et CMSIS. Les horloges sont configurées explicitement à 36 MHz pour HCLK/PCLK1 ; CAN1 est à 500 kbit/s. I2C1 est configuré à 60 kHz dans `inc/config.h`. Les signaux CAN sont TX PA12 et RX PA11. USART2 sert au diagnostic à 115200 bauds ; l'USB ST-Link sert à programmer et alimenter la Nucleo.

Les adresses ci-dessous sont des adresses **7 bits** ; les fonctions HAL utilisées dans les pilotes reçoivent leurs versions décalées à gauche d'un bit :

| Périphérique | Adresse 7 bits | Valeur utilisée dans le pilote |
|---|---:|---:|
| VL6180X | 0x29 | 0x52 |
| Expandeur de la carte fille | 0x42 | 0x84 |
| LPS22HB | 0x5D ou 0x5C | 0xBA ou 0xB8 |
| HTS221 | 0x5F | 0xBE |

Ne pas appliquer un second décalage si l'on réutilise les constantes de ce projet.

## 3. Carte du code source

| Fichier/dossier | Responsabilité |
|---|---|
| `src/main.c` | Démarrage, acquisition, commande CAN, sélection de mode et composition de télémétrie |
| `src/env_sensors.c`, `inc/env_sensors.h` | Initialisation LPS22HB/HTS221, calibration et valeurs environnementales |
| `src/vl_mode_control.c`, `inc/vl_mode_control.h` | Arbitrage IHM/switch et filtre de rebonds indépendant de la HAL |
| `src/vl6180x/vl6180x_lib.c` | Machine d'état luminosité/distance et validité des acquisitions |
| `src/vl6180x/x-nucleo-6180xa1.c` | Expandeur, afficheur, reset et lecture du switch |
| `src/vl6180x/vl6180x_api.c` et autres fichiers ST | Accès aux registres et opérations du VL6180X |
| `src/drv_i2c.c` | Transactions I2C utilisées par les capteurs |
| `src/drv_can.c` | CAN1, filtres, interruption et émission bornée |
| `src/systemClock.c`, `src/stm32f1xx_hal_msp.c` | Horloges et broches |
| `src/stm32f1xx_it.c`, `startup` | Interruptions et démarrage du processeur |
| `CMSIS`, `HAL_Driver`, `Utilities` | Bibliothèques de plateforme nécessaires |

Les anciens modules `lps22hb.c` et `hts221.c` sont conservés dans le projet commun. Le chemin actif d'acquisition environnementale de cette livraison passe par `env_sensors.c`. Lire `main.c` pour distinguer le code actif des variantes de compilation MPU9250/Dynamixel désactivées sur cette carte.

## 4. Démarrage

La HAL, l'horloge et les interfaces UART/I2C sont initialisées. `VL6180x_Init` initialise la carte fille, pilote le reset du VL6180X, attend son démarrage, lit son identification et configure sa bibliothèque. `env_init` identifie et configure les capteurs environnementaux. Ensuite, CAN1 démarre à 500 kbit/s ; le filtre accepte les IDs 1 à 4, mais le callback ne traite comme ordre VL que 0x004 au bon format.

La boucle appelle continuellement `VL6180x_Step`, interroge l'environnement toutes les 200 ms et publie une télémétrie environ toutes les secondes. Ce programme fonctionne sans RTOS ; les opérations des pilotes peuvent ajouter de la latence. Les délais donnés sont donc des cibles, pas une garantie de temps réel dur.

## 5. Acquisition environnementale

`env_init` recherche un LPS22HB répondant avec WHO_AM_I = 0xB1 sur 0xBA puis 0xB8. Il vérifie HTS221 avec WHO_AM_I = 0xBC. Il configure le LPS à 1 Hz avec BDU et auto-incrément, le HTS221 et lit ses 16 octets de calibration.

Les coefficients HTS221 définissent deux points d'étalonnage pour l'humidité et deux pour la température. Les différences de valeurs brutes sont vérifiées avant division. La conversion utilise l'interpolation linéaire :

```text
y = y0 + (brut - brut0) × (y1 - y0) / (brut1 - brut0)
```

`env_read` attend les bits de disponibilité du LPS et du HTS, lit leurs registres, interprète les mots signés et produit pression en hPa, température en °C et humidité en %. La pression brute sur 24 bits est divisée par 4096 ; l'humidité est bornée entre 0 et 100 %.

Les retours internes sont : 0 succès, 1 transaction échouée, 2 identification/calibration/non initialisé, 3 données non prêtes. Un retour « non prêt » peut conserver une précédente acquisition récente ; un défaut de lecture l'invalide. Après 2,5 s sans acquisition réussie, les valeurs environnementales expirent. Ce groupe est validé collectivement : l'absence d'un des deux capteurs ne donne pas une mesure partielle certifiée des autres dans cette implémentation.

## 6. Fonctionnement VL6180X et afficheur

`VL6180x_Step` demande le mode à `ChoisirMode`. Lors d'un changement, il invalide les anciennes acquisitions des deux modes, prépare le VL6180X et sélectionne la machine d'état correspondante. En distance, la bibliothèque configure les interruptions et les changements d'échelle ; en luminosité, elle lance le mode ALS. Les états `RunRangePoll`, `RunAlsPoll`, `ScaleSwap` et les états d'erreur pilotent les opérations et l'afficheur.

`vl_valid[2]` et `vl_last_valid[2]` ne sont mis à jour qu'après une acquisition réussie sans erreur du capteur. Le transport n'envoie pas une vieille valeur comme une nouvelle mesure après un changement de mode. Une mesure VL âgée d'au moins 2,5 s est invalidée. L'afficheur utilise les fonctions ST du module, tandis que l'IHM reçoit sa propre copie par CAN.

## 7. Switch physique et commande IHM

Le switch est lu à travers l'expandeur de la carte fille par `XNUCLEO6180XA1_GetSwitch`. La constante `SWITCH_VAL_RANGING` vaut 0 : cette position correspond à distance ; l'autre correspond à luminosité. `ChoisirMode` convertit cette représentation matérielle vers les modes CAN 0 luminosité et 1 distance.

`can_callback` rejette les ordres étendus, RTR, de mauvaise longueur ou avec une valeur supérieure à 1. Il dépose seulement le mode dans une boîte aux lettres `volatile`. La boucle la consomme atomiquement, puis appelle `vl_mode_update` avec la position du switch et `HAL_GetTick`.

`VLModeControl` conserve la position candidate, la dernière position stable, l'heure de changement et le mode sélectionné. Un mouvement physique doit rester stable **30 ms** pour être adopté. Une position immobile ne réimpose pas son mode : un choix effectué dans l'IHM reste actif même si le levier demeure dans l'autre position. Un déplacement confirmé reprend la main. Si une commande distante et un mouvement confirmé sont traités dans le même appel, le mouvement physique est appliqué en dernier.

Lors d'un changement de mode, `vl_mode_changed` déclenche un retour anticipé. Les retours sont espacés d'au moins 100 ms ; si l'émission échoue, le drapeau reste en attente. La publication normale à 1 Hz reste active. L'IHM suit le bit de mode du retour, bloque les signaux du sélecteur pendant sa mise à jour et ne renvoie pas de commande en écho. Elle ne renouvelle plus le choix VL chaque seconde.

Le levier n'est pas motorisé : une commande PC change le mode logiciel mais ne déplace pas physiquement le switch. L'alternance automatique toutes les cinq secondes est une option de l'IHM, désactivée par défaut. La désactiver pour tester l'arbitrage manuel.

## 8. CAN : identifiants et format

CAN classique, standard 11 bits, little-endian. PCLK1 = 36 MHz, prescaler = 6, BS1 = 8, BS2 = 3, SJW = 1 ; débit 500 kbit/s, point d'échantillonnage 75 %. PA12/PA11 rejoignent le transceiver. ABOM permet la récupération après bus-off, NART empêche une répétition infinie d'émission ; une écriture est bornée à 10 ms. La réception se fait en FIFO0/interruption, le traitement et l'émission dans la boucle.

### Commande PC → carte : 0x004, DLC 1

| Valeur | Mode |
|---|---|
| `00` | Luminosité |
| `01` | Distance |

Exemples : `004#00` et `004#01`. Aucune commande d'interrogation n'est nécessaire pour recevoir les mesures périodiques.

### Retour carte → PC : 0x003, DLC 8

| Octets | Type et unité |
|---|---|
| 0 | Humidité uint8, % |
| 1–2 | Pression uint16, hPa |
| 3–4 | Température HTS221 int16, 0,1 °C |
| 5–6 | Valeur VL uint16, lux ou mm |
| 7, bit 0 | Mode 0 luminosité / 1 distance |
| 7, bit 1 | Groupe environnement invalide |
| 7, bit 2 | Mesure VL invalide |
| 7, bits 3–7 | Zéro |

Valeurs sentinelles : humidité 255, pression 65535, température -32768, VL 65535. Les drapeaux ont priorité. Le mode reste lisible même si une mesure est invalide : cela permet à l'IHM de suivre le switch pendant le démarrage du capteur. Exemple de valeurs valides, 55 %, 1013 hPa, 22,5 °C et 200 mm : `003#37F503E100C80001`.

Le retour confirme l'état applicatif ; il n'y a pas de séquence propre à cette trame ni d'ACK individuel de commande. Le PC utilise l'heure de réception pour déterminer la fraîcheur. Voir le [protocole commun](../../Documentation/PROTOCOLE_CAN.md).

## 9. Compilation, flash et essai de A à Z

Ouvrir ce workspace avec `ouvrir_workspace.cmd` ou importer `Carte2_rescapt` manuellement dans CubeIDE. Depuis la racine de livraison, reconstruire avec `python tools/build_all.py --board Carte2` ; remplacer `python` par celui de votre `.venv` si nécessaire. Programmer **ce firmware uniquement sur la carte de ce rôle** : `Firmware/rescapt.elf`, ST-LINK/SWD, vérification, puis reset.

Pour tester seule la carte 2, raccorder PCAN + transceiver + carte alimentée avec la masse commune et les deux terminaisons CAN. Lancer l'IHM, connecter et vérifier Carte2 présente. Cartes 1/3 absentes est normal. Déplacer RANGE/ALS, vérifier le sélecteur et « Mode carte », choisir l'autre mode dans l'IHM, puis vérifier le retour. Placer un objet devant le VL et modifier l'éclairage pour observer les valeurs.

Les tests logiciels `tests/test_vl_mode.c` et `tests/test_vl_sync.py` couvrent rebonds, débordement du temps, priorité des commandes, retours invalides avec mode valide et absence d'écho. Le firmware de switch a été flashé avec vérification sur la Nucleo 066CFF363732594D43180841 durant la session. Cela ne certifie pas le câblage CAN ni la présence des LPS/HTS : les mesures physiques et le fonctionnement de bout en bout restent à valider.
