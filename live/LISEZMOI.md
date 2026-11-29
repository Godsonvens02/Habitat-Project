# Démo en direct : le téléphone du jury → le simulateur

Le jury scanne un QR code, appuie sur « J'ai besoin d'aide » sur son téléphone, et voit son message partir du boîtier choisi, sauter de boîtier en boîtier sur l'écran projeté, puis arriver au poste de secours. Son téléphone affiche ensuite « Arrivé en N sauts au poste de secours ».

## Les fichiers du dossier `live`

| Fichier | Rôle |
|---|---|
| `index.html` | Le simulateur, à projeter. Boutons **QR code jury** et **Téléphone sur le PC** en haut. |
| `sos.html` | La page du téléphone (ouverte par le QR code). |
| `link.js` | Le lien entre les deux, par un relais MQTT public gratuit (HiveMQ, et EMQX en secours). |
| `lib/` | Les bibliothèques MQTT et QR code, incluses pour ne dépendre d'aucun autre site. |

## Étape 1 : tester sur votre PC (5 min)

1. Ouvrir `live/index.html` (double-clic, avec Chrome ou Edge).
2. En haut, le badge doit passer au vert : **En direct · 2/2 relais** (il faut internet). S'il reste orange, le Wi-Fi bloque les relais : utilisez le mode « Téléphone sur le PC ».
3. Cliquer **Téléphone sur le PC** : un téléphone apparaît. Appuyer sur « J'ai besoin d'aide » → « Envoyer » et regarder le message traverser la carte. Ce mode marche même sans internet.

Le bouton **QR code jury** affiche un avertissement tant que le site n'est pas en ligne : c'est normal, passez à l'étape 2.

## Étape 2 : publier le dépôt sur GitHub (10 min, une seule fois)

Avec **GitHub Desktop** :

1. Ouvrir le dépôt « Habitat Project » (Fichier → Ajouter un dépôt local, si besoin).
2. En bas à gauche, écrire un résumé (par exemple « Prototype en direct ») puis **Commit to main**.
3. Cliquer **Publish repository**. Pour GitHub Pages gratuit, le dépôt doit être **public** : décocher « Keep this code private » (sauf si vous avez GitHub Pro via le Student Pack). Attention : tout ce qui est dans le dépôt devient visible.

## Étape 3 : activer GitHub Pages (5 min)

1. Sur github.com, ouvrir le dépôt → **Settings** → **Pages**.
2. Dans « Build and deployment » : Source = **Deploy from a branch**, Branch = **main**, dossier **/ (root)** → **Save**.
3. Attendre 1 à 2 minutes. L'adresse apparaît en haut de la page, du type :
   `https://VOTRE-PSEUDO.github.io/Habitat-Project/`
4. Le simulateur est alors à : `https://VOTRE-PSEUDO.github.io/Habitat-Project/live/`

## Étape 4 : répétition avec un vrai téléphone (10 min)

1. Sur le PC, ouvrir l'adresse en ligne du simulateur (pas le fichier local).
2. Cliquer **QR code jury**, choisir un boîtier (par exemple B13, dans la zone inondée).
3. Scanner avec un téléphone **en 4G** (pas le Wi-Fi de l'école), appuyer sur « J'ai besoin d'aide ».
4. Vérifier : le message part de B13 sur la carte, arrive au POSTE en rouge, et le téléphone affiche « Arrivé en … sauts ».
5. Refaire l'essai avec 2 ou 3 téléphones en même temps.

## Bonus : le bracelet Wokwi branché sur le simulateur

Le bracelet simulé sur Wokwi envoie lui aussi son SOS au simulateur, par le même relais. Mode d'emploi : `Prototype/Bracelet Wokwi (C2)/README.md`, section « Démo en direct ». En résumé : simulateur ouvert (badge vert), Wokwi lancé (`[live]` à l'écran), interrupteur sur ON, appui court. LED verte quand un boîtier a relayé, puis « At post » à l'arrivée.

## Le jour J

- Ouvrir le simulateur en ligne, vérifier le badge vert, cliquer **Réinitialiser**.
- Afficher le **QR code jury** en grand quand vous arrivez à la démo.
- Si le badge reste orange ou si un téléphone n'arrive pas à envoyer : **Téléphone sur le PC**, et un membre de l'équipe fait la démo à la place du jury.

## À savoir

- Les relais publics sont gratuits et sans garantie de service : toujours garder le mode « Téléphone sur le PC » en secours.
- Le nom de canal (`habitat-g4-vqnqpcs0aa` dans `link.js`) est aléatoire : personne d'autre ne l'utilise. Les messages ne contiennent aucune donnée personnelle réelle ; ne demandez pas au jury d'en écrire.
- Un même téléphone peut envoyer un message toutes les 30 secondes, comme le vrai boîtier.
