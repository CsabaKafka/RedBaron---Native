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
| Menüaufbau | Lage von Tafel, Knöpfen, Leisten, Zierteilen (PARTS.BMP) und Titeln aus den Screenshots `referenz/ps_000` bis `ps_003` vermessen, nicht aus Spieldaten gelesen. Woher das Original sie nimmt (fest im Programm?), ist unbekannt | `app/menu.cpp` |
| Farbverlauf der Tafeln | Diagonale Folge der Farben 226 bis 237 mit Periode 444 (2 Schritte je Spalte, −3 je Zeile), durch eine Rechenregel nachgebildet, die alle 444 Werte trifft. Der Bezugspunkt ist die linke obere Tafelecke, beim Titelschild 5 Pixel links davon | `render/menustyle.cpp` |
| Knöpfe, Titelschild, Prägeschrift | Rahmenfarben und Schriftschattierung (Licht 243 oben, 246 Fläche, 252 Unterkante; Titel 208 mit 227 und 235) aus den Screenshots abgelesen. Unterlängen ragen in die Rahmenlinie und erscheinen dort in Farbe 250 (nur am „Q“ von QUIT belegt) | `render/menustyle.cpp` |
| Hervorgehobener Knopf | Belegt (Nutzer): Das Original hebt beim Darüberfahren mit der Maus nichts hervor; die Darstellung in `ps_001`/`ps_003` (dunklere Fläche, Schrift 1 Zeile höher) gehört zur Auswahl mit den Pfeiltasten. **Bewusste Abweichung auf Wunsch des Nutzers:** Hier wird auch der Knopf unter dem Mauszeiger hervorgehoben | `app/menu.cpp` |
| Mauszeiger | Bild 0 aus ESNTL.BMP, linke obere Ecke ist die Spitze (passt zu allen 4 Screenshots) | `app/menu.cpp` |
| Maus im Menü | Belegt (Nutzer): Ausgelöst wird beim Loslassen der linken Maustaste. ANNAHME: nur, wenn auf demselben Knopf gedrückt und losgelassen wurde. Rechtsklick (geht eine Ebene zurück) ist eine Ergänzung | `app/menu.cpp` |
| Tastatur im Menü | Belegt (Nutzer): Pfeiltasten wählen, Enter und Leertaste lösen aus wie ein Linksklick. Hoch/runter laufen spaltenweise durch alle Knöpfe (links von oben nach unten, dann rechts) und beginnen am Ende wieder vorn. Der Mauszeiger springt bei jedem Pfeiltastendruck auf die Mitte des gewählten Knopfs. Esc springt im Original direkt ins Hauptmenü und beendet dort nichts. **Abweichung auf Wunsch des Nutzers:** Esc geht nur eine Ebene zurück (Hinweis → Menü → Hauptmenü). ANNAHME: Ohne Auswahl wählt die erste Pfeiltaste den ersten Knopf; links/rechts wechseln in die andere Spalte derselben Zeile. F2 (Bildbetrachter) ist eine Ergänzung | `app/menu.cpp` |
| Mauszeiger beim Öffnen | Belegt (Nutzer): Das Original setzt den Mauszeiger beim Öffnen eines Menüs auf den ersten Knopf (bei zwei Spalten links oben). **Auf Wunsch des Nutzers vorerst nicht umgesetzt** | `app/menu.cpp` |
| Hinweis „Kommt in einer späteren Stufe“ | eigene Gestaltung im Stil der Knöpfe; das Original kennt diesen Fall nicht | `app/menu.cpp` |

## Vorläufig
- **Menü:** Hauptmenü und FLY SINGLE MISSION gleichen den Screenshots pixelgenau (Test
  `oberflaeche`, läuft nur, wenn `referenz/` vorhanden ist). Die übrigen Knöpfe zeigen nur einen
  Hinweis; VIEW AIRPLANES öffnet den eigenen Flugzeugbetrachter statt der Originalansicht
  (`ps_004`, mit Beschreibung aus FTEXT.DAT und Bodenszene).

## Ungeklärt
- TBL: `Farbe2` weicht bei rund 5 % der Flächen von `Farbe1` ab. Gezeichnet wird `Farbe1`.
- TBL: Flag 0x20; unbekannte Bytes in Bauteil und Flächengruppe; 2 Byte je Fläche (EGA-Farben?);
  Einheit der Detailschwelle.
- Woher die Staffel- und Ass-Farben für die 6 CLG-Zonen kommen.
- Geschwindigkeit und Reihenfolge der Propellerphasen.
- Aufbau von BALLOON, EXPLO, FLAK, SMOKE, MISC, PTPLANE und TERR1-5 (nicht in Stufe 1).
- Beschriftungen wie "LO" auf FOKD7 sind in den Daten gespiegelt angelegt und stehen daher auf
  einer Rumpfseite verkehrt herum. Das ist kein Fehler des Programms.
