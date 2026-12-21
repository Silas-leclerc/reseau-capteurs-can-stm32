# IHM — supervision du réseau de capteurs CAN

## 1. Présentation

L'IHM est une application de bureau **Python 3 / Qt via PySide6**, avec un rendu 3D **OpenGL via PyOpenGL**. Elle affiche les mesures des cartes, distingue les données valides des données anciennes et permet de commander le moteur ainsi que le mode luminosité/distance. Elle ne remplace pas les pilotes USB/CAN, les transceivers ni le firmware des microcontrôleurs.

| Partie de l'écran | Fonction |
|---|---|
| Connexion | Choix du transport, canal et ouverture/fermeture du bus |
| Bandeau | État de connexion, démonstration ou erreur |
| Six widgets de mesure | Pression, température, humidité, vent, luminosité et distance |
| Centrale inertielle | Objet 3D, roulis/tangage/lacet, accélération et gyro |
| Moteur | Arrêt, marche, automatique, seuil vent et consigne |
| Luminosité/distance | Sélecteur, retour « Mode carte », alternance facultative |
| Présence des cartes | Carte1, Carte2 et Carte3, séparément |
| Capture | Enregistrement des trames applicatives dans un fichier JSONL |

On peut utiliser l'IHM avec une seule carte. Les fonctions des cartes absentes restent indisponibles et les commandes ne leur sont pas envoyées. La démonstration fournit des mesures synthétiques identifiées dans le bandeau et les captures.

## 2. Architecture de liaison

```mermaid
flowchart LR
    GUI[Widgets Qt et objet OpenGL] <--> P[Protocole Python et état des mesures]
    P <--> T[Transport CAN]
    T <--> USB[PCAN sous Windows / SocketCAN sous Linux]
    USB <--> BUS[Bus CAN 500 kbit/s]
    BUS <--> C1[Carte 1 : vent et moteur]
    BUS <--> C2[Carte 2 : environnement et VL6180X]
    BUS --> C3[Carte 3 : MPU9250 et Madgwick]
```

La PCAN est une interface entre USB et CAN. Les USB ST-Link des Nucleo servent à programmer/alimenter les cartes et à leur terminal série ; l'IHM ne lit pas ces ports série pour recevoir les capteurs. La liaison applicative réelle passe par CAN-H/CAN-L via les transceivers.

Les cartes publient spontanément leurs mesures. Le PC n'envoie pas d'ordres d'interrogation périodiques. Il envoie uniquement les commandes de moteur et de mode VL. La carte 3 est un émetteur de télémétrie dans ce protocole.

## 3. Fichiers et responsabilités

| Fichier | Rôle |
|---|---|
| `ihm/app.py` | Fenêtre, widgets, horloge Qt, événements utilisateur, rendu OpenGL et capture |
| `ihm/protocol.py` | Constantes d'IDs, encodage des commandes, décodage des mesures, fraîcheur et simulation |
| `ihm/transport.py` | Adaptateurs PCAN/SocketCAN, MacCAN et ouverture du simulateur |
| `ihm/requirements.txt` | Dépendances Python |
| `ihm/vendor/PCBUSB` | Bibliothèque et licences MacCAN |
| `tools/diagnose_can.py` | Réception de diagnostic sans commande applicative |
| `tools/validate_capture.py` | Analyse d'une capture IHM, types, périodes et validité |

`PythonCanBus` utilise `python-can` et configure le débit de connexion demandé à 500000. Avec SocketCAN, la configuration effective du réseau reste à faire côté Linux : la valeur passée à Python ne reconfigure pas automatiquement l'interface système. `MacBus` charge la bibliothèque fournie via ctypes et utilise le canal numérique `0x51`.

`State` conserve une `Sample` par mesure : valeur, date monotone de réception et validité. Il mémorise aussi la dernière trame reconnue par carte. `decode` vérifie l'ID, le DLC, les statuts et les drapeaux ; une donnée invalide devient `None`, pas une valeur numérique zéro.

`DemoBus` émet des trames synthétiques utilisant le même contrat applicatif. Il est utile pour les widgets et les commandes, mais n'émule ni les défauts électriques du CAN ni toutes les propriétés temporelles du matériel.

## 4. Installation Windows

