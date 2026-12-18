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
| FIGHTER.DAT: Anzahl | Die Zahl der Einträge steht nicht in der Datei. Gewählt wird die einzige Zahl n, bei der hinter n·9 Byte genau n Namen folgen und alle Namenspositionen gültig sind (lose Datei 22, Volume 17). Das Original hat die Zahl vermutlich fest im Programm | `formats/fighters.cpp` |
| FIGHTER.DAT: Werte | Byte 2 = Bauart (0 Doppel-, 1 Drei-, 2 Eindecker, 3 Druckpropeller) passt zu allen Namen, ist aber nicht belegt. Byte 3 bis 8 ungedeutet (Byte 4 = 15 bis 18, vermutlich Einführungsjahr − 1900) | `formats/fighters.h` |
| VIEW AIRPLANES: Liste | Lose Dateien gehen vor, also 22 Flugzeuge in der Reihenfolge der Tabelle. Beginn beim ersten Eintrag; PREVIOUS/NEXT laufen im Kreis. ps_004 zeigt nur den 6. Eintrag (Spad 7) | `app/airplanes.cpp` |
| VIEW AIRPLANES: Modell und Seite | Zuordnung Name → TBL-Modell und Alliierte/Mittelmächte über eine Tabelle nach Namen. Die Dateien verweisen nicht aufeinander. Kokarde PARTS 14 für Alliierte (belegt für Spad 7), Eisernes Kreuz PARTS 15 für die deutschen Flugzeuge (nicht belegt) | `app/airplanes.cpp` |
| VIEW AIRPLANES: Rahmen | Titelleiste, Zierteile, untere Leiste, Textfeld, Knöpfe und Pfeilraute aus `ps_004` vermessen, pixelgenau geprüft (Zeilen 0–55 und 140–199). Titel um x = 161 zentriert; belegt ist nur „Spad 7“ | `app/airplanes.cpp` |
| VIEW AIRPLANES: Text | Belegt (ps_004): Die Zeilenenden in FTEXT.DAT werden ignoriert, der Text wird mit FONT3 neu umbrochen (Farbe 248, ab x 67/y 152, Zeilenabstand 6). ANNAHME: Umbruchbreite 238 Pixel (belegt: zwischen 217 und 246). Längere Texte werden am Feldrand abgeschnitten, kein Blättern | `app/airplanes.cpp` |
| VIEW AIRPLANES: Szene | Belegt: Himmel in Bändern zu 4 Zeilen (Farbe 63 am Horizont bis 49, darüber 48), Horizont in Zeile 74 (Farbe 119), Flugzeug auf Rädern und Sporn mit schwarzem Schatten (64). ANNAHME: Kamera, Brennweite und Lichtrichtung durch Umrissvergleich mit ps_004 ermittelt; Boden einfarbig 125 (im Original Felder, Hügel, Bäume, ein Turm aus dem Gelände); Neigung so, dass der erste Punkt hinter dem tiefsten den Boden berührt (bei der Airco D. H. 2 dadurch recht steil) | `app/airplanes.cpp`, `render/raster.cpp` |
| VIEW AIRPLANES: Lackierung | Spad 7 nach ps_004: Zonen 0, 2, 3 → 99, Zone 1 → 96, Zone 4 → 98. Zone 5 ist kaum sichtbar (98 gewählt). Alle anderen Flugzeuge vorläufig genauso | `app/airplanes.cpp` |
| VIEW AIRPLANES: Bedienung | Nicht belegt: Pfeilraute gedrückt halten dreht das Flugzeug (links/rechts) bzw. neigt die Kamera (hoch/runter). Pfeiltasten wählen die drei Knöpfe reihum (Mauszeiger springt mit), Enter/Leertaste lösen aus, Bild auf/ab blättern. CONTINUE, Esc und Rechtsklick führen ins Hauptmenü. Hervorhebung unter der Maus wie im Menü | `app/airplanes.cpp` |

## Vorläufig
- **Menü:** Hauptmenü und FLY SINGLE MISSION gleichen den Screenshots pixelgenau (Test
  `oberflaeche`, läuft nur, wenn `referenz/` vorhanden ist). Die übrigen Knöpfe zeigen nur einen
  Hinweis. Der eigene 3D-Betrachter liegt jetzt auf F3.
- **VIEW AIRPLANES:** Rahmen pixelgenau wie `ps_004`; die Szene ist angenähert (siehe oben).
  Für weitere Klarheit wären Screenshots nützlich: andere Flugzeuge (auch deutsche), die Wirkung
  der Pfeilraute und der Pfeiltasten, gedrückte Knöpfe, eine Zeitfolge (dreht sich das Flugzeug
  von selbst?) und wohin CONTINUE führt.

## Ungeklärt
- TBL: `Farbe2` weicht bei rund 5 % der Flächen von `Farbe1` ab. Gezeichnet wird `Farbe1`.
- TBL: Flag 0x20; unbekannte Bytes in Bauteil und Flächengruppe; 2 Byte je Fläche (EGA-Farben?);
  Einheit der Detailschwelle.
- Woher die Staffel- und Ass-Farben für die 6 CLG-Zonen kommen (auch die Lackierung in VIEW AIRPLANES).
- Geschwindigkeit und Reihenfolge der Propellerphasen.
- Aufbau von BALLOON, EXPLO, FLAK, SMOKE, MISC, PTPLANE und TERR1-5 (nicht in Stufe 1).
- Beschriftungen wie "LO" auf FOKD7 sind in den Daten gespiegelt angelegt und stehen daher auf
  einer Rumpfseite verkehrt herum. Das ist kein Fehler des Programms.
