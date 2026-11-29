# Bracelet SOS — simulation Wokwi (C2)

Simulation du comportement du bracelet bio-alimenté, sans matériel, sur https://wokwi.com.

## Lancer la simulation (5 minutes)

1. Aller sur https://wokwi.com, se connecter, puis **New Project → ESP32** (ESP32 DevKit V1).
2. Remplacer le contenu des onglets par les fichiers de ce dossier :
   - `sketch.ino` → onglet *sketch.ino*
   - `diagram.json` → onglet *diagram.json* (le montage apparaît tout seul)
   - `libraries.txt` → onglet *Library Manager* (ou ajouter « Adafruit SSD1306 », « Adafruit GFX Library » et « PubSubClient »)
3. Cliquer sur ▶ (Start). L'écran OLED et le moniteur série s'allument.

## Démo en direct avec le simulateur réseau

Le bracelet se connecte au wifi virtuel de Wokwi (« Wokwi-GUEST ») et envoie son SOS au même relais MQTT que la page téléphone. Le simulateur en ligne (https://godsonvens02.github.io/Habitat-Project/live/) le reçoit et le fait passer de boîtier en boîtier.

1. Ouvrir le simulateur en ligne sur le PC et vérifier le badge vert « En direct ».
2. Lancer la simulation Wokwi. L'écran affiche « Wi-Fi... », puis `press = SOS [live]` quand le relais est connecté (moniteur série : `[live] relay ... connected`).
3. Mettre l'interrupteur « box in range » sur ON et faire un appui court sur le bouton SOS.
4. Sur le simulateur : un rond orange (le bracelet) apparaît près du boîtier B13 et le SOS traverse la carte jusqu'au poste. Le journal affiche « JURY · AIDE · Wokwi · bracelet ».
5. Sur Wokwi : **LED verte** dès qu'un boîtier a répété le message (étape 2), puis l'écran affiche **« At post »** avec le nombre de sauts (étape 3).

Réglages en haut de `sketch.ino` : `BRACELET_BOX` (le boîtier le plus proche, `B13` par défaut) et `ROOM` (doit rester identique à `live/link.js`).

Sans internet, ou si l'écran affiche `[offline]`, le bracelet repasse tout seul en démo hors ligne : le relais est simulé par l'interrupteur, comme avant.

À dire au jury : dans la vraie solution, le bracelet émet en LoRa vers un boîtier. Ici, le relais Internet joue le rôle de l'onde radio.

## Ce qu'on montre au jury

| Action dans Wokwi | Ce qui se passe | Ce que ça représente |
|---|---|---|
| Appui court sur le bouton rouge SOS | LED rouge, écran « SOS… », paquet LoRa affiché dans le moniteur série | Jeanne appelle à l'aide |
| Interrupteur « box in range » sur ON | Après ~1 s : LED verte, « Relayed, help is coming » | Un boîtier a répété le message (accusé implicite) |
| Interrupteur sur OFF puis SOS | LED rouge clignotante, « No relay » | Aucun boîtier à portée : réappuyer ou aller au boîtier (plan C) |
| Appui long (> 1,5 s) | Message « I'm safe » | « Je vais bien » |
| Potentiomètre tourné vers le bas | « Low energy », envoi refusé | Supercondensateur trop vide |
| Plusieurs SOS de suite | Le nombre « SOS in reserve » baisse | Chaque SOS coûte ~0,08 J |

## Câblage (si on refait le montage à la main)

| Composant | Broche ESP32 |
|---|---|
| Bouton SOS | D4 → bouton → GND |
| LED rouge | D25 → résistance 220 Ω → LED → GND |
| LED verte | D26 → résistance 220 Ω → LED → GND |
| Interrupteur « boîtier à portée » | D27 → interrupteur → GND |
| Potentiomètre « tension du supercondensateur » | 3V3 / GND, curseur sur D34 |
| Écran OLED SSD1306 | SDA D21, SCL D22, VCC 3V3, GND |

## Limites honnêtes

- Wokwi ne simule pas la radio LoRa : le paquet est affiché dans le moniteur série. En démo en direct, il passe par Internet (MQTT) ; hors ligne, le relais est simulé par l'interrupteur.
- La démo en direct ajoute 1 à 3 secondes de délai (Wokwi → Internet → relais → simulateur) : le bracelet attend donc 9 s au lieu des 2 s du vrai bracelet.
- Le vrai bracelet n'a pas d'écran et utilise un module LoRa très basse consommation ; l'ESP32 sert ici à faire tourner la même logique.
- Les valeurs d'énergie (1 F, 0,08 J par SOS, ~40 µW récupérés) sont des ordres de grandeur, à remplacer par vos mesures.
