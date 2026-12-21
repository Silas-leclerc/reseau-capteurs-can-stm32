# Carte 1 — moteur Dynamixel et anémomètre

## 1. Rôle et matériel

Cette carte mesure la vitesse du vent et pilote un moteur Dynamixel. Elle reçoit les ordres du PC par CAN, applique les modes arrêt, marche ou automatique et publie le vent et l'état de commande. Elle ne lit pas la vitesse mécanique réelle du moteur.

Le projet cible une **Nucleo-F103RB / STM32F103RB**, Cortex-M3, 128 Ko de flash. Il nécessite un anémomètre à impulsions, un moteur Dynamixel compatible avec les commandes du pilote, son interface électrique et son alimentation, ainsi qu'un transceiver CAN. Les caractéristiques électriques exactes du moteur et du support de laboratoire doivent être vérifiées sur le matériel utilisé.

| Liaison | Fonction dans le firmware |
|---|---|
| TIM1, entrée PA8 | Comptage des fronts montants de l'anémomètre |
| USART1, TX PA9 | Envoi des commandes Dynamixel |
| PA10 | Commande de direction de l'interface moteur dans le pilote existant |
| USART2 | Terminal de diagnostic, configuré à 115200 bauds |
| CAN1, TX PA12 / RX PA11 | Bus intercartes et PC à 500 kbit/s |
| ST-Link USB | Programmation, alimentation Nucleo et terminal virtuel |

PA10 ne doit pas être interprétée comme une entrée UART RX générique pour ce montage : le pilote Dynamixel l'utilise pour la direction de son interface. L'USB de la Nucleo ne remplace pas le CAN ni l'alimentation du moteur.

## 2. Environnement et organisation du code

Le projet `Carte1_rescapt` est importable dans STM32CubeIDE. La chaîne de compilation est GNU ARM, cible `cortex-m3`, mode Thumb et calcul flottant logiciel. Le système utilise la HAL STM32F1 et CMSIS ; `LinkerScript.ld` place le programme et ses données en mémoire. Les anciens pilotes partagent certaines variables globales : l'option `-fcommon` est conservée dans la reconstruction commune.

| Fichier/dossier | Responsabilité |
|---|---|
| `src/main.c` | Initialisation, validation des ordres, boucle principale, temporisations et télémétrie |
| `src/motor_control.c`, `inc/motor_control.h` | Machine d'état indépendante du matériel |
| `src/anemo.c`, `inc/anemo.h` | Configuration TIM1 et lecture du compteur |
| `src/dynamixel.c`, `inc/dynamixel.h` | Construction des paquets et commandes du moteur |
| `src/drv_uart.c` | Transport UART des paquets et gestion de la direction |
| `src/drv_can.c`, `inc/can_bus_types.h` | Initialisation, filtrage, émission bornée et lecture CAN |
| `src/systemClock.c` | Configuration explicite des horloges |
| `src/stm32f1xx_hal_msp.c`, `src/stm32f1xx_it.c` | Broches, horloges périphériques et interruptions |
| `startup`, `CMSIS`, `HAL_Driver`, `Utilities` | Démarrage CPU et bibliothèques de la plateforme |
| `inc/config.h` | Constantes de configuration |

Le dépôt conserve des pilotes communs de capteurs d'autres variantes. Leur présence dans les bibliothèques ne signifie pas que la carte 1 mesure l'environnement ou l'orientation : le chemin actif est celui de `main.c`.

## 3. Démarrage de A à Z

1. `motor_init` choisit arrêt, seuil 10 km/h et consigne 140.
2. La HAL, l'horloge système, les UART et TIM1 sont initialisés.
3. CAN1 est configuré à 500 kbit/s. Le filtre n'accepte que l'identifiant de commande 0x001.
4. Le moteur reçoit torque OFF, sélection du mode vitesse, torque ON puis vitesse zéro.
5. Le firmware mémorise le compteur d'impulsions et entre dans sa boucle permanente.

Les fonctions du pilote motorisent l'actionneur ; leur retour n'est pas exploité comme un accusé mécanique. La publication de l'état `running` signifie « consigne de rotation demandée », pas « mouvement constaté ».

## 4. Traitement des commandes

`can_callback` est appelé par la réception CAN. Il rejette les trames étendues, RTR, de mauvais ID ou de longueur différente de huit octets. Il vérifie le mode, la version, le seuil et la consigne, puis copie la commande dans une boîte aux lettres `volatile`. Aucun long échange moteur n'est effectué dans cette interruption.

La boucle principale copie atomiquement cette boîte aux lettres en masquant brièvement les interruptions, applique `motor_command` et mémorise l'heure de réception. Une nouvelle commande écrase éventuellement une ancienne commande non consommée ; ce canal décrit un état souhaité, pas une file d'actions à exécuter.

Si aucune commande valide n'arrive pendant **plus de trois secondes**, la carte repasse localement en arrêt. L'IHM renouvelle donc son ordre moteur toutes les secondes uniquement lorsqu'elle a récemment reçu cette carte. Ce délai se fonde sur `HAL_GetTick` et la soustraction non signée supporte le débordement du compteur de temps.

