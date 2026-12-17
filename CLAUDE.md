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
- `src/render` Framebuffer, Text, Rasterizer, ohne SDL
- `src/app` Bildschirme (ohne SDL), Kommandozeile, `main.cpp` mit SDL3
- `tests` doctest: `synthetisch` ohne, `originaldaten` mit Spieldaten
- `tools` Hilfsskripte zum Prüfen

## Stand
Stufe 1 in Arbeit.
