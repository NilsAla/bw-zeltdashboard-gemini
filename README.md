<p align="center">
  <img src="assets/logo.png" alt="Blütenwerk Münster e.V." width="96" />
</p>

# Blütenwerk Growzelt-Touchpanel

Pfeilschnelle, cleane C++-Firmware (**PlatformIO · LVGL 8.3 · Arduino_GFX · MQTT · Web-Setup & OTA**) plus fertiges **Home Assistant Package** für den **Guition ESP32-S3-4848S040** (480×480 IPS, 16 MB QIO Flash, 8 MB OPI PSRAM).

---

## Features

- **Blütenwerk Münster e.V. Design** (`#033028`, `#063D33`, `#BBFF00`, `#AF81C2`, `#F8F7F4`, `#FB923C`) inkl. Logo im Splash-Screen, Header & Web-Portal.
- **Null Störlicht in der 6h-Dunkelphase:** Backlight-PWM (GPIO 38, 150 Hz) schaltet nach **20 s** komplett auf **0 %** ab und weckt bei Touch sanft auf **15 %** auf (erster Touch wird geschluckt – kein versehentliches Drücken im Dunkeln).
- **Max. 3 Reiter unten (`ZELT` · `KLIMA` · `DÜNGER`):**
  1. **`ZELT`:** Groß **TEMP · RLF · VPD**, darunter Zelt-Quadrat mit **6 großen Topf-Quadraten** (`P1–P3` Sorte A `#BBFF00`, `P4–P6` Sorte B `#AF81C2`), klar beschriftetem **`DRAIN EC`** (`mS` + `Δ EC`) & letzter Gießung inkl. Menge (z. B. `Heute · 500ml`, orangener Rahmen bei Salzstau `Δ EC ≥ +1,0` oder pH `< 5,5` / `> 6,5`). Tipp öffnet **Modal-Popup** mit Sorte, Topping-Status + **`GETOPPT`**-Button, **`WASSER`** (`+50/+100/+200/+250/+500 ml`, Reset `0`, **`OK`** inkl. 30-Min-Untersetzer-Timer) und **`DRAIN`** (EC & pH `±0.5 / ±0.1` + **`OK`**).
  2. **`KLIMA`:** Umschaltbares natives `lv_chart` Einzelwert-Liniendiagramm (**`TEMP` | `RLF` | `VPD`** – immer nur 1 Wert gleichzeitig), voll beschriftete **Y- & X-Achse**, **Soll-Korridor** (Grün) vs. **zu hoch / zu tief** (Blütenwerk-Lila `#AF81C2` inkl. gestrichelter Grenzlinien & Live-Status), **hell/dunkel-Hintergrundbänder** (18h Licht / 6h Dunkel), **`24h / 12h`**-Umschalter sowie groß **ABLUFT (%)** und **UMLUFT (%)**.
  3. **`DÜNGER` (nur Pulver – Athena Pro Core & Grow, kein Flüssigdünger, kein Cleanse):**
     - **`W1 / Spülen`** (`Mix A`: Core `0,238 g/L`, Grow `0,396 g/L` · Ziel-EC `1,1`)
     - **`Woche 2–3`** (`Mix B`: Core `0,396 g/L`, Grow `0,660 g/L` · Ziel-EC `1,5`)
     - **`Woche 4+`** (`Mix C`: Core `0,555 g/L`, Grow `0,925 g/L` · Ziel-EC `1,9`, Standard-Start)
     - Basis Leitungswasser EC `0,5` · Kokos/Perlite · **Ziel-pH immer `5,8`**
     - **`+1L / +2L / +5L`** + Reset `0`, **PRO CORE (g) · PRO GROW (g) · ZIEL-pH (5,8)**, **Kanister 72h-Countdown** (**`ANGESETZT`** / **`WEGGEKIPPT`**) sowie **pH-Stift (14d)** & **EC-Stift (30d)** Kalibrier-Countdowns.
- **Web-Setup, Browser-OTA & mDNS:** Fallback-AP **`grow-panel-gemini`** (`192.168.4.1`), NVS-Speicherung für WLAN & Mosquitto MQTT, Browser-OTA unter **`http://grow-panel-gemini.local/ota`**.

---

## 1. Firmware bauen & flashen

### Lokal mit PlatformIO
```bash
cd firmware
pio run
```
Erzeugt automatisch:
- `firmware/.pio/build/guition_esp32s3_4848s040/grow-panel-gemini-firmware.bin` → für **Browser-OTA** (`/ota`)
- `firmware/.pio/build/guition_esp32s3_4848s040/grow-panel-gemini-factory.bin` → **Merged Image** (Bootloader + Partitionen + `boot_app0` + App) für **USB-Erstflash**

