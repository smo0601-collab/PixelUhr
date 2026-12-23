# Änderungen

## PixelUhr 1.1.0 (Firmware 1.1.0, Weboberfläche 1.1.0)

Update über WLAN möglich, alle Einstellungen bleiben erhalten.

### Behoben

- Nach einem Stromausfall ohne Internet zeigte die Uhr den Zeitpunkt, an dem die Firmware gebaut wurde, und Wecker konnten
  danach falsch klingeln. Jetzt zeigt sie `--:--`, bis die Zeit stimmt, und übernimmt sie notfalls vom Browser.
- War der Router beim Start aus, zeigte die Uhr dauerhaft den Setup-Hinweis und verdeckte einen klingelnden Wecker.
- Nach einem WLAN-Ausfall verbindet sich die Uhr aktiv neu und öffnet nach 10 Minuten das Setup-WLAN. Die Uhrzeit läuft weiter.
- Ein abgebrochener Firmware-Upload blockierte den nächsten Versuch; ein zweiter Upload konnte einen laufenden stören.
- Termine mit Uhrzeit blieben den ganzen Tag stehen. Jetzt verschwinden sie eine Stunde nach Beginn.
- Sonnenzeiten wurden nach einer geänderten Zeitzone erst am nächsten Tag neu berechnet.

### Neu

- Übersicht: Nachricht an die Uhr, Timer, Anzeige an/aus, Vorhersage für zwei Tage.
- Wecker: Lichtwecker (bis 60 Minuten), einmalige Wecker, „Nicht an Feiertagen“.
- Termine: Erinnerung mit Summer und Lauftext, Import von .ics-Dateien, bis zu 120 statt 40 Termine, „Vergangene löschen“.
- Seite „Wettervorhersage“, Übergänge zwischen den Seiten, weitere Platzhalter, `{tage:12-24}` für jährliche Countdowns.
- Helligkeitssensor (LDR) und Strombegrenzung für die LEDs (ab Werk 2000 mA).
- MQTT mit automatischer Anmeldung in Home Assistant, HTTP-Schnittstelle (`docs/API.md`).
- Uhr lässt sich als App-Symbol auf den Startbildschirm legen.

### Sicherheit

- Eine neue Firmware muss eine Minute laufen, sonst startet die vorherige wieder. Rückkehr auch von Hand möglich.
- Hochgeladene Dateien werden geprüft (ESP32-Image, richtiger Chip, PixelUhr-Kennung).
- Ohne Admin-Passwort nimmt die Uhr nur Zugriffe über lokale Adressen an (Schutz vor DNS-Rebinding).

### Geändert

- Seiten werden ab Werk überblendet. Abschalten unter *Anzeige → Seitenablauf*.
- Sehr helle Bilder können durch die Strombegrenzung dunkler sein als bisher. Einstellen unter *Hardware*.

### Geprüft

- Läuft auf einer echten Uhr. Dazu beide ESP32-Cores (2.0.17: 1,50 MB, 3.3.9: 1,67 MB von 2,03 MB), Logik-Tests, eine
  Simulation der Anzeige am PC, MQTT gegen einen echten Broker und die Weboberfläche im Browser.

## PixelUhr 1.0.3 (Firmware 1.0.3, Weboberfläche 1.0.0)

### Geändert

- Zugang ab Werk: Benutzer `admin` **ohne Passwort** (Passwortfeld leer lassen). Bisher `admin` / `pixeluhr`.
- Admin-Passwort ist optional: im Einrichtungsassistenten leer lassen, unter *WLAN & Zugang* jederzeit setzen
  (8–64 Zeichen) oder mit „Kein Passwort verwenden“ wieder entfernen (`adminPasswordClear=1`).
- „pixeluhr“ ist kein gesperrtes Standardpasswort mehr, sondern ein normales Passwort.
- Uhren, auf denen bereits ein eigenes Passwort gespeichert ist, behalten es. Uhren, die noch den alten
  Werkszugang `admin` / `pixeluhr` nutzten, sind nach dem Update ohne Passwort erreichbar.
- Tests für leeres Passwort (Firmware und Weboberfläche).


