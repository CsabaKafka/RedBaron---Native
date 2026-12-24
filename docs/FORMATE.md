# Dateiformate

Alle Zahlen Little Endian. u8/u16/u32 ohne, s16 mit Vorzeichen. Grundlage ist die
Beschreibung des Auftraggebers; Ergänzungen aus eigener Prüfung an den Daten sind mit
**[geprüft]** gekennzeichnet. Ungeklärtes steht in [OFFEN.md](OFFEN.md).

## Container: VOLUME.RMF und VOLUME.001 bis .007
`VOLUME.RMF`: 4 Byte überspringen, u16 Anzahl Volumes, dann je Volume: char[13] Name
(nullterminiert), u16 Anzahl Einträge, je Eintrag u32 Hash und u32 Offset.
VOLUME.008 ist eingetragen, hat 0 Einträge und existiert nicht. Das ist normal.

Am Offset in der Volume-Datei: char[13] Dateiname, u32 Größe, dann die Daten.
Ergebnis: 319 Einträge, 316 verschiedene Namen. Der Hash wird nicht gebraucht.

- **[geprüft]** Doppelt sind SIMSNDS.SNG (3-mal) und PROMOTE.SNG (2-mal), inhaltsgleich.
- **[geprüft]** 17 lose Dateien gibt es auch im Volume, alle mit anderem Inhalt (u. a.
  HEADS.BMP, FOKD7.TBL, FOKD7.CLG, PTPLANE.TBL).

## Chunks (PAL, SCR, BMP, FNT)
char[3] Kennung + ':', u32 Größe. Ist Bit 31 der Größe gesetzt, ist es ein Behälter: nur den
Kopf überspringen und direkt danach weiterlesen.

Gepackte Daten: u8 Verfahren, u32 entpackte Größe, Daten.

| Verfahren | Bedeutung |
|---|---|
| 0 | unkomprimiert |
| 1 | RLE: Byte c; `c & 0x80` → nächstes Byte (c & 0x7F)-mal, sonst c Bytes kopieren |
| 2 | LZW |

**[geprüft]** In allen SCR, BMP und FNT kommt nur Verfahren 2 vor.

### LZW
Bits LSB-first, Codebreite 9 bis 12, Code 256 = Reset, erster neuer Code = 257.

```
reset: tabelle = 0..255 einzelne Bytes, 256 reserviert; breite=9; cur=leer; voll=false; block=0
schleife bis Zielgröße erreicht:
  c = lies(breite); block += breite; wenn block >= breite*8: block -= breite*8
  wenn c == 256: wenn block > 0: überspringe (breite*8 - block) Bits; reset; weiter
  e = (c >= tabellengröße) ? cur + cur[0] : tabelle[c]
  ausgabe += e
  neu = cur + e[0]
  wenn länge(neu) >= 2 und nicht voll:
    wenn tabellengröße == 4096: voll = true
    sonst: neu anhängen; wenn tabellengröße == 2^breite und breite < 12: breite++, block=0
  cur = e
```
Das Überspringen der Bits nach Code 256 ist wichtig, sonst wird der Rest zu Datenmüll.

## PAL
Chunk VGA: 256 x RGB, je 0..63. Umrechnung: wert*255/63. Nicht gepackt.

## SCR (Vollbild) und BMP (Dynamix-Format, kein Windows-BMP)
SCR: immer 320x200, Chunks BIN und VGA. BMP: Chunk INF = u16 Anzahl n, u16 Breite[n],
u16 Höhe[n], danach BIN und VGA oder AMG. Alle Einzelbilder liegen hintereinander in einem
gemeinsamen Pixelstrom.

- BIN: 4 Bit je Pixel = untere Hälfte des Farbindex, oberes Nibble zuerst.
- VGA: 4 Bit je Pixel = obere Hälfte, gleiche Reihenfolge.
- AMG statt VGA (nur SE-PICT1, SE-PICT2, SE-PICT5, SIMEND.BMP): 1 Bit je Pixel, MSB zuerst,
  Farbindex = (Bit << 4) | BIN-Nibble.

