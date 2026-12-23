# Lamina

Ein 3D-Druck-Slicer für Windows, vorerst für zwei Drucker: **Anycubic Kobra S1 Combo** und **Prusa MINI+**.

![Startseite](docs/bilder/start.png)

- **Ohne Vorwissen:** Modell ablegen, Material wählen, Rezept wählen, drucken.
- **Für Profis:** Der Schalter „Profi“ öffnet die Einzelwerte. Eigene Werte gehen immer vor.
- **Rezepte statt Menüs:** Eine Kugel mischt stufenlos zwischen Tempo, Schönheit und Festigkeit. Dazu kommen fertige Rezepte wie Vase, Miniatur oder Maximal belastbar.
- **Materialbibliothek:** 227 Profile für den Kobra S1 und 219 für den MINI+, darunter je 49 von Bambu Lab. Zu jedem steht, woher seine Werte stammen.
- **Mehrfarbig:** Bis zu vier Spulen am Kobra S1 Combo. Lamina zeigt, wie viel Zeit die Farbwechsel kosten.
- **Rezept-Rennen:** Vier Rezepte slicen dein Modell und treten nach Druckzeit und Material gegeneinander an. Eigene Mischungen lassen sich speichern.
- **Werkzeuge auf der Platte:** Formen und Schilder mit Text, beste Lage finden, schneiden, spiegeln, auf Maß bringen, Platte füllen, Überhänge zeigen. Jedes Teil kann eigene Wände, Füllung und eine Höhenzone mit eigener Farbe haben.
- **Druckdoktor:** Du klickst auf das Bild, das deinem Fehldruck ähnelt. Lamina zeigt, was es ändern würde, und übernimmt es auf Wunsch.
- **Werkstatt:** Spulenlager mit Restmenge und Preis, Kosten je Druck und ein Druckbuch.
- **Live-Anzeige:** Fortschritt, Temperaturen, Pause und Abbruch über PrusaLink oder Moonraker.
- **Projekte:** Alles zusammen in einer `.lamina`-Datei.
- **Feinschliff:** Drei Testdrucke machen aus einem Profil dein eigenes.
- **Ohne Cloud und ohne Konto.**

![Vorschau](docs/bilder/vorschau.png)

![Druckdoktor](docs/bilder/doktor.png)

![Rezept-Rennen](docs/bilder/rennen.png)

## Stand

Version 0.2. Alle Profile sind aus Herstellerdaten abgeleitet und durch die Engine gelaufen, aber **noch auf keinem echten Drucker getestet**. Das gilt auch für die Vorschläge des Druckdoktors, für Pausen und für die Live-Anzeige. Bleib beim ersten Druck jedes Materials in der Nähe.

## Installieren

Den Installer `Lamina-Setup.exe` baut GitHub Actions bei jedem Push auf `main`. Du findest ihn unter „Actions“ beim letzten Lauf, bei Versionen mit Tag auch unter „Releases“. Er ist nicht signiert, Windows fragt deshalb vor dem Start nach.

## Updates

Die installierte Version fragt kurz nach dem Start und dann alle sechs Stunden bei GitHub nach einem neuen Release, prüft die SHA-256-Summe und installiert beim Beenden. Der Schalter dafür ist auf der Startseite. Das klappt nur, solange die Releases öffentlich sind.

Neue Version: `VERSION` in `CMakeLists.txt` erhöhen und den passenden Tag pushen, zum Beispiel `v0.3.0`.

## An den Drucker senden

| Drucker | Weg |
|---|---|
| Prusa MINI+ | PrusaLink im lokalen Netz oder USB-Stick |
| Kobra S1 | USB-Stick. Über das Netz nur mit der freien Zusatz-Firmware [Rinkhals](https://github.com/rinkhals-community/Rinkhals) |

Das PrusaLink-Passwort bleibt nur im Arbeitsspeicher.

## Aufbau

Lamina ist in C++20 mit Qt Quick geschrieben. Das Slicen übernimmt [OrcaSlicer](https://github.com/OrcaSlicer/OrcaSlicer) 2.5.4 als eigener Prozess ohne Fenster.

| Ordner | Inhalt |
|---|---|
| `src/core` | Bibliothek, Rezepte, Modelle, Engine, G-Code, Netzwerk |
| `src` | Szene, Vorschau und Schnittstelle zur Oberfläche |
| `qml` | Oberfläche, eine Datei je Seite |
| `profiles` | erzeugte Profilbibliothek, siehe [docs/PROFILES.md](docs/PROFILES.md) |
| `tools` | Generator der Bibliothek |

```
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=<Pfad zu Qt 6.12>
cmake --build build
```

Die Engine sucht Lamina in `engine/` neben dem Programm, dann in einer OrcaSlicer-Installation. `LAMINA_ENGINE` setzt einen eigenen Pfad. Mit gesetzter Engine slicen die Tests jedes Material und jedes Rezept; `LAMINA_SHARD=0/4` bis `3/4` verteilt die Arbeit auf vier Prozesse.

## Lizenz

[AGPL-3.0](LICENSE). Fremde Bestandteile stehen in [THIRD-PARTY.md](THIRD-PARTY.md).
