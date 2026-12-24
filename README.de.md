# Red Baron Native

Private Neuimplementierung von Red Baron (Dynamix, 1990) für Windows 11, ohne DOSBox.
Stufe 1 enthält das Hauptmenü (nach Screenshots des Originals nachgebaut), einen Bildbetrachter und einen 3D-Betrachter für die
34 Flugzeugmodelle. Stufe 2 ergänzt das Menü GRAPHICS OPTIONS (Taste G) mit hoher Auflösung, Echtfarben,
dunklerem Himmel und verfeinerten Modellen; die Einstellungen werden gespeichert. In Stufe 3 werden die
3D-Flugzeugmodelle verbessert und neu gestaltet (begonnen). Stufe 4 bringt Cockpits für alle flugfähigen Flugzeuge;
begonnen ist sie mit der Fokker E. III. In Stufe 5 werden Gebäude und Natur (Bäume usw.) verbessert und neu gestaltet;
den Anfang macht ein Holzhangar. Danach folgen das Gelände (Stufe 6), das Fliegen (Stufe 7), Luftkampf, KI und
Schäden (Stufe 8) sowie Karriere, Missionen, Missionsrekorder und Mission Builder (Stufe 9).

Das Programm braucht die Originaldateien der GOG-Version. Es liest sie nur und ändert nichts.

## Bauen
Benötigt werden Git, CMake ab 3.25 und die Visual Studio Build Tools mit "Desktopentwicklung
mit C++". Beim ersten Mal lädt CMake SDL 3.4.22 und doctest 2.5.3 aus dem Internet.

```
cmake --preset default
cmake --build --preset release
ctest --preset release
```

Meldet Windows, dass `cmake` nicht gefunden wurde, ein neues Terminal öffnen.

## Starten
`build\bin\Release\redbaron.exe` doppelklicken. Die EXE braucht keine weiteren DLLs.

Daneben liegt `redbaron.ini`:

| Eintrag | Bedeutung |
|---|---|
| `datenpfad` | Ordner mit den Originaldateien, zum Beispiel `F:\Red Baron - Neu` |
| `vollbild` | `1` startet im Vollbild |
| `totzone` | Joystick: Weg um die Mitte ohne Wirkung in Prozent, 0 bis 50 (Vorgabe 5) |
| `kennlinie` | Joystick: 0 = gerade, 100 = um die Mitte am feinsten (Vorgabe 40) |
| `rollen_umkehren`, `hoehe_umkehren`, `seite_umkehren`, `gas_umkehren` | `1` kehrt die Richtung um |
| `knopf_mg`, `knopf_blip` | Joystick: Knopf für das MG (Vorgabe 37) und zum Unterbrechen der Zündung (39), gezählt ab 1 wie in Windows; 0 = keiner |

Fehlende Einträge gelten mit ihrer Vorgabe. Eine vorhandene `redbaron.ini` ändert das Programm nie.

## Bedienung
Überall: **Alt+Enter** schaltet das Vollbild um, **Esc** geht zurück.
**G** öffnet überall das Menü GRAPHICS OPTIONS (auf Wunsch, im Original nicht vorhanden).

### GRAPHICS OPTIONS
Menü im Stil des Dialogs VIEW WHOSE AIRPLANES? für die Darstellung von VIEW AIRPLANES und Famous Aces.
Jede Zeile hat einen Knopf mit dem Namen der Option, daneben eine Knopfgruppe ON | OFF (wie die
„Radio Button Group“ von Salesforce; der gewählte Knopf ist eingedrückt, ON grün) und rechts eine kurze
Erklärung. Die Einstellungen werden bei jeder Änderung in `grafik.ini` neben dem Programm gespeichert
und beim nächsten Start wieder gelesen (fehlt die Datei, gelten die Vorgaben).