Die lose Datei INSTALL.SCR ist **[geprüft]** eine Batchdatei und kein Bild.

### Paletten
Gleicher Grundname, falls vorhanden. Sonst CREDIT.SCR → CREDITS.PAL, HEADS.BMP → PS.PAL,
Cockpit, Instrumente, Explosionen und 3D-Modelle → BARON.PAL. Weitere Zuordnungen sind
Annahmen, siehe OFFEN.md.

### Menübausteine [geprüft an Screenshots]
Im Hauptmenü und in FLY SINGLE MISSION erscheinen Bilder aus PARTS.BMP unverändert, Farbindex 0
durchsichtig, teils waagerecht gespiegelt: 5 Wappenscheibe, 6 Seitenteil des Titelschilds,
7 Spitze unten, 8 und 9 Leistenenden, 10 Trennlinie (224x2). Bild 0 aus ESNTL.BMP (gleich
PARTS.BMP Bild 0) ist der Mauszeiger, die Spitze liegt links oben. Die Positionen stehen in
`app/menu.cpp`.

## FNT
Chunk FNT: u8 0xFF, u8 maxBreite, u8 Höhe, u8 Grundlinie, u8 erstesZeichen, u8 Anzahl,
u16 Datengröße, dann gepackte Daten. Entpackt: u16 Offset[Anzahl], u8 Breite[Anzahl], Bitmaps.
Offsets zählen ab Beginn der Bitmaps. 1 Bit je Pixel, MSB zuerst, je Zeile (Breite+7)/8 Bytes.

## TBL (3D-Modelle)
Gilt für Einzelmodelle: erstes u16 == 8 und die folgenden 6 Byte alle 0, außer SMOKE.TBL.
Das sind 29 Modelle aus den Volumes und 5 lose Dateien (FOKD8, HALBD2, NIEU11, NIEU28,
SIEMENS), zusammen 34. FOKD7 liegt doppelt vor. Sammlungen mehrerer Objekte (PTPLANE, TERR1-5,
MISC) siehe unten; BALLOON, EXPLO, FLAK und SMOKE sind noch nicht untersucht. Offsets zählen ab
Dateianfang.

| Offset | Inhalt |
|---|---|
| 0x08 | u8 Maßstab: Punkte mal 2^n ergeben Welteinheiten **[geprüft]** (Flugzeuge 0; siehe Sammlungen) |
| 0x09 | u8 Art (ungedeutet) |
| 0x0C | u16 Radius |
| 0x14 | u16 Anzahl Detailstufen |
| 0x16 | u16 Offset der Detailtabelle |

- **Detailtabelle**, je 6 Byte: u16 Schwelle (3..255), u8 Kennbyte, u8 Anzahl Bauteile,
  u16 Offset. Letzter Eintrag = feinste Stufe. **[geprüft]** Alle Flugzeuge haben 4 Stufen, nur
  ZEPPELIN hat 3. Kennbyte bei Flugzeugen immer 0x40; 0x00 bei flachen Bodenflächen (Flugplatz
  in PTPLANE), 0x80 kommt in TERR1-5 vor (Bedeutung offen, wird abgewiesen).