Installer Python 3, puis ouvrir PowerShell à la racine de cette livraison :

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r .\ihm\requirements.txt
```

Sur le poste de travail actuel, `..\.venv\Scripts\python.exe -m venv .venv` permet de créer l'environnement même si l'alias Windows `python` mène au Microsoft Store. Un environnement n'est pas livré parce que ses chemins et ses binaires dépendent du poste.

Les dépendances déclarées sont PySide6 >=6.8,<7 ; PyOpenGL >=3.1.9,<4 ; python-can >=4.6,<5. Les versions exactes utilisées pour la validation sont consignées dans les contrôles de livraison lorsqu'elles sont disponibles. La PCAN réelle exige aussi le pilote PEAK et PCAN-Basic ; `pip` ne fournit pas le pilote matériel.

```powershell
# Simulation
.\.venv\Scripts\python.exe .\ihm\app.py --demo
# Matériel
.\.venv\Scripts\python.exe .\ihm\app.py --interface pcan --channel PCAN_USBBUS1
```

Cliquer sur **Connecter**. Le programme n'ouvre le bus réel qu'à cette action. Le raccourci `lancer_ihm.ps1 -Demo` lance la simulation après installation ; sans `-Demo`, il ouvre la fenêtre pour la connexion réelle.

## 5. Linux et macOS

Sous Linux, créer un environnement local et installer les dépendances, puis activer l'interface à 500 kbit/s :

```sh
python3 -m venv .venv
.venv/bin/python -m pip install -r ihm/requirements.txt
sudo modprobe peak_usb
sudo ip link set can0 up type can bitrate 500000
.venv/bin/python ihm/app.py --interface socketcan --channel can0
```

Vérifier le nom réel avec `ip -brief link`. Si l'interface est déjà active à un autre débit, la mettre hors service avant de modifier sa configuration. Installer les bibliothèques système Qt/OpenGL de la distribution si le chargement graphique échoue. Le script `lancer_ihm.sh` transmet les arguments à l'environnement `.venv` local.

Sous macOS, le transport optionnel est `--interface maccan --channel 0x51`. La bibliothèque est fournie sous `ihm/vendor/PCBUSB` ; son architecture, ses prérequis et sa compatibilité avec la machine doivent être vérifiés. Le transport matériel macOS n'a pas été validé sur un poste Mac dans cette session.

## 6. Protocole entre l'IHM et les cartes

CAN classique, IDs standard 11 bits, little-endian, 500 kbit/s. Le numéro du dossier d'une carte n'est pas son identifiant CAN. Le contrat complet est dans [Documentation/PROTOCOLE_CAN.md](Documentation/PROTOCOLE_CAN.md).

| ID | Sens | DLC | Fonction et cadence |
|---|---|---:|---|
| 0x001 | IHM → carte 1 | 8 | Mode moteur, seuil et consigne ; action utilisateur et renouvellement 1 s |
| 0x010 | Carte 1 → IHM | 8 | Vent, mode appliqué et consigne de rotation ; environ 1 Hz |
| 0x004 | IHM → carte 2 | 1 | Mode VL 0/1 ; action utilisateur ou alternance facultative |
| 0x003 | Carte 2 → IHM | 8 | Environnement, valeur VL, mode et validité ; 1 Hz et retour anticipé de changement |
| 0x002 | Carte 3 → IHM | 8 | ACC, GYR et ATT ; trois trames par cycle de 50 ms |

`motor_command` encode `<BBHHH` : mode, version 1, seuil en dixièmes de km/h, consigne brute et réservé zéro. `vl_command` encode un seul octet 0 luminosité ou 1 distance. Les mesures sont converties vers leurs unités d'affichage : température en °C, vent en km/h, gyro en rad/s et orientation en degrés.

Les retours périodiques confirment l'état applicatif. Il n'y a pas de numéro de requête ni d'ACK applicatif individuel. L'ACK CAN matériel ne certifie pas l'action mécanique du moteur. Les trames ne transportent pas de timestamp d'acquisition ; la fraîcheur affichée est fondée sur leur réception au PC.

## 7. Boucle Qt et présence des cartes

Un `QTimer` appelle `tick` toutes les 50 ms. Le transport est lu sans attente ; la fenêtre traite au maximum 200 retours par appel pour limiter le travail. Les valeurs et dates sont mémorisées, puis les widgets et la vue 3D sont actualisés.

Une carte apparaît présente lorsqu'une trame reconnue a été reçue depuis moins de trois secondes. Cela confirme sa communication, pas la validité de chacun de ses capteurs. Une carte peut être présente avec un capteur défaillant.

| Donnée | Durée de fraîcheur côté IHM |
|---|---:|
| ACC, GYR, orientation | 1 s |
| Environnement et moteur/vent | 3 s |
| Dernière luminosité et dernière distance | 12 s |

Les deux modes VL conservent leurs dernières acquisitions séparément. Leur délai de 12 s permet l'alternance facultative : une valeur peut être récente mais appartenir au mode précédent. Le texte « Mode carte » indique le mode actif confirmé. Avec l'alternance désactivée, l'autre mode finit par devenir ancien.

L'orientation invalide ou ancienne désactive l'actualisation des angles ; l'IHM n'affirme pas une nouvelle orientation à partir de zéros d'erreur. La compatibilité OpenGL 2.1 doit être disponible ; la réussite du protocole CAN ne garantit pas celle du pilote graphique.

## 8. Commandes moteur

Les boutons arrêt, marche et automatique sont actifs fonctionnellement après détection récente de la carte moteur. L'utilisateur règle un seuil 1 à 100 km/h et une consigne 0 à 200. Le choix est renouvelé chaque seconde pendant que la carte reste présente ; ce renouvellement permet au watchdog local de trois secondes de rester satisfait.

Si la carte devient absente, l'IHM cesse les émissions vers elle et revient à une intention d'arrêt. Au débranchement/à la fermeture, elle tente un dernier ordre d'arrêt si la carte était récente puis ferme le transport. Une fermeture ou un bus défaillant ne garantit pas la livraison de cette dernière trame ; l'arrêt local du firmware reste donc essentiel.

L'écran sépare intention du PC et retour reçu de la carte. Le retour moteur représente une consigne, sans retour mécanique. Le mode automatique est exécuté localement par la carte 1, pas par un calcul permanent du PC.

## 9. Synchronisation switch et sélecteur

Le changement du sélecteur utilisateur envoie 0x004 seulement si la carte 2 est récente. L'écran annonce une demande en attente. Quand 0x003 arrive, même avec des mesures invalides, le bit de mode met à jour le sélecteur et « Mode carte ». Les signaux Qt sont bloqués pendant cette mise à jour : un retour ne déclenche pas un nouvel ordre CAN.

L'IHM n'émet pas un renouvellement VL toutes les secondes. Cela évite d'effacer une action physique du switch. Le filtrage de rebonds de 30 ms est exécuté dans la carte ; celle-ci annonce le changement avec un espacement de retours d'au moins 100 ms. Le délai visible inclut acquisition, transactions I2C/CAN, ordonnanceur et rafraîchissement Qt.

La position du levier reste immobile quand le mode est commandé depuis le PC. Un mouvement ultérieur confirmé reprend la main. L'option **Alterner toutes les 5 s** est décochée par défaut ; si on l'active, l'IHM ordonne volontairement le prochain changement toutes les cinq secondes lorsque la carte est présente.

## 10. Capture et diagnostic

**Enregistrer les trames** crée un fichier JSONL ; le programme refuse d'écraser un fichier existant. Chaque ligne contient `time` (heure PC), `direction` (`rx`/`tx`), `id` (entier), `hex` (octets) et `demo` (booléen). Exemple d'une réception distante valide :

```json
{"time": 0.0, "direction": "rx", "id": 3, "hex": "37f503e100c80001", "demo": false}
```

Ici `time: 0.0` est seulement une illustration de format, pas un timestamp de capture réelle. Les notifications d'erreur CAN sont affichées comme erreurs, pas comme capteurs et ne sont pas des mesures JSONL normales du transport.

Pour diagnostiquer la réception sans commande applicative :

```powershell
.\.venv\Scripts\python.exe tools/diagnose_can.py --seconds 10 --output diagnostic.json
```

Le contrôleur reste en mode CAN normal et peut acquitter les trames : « sans commande » ne signifie pas un mode électrique listen-only. Le code de sortie 0 exige les trois cartes reçues sans notification d'erreur ; avec une seule carte, le code 2 est normal même si sa réception fonctionne. Lire `measurements`, `error_notifications` et `connection_error`.

Pour contrôler une capture :

```powershell
.\.venv\Scripts\python.exe tools/validate_capture.py capture.jsonl
```

Ce contrôle vérifie les flux et la validité selon ses critères ; il ne mesure ni la rotation réelle du moteur ni la précision des capteurs. Une capture de démonstration n'est pas une preuve matérielle.

## 11. Erreurs et reprise

Une notification `is_error_frame` produit un message distinct et une déconnexion ; son `arbitration_id` est un code d'erreur et ne doit pas être identifié comme la carte 2 ou un autre capteur. Les erreurs `heavy/warning` ou `bus-off` indiquent un défaut CAN, sans permettre à elles seules d'en identifier la cause.

Vérifier alimentation, transceivers, H/L, masse, terminaisons, débit effectif de tous les nœuds et bon firmware. Après correction, réouvrir la connexion. Le message `uptime library not available` du pilote concerne l'origine des timestamps et n'explique pas à lui seul une absence de capteurs.

## 12. Validation et limites

Les tests de Qt/protocole ont vérifié le suivi des modes, l'absence d'émission vers des cartes absentes, la conservation des messages d'erreur et les commandes simulées. La livraison conserve les tests ciblés de synchronisation et le résultat des contrôles de préparation. Les plateformes graphiques et les pilotes CAN d'une autre machine restent à vérifier ; la communication physique complète du montage n'est pas certifiée par ces tests.