| Knopf | Wirkung |
|---|---|
| All Enhancements | ON schaltet alle vier darunter ein, OFF alle aus (dann wie im Original); der Namensknopf schaltet alle aus, wenn alle an sind, sonst alle an |
| High Resolution | 1280x800 statt 320x200 wie im Original (Vorgabe aus) |
| True Color | Echtfarben mit Licht, Dunst und weichem Schatten statt 256 Farben (Vorgabe an) |
| Realistic Sky | Himmel dunkler wie ein realer Himmel statt der blassen Farben des Originals (Vorgabe an) |
| Detailed Models | verfeinerte Flugzeugmodelle (bisher Albatros D. II, D. III, Fokker Eindecker und Halberstadt D. II) statt der Modelle des Originals (Vorgabe an) |
| CONTINUE, G, Esc, Rechtsklick | zurück zum vorigen Bildschirm |

ON und OFF setzen die Option, der Namensknopf schaltet sie um. Pfeiltasten hoch/runter wählen die Zeile,
links wählt ON, rechts OFF, Enter oder Leertaste schalten um.

### Menü
Nachbau des Originalmenüs. Pfeiltasten wählen einen Knopf (hoch/runter spaltenweise im Kreis,
links/rechts in die andere Spalte), der Mauszeiger springt mit. Enter oder Leertaste lösen aus,
ebenso ein Linksklick (beim Loslassen der Taste). Anders als im Original wird auch der Knopf unter
dem Mauszeiger hervorgehoben. Esc und Rechtsklick gehen eine Ebene zurück (im Original springt Esc
direkt ins Hauptmenü); im Hauptmenü tun sie nichts.

| Knopf oder Taste | Wirkung |
|---|---|
| FLY SINGLE MISSION | Untermenü, darin RETURN TO MAIN zurück |
| VIEW AIRPLANES | Flugzeugansicht wie im Original |
| QUIT | Programm beenden |
| F2 | Bildbetrachter |
| F3 | eigener 3D-Betrachter |
| alle anderen Knöpfe | Hinweis „Kommt in einer späteren Stufe“ |

### VIEW AIRPLANES
Nachbau der Originalansicht. Zuerst fragt der Dialog VIEW WHOSE AIRPLANES? nach der Seite
(German Air Service, Royal Flying Corps, Famous Aces; CANCEL führt ins Hauptmenü). Famous Aces
zeigt die Liste der Asse mit Porträt und Lebenslauf (ACE.DAT, HEADS.BMP), SELECT ihre Flugzeuge
(APLANE.DAT) in ihrer eigenen Lackierung, mit Kennzeichen wie Udets „LO“ nur beim jeweiligen Ass; CANCEL führt zurück zum Dialog, BACK im Betrachter zurück zur Liste. Danach Name, Hoheitszeichen und Beschreibung aus FIGHTER.DAT und FTEXT.DAT, das Flugzeug
steht auf dem Flugplatz. Im Hintergrund stehen Hangars, Fahne, Turm, Bäume und Hügel aus
PTPLANE.TBL/.WLD; Hangardächer und Fahne zeigen die Farben der Seite. Dialog und Rahmen gleichen
den Screenshots pixelgenau. Die Landschaft ist an die Screenshots angepasst und liegt meist
innerhalb von 1 bis 3 Pixeln, das Flugzeug selbst ist angenähert. Die Kamera bleibt bis zum
Programmende stehen, wie im Original.