- **Bauteil**, 10 Byte: s16 Schadensgruppe (-1 = keine), u8 unbekannt, u8 Anzahl Punkte,
  u16 Offset Punkte, u8 Anzahl Flächengruppen, u8 unbekannt, u16 Offset Flächengruppen.
  - **[geprüft]** Die Flächengruppen eines Bauteils sind **Alternativen**: Es gilt immer nur eine.
    Die "Schadensgruppe" ist die Nummer des Schalters, der sie auswählt:

    | Schalter | Bedeutung | Beleg |
    |---|---|---|
    | -1 | kein Schalter, Gruppe 0 gilt | bei BE2, BRISTOL, DH4, MORANE, RE8 gibt es eine zweite Gruppe mit verbogener Geometrie |
    | 0 | Propellerphase | immer 2 Gruppen, beim ZEPPELIN 4 |
    | 1 | Tragwerk: 0 = heil, 1 = gebrochen | obere Tragfläche flach bzw. steil hochgeklappt, Streben senkrecht bzw. schräg |
    | 2 | Kennzeichen einzelner Asse | 1 bis 4 Gruppen; je Ass-Flugzeug gerendert und mit ps_028 bis ps_074 verglichen, z. B. FOKE3 0 = Udets Streifen, FOKD7 0 = Udets "LO", 1 = Degelows Hirsch, 2 = Bertholds Schwert. VIEW AIRPLANES zeigt keine Gruppe (ps_075 bis ps_096) |

    Zeichnet man alle Gruppen zugleich, erscheinen heile und gebrochene Tragfläche doppelt.
    Die Flächenzahlen in den Prüfwerten zählen alle Gruppen mit.
- **Punkte**: je 3 x s16 (x = quer, y = längs, Nase bei +y, z = oben). Enthält auch Normalen.
- **Flächengruppe**, 7 Byte, direkt hintereinander:
  - Typ 0: u8 0, u8 Anzahl Flächen, u8 unbekannt, u16 Offset Flächen, 2 Byte unbekannt
  - Typ 1 (gefüllter Kreis): u8 1, u16 Radius, u8 Punktindex, u8 Farbe, 2 Byte unbekannt
- **Fläche**, 8 Byte: u8 Flags (0x80/81/A0/A1, vereinzelt 00), u8 Farbe1, u8 Farbe2, 2 Byte
  (vermutlich EGA-Farben), u8 Normalenindex, u16 Offset Indexliste.
  - Indexliste: u8-Punktindizes bis 0xFF. 2 Punkte = Linie, ab 3 = Polygon.
  - Flag Bit 0: Normalenindex gültig, zeigt in die Punktliste des Bauteils, Länge 2048. Die
    Normale ist gleich MINUS Kreuzprodukt (p1-p0)x(p2-p0) und zeigt nach außen. Damit werden
    Rückseiten ausgeblendet. Ohne Bit 0 ist die Fläche beidseitig sichtbar.
  - **[geprüft]** Bei einigen Flächen liegen die ersten drei Punkte auf einer Geraden. Deshalb
    immer die gespeicherte Normale verwenden und nie selbst berechnen.
  - **[geprüft]** Einzelne Polygone sind konkav oder nicht ganz eben.

### Sammlungen (PTPLANE, TERR1-5, MISC) **[geprüft]**
- **Verzeichnis** am Dateianfang: je Objekt u16 Offset, u16 Segment (ein DOS-Zeiger). Es reicht
  bis zum ersten Objekt (kleinstes Segment mal 16). Basis eines Objekts = Segment mal 16; alle
  Offsets darin (Kopf, Detailtabelle, Bauteile, Flächen) zählen ab dieser Basis. Der Kopf liegt
  bei Basis + Offset und ist wie bei den Einzelmodellen aufgebaut (Einzelmodell = Basis 0,
  Offset 8). Leere Objekte haben 0 Detailstufen.
- Maßstab (Kopfbyte 0) in PTPLANE: Hügel 7, Flugplatz 2, Turm 1, Hangars, Fahne, Bäume und
  Schatten 0.
- **PTPLANE.TBL** (Landschaft von VIEW AIRPLANES), 32 Einträge: 0, 4, 11 leer; 1 bis 3 Hügel
  (Farben 112 bis 116); 5, 6 und 7 Hangars, 8 Fahne auf einem Sockel (Schalter 0: Gruppe 0
  deutsch, Gruppe 1 britisch; bei den Hangars die Dachfarbe); 9 Flugplatz (Bodenflächen 44, 127,
  125); 10 Turm auf Stelzen; 12 Baumgruppe (Stämme und Kreise als Kronen); 13 bis 31 schwarze
  Flugzeugschatten (in der WLD nicht verwendet).
