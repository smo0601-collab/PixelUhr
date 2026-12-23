# HTTP- und MQTT-Schnittstelle

Damit lassen sich Nachrichten, Timer und Anzeige von anderen Geräten steuern, z. B. Home Assistant,
Node-RED, Kurzbefehle auf dem iPhone oder Tasker.

## HTTP

Alle Aufrufe brauchen die Admin-Anmeldung (HTTP Basic Auth, ab Werk Benutzer `admin` ohne Passwort) und bei
Daten den Header `Content-Type: application/json`. Antworten sind JSON; Fehler enthalten `error`.

```bash
curl -u admin: -H 'Content-Type: application/json' \
  -d '{"text":"Post ist da!","icon":"bell","sound":true}' http://pixeluhr.local/api/notify
```

| Aufruf | Daten | Wirkung |
| --- | --- | --- |
| `POST /api/notify` | `text` (bis 200 Zeichen), optional `icon`, `color` (`#RRGGBB`), `repeats` (1–10), `speed` (1–10), `rainbow`, `sound`, `wake` | zeigt sofort eine Nachricht; mehrere laufen nacheinander. `wake` macht sie auch bei dunkler oder ausgeschalteter Anzeige lesbar |
| `POST /api/timer` | `seconds` (0–86400), optional `label` | startet den Timer, `0` bricht ihn ab |
| `POST /api/display/power` | `on` (true/false), optional `brightness` | Anzeige an/aus. Ohne `brightness` gilt wieder die eingestellte Helligkeit |
| `POST /api/alarm/stop` | – | stoppt Wecker oder abgelaufenen Timer |
| `POST /api/alarm/snooze` | – | Schlummern |
| `GET /api/status` | – | Uhrzeit, Wetter, Vorhersage, Timer, Wecker, Speicher, WLAN |

Symbole: `none`, `calendar`, `cake`, `trash`, `hourglass`, `star`, `suitcase`, `warning`, `bell`, `news`, `sunrise`,
`sunset`, `moon`, `wifi`, `weather`, `heart`. Im Text funktionieren die Platzhalter der Lauftexte (`{zeit}`, `{temp}` …).

Ohne Admin-Passwort nimmt die Uhr nur Aufrufe über IP-Adresse, einfache Namen und lokale Domains an (`.local`,
`.fritz.box`, `.lan`, `.home.arpa` …). Das verhindert, dass fremde Webseiten sie über manipulierte DNS-Einträge bedienen.
Für andere Adressen, z. B. hinter einem Reverse-Proxy, ein Passwort setzen.

## MQTT

Einschalten unter *WLAN & Zugang → Smart Home (MQTT)*. `<uhr>` ist `pixeluhr-` plus die sechs Zeichen aus dem Namen
des Setup-WLANs, z. B. `pixeluhr-A1B2C3`.

| Topic | Richtung | Inhalt |
| --- | --- | --- |
| `<uhr>/status` | Uhr → Broker | `online` / `offline` (retained, Last Will) |
| `<uhr>/state` | Uhr → Broker | JSON: `state`, `brightness`, `alarm`, `timer`, `page`, `light`, `version` |
| `<uhr>/notify` | Broker → Uhr | Text oder dasselbe JSON wie `/api/notify` |
| `<uhr>/display/set` | Broker → Uhr | `ON`, `OFF` oder `{"state":"ON","brightness":40}` |
| `<uhr>/timer/set` | Broker → Uhr | Sekunden oder `{"seconds":300,"label":"Tee"}`, `0` bricht ab |
| `<uhr>/alarm/set` | Broker → Uhr | `STOP` oder `SNOOZE` |

Die Helligkeit reicht von 0 bis 102 (40 %), mit freigeschalteter voller Helligkeit bis 255. In Home Assistant wird die
Uhr über MQTT-Discovery automatisch angelegt. Beispiel für eine Automation:

```yaml
action: mqtt.publish
data:
  topic: pixeluhr-A1B2C3/notify
  payload: '{"text":"Waschmaschine fertig","icon":"bell","sound":true,"wake":true}'
```

Die Verbindung ist unverschlüsselt (kein TLS) und für einen Broker im Heimnetz gedacht. Nachrichten über 1 KB werden
ignoriert.
