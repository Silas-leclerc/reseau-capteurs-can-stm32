# Livraison finale — réseau de capteurs CAN

Cette livraison regroupe trois projets STM32F103RB indépendants et une IHM Qt en Python. Chaque carte acquiert ses propres capteurs ou commande son actionneur ; le PC reçoit les mesures par un bus CAN commun à **500 kbit/s**.

## Organisation

```text
Version final projet/
├── Workspaces/
│   ├── Workspace_Carte1/     moteur Dynamixel et anémomètre
│   ├── Workspace_Carte2/     environnement, luminosité et distance
│   └── Workspace_Carte3/     MPU9250 et orientation Madgwick
├── ihm/                    application PC et bibliothèque MacCAN
├── tools/                  compilation, diagnostic et analyse de captures
├── tests/                  tests ciblés du switch et de sa synchronisation Qt
├── Documentation/          contrat CAN commun
├── Validation/             résultat des contrôles de livraison
├── README_IHM.md
├── lancer_ihm.ps1
└── lancer_ihm.sh
```

Chaque workspace contient un **README détaillé**, un projet `CarteN_rescapt`, un dossier `Firmware` avec les images ELF/BIN et un raccourci d'ouverture. Les sources, bibliothèques HAL/CMSIS, fichiers de démarrage et script de liaison sont conservés car ils sont nécessaires à la reconstruction. Les anciens projets, traces matérielles, environnements Python et caches Eclipse ne font pas partie de la livraison.

## Documents à lire

- [Carte 1 : matériel, algorithmes, source, CAN et flash](Workspaces/Workspace_Carte1/README.md).
- [Carte 2 : capteurs, switch synchronisé, source et CAN](Workspaces/Workspace_Carte2/README.md).
- [Carte 3 : MPU9250, fusion Madgwick, source et CAN](Workspaces/Workspace_Carte3/README.md).
- [IHM : installation, fonctionnement et architecture](README_IHM.md).
- [Protocole CAN : formats exacts des messages](Documentation/PROTOCOLE_CAN.md).
- [Vérifications et limites](Validation/README.md).

## Démarrage sous Windows

Ouvrir PowerShell dans ce dossier. Créer un environnement Python **sur la machine utilisée** ; ne pas copier celui d'un autre ordinateur.

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r .\ihm\requirements.txt
.\.venv\Scripts\python.exe .\ihm\app.py --demo
```

Sur l'ordinateur actuel, si `python` est introuvable, le Python du dossier parent est disponible pour créer l'environnement :

```powershell
..\.venv\Scripts\python.exe -m venv .venv
```

Pour le matériel, installer le pilote PEAK/PCAN-Basic, alimenter et raccorder les cartes, puis :

```powershell
.\.venv\Scripts\python.exe .\ihm\app.py --interface pcan --channel PCAN_USBBUS1
```

Cliquer sur **Connecter**. Il est possible de tester une seule carte : les deux autres apparaissent alors absentes. La simulation ne démontre pas le fonctionnement physique du montage.

## Démarrage sous Linux

```sh
python3 -m venv .venv
.venv/bin/python -m pip install -r ihm/requirements.txt
sudo modprobe peak_usb
sudo ip link set can0 up type can bitrate 500000
.venv/bin/python ihm/app.py --interface socketcan --channel can0
```

Adapter `can0` au nom réel de l'interface. Installer Python/venv et les bibliothèques Qt/OpenGL de la distribution si elles manquent. Voir le guide IHM pour le diagnostic.

## Ouvrir et compiler les workspaces

Sous Windows, double-cliquer sur `ouvrir_workspace.cmd` du workspace choisi. Au premier lancement, le script importe le projet dans un nouveau workspace Eclipse puis ouvre CubeIDE. Le chemin du logiciel correspond à l'installation locale STM32CubeIDE 2.0.0. Sur un autre poste, ouvrir CubeIDE manuellement avec ce dossier comme workspace, puis **File > Import > General > Existing Projects into Workspace**. Ne pas copier le projet une seconde fois : il se trouve déjà dans le dossier.

Pour reconstruire les trois images avec le script commun :

```powershell
.\.venv\Scripts\python.exe .\tools\build_all.py
# Une seule carte :
.\.venv\Scripts\python.exe .\tools\build_all.py --board Carte2
```

Le compilateur GNU ARM doit être installé via STM32CubeIDE ou présent dans PATH. Les résultats sont écrits dans `Workspaces/Workspace_CarteN/Firmware`. La compilation ne programme aucune carte. Les fichiers temporaires de compilation peuvent être retirés après réussite ; conserver `.elf` et `.bin`.

## Programmer les cartes

Brancher **une seule nouvelle Nucleo à la fois** sur son USB ST-Link. Dans STM32CubeProgrammer : ST-LINK/SWD, Connect, sélectionner le fichier du bon rôle, activer la vérification, programmer puis redémarrer.

| Carte physique | Image |
|---|---|
| Moteur/anémomètre | `Workspaces/Workspace_Carte1/Firmware/rescapt.elf` |
| Capteurs environnementaux/VL6180X | `Workspaces/Workspace_Carte2/Firmware/rescapt.elf` |
| Centrale inertielle MPU9250 | `Workspaces/Workspace_Carte3/Firmware/rescapt.elf` |

Étiqueter les cartes après programmation. Le numéro ST-Link identifie la Nucleo, pas automatiquement son rôle. Utiliser les trois firmwares de cette livraison ensemble : l'ancien protocole par requêtes et réponses 0x55/0x56/0x57 n'est pas compatible.

## Bus physique

Chaque carte doit avoir un transceiver CAN. Relier CAN-H, CAN-L et la masse entre les supports et la PCAN ; PA12/PA11 sont les signaux logiques TX/RX du STM32, pas directement H/L. Prévoir deux résistances de 120 Ω, aux extrémités du bus, et non une par carte. Hors tension, environ 60 Ω doivent être mesurés entre H et L. Sur une PCAN-USB DB9 conforme à son brochage CAN : 7 = H, 2 = L, 3 = masse. Vérifier le brochage des supports du laboratoire avant de considérer tout connecteur DB9 comme un port CAN.

L'USB ST-Link alimente/programme une Nucleo ; il ne transmet pas les messages CAN de l'application. Le moteur peut nécessiter une alimentation distincte adaptée à son matériel. Le bus CAN n'alimente pas les autres cartes. Pour un essai individuel, conserver la PCAN et la carte alimentée, avec les deux terminaisons, et déconnecter les nœuds non alimentés du bus.

## État de validation

Le code et les documents décrivent les fonctionnalités implémentées. La compilation ARM et les tests logiciels sont contrôlés dans cette livraison ; les tests physiques complets, la calibration du vent, la précision des capteurs et le retour mécanique du moteur ne sont pas certifiés. La nouvelle synchronisation du switch a été programmée sur une carte 2 pendant la session, mais le test physique de bout en bout reste à réaliser.