| Eingabe | Wirkung |
|---|---|
| PREVIOUS / NEXT, Bild auf/ab | voriges / nächstes Flugzeug (im Kreis) |
| BACK, Esc, Rechtsklick | zurück zur Auswahl der Seite (im Original heißt der Knopf CONTINUE und führt ins Hauptmenü) |
| Pfeilraute | gedrückt halten: Kamera gleitet um das Flugzeug (links/rechts) oder nach oben/unten (im Original je Klick ein Schritt und Zoom, auf Wunsch geändert) |
| ROTATE, Taste R | Kamera kreist von selbst um das Flugzeug, erneut drücken hält an (früher Taste A, die jetzt steuert) |
| COCKPIT, Taste C | Blick vom Pilotensitz, nur beim Fokker Eindecker mit dem neuen Modell |
| Taste E | Motor an und aus, mit Ton; nur beim Fokker Eindecker mit dem neuen Modell |
| W / S, A / D | Knüppel drücken / ziehen, nach links / rechts, solange gehalten; nur beim Fokker Eindecker mit dem neuen Modell |
| Y / X | Seitenruder links / rechts, ebenso |
| 1 bis 9, 0 | Gas: 1 = Standgas, 9 und 0 = Vollgas; Stufen des Originals |
| Mausrad | heranzoomen, zurück (0,6- bis 6-fach, bei allen Flugzeugen) |
| Pos1 | normale Größe |
| Pfeiltasten | Knopf wählen, Mauszeiger springt mit; Enter löst aus, die Leertaste auch, solange sie nicht das MG abfeuert |
| Leertaste | MG abfeuern, solange gehalten; nur beim Fokker Eindecker mit dem neuen Modell |

Joystick (Ergänzung auf Wunsch): Stick und Pedale steuern in Außen- und Cockpitsicht stufenlos, ein kleiner Ausschlag
bewegt die Ruder nur ein wenig. Eingerichtet sind der WinCtrl URSA MINOR (Knüppel, Drehgriff als Seitenruder, Schubregler) und die
Thrustmaster-Pedale T-Rudder; beim Seitenruder gilt der größere Ausschlag von beiden. Andere Joysticks steuern nur den Knüppel. Die Geräte
lassen sich während des Spiels an- und abstecken. Eine gehaltene Taste geht vor.
Beim Gas gilt, was zuletzt bewegt wurde, Zifferntaste oder Schubregler. Nach dem Anlassen läuft der Motor immer im Standgas, auch wenn der Regler
weiter vorn steht; er übernimmt, sobald man ihn bewegt.
Knopf 39 (Blip) unterbricht die Zündung, solange er gedrückt ist: Der Motor verstummt und verliert Drehzahl, losgelassen kommt er wieder.
Nach rund 3 Sekunden bleibt er am Boden ganz stehen; dann mit E neu anlassen. Knopf 37 feuert das MG, 400 Schuss je Minute mit dem Klang des
Originals und Mündungsfeuer. Geschosse, Munitionsvorrat und Ladehemmungen kommen erst mit dem Luftkampf (Stufe 8).

Motor (Ergänzung auf Wunsch): Nach Taste E läuft der Umlaufmotor mit dem Propeller im Standgas (550 U/min), mit Vollgas bei 1200 U/min; schnell
drehend erscheinen beide als durchscheinende Scheibe. Er läuft beim Wechsel zwischen Außenansicht und Cockpit weiter und geht
beim Blättern aus. Das Flugzeug bleibt stehen.

Motorklang: der des Originals, zur Laufzeit aus den Spieldaten erzeugt wie auf der AdLib-Karte. Er wird mit der Drehzahl
höher und läuft nach dem Abstellen aus. Wie im Original klingt er innen anders als außen. Unter GRAPHICS OPTIONS
und bei minimiertem Fenster ist er still. Ohne Tongerät läuft das Programm stumm.

Cockpitsicht (Ergänzung auf Wunsch, noch kein Fliegen): Der Blick vom Platz des Piloten füllt das
ganze Bild, das Flugzeug steht dabei am selben Platz in der Landschaft. Manometer, Höhenmesser und der Kompass in der
rechten Flügelwurzel tragen Zifferblätter. Mit laufendem Motor steigt der
Kraftstoffdruck am Manometer und die Zeiger zittern leicht; der Höhenmesser steht am Boden auf null, die Kompassrose schwingt beim Anlassen und dreht sich, wenn bei laufendem Motor das Seitenruder ausschlägt. Beim Blick zur Seite lehnt sich
der Pilot hinüber, so ist auch der Kompass zu sehen (nach rechts und unten schauen). Die Zahlen liest man am
besten mit High Resolution, bei 320x200 erst herangezoomt.