- TERR1-5 und MISC: In TERR4 und MISC passen einzelne Objekte nicht zu diesem Aufbau (siehe
  OFFEN.md).

## WLD (Aufstellung einer Landschaft) **[geprüft]**
Je Objekt 20 Byte: u32 Objektnummer (Index im Verzeichnis der gleichnamigen TBL), u32 Drehung um
die Hochachse (2^32 = voller Kreis, gegen den Uhrzeigersinn; Richtung an den Baumgruppen geprüft), s32 x, y, z. Welt: x, y waagerecht,
z oben, Boden bei z = 0; Modellpunkte mal 2^Maßstab, gedreht, plus Position. PTPLANE.WLD hat 18
Objekte: Flugplatz (−5632, 1024), vier Hangars (Objekt 6) bei x = 1224 und y = 4096, 2048, 0,
−2048, Hangar 5 bei (−3300, −5150), Fahne (−124, −4991), Turm (−1423, 6838), sechs Baumgruppen
in 5000 bis 21000 Einheiten Entfernung und vier Hügel 280000 bis 470000 Einheiten entfernt. Die Größen von TERR1-5.WLD sind
Vielfache von 20.

## CLG (Lackierung, gehört zur gleichnamigen TBL)
6 x u16 Anzahl, danach 6 Listen mit u16-Offsets. Offset + 8 = Position eines Flächensatzes in
der TBL. Die 6 Zonen haben in der TBL die Platzhalterfarben C2, FF, CE, D3, F3, E0.

**[geprüft]** 22 der 34 Modelle haben eine CLG. Die lose FOKD7.CLG gehört zur losen FOKD7.TBL:
TBL und CLG immer aus derselben Quelle laden. Ohne CLG sind AVIATIK, BE2, BRISTOL, DH4, FE2,
GOTHA, HANDLEY, JUNKER, RE8, ROLAND, RUMPLER und ZEPPELIN.

## FIGHTER.DAT und FTEXT.DAT (VIEW AIRPLANES)
Lose Datei und Volume unterscheiden sich: lose 22 Flugzeuge (497 Byte), Volume 17 (367 Byte).
Namen in der losen Datei mit Leerzeichen („Airco D. H. 2“), im Volume ohne („Airco D.H.2“).

**FIGHTER.DAT** **[geprüft]**: n Einträge zu 9 Byte, danach n nullterminierte Namen.
- u16 Position des Namens, gezählt ab Ende der Tabelle (n·9)
- u8 Bauart, vermutlich 0 Doppeldecker, 1 Dreidecker, 2 Eindecker, 3 Druckpropeller
- u8 Monat und u8 Jahr − 1900 der Einführung (Byte 3 und 4) **[geprüft]** als Sortierschlüssel der
  Liste in VIEW AIRPLANES (ps_075 bis ps_096); ANNAHME: Monat ab 0 = Januar
- 4 Byte ungedeutet
- n steht nicht in der Datei. Die Namensliste hat eine andere Reihenfolge als die Tabelle.

**FTEXT.DAT** **[geprüft]**: n u16-Positionen, gezählt ab Ende der Tabelle (n·2), danach die
Texte in ASCII. 0 trennt Zeilen; ein Text reicht bis zum nächsten Textanfang. Gleiche Reihenfolge
wie die Tabelle in FIGHTER.DAT. Das Original ignoriert die Zeilenenden und bricht neu um (ps_004).

## ACE.DAT und APLANE.DAT (Famous Aces)
Lose 25 Asse (ACE.DAT 13135 Byte), Volume 19. Die losen Dateien gehen vor.

**ACE.DAT** **[geprüft]**: n Datensätze zu 93 Byte, jeder beginnt mit 0xFE; danach 0xFD und der
Textteil. n steht nicht in der Datei, es ist die Zahl der 0xFE-Datensätze.
- u8 Seite (0 deutsch, 1 alliiert), u8 Nation (ANNAHME: 0 D, 1 GB, 2 F, 4 Kanada, 5 USA),
  u8 Abschüsse, u16 Position des Textblocks (ab dem Byte nach 0xFD)
