# Vérifications de livraison et limites

La préparation du dossier final porte sur la cohérence des fichiers, la reconstruction ARM et les tests ciblés du switch. Les résultats exécutés depuis cette livraison sont consignés dans `controle_livraison.json`. Le fichier `SHA256SUMS.json` à la racine identifie les fichiers livrés ; les dossiers temporaires générés après ouverture ou compilation ne sont pas inclus.

## Vérifications logicielles

- Reconstruction de chaque projet avec GNU ARM et les sources de son workspace final.
- Concordance des sources entre le dossier final et la version intégrée utilisée pour cette livraison.
- Vérification des chemins et noms des projets CubeIDE, des liens Markdown et de la syntaxe Python.
- Test C du contrôle VL : commandes distantes, retour du switch, filtre de rebonds et débordement du compteur de temps.
- Test Qt de synchronisation : mode reçu valide même si les capteurs sont invalides, aucun écho de commande, aucune réémission VL périodique.

Le test Qt ciblé est exécutable depuis la racine avec `python tests/test_vl_sync.py` après installation des dépendances. Le test C nécessite un compilateur natif et s'exécute en compilant `tests/test_vl_mode.c` avec `Workspaces/Workspace_Carte2/Carte2_rescapt/src/vl_mode_control.c` et l'en-tête du même projet. Il ne nécessite pas une Nucleo.

Les tests plus larges de Madgwick, moteur, environnement, codec, fautes I2C et Qt/OpenGL ont été exécutés dans le projet de travail durant l'intégration. Ce dossier conserve uniquement les tests ciblés additionnels, sans prétendre inclure toute la suite historique.

## Vérification de programmation passée

Le nouveau firmware carte 2 a été programmé avec vérification et reset sur la Nucleo identifiée par ST-Link `066CFF363732594D43180841`. Il contenait la synchronisation du switch. Cette opération est distincte d'une validation des mesures sur bus réel et n'impose pas ce numéro de série aux nouvelles cartes.

## Ce qui reste à vérifier physiquement

- Présence et raccordement de chaque capteur ; la carte bleue VL6180X seule n'inclut pas LPS22HB et HTS221.
- Continuité H/L, masse, transceivers et deux terminaisons ; l'état des câbles ne peut pas être validé par lecture USB.
- Réception sans erreurs des trois cartes, cadences observées et changements de mode dans les deux directions.
- Rotation réelle du moteur, alimentation adaptée et arrêt après perte du renouvellement.
- Calibration de la relation impulsions/vent et précision des capteurs.
- Biais et repère du MPU9250 ; dérive du lacet attendue sans magnétomètre.

Les essais CAN antérieurs ont rencontré des notifications d'erreur et une absence de mesures. Ils ne constituent pas une preuve de bon fonctionnement du montage. Le dossier final ne contient donc aucune capture présentée comme une validation physique réussie.