| Eingabe | Wirkung |
|---|---|
| E | Motor an und aus |
| W / S, A / D | Knüppel drücken / ziehen, nach links / rechts, solange gehalten; Tragflächen, Höhenruder und Seile gehen mit |
| Y / X | Seitenruder und Pedale links / rechts, solange gehalten |
| 1 bis 9, 0 | Gas: 1 = Standgas, 9 und 0 = Vollgas |
| Leertaste | MG abfeuern, solange gehalten |
| Maus ziehen, Pfeiltasten | umsehen |
| Mausrad, Bild auf/ab | heranzoomen, zurück |
| Pos1 | Ausgangsblick |
| C, Esc, Rechtsklick | zurück zur Außenansicht |

Echtfarben (Abweichung auf Wunsch, True Color): Die Szene wird zusätzlich in 16,7 Mio. Farben gerechnet.
Flächen werden je nach Sonnenstand heller oder dunkler, der Himmel ist ein stufenloser Verlauf,
Boden und Landschaft gehen mit der Entfernung in Dunst über, der Schatten dunkelt den Boden ab statt
ihn schwarz zu färben. Rahmen, Knöpfe, Text und Mauszeiger bleiben die Originalgrafik.

Verfeinerte Modelle (Abweichung auf Wunsch, vorerst nur Albatros D. II, D. III, Fokker Eindecker und Halberstadt D. II; die
übrigen deutschen Flugzeuge kommen einzeln nacheinander hinzu): Das Programm baut beim Laden
aus dem Originalmodell ein Netz mit mehreren tausend Flächen. Der Rumpf wird rund, Tragflächen,
Höhen- und Seitenleitwerk bekommen ein Profil, die Propellerhaube wird eine runde Spitze. Die Räder
sind rund mit Reifenwulst, statt der Bogenstriche des Originals steht ein Zweiblattpropeller aus Holz,
und Spanndrähte verspannen Tragflächen und Fahrwerk (bei den Doppeldeckern gibt es die Drähte im
Original nicht; die Fokker Dr. I, D. VII und D. VIII bleiben wie im Vorbild ohne Drähte, der Eindecker
behält seine Drähte aus dem Original). Die Streben sind stromlinienförmige Rohre. Maße,
Umrisse, Farben und Lackierung bleiben, Kreuze und Abzeichen liegen auf der neuen Oberfläche. In
Echtfarben werden die runden Flächen weich schattiert.

Der Fokker Eindecker (E. III) zeigt in VIEW AIRPLANES ein eigenes, in Blender gebautes Modell mit Textur:
Bespannung mit Rippen, Kreuze auf Tragflächen, Rumpf und Seitenruder, Umlaufmotor, MG und Verspannung. Es liegt
als `modelle/FOKE3.rbm` neben der EXE, ist so lang wie das Modell des Spiels und nicht verzerrt; die Spannweite
ist deshalb rund 22 % kleiner als im Original. Mit 256 Farben mischt ein Punktraster die fehlenden
Beigetöne. Fehlt die Datei, und bei Famous Aces (eigene Lackierung je Ass), erscheint das folgende Modell.

Der verfeinerte Fokker Eindecker ist nach einer Dreiseitenansicht geformt. Maße und Lage kommen aus dem Spiel, die
Formen aus der Zeichnung. Die Motorhaube und der vordere Rumpf sind rund und unten flach (Schnitt A-A),
dahinter geht der Rumpf in einen Kasten über. Die Tragfläche ist dünn und gewölbt (Profil D-D). Das
Leitwerk ist flach, Seitenruder und Höhenruder haben runde Umrisse. Der Propeller sitzt wie im Spiel ein
Stück vor der Haube auf einer Achse mit Nabe, auf dem Rumpf liegt das MG (Kühlmantel, Gehäuse, Mündung).