- 87 Byte Laufbahn, vermutlich Paare (Einheit, Flugzeugnummer) je Monat, 0xFF = keine Angabe,
  am Ende 7 Byte ungedeutet (Daten?)
- Textblock: genau 11 nullterminierte Zeichenketten: Name, Kurzname (für den Titel „VON
  RICHTHOFEN'S PLANES“), 7 Zeilen Lebenslauf (auch leere), 2 Zeilen für den Dogfight
- Porträt: Bild n in HEADS.BMP (lose Datei mit 27 Bildern, belegt an Richthofen 0, Udet 1,
  Hawker 15, Dallas 24; die Volume-HEADS.BMP hat nur 21)

**APLANE.DAT** **[geprüft]**: n u16-Positionen (ab Ende der Tabelle), gleiche Reihenfolge wie
ACE.DAT. Je Ass Flugzeuge aus u8 Flugzeugnummer, nullterminierten Zeilen und 0xFD; ein weiteres
0xFD beendet das Ass.

**Flugzeugnummer**: 0..11 die alliierten Jäger, 18..27 die deutschen, jeweils in der Reihenfolge
der Tabelle in FIGHTER.DAT (deutsch: Nummer − 6). Belegt durch alle Texte in APLANE.DAT (z. B.
Mannock 2 = Nieuport 17, 6 = S.E.5a; Richthofen 20 = Albatros D.III). ANNAHME: 12..17 sind die
alliierten Zwei- und Mehrsitzer.

**Reihenfolge der Liste** (ps_017 bis ps_022): erst deutsch, dann alliiert, je Seite Auswahlsortieren
nach Abschüssen absteigend, bei Gleichstand gewinnt der letzte gleiche Wert. Erklärt beide
Gleichstände der Screenshots.

**Lackierung der Ass-Flugzeuge**: nicht in diesen Dateien. Quelle noch unbekannt; vorerst aus den
Screenshots ps_028 bis ps_074 gemessen (`src/app/aceliveries.h`). Ebenso die Horizontzeile je Ass.

## SNG und SXCODE2.OVL (Klänge für AdLib)

Beide sind Behälter `SSM:` mit gepackten Teilen (Verfahren, Größe, Daten wie bei den Chunks).

**SIMSNDS.SNG** **[geprüft]**: 30 Teile `SNG:`, je ein Klang, dazu `INF:` (60 Byte, Bedeutung offen). Klang entpackt: `84 00`,
dann je Gerät eine Nummer (0 = AdLib, 0x0C = MT-32, 0x12 = PS/1, 0x13 = PC-Lautsprecher) und Spuren zu 6 Byte (u8 0,
u8 Kennung, u16 Anfang, u16 Länge), beendet mit `FF`; am Ende der Liste noch ein `FF`. Der Anfang zählt ab Byte 2.
Spur: u8 Kanal, u8 Stimmen, danach Ereignisse wie in MIDI mit Wartezeit davor (`F8` = lange Pause), laufender Status, Ende `FC`.
Klang 2 = Motor aus dem Cockpit (Klangfarbe 4, Note 24, Anschlag 64), Klang 3 = Motor von außen (Klangfarbe 5, Note 24,
Anschlag 127), beide als Dauerton ohne Loslassen. Klang 1 = Schuss des eigenen MG (Klangfarbe 3, Note 14, Anschlag 127, nach
6 Takten losgelassen; ANNAHME: 60 Takte je Sekunde).

**SXCODE2.OVL** **[geprüft, soweit benutzt]**: Tontreiber und Klangfarben je Gerät. `ADL:` = Treiber für AdLib (Kennung `06 adldrv` ab
0x09); Tabelle der Frequenzzahlen ab 0x22A (u16, 48 je Oktave, also Viertel-Halbtöne), Pegeltabelle ab 0x624 (64 Byte).
`003:` = Klangfarben: 19 Byte Kopf ab `89`, 48 Klangfarben, `AB CD`, weitere 48. Klangfarbe (28 Byte): zweimal 13 Byte (Modulator,
Träger): KSL, Vielfaches, Rückkopplung, Anstieg, Haltepegel, Halten, Abfall, Ausklang, Dämpfung, Tremolo, Vibrato, KSR,
Phasensteuerung (0 = addieren); dann zwei Wellenformen.

Lautstärke: Pegel = ((Tabelle[Kanal/2]+1) · (Tabelle[Anschlag/2]+1) >> 6) − 1; Dämpfung des Trägers = 63 − Pegel · (63 − Dämpfung) / 63.
Tonhöhe: Schritt = 4 · Note + (Bend − 8192) / 171, Oktave = Schritt / 48 − 1.

## RBM (eigenes Format, keine Originaldaten)
Texturierte Modelle, erzeugt aus den Blender-Modellen des Nutzers: Flugzeuge in `modelle/<TBL-Name>.rbm`,
Objekte der Landschaft in `modelle/PTPLANE-<Objektnummer>-<Seite>.rbm` (Seite wie Schalter 0: 0 deutsch,
1 alliiert; Ursprung und Achsen wie das Originalobjekt, im Spiel 64 Einheiten je Meter). Die Dateien schreibt
`export_redbaron.py` im Ordner des jeweiligen Blender-Modells. Leser: `formats/rbm.*`. Meter, x rechts, y zur
Nase, z oben. Alles liegt ohne Lücken hintereinander, die Dateigröße muss genau zum Kopf passen.

| Inhalt | Aufbau |
|---|---|
| Kopf | char[4] „RBM1“, u32 Anzahl Teile, Werkstoffe, Gruppen, Drähte, Ecken, Eckennummern, u32 Breite und Höhe der Textur (Zweierpotenz bis 8192), u32 Anzahl Stellungen, u32 Summe ihrer Ecken, u32 Summe ihrer Drähte |
| Teil | char[24] Name, f32[3] Drehpunkt (Propeller, Räder, Ruder), f32[3] Drehachse (Länge 1, Rechtsschraube; 0 = fest), f32 Ausschlag im Bogenmaß (Zeiger: vom ersten bis zum letzten Skalenwert; 0 = dreht rundum). Das Teil `Pilotenauge` hat keine Flächen, sein Drehpunkt ist der Augpunkt der Cockpitsicht. Teile namens `MG` oder `MG_…` (je Waffe eins) zeigen an ihrem vordersten Rand das Mündungsfeuer |
| Werkstoff | u8 R, G, B (sRGB), u8 Kennbyte: Bit 0 = Farbe aus der Textur |
| Gruppe | u32 Teil, u32 Werkstoff, u32 erste Eckennummer, u32 Anzahl (beide durch 3 teilbar) |
| Draht | u32 Teil, u32 Werkstoff, f32[3] Anfang, f32[3] Ende, u32 Verschattung (0 bis 255, wie bei den Ecken) |
| Ecken | erst alle Lagen f32[3], dann alle Normalen s16[3] (/32767), dann alle UV u16[2] (/65535, v nach oben), dann alle Verschattungen u8 (Anteil des freien Himmels, 255 = im Freien; bisher nur im Innenraum gerechnet) |
| Eckennummern | u32, je drei ein Dreieck, von außen gesehen gegen den Uhrzeigersinn |
| Stellungen | Endlagen der Steuerung. Erst alle Köpfe: char[24] Name (`Verwindung+`, `Verwindung-`, `Hoehenruder+`, `Hoehenruder-`, `Seitenruder+`, `Seitenruder-`; + = Rolle rechts, gezogen, Seitenruder rechts), u32 Anzahl Ecken, u32 Anzahl Drähte. Dann alle Ecken: u32 Ecke, f32[3] Weg gegen die Ruhelage. Dann alle Drähte: u32 Draht, f32[3] Weg des Anfangs, f32[3] Weg des Endes |
| Textur | 256 × u8 R, G, B, danach Breite × Höhe u8 Farbnummern, oberste Zeile zuerst |
