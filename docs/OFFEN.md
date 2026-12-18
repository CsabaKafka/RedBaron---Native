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
| Knöpfe, Titelschild, Prägeschrift | Rahmenfarben und Schriftschattierung (Licht 243 oben, 246 Fläche, 252 Unterkante; Titel 208 mit 227 und 235) aus den Screenshots abgelesen. Unterlängen ragen in die Rahmenlinie und erscheinen dort in Farbe 250 (belegt am „Q“ von QUIT und an „Royal Flying Corps“). Waagerechte Lage der Schrift: x0 + (Knopfbreite − Textbreite + 2)/2, abgerundet; belegt an allen Knöpfen, auch bei ungerader Knopfbreite (ps_015) | `render/menustyle.cpp` |
| Hervorgehobener Knopf | Belegt (Nutzer): Das Original hebt beim Darüberfahren mit der Maus nichts hervor; die Darstellung in `ps_001`/`ps_003` (dunklere Fläche, Schrift 1 Zeile höher) gehört zur Auswahl mit den Pfeiltasten. **Bewusste Abweichung auf Wunsch des Nutzers:** Hier wird auch der Knopf unter dem Mauszeiger hervorgehoben | `app/menu.cpp` |
| Mauszeiger | Bild 0 aus ESNTL.BMP, linke obere Ecke ist die Spitze (passt zu allen 4 Screenshots) | `app/menu.cpp` |
| Maus im Menü | Belegt (Nutzer): Ausgelöst wird beim Loslassen der linken Maustaste. ANNAHME: nur, wenn auf demselben Knopf gedrückt und losgelassen wurde. Rechtsklick (geht eine Ebene zurück) ist eine Ergänzung | `app/menu.cpp` |
| Tastatur im Menü | Belegt (Nutzer): Pfeiltasten wählen, Enter und Leertaste lösen aus wie ein Linksklick. Hoch/runter laufen spaltenweise durch alle Knöpfe (links von oben nach unten, dann rechts) und beginnen am Ende wieder vorn. Der Mauszeiger springt bei jedem Pfeiltastendruck auf die Mitte des gewählten Knopfs. Esc springt im Original direkt ins Hauptmenü und beendet dort nichts. **Abweichung auf Wunsch des Nutzers:** Esc geht nur eine Ebene zurück (Hinweis → Menü → Hauptmenü). ANNAHME: Ohne Auswahl wählt die erste Pfeiltaste den ersten Knopf; links/rechts wechseln in die andere Spalte derselben Zeile. F2 (Bildbetrachter) ist eine Ergänzung | `app/menu.cpp` |
| Mauszeiger beim Öffnen | Belegt (Nutzer): Das Original setzt den Mauszeiger beim Öffnen eines Menüs auf den ersten Knopf (bei zwei Spalten links oben). **Auf Wunsch des Nutzers vorerst nicht umgesetzt** | `app/menu.cpp` |
| Hinweis „Kommt in einer späteren Stufe“ | eigene Gestaltung im Stil der Knöpfe; das Original kennt diesen Fall nicht | `app/menu.cpp` |
| FIGHTER.DAT: Anzahl | Die Zahl der Einträge steht nicht in der Datei. Gewählt wird die einzige Zahl n, bei der hinter n·9 Byte genau n Namen folgen und alle Namenspositionen gültig sind (lose Datei 22, Volume 17). Das Original hat die Zahl vermutlich fest im Programm | `formats/fighters.cpp` |
| FIGHTER.DAT: Werte | Byte 2 = Bauart (0 Doppel-, 1 Drei-, 2 Eindecker, 3 Druckpropeller) passt zu allen Namen, ist aber nicht belegt. Byte 3 bis 8 ungedeutet (Byte 4 = 15 bis 18, vermutlich Einführungsjahr − 1900) | `formats/fighters.h` |
| VIEW AIRPLANES: Auswahl | Belegt (Nutzer, ps_015): Zuerst fragt der Dialog VIEW WHOSE AIRPLANES? nach German Air Service, Royal Flying Corps oder Famous Aces (dazu CANCEL). Schwarzer Grund, Palette PS.PAL, Hoheitszeichen PARTS 17 (Kreuz), 16 (Kokarde), 24 (Scheibe); pixelgenau geprüft. Titel FONT3 fett (jede Glyphe zweimal, 1 Pixel versetzt, Vorschub + 1), Farben 234/231/225, 11 Pixel vom linken Tafelrand (ANNAHME: nicht mittig). Belegt (Nutzer): Im Original führt CONTINUE aus dem Betrachter ins Hauptmenü. **Abweichung auf Wunsch des Nutzers:** CONTINUE, Esc und Rechtsklick führen zurück zu diesem Dialog; CANCEL führt ins Hauptmenü. ANNAHME: Esc und Rechtsklick im Dialog wie CANCEL; Pfeiltasten wählen reihum. Famous Aces zeigt im Original eine Liste der Asse (Angabe des Nutzers, siehe unten); hier vorerst ein Hinweis |
| VIEW AIRPLANES: Famous Aces | Angabe des Nutzers: Liste der Asse, oben das Ass mit den meisten Abschüssen, erst die deutschen, dann die alliierten. SELECT zeigt die Flugzeuge, CANCEL führt im Original ins Hauptmenü; **auf Wunsch des Nutzers** soll CANCEL zurück zum Auswahldialog führen. Die Daten stehen vermutlich in ACE.DAT (Format noch nicht untersucht). Noch nicht gebaut, Screenshots fehlen | `app/airplanes.cpp` | `app/airplanes.cpp` |
| VIEW AIRPLANES: Liste | Lose Dateien gehen vor (22 Flugzeuge). Gezeigt werden die Flugzeuge der gewählten Seite in der Reihenfolge der Tabelle: 10 deutsche, 12 alliierte. Belegt (ps_016 = ps_006): German Air Service beginnt mit der Fokker Eindecker, ihrem ersten Eintrag. Belegt (Nutzer): Royal Flying Corps beginnt mit der Morane Bullet, ebenfalls dem ersten Eintrag. PREVIOUS/NEXT laufen im Kreis | `app/airplanes.cpp` |
| VIEW AIRPLANES: Modell und Seite | Zuordnung Name → TBL-Modell und Alliierte/Mittelmächte über eine Tabelle nach Namen. Die Dateien verweisen nicht aufeinander. Kokarde PARTS 14 für Alliierte (belegt für Spad 7), Eisernes Kreuz PARTS 15 für die deutschen Flugzeuge (belegt für die Fokker Eindecker) | `app/airplanes.cpp` |
| VIEW AIRPLANES: Rahmen | Titelleiste, Zierteile, untere Leiste, Textfeld, Knöpfe und Pfeilraute aus `ps_004` vermessen, pixelgenau geprüft an `ps_004` und `ps_005` (Titel, Himmel, untere Leiste außer Textfeld). Titel um x = 161 zentriert, belegt mit „Spad 7“ und „Nieuport 11“ | `app/airplanes.cpp` |
| VIEW AIRPLANES: Text | Belegt (ps_004, ps_005): Die Zeilenenden in FTEXT.DAT werden ignoriert, der Text wird mit FONT3 neu umbrochen (Farbe 248, Zeilenabstand 6), im Original bei 230 bis 232 Pixeln Breite in einem Feld (64,149)-(306,172). **Abweichung auf Wunsch des Nutzers:** Das Feld ist für den Knopf ROTATE schmaler, (64,143)-(250,172), umbrochen wird auf 182 Pixel, dafür 4 Zeilen ab y 146. Längere Texte werden am Feldrand abgeschnitten | `app/airplanes.cpp` |
| VIEW AIRPLANES: ROTATE | **Ergänzung auf Wunsch des Nutzers**, kein Original: Knopf rechts neben dem Textfeld (oder Taste A) lässt die Kamera mit 0,7 rad/s um das Flugzeug kreisen, bis er erneut gedrückt wird. Eingeschaltet sieht er aus wie ein gewählter Knopf | `app/airplanes.cpp` |
| VIEW AIRPLANES: Szene | Belegt: Himmel in Bändern zu 4 Zeilen (Farbe 63 am Horizont bis 49, darüber 48), Horizontlinie in Farbe 119, Flugzeug auf Rädern und Sporn mit schwarzem Schatten (64). Belegt (Nutzer): Beim Blättern bleibt der Hintergrund exakt stehen, nur das Flugzeug wechselt. Horizont und Anfangsdrehung gehören also zur Seite: Royal Flying Corps Horizont 74 (Spad 7, Nieuport 11), German Air Service 78 (Fokker Eindecker, in allen Bildern gleich, auch beim Zoomen), die deutsche Anfangsansicht etwa spiegelbildlich zur alliierten. ANNAHME: Kamera, Brennweite und Lichtrichtung durch Umrissvergleich mit ps_004, ps_005 und ps_006 ermittelt; alle drei passen mit fast denselben Werten in Modellradien, die Kamera richtet sich also nach der Flugzeuggröße. Boden einfarbig 125 (im Original Felder, Hügel, Bäume, Hangar, Fahne, Turm aus dem Gelände). Neigung so, dass der erste Punkt hinter dem tiefsten den Boden berührt | `app/airplanes.cpp`, `render/raster.cpp` |
| VIEW AIRPLANES: Lackierung | Je Flugzeug aus Screenshots: Spad 7 (ps_004) Zonen 0, 2, 3 → 99, 1 → 96, 4 → 98; Nieuport 11 (ps_005) Zonen 0, 2, 3 → 87, 4 → 85; Fokker Eindecker (ps_006) Zonen 0, 2 → 47, 4 → 38, 5 → 75 (nur 19 Pixel). Nicht sichtbare Zonen ANNAHME. Flugzeuge ohne Screenshot tragen die Farben der Spad 7. Das Original schattiert vermutlich je Fläche (siehe „Ungeklärt“); hier hat jede Zone eine Farbe | `app/airplanes.cpp` |
| VIEW AIRPLANES: Bedienung | Belegt (ps_006 bis ps_014): Ohne Eingabe bewegt sich nichts. Jeder Klick auf den rechten oder linken Pfeil lässt die Kamera um etwa 7,3° um das Flugzeug kreisen, die Landschaft dreht mit (gemessen 7,1/13,8/21,9° nach 1/2/3 Klicks rechts). Hoch/runter zoomen (Angabe des Nutzers); runter vergrößert den waagerechten Abstand um den Faktor 1,21 (ps_011), die Augenhöhe bleibt. Ein gedrückter Knopf sieht aus wie hier ein Knopf unter dem Mauszeiger (ps_014, pixelgenau). ANNAHME: hoch verkleinert um denselben Faktor, höchstens 4 Schritte je Richtung; ausgelöst wird beim Loslassen auf demselben Pfeil. Belegt (Nutzer): Beim Blättern bleiben Drehung und Zoom erhalten, die Anfangsansicht gibt es nur nach dem Spielstart. Daher bleibt die Kamera auch nach dem Verlassen und erneutem Öffnen stehen (ANNAHME: auch beim Wechsel der Seite). Pfeiltasten wählen die vier Knöpfe reihum (Mauszeiger springt mit), Enter/Leertaste lösen aus, Bild auf/ab blättern. CONTINUE, Esc und Rechtsklick führen zum Auswahldialog (Wunsch des Nutzers, im Original ins Hauptmenü). Hervorhebung unter der Maus wie im Menü (Wunsch des Nutzers) | `app/airplanes.cpp` |