Die Halberstadt D. II ist ebenso nach einer Dreiseitenansicht geformt: vorn ein Rumpf mit flacher
Kuppel und runden unteren Ecken (Schnitt A-A), hinter dem Cockpit ein runder Rücken über geraden
Seiten (B-B), der zum Heck in einen Kasten übergeht (C-C). Profil nach D-D, flaches Leitwerk mit
runden Ecken, Propeller mit Nabe vor der geschlossenen Nase, die Ruderstreben sind dünne Rohre.
Grob nachgebaut ist der Motor über der Rumpfkante: sechs Zylinder mit dem Band der Zylinderköpfe,
darauf die Stutzen, der Sammler und der hohe Schornstein an der rechten Seite. Das MG liegt rechts
auf der Rumpfschulter neben dem Motor und reicht bis kurz hinter den Propeller.

Die Albatros D. II folgt ebenso ihrer Dreiseitenansicht: vorn ein runder Rumpf (Schnitt A-A), dahinter
oben rund mit geraden Seiten und flachem Bogen unten (B-B, C-C), ein spitzer Spinner im Ring der
Motorhaube, dünnes gewölbtes Profil und runde Leitwerke. Grob nachgebaut sind die zwei MG vor dem
Cockpit, der Behälter über dem Motor, die Kühler an den Rumpfseiten und der Auspuff, der rechts unter
der oberen Tragfläche austritt und nach außen abknickt. Da der Rumpf im Spiel breiter ist als in der
Zeichnung, sind die Querlagen der Anbauteile mit ihm gestreckt.

Die Albatros D. III folgt ihrer eigenen Dreiseitenansicht: Rumpfschnitte oben rund mit geraden Seiten
und flachem Bogen unten, ein stumpfer, runder Spinner im Ring der Motorhaube, zwei MG über dem Motor,
der Auspuff rechts, das Wasserrohr vom Motor zur oberen Tragfläche und der Kühler als schwarzes Feld in
der oberen Tragfläche rechts der Mitte. Kühler am Rumpf hat sie nicht mehr.
Die Spanndrähte folgen der Vorderansicht: je Feld und Seite ein Kreuz.

ROTATE gibt es im Original nicht; dafür ist das Textfeld schmaler und eine Zeile höher. In hoher
Auflösung werden Himmel, Boden, Landschaft und Flugzeug 4-fach gerechnet; Rahmen, Knöpfe, Text und Mauszeiger
bleiben die Originalgrafik, vergrößert.

### Bildbetrachter
| Taste | Wirkung |
|---|---|
| Pfeil links/rechts, Linksklick | Bild wechseln |
| Pfeil hoch/runter | Palette wechseln |
| P | passende Palette wiederherstellen |
| Leertaste oder Enter | Übersicht oder Einzelbild (nur BMP) |
| Bild auf/ab | Einzelbild wechseln |
| Mausrad | Einzelbild vergrößern |
| Q | Datei aus Volume oder lose Datei |
| H | Infozeile ein/aus |
| Rechtsklick | zurück |

Ein "?" hinter der Palette heißt: Die Zuordnung ist eine Annahme.

### 3D-Betrachter (F3)
| Taste | Wirkung |
|---|---|
| Maus ziehen | drehen |
| Mausrad | zoomen |
| Pfeil links/rechts | Modell wechseln |
| Pfeil hoch/runter | Detailstufe |
| D | Drahtgitter |
| R | Auflösung 320x200 oder 4-fach |
| A | automatisch drehen |
| S | Tragwerk heil oder gebrochen |
| P | Propellerphase |
| V | Abzeichen |
| 1 bis 6, Klick auf Farbfeld | Farbe einer Lackierzone wählen |
| Rechtsklick auf Farbfeld | diese Zone zurücksetzen |
| Rücktaste | alle Zonen zurücksetzen |
| Q | Datei aus Volume oder lose Datei (FOKD7) |
| Pos1 | Ansicht zurücksetzen |
| H | Einblendungen ein/aus |

