# Contrat applicatif CAN v1

CAN classique, trames standard 11 bits, 500 kbit/s, données little-endian. Le numéro de carte ne correspond pas au nom physique du dossier : chaque émetteur possède un identifiant unique. Les IDs 0x001 et 0x004 sont les commandes du PC, les trois autres les mesures des cartes.

| ID | Émetteur → destinataire | DLC | Période |
|---|---|---:|---|
| 0x001 | PC → Carte1 moteur | 8 | 1 s et action utilisateur |
| 0x002 | Carte3 IMU → PC | 8 | 50 ms, trois types par cycle |
| 0x003 | Carte2 capteurs → PC | 8 | 1 s ; changement de mode annoncé dès que possible, espacement ≥100 ms |
| 0x004 | PC → Carte2 mode VL | 1 | action utilisateur ; toutes les 5 s seulement si alternance activée |
| 0x010 | Carte1 vent/moteur → PC | 8 | 1 s |

## Commande moteur 0x001

Octet 0 : mode 0 arrêt, 1 marche, 2 automatique. Octet 1 : version = 1. Octets 2–3 : seuil vent uint16 en 0,1 km/h (10..1000). Octets 4–5 : consigne vitesse Dynamixel uint16 (0..200). Octets 6–7 : réservés, zéro. Commandes hors format ignorées. Au-delà de 3 s sans commande valide, arrêt local. Exemple automatique à 12,5 km/h et vitesse 140 : `001#02017D008C000000`.

## Retour vent/moteur 0x010

Octet 0 : séquence modulo 256. Octet 1 : mode effectivement sélectionné. Octets 2–3 : vent uint16 en 0,1 km/h. Octet 4 : consigne de rotation 0 arrêt / 1 tourne. Octet 5 : version = 1. Octets 6–7 : seuil effectif en 0,1 km/h. Ce retour confirme le traitement de la commande et ne mesure pas la rotation mécanique du moteur.

## IMU 0x002

Octet 0 : séquence commune au cycle, modulo 256. Octet 1 : type dans bits 7..4 et statut dans bits 3..0. Octets 2–3, 4–5, 6–7 : trois int16 signés.

| Type | Composantes | Facteur physique |
|---|---|---|
| 1 | accélération X/Y/Z | 0,001 g |
| 2 | vitesse angulaire X/Y/Z | 0,1 °/s ; convertie en rad/s par l'IHM |
| 3 | roulis/tangage/lacet | 0,01 ° |

Statut 0 valide, 1 I2C, 2 occupé, 3 timeout, 4 identifiant capteur, 5 non initialisé, 6 argument, 7 non prêt/intervalle de fusion invalide, 8 débordement, 9 configuration, 10 encodage. Si statut non nul, les six octets des valeurs sont zéro mais **ne sont pas des mesures valides**.

Madgwick intègre les vitesses en rad/s, avec le dt réellement mesuré ; acquisition visée 10 ms, transmission visée 50 ms. Un dt >100 ms invalide l'orientation de ce cycle et réinitialise la fusion avant reprise. La normalisation du quaternion est interne ; les Euler sont seulement le format de visualisation. Les acquisitions accel/gyro sont successives, sans prétendre à une simultanéité matérielle exacte.

## Environnement/VL 0x003

Octet 0 : humidité uint8 en %. Octets 1–2 : pression uint16 en hPa. Octets 3–4 : température HTS221 int16 en 0,1 °C. Octets 5–6 : valeur VL uint16 (lux ou mm). Octet 7 : bit 0 mode (0 lumière / 1 distance), bit 1 environnement invalide, bit 2 VL invalide, autres bits zéro.

Environnement invalide : humidité 255, pression 65535, température -32768. VL invalide : valeur 65535. Les drapeaux ont priorité sur les valeurs. Les valeurs environnementales sont acquises ensemble lorsque leurs données sont prêtes ; elles expirent côté firmware après 2,5 s sans acquisition réussie. Le VL publie uniquement une mesure du mode actif récemment réussie.

## Commande mode VL 0x004

Un octet : 0 luminosité, 1 distance. Les trames RTR, étendues, de longueur incorrecte ou avec une autre valeur sont ignorées. L'octet 7 de la télémétrie confirme le mode réel.

Cette commande n'est pas renouvelée chaque seconde. Elle est envoyée à l'action utilisateur, ou toutes les cinq secondes si l'alternance IHM est explicitement activée. La carte valide un changement physique du switch après 30 ms de stabilité. Une position immobile ne remplace pas un ordre distant ; un nouveau mouvement confirmé reprend la main. Un changement de mode déclenche un retour anticipé, avec un espacement minimal de 100 ms entre émissions ; la publication normale reste à une seconde.

Le retour de mode met à jour le sélecteur de l'IHM sans déclencher une émission en écho. Le mode est exploitable même si les bits d'invalidité de mesures sont actifs. Le levier physique n'est pas actionné à distance.

## Validation de livraison

Les trames périodiques constituent les retours d'état applicatifs. Aucun ACK applicatif individuel ni timestamp d'acquisition n'est inclus. Une carte absente, une donnée invalide et une donnée ancienne restent distinctes dans l'IHM. Les anciennes traces aux IDs 0x301/302/303 sont historiques et incompatibles avec cette version.
