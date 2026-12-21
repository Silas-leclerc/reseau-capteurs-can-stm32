# Réseau de capteurs sur bus CAN · STM32

> Trois cartes Nucleo STM32F103 partagent un même bus CAN à 500 kbit/s. Chacune gère ses capteurs ou son actionneur, et un PC supervise l'ensemble grâce à une interface Qt.

![Banc du réseau de capteurs avec l'interface de supervision](docs/img/banc_ihm.png)

*Le banc : les trois cartes sur leurs supports, l'anémomètre, l'adaptateur PCAN-USB et l'IHM qui affiche les mesures en temps réel.*

**Projet d'équipe · ENIB, 4e année · automne 2026**
`C` `STM32CubeIDE` `HAL STM32F1` `CAN 2.0A` `I²C` `Python` `PySide6 / Qt` `OpenGL` `python-can` `PCAN-USB`

---

## Le problème

Plusieurs microcontrôleurs, chacun relié à des capteurs différents, doivent échanger leurs mesures sur **un seul bus**, de façon fiable, et un PC doit pouvoir les lire et envoyer des commandes. Toute la difficulté se trouve aux interfaces : qui émet quoi, à quel rythme, sous quel identifiant, dans quel format, et comment signaler une donnée invalide.

## Architecture

```mermaid
flowchart LR
    PC["PC · IHM Qt<br/>Python, python-can"] <-->|USB| PCAN[PCAN-USB]
    PCAN <-->|"CAN-H / CAN-L · 500 kbit/s"| BUS(("Bus CAN"))
    BUS <--> C1["Carte 1<br/>anémomètre + moteur Dynamixel"]
    BUS <--> C2["Carte 2<br/>pression · humidité · température<br/>luminosité / distance"]
    BUS <--> C3["Carte 3<br/>centrale inertielle MPU9250"]
```

| Carte | Capteurs / actionneur | Trame émise |
|---|---|---|
| Carte 1 | Anémomètre à impulsions (TIM1), moteur Dynamixel (UART) | `0x010` toutes les 1 s |
| **Carte 2** | **LPS22HB (pression), HTS221 (humidité, température), VL6180X (luminosité ou distance)** | `0x003` toutes les 1 s |
| Carte 3 | MPU9250 (accéléromètre, gyroscope) et filtre de Madgwick | `0x002` toutes les 50 ms |
| PC | Commande du moteur et choix du mode du VL6180X | `0x001`, `0x004` |

Le format exact de chaque octet est décrit dans le [contrat CAN commun](Documentation/PROTOCOLE_CAN.md).

## Ce que j'ai réalisé

Nous avons travaillé ensemble sur tout le système. J'ai pris en charge la **carte 2 (capteurs d'environnement)** et la **communication sur le bus CAN**, et j'ai participé au développement des cartes 1 et 3 avec mes coéquipiers.

- **Carte 2** : développement et adaptation des drivers I²C du LPS22HB (pression), du HTS221 (humidité, température, lecture de ses coefficients de calibration) et du VL6180X (luminosité ou distance).
- **Communication CAN** : configuration du contrôleur CAN des STM32 à 500 kbit/s, filtres de réception, envoi et réception des trames entre les trois cartes et le PC, gestion des données absentes ou invalides avec des drapeaux dans les trames.
- **Contrat d'interface commun** : identifiants CAN, format de chaque octet, unités et cadences, pour que toutes les cartes et l'IHM se comprennent.
- **Cartes 1 et 3** : aide à l'intégration de l'anémomètre et du moteur Dynamixel, puis de la centrale inertielle MPU9250, et tests de l'ensemble sur le banc avec l'adaptateur PCAN-USB.

## Ce que j'en retiens

- Sur un bus partagé, le **contrat d'interface** compte autant que le code : sans identifiants, unités et cas d'erreur définis à l'avance, les cartes ne se comprennent pas.
- Une donnée **absente**, **invalide** ou **ancienne** doit rester distincte jusqu'à l'écran.
- Le câblage aussi se vérifie : il faut deux résistances de 120 Ω aux extrémités du bus, soit environ 60 Ω mesurés entre CAN-H et CAN-L hors tension.

## Contenu du dépôt

```text
├── Workspaces/
│   ├── Workspace_Carte1/   moteur Dynamixel et anémomètre (projet CubeIDE + firmware .bin)
│   ├── Workspace_Carte2/   environnement et VL6180X
│   └── Workspace_Carte3/   MPU9250 et Madgwick
├── ihm/                    application PC (Qt, OpenGL, python-can)
├── tools/                  compilation des 3 cartes, diagnostic du bus, analyse de captures
├── tests/                  tests ciblés (C et Qt) de la synchronisation du mode
├── Documentation/          contrat CAN commun
├── Validation/             contrôles de livraison et limites connues
├── LIVRAISON.md            guide complet : compilation, programmation, câblage
└── README_IHM.md           guide de l'interface
```

Pour garder le dépôt lisible, les bibliothèques ST (`HAL_Driver` et `CMSIS` de STM32CubeF1) ne sont pas incluses : copie-les depuis le paquet STM32CubeF1 dans chaque dossier `CarteN_rescapt` avant de compiler.

Chaque carte possède un README détaillé : [Carte 1](Workspaces/Workspace_Carte1/README.md) · [Carte 2](Workspaces/Workspace_Carte2/README.md) · [Carte 3](Workspaces/Workspace_Carte3/README.md).

## Lancer l'IHM en démonstration (sans matériel)

```sh
python -m venv .venv
# Windows : .venv\Scripts\activate    Linux / macOS : source .venv/bin/activate
pip install -r ihm/requirements.txt
python ihm/app.py --demo
```

Avec le matériel : `python ihm/app.py --interface pcan --channel PCAN_USBBUS1` sous Windows, ou `--interface socketcan --channel can0` sous Linux. Les étapes de compilation et de programmation des cartes sont dans [LIVRAISON.md](LIVRAISON.md).

## État de validation

Les trois firmwares compilent et les tests logiciels ciblés passent (voir [Validation](Validation/README.md)). La validation physique complète de bout en bout, la calibration de l'anémomètre et la précision des capteurs restent à confirmer sur banc : elles ne sont pas présentées ici comme acquises.

---

Projet encadré à l'ENIB (École Nationale d'Ingénieurs de Brest). La bibliothèque macOS `ihm/vendor/PCBUSB` appartient à UV Software et est redistribuée avec sa licence.
