# Carte 3 — MPU9250 et orientation Madgwick

## 1. Rôle et environnement

La carte 3 acquiert les trois axes de l'accéléromètre et du gyroscope MPU9250, estime l'orientation avec Madgwick et publie les résultats sur CAN. L'IHM affiche les axes et utilise les angles pour orienter un objet OpenGL.

Le projet `Carte3_rescapt` cible une **Nucleo-F103RB / STM32F103RB**, Cortex-M3, GNU ARM, HAL STM32F1 et CMSIS. Le matériel nécessaire est le MPU9250 relié à I2C1, un transceiver CAN et l'alimentation de la carte. `inc/config.h` définit I2C1 à 60 kHz et l'adresse MPU 0x68 en 7 bits, transmise à la HAL sous la forme `0x68 << 1`.

CAN1 utilise TX PA12/RX PA11, avec PCLK1 à 36 MHz et un débit de 500 kbit/s. USART2 à 115200 bauds sert aux diagnostics via le port virtuel ST-Link. Le programme configure aussi USART1 par le socle commun, mais la fonction active de cette carte n'est pas le pilotage Dynamixel. La carte fille bleue VL6180X n'est pas nécessaire à cette variante.

Le **magnétomètre n'est pas utilisé**. Le lacet est relatif et peut dériver : le système n'est pas une boussole donnant un cap absolu.

## 2. Organisation du code

| Fichier/dossier | Fonction |
|---|---|
| `src/main.c` | Démarrage du MPU et de la télémétrie ; boucle d'acquisition |
| `src/mpu9250.c`, `inc/mpu9250.h` | Accès MPU, vérifications, conversions et planification |
| `src/madgwick.c`, `inc/madgwick.h` | Filtre quaternion et conversion Euler |
| `src/mpu9250_can_codec.c` | Encodage des trois types de trames et gestion des dépassements |
| `src/mpu9250_can.c`, `inc/mpu9250_can.h` | Émission, compteurs de succès/échec et journal CAN |
| `src/drv_i2c.c` | Transactions synchrones avec résultat et timeout |
| `src/drv_can.c` | Initialisation CAN dédiée télémétrie, émission bornée et lecture ESR |
| `src/systemClock.c`, `src/stm32f1xx_hal_msp.c` | Horloges, multiplexage et GPIO |
| `src/stm32f1xx_it.c`, `startup` | Interruptions et démarrage CPU |
| `HAL_Driver`, `CMSIS`, `Utilities` | Bibliothèques de plateforme |

Les branches `VL6180X_PRESS_HUM_TEMP` et `DYN_ANEMO` sont désactivées dans le main. Les bibliothèques communes restent incluses, mais la branche `MPU9250` définit la fonction réelle. Il n'y a pas de RTOS ni de tâche parallèle.

## 3. Initialisation complète du capteur

Après la HAL, les horloges et les UART/I2C, `mpu9250_InitMPU9250` lit WHO_AM_I et attend **0x71**. Une erreur d'identification est signalée explicitement. Le pilote reset le MPU, attend 100 ms, choisit la source d'horloge, puis écrit sa configuration.

Le filtre numérique est réglé autour de 41 Hz. `SMPLRT_DIV = 9` vise 100 Hz à partir de la base 1 kHz. Les pleines échelles définies dans le pilote sont ±4 g et ±1000 °/s. Les registres écrits sont relus ; une différence renvoie une erreur de configuration. Le maître I2C auxiliaire et le bypass magnétomètre sont désactivés.

La calibration gyro existe dans `mpu9250_CalibrateMPU9250` : elle moyenne 100 acquisitions et mémorise un biais en rad/s. Elle **n'est pas appelée automatiquement** au démarrage dans cette livraison, car la carte pourrait être en mouvement. Pour l'ajouter à une variante, immobiliser le capteur pendant la procédure et en tester le résultat.

Le CAN est initialisé même lorsque le capteur a échoué, afin de publier des statuts invalides au lieu d'annoncer de fausses mesures zéro. Un capteur non initialisé ne se réinitialise pas automatiquement en boucle dans ce chemin ; vérifier le matériel puis redémarrer après correction.

## 4. Lecture et conversions

Les registres axes sont lus en six octets, deux octets signés par axe, dans l'ordre natif MPU. `signed_word` reconstruit explicitement le complément à deux. `mpu9250_ReadAccel` convertit les valeurs brutes en g ; `mpu9250_ReadGyro` les convertit en rad/s et retire le biais configuré.

Pour les pleines échelles ci-dessus :

```text
accélération [g] = brut × 4 / 32768
gyro [rad/s] = brut × 1000 / 32768 × π/180 − biais
```

Les lectures accéléromètre et gyro sont successives. Le programme ne prétend pas une simultanéité matérielle exacte entre ces deux transactions. Les fonctions vérifient pointeurs et état d'initialisation, et propagent les erreurs I2C/BUSY/TIMEOUT.

## 5. Planification de l'acquisition

`mpu9250_Step` est appelée continuellement par main. Elle revient immédiatement tant que moins de dix millisecondes se sont écoulées. À l'échéance, elle lit accélération et gyro, calcule l'orientation si les deux lectures sont valides et utilise le temps écoulé réellement mesuré.

Environ toutes les 50 ms, elle envoie successivement ACC, GYR et ATT avec une séquence commune. Chaque type vise donc **20 Hz**, soit 60 trames de données par seconde en conditions nominales. Les temps des transactions et les échecs d'émission peuvent modifier la cadence réellement observée.

