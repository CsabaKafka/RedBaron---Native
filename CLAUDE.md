# Red Baron Native

Private, originalgetreue Neuimplementierung von Red Baron (Dynamix, 1990) als natives
Windows-11-Programm ohne DOSBox. Liest die Originaldateien zur Laufzeit aus der GOG-Installation.

## Regeln
- Spieldaten: `F:\Red Baron - Neu`. **NUR LESEN**, dort nie etwas ändern oder anlegen.
- Keine Originaldaten und keine daraus exportierten Bilder ins Repository.
- Keinen Code aus ScummVM oder anderen Projekten übernehmen. Grundlage ist `docs/FORMATE.md`.
- Nichts erfinden: Unbelegtes im Code und in `docs/OFFEN.md` als `ANNAHME` markieren.
- Dateien mit Bereichsprüfung lesen (`formats/bytes.h`). Defekte Daten → `FormatError`, kein Absturz.
- Prüfwerte in `tests/test_gamedata.cpp` sind vorgegeben: bei Abweichung den Code korrigieren.
- Exportierte Bilder selbst ansehen, bevor etwas als fertig gilt.
- Immer nur die beauftragte Stufe umsetzen. Mit dem Nutzer Deutsch sprechen.

## Bauen und testen
CMake liegt unter `C:\Program Files\CMake\bin`.
```
cmake --preset default
cmake --build --preset release
ctest --preset release
```

## Struktur
- `src/formats` Dateiformate, ohne SDL
- `src/render` Framebuffer, Text, Rasterizer, Menüelemente, ohne SDL
- `src/app` Bildschirme (ohne SDL), Kommandozeile, `main.cpp` mit SDL3
- `tests` doctest: `synthetisch` ohne, `originaldaten` mit Spieldaten
- `tools` Hilfsskripte zum Prüfen

## Stand
Stufe 1 fertig (17.12.2026): Formatleser, Bildbetrachter, Flugzeugbetrachter, Kommandozeile, Tests.
18.12.2026: Hauptmenü und FLY SINGLE MISSION nach den DOSBox-Screenshots in `referenz/` pixelgenau
nachgebaut (`render/menustyle.*`, `app/menu.cpp`), Bildbetrachter auf F2. VIEW AIRPLANES nach
`ps_004` (`app/airplanes.cpp`, `formats/fighters.*`, Bodenszene in `render/raster.cpp`), eigener
3D-Betrachter auf F3. VIEW AIRPLANES hat auf Wunsch des Nutzers einen Knopf ROTATE (Textfeld dafür
schmaler). Davor der Auswahldialog VIEW WHOSE AIRPLANES? (ps_015, PS.PAL); Horizont und Anfangsdrehung
gehören zur Seite, nicht zum Flugzeug. Famous Aces: Liste `app/aces.cpp` (ps_017–022, pixelgenau),
Formate `formats/aces.*`, Ass-Flugzeuge über `makeAceViewer` (ps_023–074), Lackierung und
Horizont je Ass gemessen in `app/aceliveries.h`. Der Nutzer liefert je Flugzeug Screenshots (Fokker Eindecker als erstes, 9 Bilder) (`referenz/`, Name steht im Titel);
daraus Lackierung, Schattierung, Kamera und Wirkung der Pfeilraute ableiten. 18./19.12.: auf Wunsch
hohe Auflösung, Echtfarben, dunklerer Himmel, Landschaft aus PTPLANE.TBL/.WLD und verfeinerte Modelle
der deutschen Flugzeuge (`render/mesh.cpp`). 21.12.: Menü GRAPHICS OPTIONS (`app/graphics.cpp`, Taste G
überall) schaltet diese Darstellung statt der früheren Tasten R/H/F/M. Verfeinert gezeigt werden auf Wunsch
vorerst nur Albatros D. II und D. III (`kDetailedModels`); die übrigen kommen einzeln nacheinander hinzu,
für den Dr. I ist ein Kastenrumpf nach dem Original vorbereitet (`kBoxFuselage`). 21.12.: Fokker Eindecker nach
der Dreiseitenansicht des Nutzers verfeinert (`kVorlagen` in `render/mesh.cpp`: Maße aus dem Spiel, Formen aus der
Zeichnung; Vorlagen in `referenz/flugzeuge/<MODELL>/`). 22.12.: ebenso die Halberstadt D. II (`kHalbD2Schnitte`, Motor, Auspuff, MG), danach die Albatros D. II (`kAlbaD2...`) und D. III (`kAlbaD3...`). 23.12.: Fokker Eindecker in VIEW AIRPLANES
als texturiertes Blender-Modell des Nutzers (`modelle/FOKE3.rbm`, `formats/rbm.*`, `render/textured.*`; Quelle und Export im
Ordner des Fokker-Modells unter `Documents/Claude Code Projekte`), Flugverhalten soll später dem Original entsprechen. Dazu auf Wunsch eine Cockpitsicht (`app/cockpit.*`,
Knopf COCKPIT oder Taste C; Motor mit Taste E, Knüppel W/A/S/D, Seitenruder Y/X, Zeiger, Kompassrose: `app/motion.*`, innen und außen; Motorklang des Originals: `formats/sound.*`, `audio/*`, Ausgabe in `app/main.cpp`; Zoom außen mit dem Mausrad; 24.12.: Joystick und Pedale stufenlos, für alle Flugzeuge gemeinsam: `app/joystick.*`; Gas mit 1 bis 9, 0 und Schubregler, Standgas nach dem Anlassen; Blip-Knopf und MG mit Klang und Mündungsfeuer, ohne Geschosse). Grafikeinstellungen in `grafik.ini` neben der EXE. `referenz/` gehört dem
Nutzer und kommt nicht ins Repository; die Vergleichstests überspringen sich ohne sie. Stufe 2 (Menü für Grafik und Einstellungen, erste Version) vom Nutzer als fertig erklärt; Nummerierung wie in README.md. Stufe 3: 3D-Flugzeugmodelle verbessern und neu gestalten (läuft, die verfeinerten Modelle nach den Zeichnungen). Einteilung ab Stufe 4 vom Nutzer am 24.12.2026 neu festgelegt:
Stufe 4 Cockpits für alle flugfähigen Flugzeuge (läuft, zuerst die Fokker E. III), Stufe 5 Gebäude und Natur (Bäume usw.) verbessern und neu gestalten (begonnen mit dem Holzhangar),
Stufe 6 Gelände, Stufe 7 Fliegen, Stufe 8 Luftkampf, KI und Schäden, Stufe 9 Karriere, Missionen, Missionsrekorder und Mission Builder. Die Stufen 6 bis 9 jeweils erst auf ausdrücklichen Auftrag beginnen.

Bilder prüfen: `redbaron.exe --export-images` / `--render-model` / `--render-screen` in einen
Ordner außerhalb des Repositorys, dann `tools/kontaktbogen.py`.
