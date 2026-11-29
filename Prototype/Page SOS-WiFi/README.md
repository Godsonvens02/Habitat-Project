# Page SOS-WiFi et code du boîtier

## Les fichiers

| Fichier | À quoi il sert |
|---|---|
| `sos_page.html` | La page que voit le téléphone. S'ouvre aussi seule dans un navigateur : c'est la **maquette cliquable** (l'envoi est alors simulé). |
| `box_portal.ino` | Le programme de la **carte « portail »** du boîtier (ESP32) : point d'accès « SOS-WiFi », page qui s'ouvre toute seule, boutons du boîtier, capteur d'eau, envoi vers la carte Meshtastic. La page ci-dessus est déjà intégrée dedans. |
| `box_portal_template.ino` | Le même programme avec `__PAGE__` à la place de la page, pour la remplacer si vous modifiez `sos_page.html`. |
| `rescue_post.py` | Le **poste de secours** : un ordinateur relié en USB à une carte Meshtastic affiche chaque SOS et renvoie la confirmation au téléphone. |

## Comment les messages circulent

1. Le téléphone se connecte à « SOS-WiFi » ; la page s'ouvre (portail captif).
2. « J'ai besoin d'aide » → la carte portail écrit une ligne sur le fil série : `SOS|B6|HELP|12|n=3|elderly|2e étage`.
3. La carte Meshtastic (logiciel non modifié, module série en mode **TEXTMSG**) diffuse cette ligne comme message texte sur le réseau maillé.
4. Le poste de secours reçoit le message, l'affiche et répond `ACK|B6|12`.
5. La carte portail reçoit la confirmation ; la page affiche « Arrivé au poste de secours ».

## Réglage de la carte Meshtastic (une fois)

Avec l'application Meshtastic ou la ligne de commande :

```
meshtastic --set serial.enabled true --set serial.mode TEXTMSG --set serial.baud BAUD_9600 --set serial.rxd <broche> --set serial.txd <broche>
```

Brancher en croisé : TX de l'ESP32 (GPIO17) → RX de la carte Meshtastic, RX de l'ESP32 (GPIO16) ← TX de la carte Meshtastic, GND commun. Le mode TEXTMSG n'utilise que le canal principal.

## Tester sans matériel

- **La page** : ouvrir `sos_page.html` dans un navigateur ou sur un téléphone (maquette publiée en ligne aussi).
- **Le programme du boîtier dans Wokwi** : mettre `#define WOKWI_MODE true`, créer un projet ESP32, coller le code. Wokwi ne crée pas de point d'accès : en mode Wokwi, la carte rejoint le réseau virtuel « Wokwi-GUEST », et la page s'ouvre dans votre navigateur via la passerelle IoT de Wokwi. La carte Meshtastic n'existe pas dans Wokwi : les messages s'affichent dans le moniteur série.
- **Le poste de secours** : `pip install meshtastic`, puis `python rescue_post.py` avec une carte Meshtastic branchée.

## Limites honnêtes

- Le code a été vérifié en syntaxe, mais pas compilé ni testé sur une vraie carte (pas de matériel ici). Prévoir une séance de mise au point.
- Selon les téléphones, la page ne s'ouvre pas toujours toute seule : afficher l'adresse **http://192.168.4.1** sur le boîtier.