## PixelUhr 1.0.2 (Firmware 1.0.2, Weboberfläche 1.0.0)

### Behoben

- Seitenablauf sprang zurück an den Anfang, sobald eine leere Seite (z. B. keine Warnungen, keine Termine)
  übersprungen werden musste. Die Suche nach der nächsten Seite mit Inhalt rechnete von der zuletzt geprüften
  statt von der aktuellen Seite weiter und übersprang dadurch immer größere Abstände. Jetzt wird jede Seite
  genau einmal der Reihe nach geprüft (`nextPageWithContent()` in `src/runtime_policy.h`, mit Test).


## PixelUhr 1.0.1 (Firmware 1.0.1, Weboberfläche 1.0.0)

### Behoben

- Uhr war nicht mehr erreichbar und das WLAN brach ab, sobald ein Lauftext mit Regenbogenfarben (oder ein
  anderer Farbeffekt) lief. Ursache: Die Matrix wurde 40-mal pro Sekunde komplett neu gesendet, jeweils mit
  gesperrtem Zustand. Webserver und WLAN kamen kaum noch zum Zug.
  - Farbeffekte ohne Bewegung (Regenbogen, Konfetti, Farbverlauf) laufen jetzt mit 10 Bildern pro Sekunde,
    Scrollen mit 33, Animationen mit 20, der Wecker mit 20.
  - Die LED-Ausgabe läuft außerhalb der Sperre, Webanfragen werden dadurch nicht mehr blockiert.
  - Die Hauptschleife gibt WLAN und Webserver zwischen zwei Bildern immer mindestens 10 ms Zeit.


## PixelUhr 1.0.0 (Firmware 1.0.0, Weboberfläche 1.0.0)

Erste Version von PixelUhr auf Basis von PixelClock 0.1.22 (Firmware) / 0.1.21 (Weboberfläche).
**Erfordert eine Erstinstallation per USB** (neue Partitionstabelle).

### Umbenennung

- Projekt, Weboberfläche, Dokumentation, Skripte und Release-Dateien heißen jetzt **PixelUhr**.
- Setup-WLAN `PixelUhr-Setup-XXXXXX` (offen, ohne Passwort), Adresse `http://pixeluhr.local`,
  Router-Name `pixeluhr-XXXXXX`, Werkszugang `admin` / `pixeluhr` (ab 1.0.3: `admin` ohne Passwort).
- Versionsmarker `PIXELUHR_FIRMWARE_VERSION=` und `PIXELUHR_LITTLEFS_VERSION=`.
- Sicherungsdateien heißen `pixeluhr-settings`; alte `pixel-clock-settings` werden weiterhin importiert.

### Neu

- Frei konfigurierbarer Seitenablauf mit 15 Seitentypen und eigener Dauer je Seite.
- Lauftexte mit Farben, Regenbogen, Schrift, Geschwindigkeit, Richtung, Wiederholungen, Pause, Anzeigedauer,
  Zeitplan (Wochentage, Uhrzeit, Datum, automatisches Ende), dauerhafter Anzeige, Platzhaltern und
  „Auf der Uhr testen“.
- Termine und Kalender: sechs Terminarten, Wiederholungen mit Intervall, Vorlauf, Farbe, eigener Lauftext,
  „nur im Kalender“, Vorschau „Demnächst“ und Vorlagen. Countdown-Texte „Noch X Tage“, „Morgen“, „Heute“.
- Deutsche Feiertage je Bundesland inklusive Ostern-Berechnung, optional Gedenk- und Aktionstage.
- Wetterdetails: gefühlte Temperatur, Regenwahrscheinlichkeit, Wind, Böen, Luftfeuchtigkeit für alle fünf Anbieter
  (fehlende gefühlte Temperatur wird aus Windchill bzw. Hitzeindex berechnet).
- Neue Wettersymbole: Starkregen, Schneeregen, Wind.
- Wetterwarnungen für Frost, Hitze, Sturm und Gewitter.
- Wecker (6), Summer-Unterstützung (aktiver Piezo, Pin und Pegel einstellbar), Schlummern, Stopp per BOOT-Taste.
- Stündlicher Hinweis mit Zeitfenster.
- Nachrichten-Schlagzeilen aus RSS/Atom, Spruch des Tages, Begrüßung, Kalenderwoche, Sonnenzeiten, Mondphase,
  WLAN-Signal, vier Animationen, Konfetti am Geburtstag.
