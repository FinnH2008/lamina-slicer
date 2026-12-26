# Lamina

Ein 3D-Druck-Slicer für Windows, vorerst für zwei Drucker: **Anycubic Kobra S1 Combo** und **Prusa MINI+**.

![Startseite](docs/bilder/start.png)

- **Ohne Vorwissen:** Modell ablegen, Material wählen, Rezept wählen, drucken.
- **Für Profis:** Der Schalter „Profi“ öffnet die Einzelwerte. Eigene Werte gehen immer vor.
- **Rezepte statt Menüs:** Eine Kugel mischt stufenlos zwischen Tempo, Schönheit und Festigkeit. Dazu kommen fertige Rezepte wie Vase, Miniatur oder Maximal belastbar.
- **Materialbibliothek:** 227 Profile für den Kobra S1 und 219 für den MINI+, darunter je 49 von Bambu Lab. Zu jedem steht, woher seine Werte stammen.
- **Mehrfarbig:** Bis zu vier Spulen am Kobra S1 Combo. Modelle lassen sich direkt auf der Platte anmalen: mit dem Pinsel, Fläche für Fläche oder ein ganzer Körper auf einmal. Bunte 3MF-Dateien aus OrcaSlicer, Bambu Studio und PrusaSlicer öffnet Lamina mit ihren Farben. Die Vorschau zeigt, wie viel Zeit die Farbwechsel kosten. Der MINI+ hat eine Spule, dort geht Farbe nur in Höhenstreifen mit Wechsel von Hand.
- **Berater „Perfekt einstellen“:** Du schreibst, was das Teil können soll. Lamina misst es, wählt Rezept, Wände, Füllung, Stützen und Rand und begründet jeden Wert. Auf Wunsch hilft eine KI auf deinem eigenen PC beim Erkennen.
- **Rezept-Rennen:** Vier Rezepte slicen dein Modell und treten nach Druckzeit und Material gegeneinander an. Eigene Mischungen lassen sich speichern.
- **Werkzeuge auf der Platte:** Formen und Schilder mit Text, beste Lage finden, schneiden, spiegeln, auf Maß bringen, Platte füllen, Überhänge zeigen. Jedes Teil kann eigene Wände, Füllung und eine Höhenzone mit eigener Farbe haben.
- **Druckdoktor:** Du klickst auf das Bild, das deinem Fehldruck ähnelt. Lamina zeigt, was es ändern würde, und übernimmt es auf Wunsch.
- **Werkstatt:** Spulenlager mit Restmenge und Preis, Kosten je Druck und ein Druckbuch.
- **Live-Anzeige:** Fortschritt, Temperaturen, Pause und Abbruch über PrusaLink oder Moonraker.
- **Projekte:** Alles zusammen in einer `.lamina`-Datei.
- **Rechenkern:** Lamina rechnet je Schicht aus, wie heiß die Düse sein muss, wie viel Luft das Teil braucht und ob die Schicht langsamer werden muss. Die Vorschau zeigt die Kurven unter „Wärme“. Gilt für einfarbige Drucke.
- **Schrägen ohne Stufen:** Die Düse folgt flachen Schrägen in der Höhe oder überzieht sie nach dem Drucken schräg mit einer glatten Haut.
- **Düse und Platte:** 0,1 bis 1,2 mm, Messing, gehärteter Stahl oder Kupfer, fünf Druckplatten. Bahnen, Schichten, Durchfluss und Betttemperatur richten sich danach.
- **Feinschliff:** Vier Testdrucke machen aus einem Profil dein eigenes.
- **Ohne Cloud und ohne Konto.**

![Einrichtung](docs/bilder/willkommen.png)

![Berater](docs/bilder/berater.png)

![Vorschau](docs/bilder/vorschau.png)

![Rechenkern](docs/bilder/waerme.png)

![Druckdoktor](docs/bilder/doktor.png)

![Rezept-Rennen](docs/bilder/rennen.png)

## Stand

Version 0.5. Alle Profile sind aus Herstellerdaten abgeleitet und durch die Engine gelaufen, aber **noch auf keinem echten Drucker getestet**. Das gilt auch für die Vorschläge des Beraters und des Druckdoktors, für Pausen, bemalte Modelle und für die Live-Anzeige. Der Rechenkern und die geglätteten Schrägen beruhen auf Rechenmodellen, nicht auf Messungen am Drucker. Bleib beim ersten Druck jedes Materials in der Nähe.

## Installieren

Den Installer `Lamina-Setup.exe` baut GitHub Actions bei jedem Push auf `main`. Du findest ihn unter „Actions“ beim letzten Lauf, bei Versionen mit Tag auch unter „Releases“. Er ist nicht signiert, Windows fragt deshalb vor dem Start nach.

## Updates

Die installierte Version fragt kurz nach dem Start und dann alle sechs Stunden bei GitHub nach einem neuen Release, prüft die SHA-256-Summe und installiert beim Beenden. Der Schalter dafür ist auf der Startseite. Das klappt nur, solange die Releases öffentlich sind.

Neue Version: `VERSION` in `CMakeLists.txt` erhöhen und den passenden Tag pushen, zum Beispiel `v0.5.0`.

## KI

Die KI ist freiwillig. Erst nach einem Klick lädt Lamina einmalig rund 3,4 GB: Qwen3.5 4B von Hugging Face und das Programm llama.cpp von GitHub, beide auf eine feste Fassung mit SHA-256-Summe festgelegt (`assets/ai.json`). Danach läuft sie ohne Internet, ist nur für Lamina auf diesem PC erreichbar und beendet sich nach drei Minuten Pause. Nötig sind mindestens 8 GB Arbeitsspeicher.

Sie sieht vier Ansichten des Teils, Dateiname, Maße und deinen Wunsch und sagt nur, was es ist und was es aushalten muss. Die Druckwerte berechnet `src/core/Advisor.cpp` nach festen Regeln. Sie kann sich irren, deshalb lässt sich jede Deutung ändern.

Unter Linux gibt `LAMINA_LLAMA` den Pfad zu einem eigenen `llama-server` an.

## An den Drucker senden

| Drucker | Weg |
|---|---|
| Prusa MINI+ | PrusaLink im lokalen Netz oder USB-Stick |
| Kobra S1 | USB-Stick. Über das Netz nur mit der freien Zusatz-Firmware [Rinkhals](https://github.com/rinkhals-community/Rinkhals) |

Das PrusaLink-Passwort bleibt nur im Arbeitsspeicher.

## Aufbau

Lamina ist in C++20 mit Qt Quick geschrieben. Das Slicen übernimmt [OrcaSlicer](https://github.com/OrcaSlicer/OrcaSlicer) 2.5.4 als eigener Prozess ohne Fenster. Danach bearbeitet Lamina den G-Code selbst: `Glide.cpp` legt die glatte Haut auf Schrägen, `Thermo.cpp` rechnet Temperatur, Luft und Tempo.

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