## 5. Mesure du vent

TIM1 est un compteur libre sur 16 bits, période 65535. La boucle lit le compteur environ toutes les secondes et calcule la différence modulo 65536 par rapport à la lecture précédente. Elle ne remet pas le compteur à zéro, afin d'éviter de perdre des fronts entre une lecture et un reset.

La conversion implémentée suppose la relation du montage pédagogique **fréquence en Hz = vitesse en km/h**. Pour `N` impulsions pendant `Δt` millisecondes :

```text
vent en dixièmes de km/h = N × 10000 / Δt
```

Le résultat est saturé à 65535 avant transport. Cette conversion doit être étalonnée sur l'anémomètre réellement connecté ; elle ne prouve pas une précision métrologique. Une différence modulo est ambiguë si plusieurs tours complets du compteur se produisent entre deux lectures.

## 6. Modes du moteur

| Mode | Comportement |
|---|---|
| 0 — arrêt | Vitesse demandée zéro |
| 1 — marche | Vitesse demandée égale à la consigne, de 0 à 200 |
| 2 — automatique | Déclenchement selon le vent mesuré |

En automatique, `motor_update` active la rotation quand le vent dépasse strictement le seuil. Il l'arrête quand le vent est au moins **1 km/h sous le seuil**. Entre ces limites, l'état précédent est conservé : c'est l'hystérésis qui évite les oscillations autour du seuil. La décision automatique est réévaluée lors de la mesure périodique du vent. La boucle n'envoie une nouvelle consigne Dynamixel que lorsque la vitesse demandée change.

La valeur 140 est une consigne brute du protocole du moteur. Elle n'est pas annoncée comme 140 tr/min ; l'unité dépend du modèle Dynamixel.

## 7. Implémentation CAN

CAN classique, IDs standard 11 bits, huit octets maximum, little-endian. L'horloge PCLK1 est 36 MHz ; prescaler 6, BS1 = 8 quanta, BS2 = 3 quanta et SJW = 1 donnent `36 MHz / (6 × 12) = 500 kbit/s`, avec point d'échantillonnage à 75 %. Les horloges AFIO/CAN et les broches sont initialisées par la MSP.

Le pilote active ABOM pour permettre une récupération après bus-off et NART pour éviter de répéter indéfiniment une ancienne émission. L'envoi applicatif est borné à 10 ms et peut échouer ; ces réglages ne réparent ni une inversion H/L ni l'absence de terminaison.

### Commande PC → carte : 0x001, DLC 8

| Octets | Contenu |
|---|---|
| 0 | Mode 0/1/2 |
| 1 | Version 1 |
| 2–3 | Seuil uint16, 0,1 km/h, valeurs 10 à 1000 |
| 4–5 | Consigne uint16, 0 à 200 |
| 6–7 | Réservés, émis à zéro par l'IHM |

Le callback ne contrôle pas les octets réservés ; les bornes précédentes sont effectivement vérifiées. Exemple automatique, seuil 12,5 km/h et consigne 140 : `001#02017D008C000000`.

### Retour carte → PC : 0x010, DLC 8, environ 1 Hz

| Octets | Contenu |
|---|---|
| 0 | Séquence modulo 256 |
| 1 | Mode appliqué |
| 2–3 | Vent uint16, 0,1 km/h |
| 4 | État de consigne de rotation, 0/1 |
| 5 | Version 1 |
| 6–7 | Seuil appliqué, 0,1 km/h |

Voir le [contrat commun](../../Documentation/PROTOCOLE_CAN.md) et le [guide IHM](../../README_IHM.md). L'ACK CAN matériel confirme la réception d'une trame par un nœud ; il ne confirme pas l'exécution du moteur. Le retour 0x010 permet au PC de connaître l'état applicatif.

## 8. Compilation, flash et essai

Ouvrir `ouvrir_workspace.cmd`, ou importer `Carte1_rescapt` comme projet existant dans ce workspace. Pour la reconstruction vérifiée commune, depuis la racine de la livraison : `python tools/build_all.py --board Carte1`, en utilisant l'exécutable Python de votre environnement si la commande `python` n'est pas disponible.

Le dossier `Firmware` contient les images compilées. Programmer `Firmware/rescapt.elf` via STM32CubeProgrammer en ST-LINK/SWD avec vérification puis reset. Après une compilation propre à CubeIDE, utiliser le nouvel ELF de `Carte1_rescapt/Debug` ou `Release` ; il n'actualise pas automatiquement l'image livrée dans `Firmware`.

Pour l'essai, connecter la PCAN et cette carte avec transceivers, masse et deux terminaisons, puis ouvrir l'IHM. Vérifier la présence de Carte1, les impulsions/valeurs de vent, marche/arrêt et automatique. Interrompre le renouvellement PC et vérifier l'arrêt local après trois secondes. Le moteur, sa mécanique et l'étalonnage du vent exigent un essai physique ; les tests de logique seuls ne les certifient pas.
