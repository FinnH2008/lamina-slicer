# Profilbibliothek

`tools/build_library.py` erzeugt `profiles/` aus den Profilen von OrcaSlicer 2.5.4 (Commit `74449c731f`) und Prusas eigenem Profilpaket 2.5.20 (Commit `c2fb1ad2f3`). Werte bitte im Generator ändern, nicht in den JSON-Dateien.

## Regel

- **Temperaturen und Kühlung** gehören zum Filament und kommen von dessen Hersteller.
- **Durchfluss, Flussfaktor und Pressure Advance** gehören zum Drucker. Ein Bambu-Profil mit 21 mm³/s gilt nur an einem Bambu-Hotend.

| Herkunft | Bedeutung | Kobra S1 | MINI+ |
|---|---|---|---|
| `stock` | Profil des Druckerherstellers für genau diesen Drucker | 8 | 18 |
| `sister` | Anycubic-Profil für den Kobra S1 Max | 16 | – |
| `derived` | nach der Regel oben zusammengesetzt | 203 | 201 |
| `measured` | in der App selbst gemessen, geht immer vor | | |

## Was Lamina anders macht als das Standardprofil

| Änderung | Grund |
|---|---|
| Innenwände vor Außenwand | Die Engine wendet „präzise Außenwand“ nur in dieser Reihenfolge an |
| Präzise Außenwand an | Maßhaltigkeit |
| Elefantenfuß-Ausgleich 0,15 mm | erste Schicht quillt weniger über |
| Tempo, Beschleunigung, Wände und Füllung je Rezept | Mischung aus drei Eckpunkten |
| Spülmenge nach Farbpaar, Multiplikator 1,0 | Standard laut Anycubic-Wiki, die Engine hätte 0,3 genommen. Höchstens 900 mm³ je Wechsel |
| S1: Leerzeichen vor `;` bei `SET_PRESSURE_ADVANCE` | Anycubics Klipper liest den Wert sonst als 0 ([OrcaSlicer 18413](https://github.com/OrcaSlicer/OrcaSlicer/pull/18413)). Dort am Kobra 3 belegt, am S1 nicht bestätigt |
| MINI+: `M572 S…` statt `M900 K…` | So steht es in Prusas eigenem Input-Shaper-Profil |

## Düse und Druckplatte

`src/core/Rig.cpp` passt die Profile an die montierte Düse und Platte an.

| Was | Regel | Herkunft |
|---|---|---|
| Linienbreite | wächst mit dem Durchmesser, höchstens das 1,4-Fache | Faustregel |
| Schichthöhe | 20 bis 70 % des Durchmessers | Faustregel |
| Durchfluss unter 0,4 mm | sinkt mit der vierten Potenz des Durchmessers | gerechnet, passt zu Anycubics Werten für 0,25 mm am S1 Max |
| Gehärteter Stahl | 10 % weniger Durchfluss, 5 °C mehr | Annahme |
| Fasern und andere Schleifmittel | erst ab 0,4 mm, Hinweis bei Messing und Kupfer | Härteangabe im Profil |
| Kühle Griffplatte | PLA 45 °C, PLA-CF 50 °C, PETG 70 °C | Bambu-Profile für die SuperTack-Platte |
| Effektplatte | höchstens 80 °C, erste Schicht höchstens 30 mm/s | Suchauszüge, nicht im Volltext gelesen |

Für 0,1, 0,2, 1,0 und 1,2 mm gibt es keine Herstellerprofile dieser Drucker. Die Werte sind hochgerechnet.

## Rechenkern

`src/core/Thermo.cpp` liest den fertigen G-Code und ändert nur Temperatur, Lüfter und Tempo. Wege und Materialmenge bleiben gleich.

- **Schmelzen:** Graetz-Lösung für ein Filament im beheizten Kanal. Je schneller es fließt, desto kälter ist sein Kern. Die Düse gleicht das aus, höchstens 10 °C nach unten und 12 °C nach oben und nie außerhalb der Grenzen von Material und Drucker. Von Schicht zu Schicht ändert sie sich um höchstens 0,5 °C.
- **Abkühlen:** Wärmeleitung durch die obersten 48 Schichten, dazu Luft, Strahlung und Bett. Ist eine Schicht noch zu weich, wenn die nächste kommt, steigt erst der Lüfter, dann sinkt das Tempo, zuerst innen.
- **Annahmen:** Wärmekapazität, Leitfähigkeit und Zieltemperatur gelten je Kunststoffart, der Wärmeübergang der Bauteilkühlung ist geschätzt. Lamina bekommt keine Messwerte aus dem Drucker zurück. Die Temperaturen stehen vor dem Druck fest.
- **Aus:** bei mehrfarbigen Drucken, bei Testtürmen und wenn du den Rechenkern beim Rezept im Profi-Modus ausschaltest.

## Offen

- Kein Profil wurde bisher real gedruckt. Zeiten sind Schätzungen der Engine.
- Ob die Firmware des S1 die Spülmengen aus der Datei übernimmt, ist ungeklärt. „In die Füllung spülen“ ist deshalb aus.
- Senden an den S1 über Rinkhals ist nur gegen einen nachgebauten Server getestet.
- Trocknungszeiten mit dem Zusatz „Richtwert“ stammen nicht vom Hersteller.

## Recherche

Testberichte und Foren ließen sich beim Zusammenstellen nur über Suchauszüge lesen, nicht im Volltext. Sie dienten als Hinweise, die Zahlen stammen aus den Profilen oben.

- Anycubic-Wiki (wiki.anycubic.com): Abfall verringern, TPU drucken, Trocknen im ACE Pro
- Bambu Lab Wiki (wiki.bambulab.com): Filamentübersicht
- Tom’s Hardware: Test des Kobra S1
- Preslice: Seiten zum Kobra S1
- 3D Print Book: Test des ACE Pro
- Prusa-Forum: Fäden bei PETG am MINI