Leere Farbfelder bedeuten: Das Modell hat diese Lackierzone nicht.

## Kommandozeile
```
redbaron.exe --export-images <Ordner>
redbaron.exe --render-model FOKDR1 bild.png
redbaron.exe --render-model ALBA_D3 bild.png --yaw 150 --pitch 30 --detail 4 --schaden 1
redbaron.exe --render-screen menue bild.png --maus 100 106
redbaron.exe --render-screen einzel bild.png --maus 200 125 --klick
redbaron.exe --render-screen grafik bild.png --maus 70 32 --klick     (GRAPHICS OPTIONS, Hauptschalter geklickt)
redbaron.exe --render-screen flugzeugwahl bild.png --maus 150 78
redbaron.exe --render-screen asse bild.png 21 --maus 0 199      (Listenplatz 21 gewählt)
redbaron.exe --render-screen ass bild.png 0                     (Flugzeuge von Ass 0 in ACE.DAT)
redbaron.exe --render-screen flugzeuge bild.png "Fokker Dr. I"
redbaron.exe --render-screen flugzeuge bild.png "Spad 7" --zonen 99 96 99 99 98 98 --kamera 0.706 1.56 -0.01 0.32 0.164 148.6 0.126 -0.177
redbaron.exe --render-screen flugzeuge bild.png "Fokker D. VII" --abzeichen 0   (mit Udets "LO"; -1 = keins)
redbaron.exe --render-screen flugzeuge bild.png "Fokker Dr. I" --hoch            (1280x800)
redbaron.exe --render-screen flugzeuge bild.png "Spad 7" --drehung 88.74          (wie ps_004 gedreht)
redbaron.exe --render-screen flugzeuge bild.png "Spad 7" --ohne-landschaft
redbaron.exe --render-screen flugzeuge bild.png "Albatros D. II" --waagrecht   (waagrecht statt auf dem Sporn)
redbaron.exe --render-screen flugzeuge bild.png "Spad 7" --original-himmel   (blasser Himmel des Originals)
redbaron.exe --render-screen flugzeuge bild.png "Spad 7" --256-farben        (Farbnummern statt Echtfarben)
redbaron.exe --render-screen flugzeuge bild.png "Albatros D. III" --original-modelle
redbaron.exe --render-screen cockpit bild.png --hoch                             (Blick aus dem Cockpit)
redbaron.exe --render-screen cockpit bild.png --hoch --blick -85 -50 2           (85 Grad nach rechts, 50 nach unten, 2-fach: Kompass)
redbaron.exe --render-screen cockpit bild.png --hoch --taste E 4 --taste D 1     (Motor 4 Sekunden an, dann Knüppel rechts)
redbaron.exe --render-screen flugzeuge bild.png "Fokker Eindecker" --zoom 2.5     (wie mit dem Mausrad)
redbaron.exe --render-motor innen motor.wav          (Motorklang, 10 Sekunden; innen oder aussen)
redbaron.exe --render-motor innen motor.wav --knoepfe     (dazu MG und Blip)
redbaron.exe --render-screen cockpit bild.png --hoch --taste E 4 --mg 0.01     (Mündungsfeuer)
redbaron.exe --dump-model ALBA_D3                    (Modell als Text: Bauteile, Punkte, Flächen)
redbaron.exe --render-screen flugzeuge bild.png "Spad 7" --welt 633.5 319.8 136.2 -2.3827 132.3 678.7
                 (Landschaftskamera: Auge x y z, Blickrichtung, Brennweite, Abstand zum Drehpunkt)
redbaron.exe --help
```
In den Spieleordner schreibt das Programm grundsätzlich nicht.

## Weitere Dokumente
- [docs/FORMATE.md](docs/FORMATE.md): Dateiformate
- [docs/OFFEN.md](docs/OFFEN.md): Annahmen und offene Punkte