## Vorläufig
- **Menü:** Hauptmenü und FLY SINGLE MISSION gleichen den Screenshots pixelgenau (Test
  `oberflaeche`, läuft nur, wenn `referenz/` vorhanden ist). Die übrigen Knöpfe zeigen nur einen
  Hinweis. Der eigene 3D-Betrachter liegt jetzt auf F3.
- **VIEW AIRPLANES:** Auswahldialog pixelgenau wie `ps_015`, Rahmen wie `ps_004`/`ps_005`/`ps_016`; die Szene ist angenähert (siehe oben).
  Der Nutzer liefert je Flugzeug Screenshots (Fokker Eindecker: ps_006 bis ps_014, ps_016). Zum Abgleich: `--render-screen flugzeuge` mit
  `--zonen` und `--kamera`.
  Für weitere Klarheit wären Screenshots nützlich: andere Flugzeuge (auch deutsche), die Wirkung
  der Pfeilraute und der Pfeiltasten, gedrückte Knöpfe, eine Zeitfolge (dreht sich das Flugzeug
  von selbst?) und wohin CONTINUE führt.

## Ungeklärt
- TBL: `Farbe2` weicht bei rund 5 % der Flächen von `Farbe1` ab. Gezeichnet wird `Farbe1`.
- TBL: Flag 0x20; unbekannte Bytes in Bauteil und Flächengruppe; 2 Byte je Fläche (EGA-Farben?);
  Einheit der Detailschwelle.
