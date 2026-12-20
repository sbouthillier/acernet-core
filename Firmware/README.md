# acer-core — Firmware (Zephyr)

Firmware Zephyr pour le board **acer-core** (ESP32-S3-WROOM-1-N4 + module LoRa Wio-SX1262).

## Environnement

Développement dans VSCode + Dev Container, image
`ghcr.io/sbouthillier/embedded-zephyr:v1.0.0` (Zephyr **v4.3.0**, SDK 0.17.4).
La configuration est dans `Firmware/.devcontainer/` et `Firmware/.vscode/`.

1. Ouvrir le dossier `Firmware/` dans VSCode, puis *Dev Containers: Reopen in Container*.
2. Tout le dépôt est monté dans `/home/developer/zephyr-workspace/acernet-core` (pour que git
   fonctionne), c'est-à-dire dans le workspace west de l'image : `west` y trouve Zephyr directement.
3. À la création du conteneur, le workspace west de l'image est redirigé vers
   `Firmware/west.yml` et `west update` récupère les modules propres au projet
   (`loramac-node`). **La révision de Zephyr dans `west.yml` doit rester celle de l'image.**
4. Compiler : menu *Terminal > Run Build Task…* ou `Cmd+Shift+P` → *Tasks: Run Build Task* (tâche *Zephyr: Build*), ou dans le terminal du conteneur :

   ```sh
   west build -d build -b acer_core/esp32s3/procpu app
   ```

### Flash (depuis macOS)

Docker Desktop ne donne pas accès à l'USB au conteneur : le flash se fait depuis l'hôte.

```sh
pip install esptool                 # une seule fois
Firmware/scripts/flash-host.sh      # détecte /dev/cu.usbmodem*, ou passer le port en argument
python3 -m serial.tools.miniterm /dev/cu.usbmodemXXXX 115200   # console
```

## Arborescence

```
Firmware/
├── west.yml                  # Manifeste west : Zephyr v4.3.0 + modules du projet
├── .devcontainer/            # Dev Container (image embedded-zephyr)
├── .vscode/                  # Tâches build/menuconfig, IntelliSense
├── zephyr/module.yml         # Module Zephyr : expose le board et les bindings (board_root, dts_root)
├── app/                      # Application principale
│   ├── CMakeLists.txt
│   ├── prj.conf
│   ├── boards/               # Overlays / .conf spécifiques à un board
│   └── src/main.c
├── boards/acernet/acer_core/ # Définition du board (HWMv2) : DTS, pinctrl, Kconfig
├── dts/bindings/             # Bindings devicetree custom
├── drivers/                  # Drivers hors-arbre (si nécessaire)
├── lib/                      # Bibliothèques internes réutilisables
├── include/                  # En-têtes partagés
├── scripts/flash-host.sh     # Flash depuis macOS avec esptool
└── doc/                      # Documentation firmware
```

## Brochage (schéma rev 1.1)

| Fonction                         | GPIO ESP32-S3 |
|----------------------------------|---------------|
| LoRa SCK / MOSI / MISO           | IO12 / IO13 / IO14 (SPI2) |
| LoRa NSS                         | IO9  |
| LoRa RESET (actif bas)           | IO10 |
| LoRa BUSY                        | IO11 |
| LoRa DIO1 (IRQ)                  | IO47 |
| LoRa RF_SW1 (switch RF, RX)      | IO21 |
| LED verte D1 (active haute)      | IO48 (`led0`) |
| Bouton USER (actif bas)          | IO0 (`sw0`) |
| UART0 TX / RX                    | IO43 / IO44 |
| USB Serial/JTAG (console)        | IO19 / IO20 |

Alias devicetree disponibles : `led0`, `sw0`, `lora0`.
