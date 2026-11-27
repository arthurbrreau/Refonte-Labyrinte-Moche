# Knight Maze : La Descente — PADARMA Edition

Roguelike d'action en vue de dessus, écrit en **C17** avec **raylib**.
Descends dans un donjon généré aléatoirement, étage après étage, jusqu'au **Roi Squelette**.

## Le jeu

- **Donjons procéduraux** : chaque étage (100 × 72 tuiles) contient 13 à 21 salles reliées par des couloirs, avec boucles, salle secrète, boutique, salle au trésor, salle élite et escalier.
- **4 biomes** : Cryptes oubliées, Sables engloutis, Abysses inondés, Antre du Roi (lave).
- **4 difficultés** : Facile, Moyen, Difficile, Impossible (score multiplié selon la difficulté).
- **6 armes** : épée, dagues, lance, hache, marteau (zone + étourdissement), arc. Elles se débloquent par des exploits (étage atteint, ennemis vaincus...) ou en les trouvant dans le donjon. Progression sauvegardée dans `progress.txt`.
- **Combat** à la souris (ou à la manette), **dash** invincible, **bombes**, **potions**.
- **Parade** : frappe une flèche ou un orbe pour le renvoyer.
- **7 ennemis** : squelette, archer, chauve-souris, slime (se divise), brute (charge), nécromancien (invocations, orbes à tête chercheuse), et le **boss** en 2 phases.
- **Élites** à aura dorée : ils gardent la **clé** de l'escalier.
- **Salles verrouillées** : les grilles se ferment tant qu'il reste des ennemis. Certaines tendent des **embuscades** en plusieurs vagues.
- **Progression** : expérience, montées de niveau, **15 améliorations** au choix (Lame spectrale, Vampirisme, Plume de phénix...).
- **Boutique** (4 articles, relance du stock auprès du marchand) : potions, bombes, pierre d'aiguisage, bouclier, carte, armes, clé...
- **Coffres**, **reliques**, **autel de sacrifice**, murs fissurés à faire sauter, caisses et jarres destructibles.
- **Pièges** : pics rythmés, portails de téléportation, lave.
- **Lumière dynamique** : champ de vision, torches, brouillard de guerre, minimap et carte complète.
- **Effets** : particules, tremblement d'écran, gel à l'impact, sons synthétisés à la volée.
- **Records** sauvegardés dans `scores.txt`.
- Vaincre le Roi Squelette (étage 5) donne la victoire, puis un **mode infini** facultatif.

## Commandes

| Action | Clavier / souris | Manette |
| --- | --- | --- |
| Se déplacer | ZQSD / WASD / flèches | Stick gauche |
| Viser | Souris | Stick droit |
| Attaquer | Clic gauche / J | X / RT |
| Dash | Espace / Shift / Clic droit | A / LT |
| Bombe | F / B / Clic molette | Y |
| Potion | R / H | LB |
| Interagir (coffre, boutique, escalier) | E / Entrée | B |
| Carte | TAB | Select |
| Pause | Échap / P | Start |
| Plein écran / musique | F11 / F2 | |

## Compiler et lancer

```bash
make          # compile dans build/game
make run      # compile puis lance le jeu
make test     # vérifie la génération sur 4000 étages
make clean
```

Lance le jeu **depuis la racine du projet** : il charge `assets/` en chemin relatif.

### Outils de test

- `KM_AUTOTEST=1 ./build/game` : un bot joue un scénario et enregistre des captures `shot_*.png`.
- `KM_AUTOTEST=soak ./build/game` : enchaîne 30 étages pour détecter les plantages.
- `KM_AUTOTEST=balance ./build/game` : un bot sans invincibilité nettoie les étages 1 à 5 et affiche les dégâts subis.

## Architecture

| Fichier | Rôle |
| --- | --- |
| `include/game.h` | Types, constantes et prototypes partagés |
| `src/main.c` | Fenêtre, boucle principale, rendu 640×360 agrandi sans flou |
| `src/game.c` | Machine à états, étages, salles, progression, scores |
| `src/world.c` | Génération procédurale, collisions, vision, lumière, pathfinding |
| `src/player.c` | Chevalier : déplacement, épée, parade, dash, améliorations |
| `src/enemy.c` | IA des ennemis et du boss |
| `src/combat.c` | Projectiles, bombes, explosions, objets destructibles |
| `src/items.c` | Objets, coffres, boutique, autel |
| `src/fx.c` | Particules, textes flottants, tremblement |
| `src/ui.c` | HUD, minimap, menus et écrans |
| `src/assets.c` | Textures (chargées et générées), sons (chargés et synthétisés), musiques |
| `src/autotest.c` | Bot de test (actif seulement avec `KM_AUTOTEST`) |
| `tools/make_gfx.py` | Génère les textures pixel art de `assets/gfx/` (Python + Pillow) |
| `tests/gen_check.c` | Test de la génération procédurale |

---

# Environnement de développement – Projet Raylib (C)

Ce projet utilise **raylib** pour le rendu graphique et est développé en **C**, avec une compilation via **Makefile**.  
Ce document explique comment installer l’environnement de développement sur :

