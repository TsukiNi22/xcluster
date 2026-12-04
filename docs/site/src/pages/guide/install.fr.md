+++
title = "Installation"
summary = "Dépendances, paquets (dnf, apt, pacman), compilation depuis les sources, application Android et premières vérifications."
section = "guide"
order = 10
keywords = "rpm deb arch pacman dnf apt fedora debian ubuntu setup.sh cmake compilation apk android complétion nom"
+++

xcluster est un programme C++20 (`xcluster`) avec un petit wrapper pour les commandes lourdes (`xcluster-run`). Claude Code est l'agent par défaut : installez `claude` et connectez-vous d'abord, xcluster le pilote.

## Prérequis {#requirements}

| Quoi | Version | Fedora (`dnf`) | Debian / Ubuntu (`apt`) | Arch (`pacman`) |
|---|---|---|---|---|
| clang++, CMake | C++20, 3.20 ou plus | `clang cmake` | `clang cmake` | `clang cmake` |
| [libutils](https://github.com/TsukiNi22/libutils) | 5.0.0 ou plus | `libutils` | `libutils` | `libutils` |
| nlohmann/json | 3.10 ou plus | `json-devel` | `nlohmann-json3-dev` | `nlohmann-json` |
| toml++ | 3.0 ou plus | `tomlplusplus-devel` | `libtomlplusplus-dev` | `tomlplusplus` |
| OpenSSL (optionnel : https de l'accès web, micro de la page web) | toutes | `openssl-devel` | `libssl-dev` | `openssl` |
| Qt6 Widgets (optionnel : la fenêtre) | 6.2 ou plus | `qt6-qtbase-devel` | `qt6-base-dev` | `qt6-base` |
| chafa, ImageMagick (optionnel : images dans le terminal) | toutes | `chafa ImageMagick` | `chafa imagemagick` | `chafa imagemagick` |
| un agent | | `claude` (défaut), `ollama`, `qwen`, `opencode`, `codex` | | |

Les paquets n'ont besoin d'aucun outil de compilation : seulement des bibliothèques. FTXUI (l'interface terminal) est téléchargé par CMake dans une version fixe lors d'une compilation depuis les sources : la première configuration demande un accès réseau. Sans Qt6 la fenêtre n'est pas compilée (`--gui` le dit) et l'interface terminal reste.

## Paquets {#distros}

Les paquets sont publiés dans un dépôt signé (RPM, DEB et Arch) : `xcluster` (la version optimisée), `xcluster-db` (debug) et `xcluster-as` (AddressSanitizer), chacun avec un canal `-pre` pour les pré-versions. `setup.sh` enregistre le dépôt et sa clé dans votre gestionnaire de paquets :

```bash
curl -fsSL https://raw.githubusercontent.com/TsukiNi22/xcluster/main/setup.sh | bash -s -- --install
```

Sans `--install` il enregistre seulement le dépôt ; installez ensuite avec votre gestionnaire de paquets :

```bash
sudo dnf install xcluster      # Fedora
sudo apt install xcluster      # Debian / Ubuntu
sudo pacman -S xcluster        # Arch
```

Le binaire va dans `/usr/bin`, avec la complétion bash, zsh et fish ; les mises à jour arrivent avec celles du système. `--pre` choisit le canal des pré-versions (`xcluster-pre`).

## Depuis les sources {#source}

```bash
git clone https://github.com/TsukiNi22/xcluster.git
cd xcluster
cmake -S . -B build -DCMAKE_BUILD_TYPE=Optimized
cmake --build build --parallel 4          # ./xcluster à la racine
cmake --install build --prefix ~/.local   # ~/.local/bin/xcluster + les complétions
```

Les modes de compilation sont `Debug`, `Asan` et `Optimized` (défaut). Options : `-DXCLUSTER_GUI=OFF` saute la fenêtre Qt6, `-DBUILD_TESTS=ON` compile les tests unitaires (`./unit_tests`). Une compilation prend jusqu'à ~0,8 Go : le build se limite lui-même (`BUILD_MEMORY_MB`, 4 Go par défaut), gardez un `--parallel` limité sur un petit ordinateur.

## L'application Android {#apk}

L'application est une coque autour de la page web de votre propre ordinateur. `xcluster app build` la compile avec le SDK Android et un JDK (sans Gradle) et la signe avec une clé créée une fois dans `~/.config/xcluster/android/release.jks` : les mises à jour exigent la même clé, gardez-en une copie. `xcluster app` dit quelle version est compilée, et ce qui manque encore pour la compiler.

**Elle est compilée avec le binaire** : `cmake --install` (et `setup.sh`) la compile à la fin quand le SDK et un JDK sont là (`-DXCLUSTER_APP=OFF` : non), et un cœur d'une nouvelle version la compile en arrière-plan à son démarrage (`[web] app = false` : non). Une clé créée par claude-cluster 1.x est gardée.

```bash
xcluster app           # l'APK compilé (sa version), ses sources, ce qui manque
xcluster app build     # compilé maintenant -> ~/.local/share/xcluster/app/xcluster.apk
xcluster app install   # installé sur le téléphone branché en USB (adb, débogage USB activé)
```

Dès que l'accès web est ouvert, la page propose l'APK sur `/app.apk` : *Install the app* dans un navigateur Android, *Download the APK* ailleurs (*This device* dans les réglages). Voir [Notifications et application téléphone](page:notifications-apk) pour ce qu'elle fait et [Téléchargements](page:downloads) pour les fichiers.

## Vérifier que ça marche {#check}

```bash
xcluster --version
xcluster            # interface terminal dans un terminal, sinon la fenêtre
xcluster serve      # sans interface : piloté par les commandes et le serveur MCP
xcluster name xc    # optionnel : un autre nom sur cet ordinateur, et la commande xc
```

Ensuite : [votre première session](page:first-session). En cas de problème, voir [Dépannage](page:troubleshooting).