Un intervalle d'acquisition supérieur à 100 ms rend l'orientation invalide pour le cycle et réinitialise le filtre avant la reprise. Les accélérations/gyros peuvent néanmoins être publiés selon leurs propres statuts. Des informations de capteur et des compteurs CAN sont imprimés sur le terminal environ une fois par seconde.

## 6. Madgwick : déroulement de l'algorithme

`madgwick_init` fixe le quaternion identité, le gain **beta = 0,02** et l'état non prêt. `madgwick_update` exige un dt fini, positif et au plus 0,1 s, des axes finis et une norme d'accélération non nulle.

La première orientation est estimée à partir de la gravité, y compris si la carte démarre retournée. Cette initialisation est acceptée seulement pour une norme entre 0,75 g et 1,25 g. Le lacet initial ne provient pas d'une référence magnétique.

Pour chaque mise à jour :

1. Normaliser l'accélération pour obtenir la direction mesurée de gravité.
2. Calculer la dérivée du quaternion à partir du gyro en rad/s.
3. Calculer le résidu entre la gravité prédite par le quaternion et la gravité mesurée.
4. Former le gradient `Jᵀf`, le normaliser s'il n'est pas nul et retrancher sa correction pondérée par beta.
5. Intégrer avec le dt mesuré et normaliser le nouveau quaternion.

La correction par gravité n'est utilisée que lorsque la norme est proche de 1 g ; hors de cet intervalle, l'intégration gyro continue sans cette correction. Cela limite l'effet d'accélérations linéaires fortes, sans les éliminer complètement. Une norme quaternion invalide est rejetée.

`madgwick_euler` convertit ensuite le quaternion en roulis, tangage et lacet, en degrés. L'argument de `asin` est borné dans [-1,1]. Le quaternion est l'état interne du filtre ; les Euler sont seulement le format transporté pour l'affichage. Près des singularités Euler, l'affichage des angles peut varier fortement même lorsque l'état quaternion reste cohérent.

## 7. CAN : initialisation et codage

`can_TelemetryInit` configure une émission dédiée sans callback RX applicatif ni réponse à d'anciennes requêtes. PCLK1 = 36 MHz, prescaler 6, BS1 = 8, BS2 = 3, SJW = 1 produisent 500 kbit/s et un point d'échantillonnage de 75 %. Le pilote contrôle la fréquence attendue avant d'activer cette voie. ABOM et NART sont activés ; chaque écriture est bornée à 10 ms.

`mpu9250_CAN_Send` crée une trame standard **0x002**, DLC 8, appelle le codec, puis émet. Un succès HAL incrémente `sent`, un échec `failed`. Le registre ESR du contrôleur est inclus dans le journal. Ces compteurs sont internes et ne sont pas des mesures de mouvement.

### Format commun aux trois types

| Octets | Contenu |
|---|---|
| 0 | Séquence modulo 256, commune au cycle |
| 1, bits 7–4 | Type 1 ACC, 2 GYR, 3 ATT |
| 1, bits 3–0 | Statut |
| 2–3 | Première composante int16 little-endian |
| 4–5 | Deuxième composante int16 little-endian |
| 6–7 | Troisième composante int16 little-endian |

| Type | Valeurs | Facteur |
|---|---|---|
| 1 | Accélération X/Y/Z | 0,001 g par unité |
| 2 | Gyro X/Y/Z | 0,1 °/s par unité ; IHM convertit en rad/s |
| 3 | Roulis/tangage/lacet | 0,01 ° par unité |

Exemple ACC, séquence 1, statut valide, X=0 g, Y=0 g, Z=1 g : `002#011000000000E803`. La séquence ne doit pas servir de timestamp d'acquisition.

### Statuts et erreurs

| Code | Signification |
|---|---|
| 0 | Donnée valide |
| 1 | I2C |
| 2 | Occupé |
| 3 | Timeout |
| 4 | Identité du capteur |
| 5 | Non initialisé |
| 6 | Argument |
| 7 | Non prêt ou intervalle de fusion invalide |
| 8 | Débordement de codage |
| 9 | Configuration |
| 10 | Encodage |

Si le statut est non nul, les six octets des valeurs sont mis à zéro et doivent être interprétés comme **invalides**, jamais comme des axes mesurés nuls. Le codec rejette/annonce les dépassements du format int16. Il n'y a pas de commande CAN permettant de calibrer ou modifier beta depuis l'IHM dans cette version. Voir le [contrat commun](../../Documentation/PROTOCOLE_CAN.md).

## 8. Compilation, programmation et test

Ouvrir `ouvrir_workspace.cmd` ou importer `Carte3_rescapt` dans ce workspace. Depuis la racine de livraison : `python tools/build_all.py --board Carte3`, avec le Python de votre environnement. Programmer `Firmware/rescapt.elf` via ST-LINK/SWD dans STM32CubeProgrammer, activer la vérification puis reset.

Pour une carte seule, raccorder PCAN et transceiver CAN avec alimentation, masse et deux terminaisons. Dans l'IHM, vérifier Carte3 présente et les axes. À plat et immobile, la norme d'accélération devrait être proche de 1 g et le gyro proche de zéro, selon l'étalonnage. Tourner doucement la carte, vérifier les signes des axes et la rotation 3D. Le lacet peut dériver ; un test de cap absolu n'est pas adapté à ce filtre sans magnétomètre.

Les tests logiciels du projet de travail couvrent codec, erreurs I2C et fusion ; la compilation de cette livraison est recontrôlée. Le comportement sur capteur réel, les biais, le repère mécanique de montage et les performances de dynamique exigent une validation physique. Un firmware vérifié en flash ne constitue pas à lui seul cette validation.
