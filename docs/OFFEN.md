# Offene Punkte und Annahmen

## Annahmen im Code
| Thema | Annahme | Fundstelle |
|---|---|---|
| Vorrang | Lose Dateien gehen gleichnamigen Volume-Dateien vor | `formats/archive.h` |
| Paletten | CANVAS.SCR → CANVPAL, BRITBODY → B-SALUTE, GERMBODY → G-SALUTE, OFFICER → PRECORD, ESNTL und PARTS → PS. Nach Augenschein im Vergleich aller 35 Paletten; OFFICER sieht mit MEDALS.PAL ebenso richtig aus. Der Bildbetrachter zeigt dort ein "?" | `formats/image.cpp` |
| Kreis (Typ 1) | Pilotenkopf; immer als zum Betrachter gedrehte Scheibe gezeichnet | `render/raster.cpp` |
| Schalter 2 | Abzeichen. Welche Alternative wann gilt, ist unbekannt; Standard ist 0 | `formats/model.h` |
| Fehlende Alternative | Hat ein Bauteil die gewählte Gruppe nicht, entfällt es (bei MORANE übernimmt ein Nachbarteil dessen Strebe) | `render/raster.cpp` |
| Zweite Gruppe bei Schalter -1 | wird nie gezeichnet, weil sie Bruchgeometrie enthält | `render/raster.cpp` |
| Spiegelung | +x ist in Flugrichtung rechts. Die Modelle sind symmetrisch und geben keinen Beweis her. Einziger Hinweis: Die SPAD_7 trägt so eine "2" (Guynemers Nummer), gespiegelt wäre es eine "5" | `render/raster.cpp` |
| Überdeckung | Original vermutlich ohne Z-Buffer. Deckungsgleiche Flächen: spätere in der Datei liegt oben (1,5 Einheiten Spielraum, im selben Bauteil bei paralleler Fläche 4 % des Radius) | `render/raster.cpp` |
| Kantenansicht | Beidseitige Flächen, die schmaler als ein Pixel sind, bleiben als Linie sichtbar | `render/raster.cpp` |
| Linienbreite | 1 Pixel bei 320x200, 2 Pixel bei 4-facher Auflösung | `render/raster.cpp` |
| Himmelsfarbe, Blickwinkel, Startansicht | frei gewählt, nur für den Betrachter | `app/modelviewer.cpp` |

## Vorläufig
- **Menü:** In `referenz/` liegen keine Screenshots. Anordnung, Schriftwahl (FONT2) und Farben sind
  deshalb frei gewählt. Nur Hintergrund, Schrift und Texte sind original.

## Ungeklärt
- TBL: `Farbe2` weicht bei rund 5 % der Flächen von `Farbe1` ab. Gezeichnet wird `Farbe1`.
- TBL: Flag 0x20; unbekannte Bytes in Bauteil und Flächengruppe; 2 Byte je Fläche (EGA-Farben?);
  Einheit der Detailschwelle.
- Woher die Staffel- und Ass-Farben für die 6 CLG-Zonen kommen.
- Geschwindigkeit und Reihenfolge der Propellerphasen.
- Aufbau von BALLOON, EXPLO, FLAK, SMOKE, MISC, PTPLANE und TERR1-5 (nicht in Stufe 1).
- Beschriftungen wie "LO" auf FOKD7 sind in den Daten gespiegelt angelegt und stehen daher auf
  einer Rumpfseite verkehrt herum. Das ist kein Fehler des Programms.
