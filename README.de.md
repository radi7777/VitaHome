# VitaHome

[English](README.md) · **Deutsch**

Home-Assistant-Dashboards für die PS Vita: Lampen, Rollos, Steckdosen, Heizung
und Messwerte, bedienbar per Touch oder Tasten.

![Wohnzimmer](docs/wohnzimmer.png)

| | |
|---|---|
| ![Schlafzimmer](docs/schlafzimmer.png) | ![Solar](docs/solar.png) |

*Bilder aus der Testumgebung mit erfundenen Geräten und Werten.*

## Funktionen
- Ein Dashboard pro Raum, Wechsel durch Wischen oder mit L/R
- Liest Geräte und Räume aus Home Assistant und legt daraus Dashboards an
- Dashboards und Kacheln direkt auf der Vita bearbeiten
- Zugangsdaten per Bildschirmtastatur oder am Handy/PC im Browser eingeben
- Gauges mit Farbbereichen für Messwerte, z. B. Solar und Verbrauch
- Reihenfolge der Dashboards per Ziehen ändern, Löschen durch langes Drücken
- Schickt die Vita im Akkubetrieb nach einstellbarer Zeit ohne Bedienung in den
  Standby (Vorgabe 5 Minuten, abschaltbar); am Strom bleibt sie wach
- Deutsch und Englisch, Gerätenamen kommen aus Home Assistant
- Nachfrage vor dem Schalten, pro Kachel einstellbar

## Voraussetzungen
- PS Vita mit HENkaku/Ensō und VitaShell (getestet mit Firmware 3.65)
- Home Assistant, im WLAN über seine IP-Adresse erreichbar (Namen wie
  `homeassistant.local` findet die Vita nicht), und ein langlebiges Zugriffstoken
  (Home Assistant → Profil → Sicherheit)

## Installieren
`VitaHome.vpk` aus dem [neuesten Release](https://github.com/radi7777/VitaHome/releases/latest)
laden, auf die Vita kopieren und in VitaShell installieren. Beim ersten
Start führt die App durch die Einrichtung, später geht alles über das Zahnrad.
Gespeichert wird in `ux0:data/VitaHome/` (`config.txt`, `dashboards.txt`).

## Stand
Frühe Version, getestet auf einer PS Vita mit einem echten Home Assistant.
Home Assistant über `https://` geht noch nicht, bitte die lokale `http`-Adresse nehmen.

**Sicherheit:** Das Token liegt unverschlüsselt auf der Speicherkarte, und die
Eingabe per Browser läuft über einfaches HTTP. Beides nur im eigenen WLAN nutzen.

## Bauen
Braucht [VitaSDK](https://vitasdk.org) und CMake.

    export VITASDK=$HOME/vitasdk PATH=$HOME/vitasdk/bin:$PATH
    cmake -S . -B build && cmake --build build      # build/VitaHome.vpk

`host/run.sh` testet Oberfläche und Netzwerk am Mac und legt Bilder in `host/out/`
ab. `tools/make_assets.py` erzeugt Symbole und LiveArea-Bilder.

## Test-Home-Assistant
    python3 host/mock_ha.py 18123 <IP des Rechners>     # in der App: token = test

Dazu passend: `examples/dashboards.de.txt`.

## Aufbau
- `src/ha.c` Netzwerk-Thread: Abfrage per `/api/template`, Dienste, Gerätekatalog
- `src/dash.c` Datenmodell, Datei, Dashboards aus Räumen erzeugen
- `src/ui.c` Dashboards: Layout, Wischen, Zustände, Schalten
- `src/menu.c` Einstellungen und Editor, `src/websetup.c` Eingabe per Browser
- `src/lang.c` Übersetzungen (geprüft von `tools/check_lang.py`)
- `src/draw.c` Grundformen, `src/gfx_vita.c` / `host/gfx_host.c` Zeichenschicht
- `src/main.c`, `src/platform_vita.c` Touch, Tasten, Tastatur, Akku, WLAN

## Lizenz
MIT, siehe [LICENSE](LICENSE). Fremde Bestandteile:
Schrift [Inter](https://rsms.me/inter/) (SIL OFL 1.1, siehe `fonts/LICENSE-Inter.txt`),
Symbole [Material Design Icons](https://pictogrammers.com) (Apache 2.0).
Kein offizielles Projekt von Home Assistant oder Sony.