- Nachtmodus „von Sonnenuntergang bis Sonnenaufgang“ (lokal berechnet).
- Vollständige 5×7-Schrift mit Klein- und Großbuchstaben, Umlauten, ß, €, °; die 3×5-Schrift hat jetzt alle Buchstaben.
- Weboberfläche: neue Menüpunkte Lauftext, Termine, Wecker, Extras und Update; Live-Ansicht auch auf der
  Lauftext-Seite; Wetterdetails und anstehende Termine auf der Übersicht; Export/Import inklusive aller Nutzerdaten.
- **Weboberfläche fest in der Firmware** (gzip-komprimiert in `src/web_assets.h`, erzeugt von `tools/embed_web.py`):
  eine einzige Datei für Installation und Updates, kein LittleFS und kein Upload-Plugin mehr nötig.
- Arduino-IDE-Unterstützung (`PixelUhr.ino`), kompatibel mit ESP32-Core 2.0.17 und 3.x (mbedTLS 2 und 3).

### Verbessert

- Partitionstabelle ohne LittleFS: Firmware-Slots von 1,44 auf 1,94 MB vergrößert, eigener 64-KB-Bereich
  `userdata` für Nutzerdaten (übersteht Firmware-Updates).
- Separates Weboberflächen-Update entfällt; die Oberfläche wird mit jedem Firmware-Update aktualisiert.
- Eingebettete Dateien werden mit ETag ausgeliefert (unveränderte Dateien lädt der Browser nicht erneut).
- Flüssiges Scrollen: 25-ms-Bildrate nur während Lauftexte oder Animationen laufen, sonst wie bisher 1 s.
- Seitenindikator passt sich der Anzahl der Seiten an.
- Gleichzeitige Update-Uploads werden abgewiesen.
- Ungenutzte Zeichenfunktionen in `display.cpp` entfernt.

### Geänderte Dateien

`src/app_state.h`, `src/app_state.cpp`, `src/config.cpp`, `src/display.cpp`, `src/main.cpp`,
`src/maintenance.cpp`, `src/network_time.cpp`, `src/network_worker.cpp`, `src/weather.cpp`,
`src/weather_data.h`, `src/weather_decode.h`, `src/weather_icons.h`, `src/web_api.cpp`, `src/web_updates.cpp`,
`src/admin_auth.cpp`, `data/index.html`, `data/app.js`, `data/app.css`, `data/i18n.js`, `data/setup.js`,
`data/updates.js`, `partitions.csv`, `platformio.ini`, `tests/firmware-tests.cpp`,
`tests/ui.test.cjs`, `tests/mock-server.mjs`, `.github/workflows/*.yml`, `tools/*.ps1`, `*.cmd`, `README*.md`,
`docs/*.md`, `CONTRIBUTING.md`, `LICENSE`.

### Neue Dateien

`PixelUhr.ino`, `src/features.h`, `src/features.cpp`, `src/pages.cpp`, `src/alarm.cpp`, `src/news.cpp`,
`src/display_internal.h`, `src/text_layout.h`, `src/font5x7.h`, `src/calendar_logic.h`, `src/rss_parse.h`,
`src/web_assets.h` (generiert), `data/features.js`, `tools/mkfont.py`, `tools/embed_web.py`,
`scripts/embed_web_pio.py`, `LICENSE-FONT.txt`, `CHANGELOG.md`.

### Entfernte Dateien

`scripts/prepare_web.py` (LittleFS-Staging), die Weboberflächen-Upload-Route `/api/update/web`.

### Offene Punkte

- Test auf echter Hardware (Matrix, Summer, WLAN, OTA) steht aus. Kompiliert ist alles mit Core 2.0.17 und 3.3.9
  (1,43 MB bzw. 1,61 MB von 1,94 MB),
  die nativen Logik-Tests und die UI-Tests laufen durch.
- Feiertage nur für Deutschland. Schulferien sind bewusst nicht enthalten.