- Woher die Staffel- und Ass-Farben für die 6 CLG-Zonen kommen (auch die Lackierung in VIEW AIRPLANES).
- Schattierung: FIGHTER.PAL besteht aus Farbreihen von dunkel nach hell (u. a. Grau 64–87,
  Grün 88–99, Blau 100–111, Rot 24–35). In ps_004/ps_005 trägt eine Zone je nach Fläche mehrere
  Töne derselben Reihe (Spad Rumpf 98/99, Nieuport Rumpf 82/84/85/87, waagerechte Flächen am
  hellsten). Das Original schattiert also wohl nach Flächenrichtung und Licht. Regel noch offen;
  die Screenshots je Flugzeug sollen das klären.
- VIEW AIRPLANES: Behält das Original beim erneuten Öffnen das zuletzt gezeigte Flugzeug? Bleibt die Kamera beim Wechsel der Seite? Aufbau der Liste Famous Aces und ihrer Flugzeugansicht (Screenshots); Format von ACE.DAT.
- Geschwindigkeit und Reihenfolge der Propellerphasen.
- Aufbau von BALLOON, EXPLO, FLAK, SMOKE, MISC, PTPLANE und TERR1-5 (nicht in Stufe 1).
- Beschriftungen wie "LO" auf FOKD7 sind in den Daten gespiegelt angelegt und stehen daher auf
  einer Rumpfseite verkehrt herum. Das ist kein Fehler des Programms.