- **Windows**
- **macOS (Apple Silicon & Intel)**

---

## Prérequis communs

- Un éditeur de code (recommandé : **Visual Studio Code**)
- Un terminal (PowerShell / Terminal macOS)
- Le projet cloné sur votre machine

```bash
git clone <url-du-depot>
cd raylib-board-game
````

---

# ✅ Installation sous macOS

### 1. Installer les outils de compilation Apple

```bash
xcode-select --install
```

---

### 2. Installer Homebrew (si ce n’est pas déjà fait)

```bash
/bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"
```

Puis suivez les instructions affichées pour activer `brew` dans votre shell.

---

### 3. Installer raylib et pkg-config

```bash
brew install raylib pkg-config
```

---

### 4. Vérifier l’installation

```bash
pkg-config --libs raylib
```

Une ligne de librairies doit s’afficher (sinon, l’installation a échoué).

---

### 5. Compiler le projet

À la racine du projet :

```bash
make
```

---

### 6. Lancer le programme

```bash
make run        # ou ./build/game
```

---

# ✅ Installation sous Windows (via MSYS2 – méthode recommandée)

Cette méthode fournit un environnement Linux-like propre pour compiler en C sous Windows.

---

## 1. Installer MSYS2

Téléchargement :

> [https://www.msys2.org](https://www.msys2.org)

Installer avec les options par défaut.

---

## 2. Mettre à jour MSYS2

Ouvrir **MSYS2 MINGW64** et taper :

```bash
pacman -Syu
```

Fermer la fenêtre si demandé, puis rouvrir et relancer :

```bash
pacman -Syu
```

---

## 3. Installer le compilateur + raylib

Toujours dans **MINGW64** :

```bash
pacman -S mingw-w64-x86_64-gcc
pacman -S mingw-w64-x86_64-gdb
pacman -S mingw-w64-x86_64-raylib
pacman -S mingw-w64-x86_64-pkg-config
pacman -S make
```

---

## 4. Vérifier l’installation

```bash
pkg-config --libs raylib
gcc --version
gcdb --version
```

---

## 5. Compiler le projet

Dans le dossier du projet (depuis le terminal MSYS2) :

```bash
make
```

---

## 6. Lancer le programme

```bash
make run        # ou ./build/game.exe
```

---

# ✅ Utilisation avec VS Code

Recommandé pour tous :

Extensions à installer :

* **C/C++ (Microsoft)**

Fichiers déjà fournis dans le projet :

* `.vscode/tasks.json` → compilation
* `.vscode/launch.json` → exécution + debug

---

### Raccourcis utiles

| Action         | Raccourci          |
| -------------- | ------------------ |
| Compiler       | `Ctrl + Shift + B` |
| Lancer + Debug | `F5`               |

---

# ✅ Commandes utiles

| Action            | Commande     |
| ----------------- | ------------ |
| Compiler          | `make`       |
| Nettoyer          | `make clean` |
| Compiler + lancer | `make run`   |

---

# ✅ Problèmes courants

### ❌ Le programme ne se met pas à jour dans VS Code

Ou si vous observez une erreur récurrente et étrange...
C'est peut-être parceque le programme exécuté ne correspond plus au code source.

Donc dans le doute... Reboot !
Tapez la commande `make clean` et recompilez le tout.

---

### ❌ Correction de l’erreur IntelliSense sur `#include "raylib.h"`

Si l’éditeur VS Code affiche une erreur sur `#include "raylib.h"` alors que la compilation fonctionne, c’est normal :  
**IntelliSense ne connaît pas automatiquement les chemins d’inclusion fournis par `pkg-config`.**  
Il faut les ajouter manuellement.

---

#### ✅ macOS

1. Ouvrir la palette de commandes :

```
Cmd + Shift + P
```

2. Taper :

```
C/C++: Edit Configurations (JSON)
```

3. Dans le fichier `.vscode/c_cpp_properties.json`, ajouter (ou vérifier) :

```json
{
"configurations": [
 {
   "name": "macOS",
   "compilerPath": "/usr/bin/clang",
   "cStandard": "c17",
   "intelliSenseMode": "macos-clang-arm64",
   "includePath": [
     "${workspaceFolder}/include",
     "/opt/homebrew/include"
   ]
 }
],
"version": 4
}
````

4. Redémarrer VS Code.

✅ L’erreur sur `raylib.h` doit disparaître.

---

#### ✅ Windows (MSYS2 / MinGW64)

1. Ouvrir la palette de commandes :

```
Ctrl + Shift + P
```

2. Taper :

```
C/C++: Edit Configurations (JSON)
```

3. Dans `.vscode/c_cpp_properties.json` :

```json
{
  "configurations": [
    {
      "name": "Windows",
      "compilerPath": "C:/msys64/mingw64/bin/gcc.exe",
      "cStandard": "c17",
      "intelliSenseMode": "windows-gcc-x64",
      "includePath": [
        "${workspaceFolder}/include",
        "C:/msys64/mingw64/include"
      ]
    }
  ],
  "version": 4
}
```

4. Redémarrer VS Code.

✅ L’erreur disparaît et l’auto-complétion raylib fonctionne.

---

Bon développement ! 🎮