### USB-Erstflash (`grow-panel-gemini-factory.bin`)
- **Web-Flasher (Chrome/Edge):** z. B. [Adafruit ESPTool](https://adafruit.github.io/Adafruit_WebSerial_ESPTool/) öffnen, Baud `460800`, Offset **`0x0`**, `grow-panel-gemini-factory.bin` flashen (Daten-USB-Kabel nutzen; bei CH340 bevorzugt USB-A auf USB-C, nicht 921600 Baud).
- **CLI (`esptool.py`):**
  ```bash
  esptool.py --chip esp32s3 --baud 460800 write_flash 0x0 grow-panel-gemini-factory.bin
  ```

### Ersteinrichtung & OTA
1. Nach dem Erstflash öffnet das Panel das WLAN **`grow-panel-gemini`** (offen, Captive Portal unter `http://192.168.4.1/`).
2. WLAN-Daten & Mosquitto MQTT-Broker eintragen → **Speichern & Neustarten**.
3. Danach ist das Panel im LAN unter **`http://grow-panel-gemini.local/`** und Browser-OTA unter **`http://grow-panel-gemini.local/ota`** erreichbar (IP & Setup-AP-Button auch jederzeit per Tipp auf das Blütenwerk-Logo oben links abrufbar). Während eines OTA-Updates schaltet das Backlight kurz auf 0 %, um RGB-DMA-Flackern beim Flash-Schreiben zu vermeiden.

---

## 2. Home Assistant Package einrichten

1. In der `configuration.yaml` Packages aktivieren (falls noch nicht geschehen):
   ```yaml
   homeassistant:
     packages: !include_dir_named packages
   ```
2. [`ha_package/growzelt.yaml`](ha_package/growzelt.yaml) nach `/config/packages/growzelt.yaml` kopieren.
3. Lokalen Kalender für das Grow-Tagebuch anlegen:
   - *Einstellungen → Geräte & Dienste → Integration hinzufügen → **Lokaler Kalender***
   - Name: **`Grow Tagebuch`** → erzeugt `calendar.grow_tagebuch`
4. Sicherstellen, dass **Mosquitto MQTT** in Home Assistant aktiv ist und Home Assistant neu starten.

### Eingebundene Mars Hydro Entitäten
- `sensor.mh_cb43_9c139e196a54_temperature`
- `sensor.mh_cb43_9c139e196a54_humidity`
- `sensor.mh_cb43_9c139e196a54_vpd`
- `binary_sensor.mh_cb43_9c139e196a54_day_sensor`
- `fan.mh_cb43_9c139e196a54_blower_inline_fan`
- `fan.mh_cb43_9c139e196a54_oscillating_fan`
- `light.mh_cb43_9c139e196a54_light`

### MQTT Topics
| Richtung | Topic | Inhalt |
|---|---|---|
| HA → Panel (retained) | `growzelt/state/climate` | Live Temp, RLF, VPD, Tag/Nacht, Abluft %, Umluft %, Woche |
| HA → Panel (retained) | `growzelt/state/history` | Stündlicher 24h-Ringpuffer (`t`, `h`, `v`, `d` Licht/Dunkel-Flag) |
| HA → Panel (retained) | `growzelt/state/pots` | Sortennamen & Daten der 6 Töpfe (`w_date`, `w_ml`, `ec`, `ph`, `top`) |
| HA → Panel (retained) | `growzelt/state/timers` | Aktiver Mix, Feed-EC, 30-Min-Untersetzer, 72h-Kanister, pH/EC-Stift |
| Panel → HA | `growzelt/cmd/water` | `{"pot":1,"ml":500}` → Kalender + 30-Min-Untersetzer-Timer |
| Panel → HA | `growzelt/cmd/drain` | `{"pot":1,"ec":1.9,"ph":5.8}` → Kalender + Salzstau/pH-Alarm |
| Panel → HA | `growzelt/cmd/top` | `{"pot":1}` → Topping-Datum + Kalender |
| Panel → HA | `growzelt/cmd/canister` | `{"action":"start","liters":10,"mix":"C"}` / `{"action":"empty"}` |
| Panel → HA | `growzelt/cmd/saucer` | `{"action":"ack"}` → Untersetzer-Timer quittieren |
| Panel → HA | `growzelt/cmd/calibrate` | `{"pen":"ph"}` / `{"pen":"ec"}` → 14d / 30d Reset + Kalender |
| Panel → HA | `growzelt/cmd/mix` | `{"mix":"A"|"B"|"C"}` → Dünger-Mix & Ziel-EC |
| Panel → HA | `growzelt/cmd/sync` | `{}` → Sofort-Sync aller Retained-States beim Verbinden |
