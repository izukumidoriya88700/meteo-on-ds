# Meteo DS

Application météo pour Nintendo DS / DSi, écrite en C avec devkitARM + libnds (Calico).

Le fichier `MeteoDS.nds` compilé est à la racine de ce dépôt (branche `main`).

## Fonctionnalités

- **Météo actuelle** sur l'écran du haut : température, ressenti, humidité, vent, lever/coucher du soleil, icône météo et fond d'écran qui change selon la météo (jour/nuit, pluie, neige, orage, brouillard…)
- **Prévisions** sur l'écran du bas : 6 jours + températures des prochaines heures
- **Villes multiples** : bouton **+** en haut à droite pour ajouter une ville (recherche par nom via géocodage), `<` / `>` (ou L/R) pour changer de ville, menu villes pour en supprimer
- **Wi-Fi** :
  - au démarrage, l'application essaie les **connexions sauvegardées des slots 1 à 6** (paramètres Wi-Fi Nintendo enregistrés dans la console), avec affichage de la progression
  - si aucune ne fonctionne, elle **scanne les réseaux alentour** et affiche la puissance du signal (1 à 3 barres) et le type de sécurité (cadenas) ; touchez un réseau pour vous connecter (clé demandée si nécessaire)
  - le dernier réseau utilisé est mémorisé et re-testé automatiquement au démarrage suivant
- **Paramètres** : langue (English / Français / Deutsch / Italiano / Español), unité (°C/°F), serveur météo (Open-Meteo / wttr.in)

## Interface

- Écran haut : fond d'écran graphique par météo (soleil, lune et étoiles, nuages, pluie, neige, orage, brouillard), grande température avec ombre, icône météo détaillée, carte d'informations.
- Écran bas : interface graphique moderne (boutons arrondis avec ombres, cartes), clavier tactile complet (majuscules, symboles, effacement).

## Compatibilité Wi-Fi (important)

- Les slots 1-6 correspondent aux connexions enregistrées dans les réglages Wi-Fi de la console (Nintendo Wi-Fi Connection / réglages DSi).
- **Mode DS (ROM `.nds` standard, flashcart, TWiLight Menu++)** : seuls les réseaux **ouverts et WEP** sont supportés — c'est une limite matérielle du radio DS en mode compatibilité, pas un bug de l'application.
- **Mode DSi** : les réseaux **WPA/WPA2-PSK** fonctionnent également (les réseaux WPA affichent une étiquette « DSi » dans la liste quand le mode DSi n'est pas disponible).
- Astuce : pour tester rapidement, activez le partage de connexion de votre téléphone **sans mot de passe** (réseau ouvert).
- Les serveurs météo sont interrogés en **HTTP simple (port 80)** : aucun réseau ne doit bloquer le port 80.

## Compilation

```bash
export DEVKITPRO=/opt/devkitpro
export DEVKITARM=$DEVKITPRO/devkitARM
make
```

Produit `MeteoDS.nds` (nécessite devkitARM r53+ avec libnds/dswifi/libfat Calico).

## Fichiers

- `source/main.c` — vues, navigation, connexion au démarrage
- `source/ui.c` — rendu bitmap 8 bpp des deux écrans (fonds d'écran, icônes, boutons, clavier graphique)
- `source/wifi.c` — slots 1-6, scan, connexion manuelle (Open/WEP/WPA)
- `source/weather.c` — Open-Meteo + wttr.in, codes météo
- `source/http.c` — client HTTP minimal (sockets, timeout, chunked)
- `source/json.c` — mini-parseur JSON
- `source/config.c` — réglages et villes dans `/data/meteonds.cfg` (carte SD)
- `source/font_custom.h` — police (police libnds + glyphes accentués FR/DE/IT/ES et icônes météo)

## Licences

- Police basée sur la police par défaut de libnds (licence zlib, devkitPro), avec glyphes additionnels.
- Données météo : [Open-Meteo](https://open-meteo.com) (CC-BY 4.0) et [wttr.in](https://wttr.in).
