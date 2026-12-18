// ACE.DAT (Asse) und APLANE.DAT (Flugzeuge der Asse) fuer VIEW AIRPLANES / Famous Aces.
// Aufbau aus den Dateien erschlossen, siehe docs/FORMATE.md.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "formats/bytes.h"

namespace rb {

struct AcePlane {
    // Flugzeugnummer wie in der Laufbahntabelle von ACE.DAT. Belegt durch die Texte: 0..11 sind die
    // alliierten Jaeger, ab 18 die deutschen, jeweils in der Reihenfolge von FIGHTER.DAT
    // (siehe fighterIndex).
    std::uint8_t type = 0;
    std::vector<std::string> lines; // Text, eine Zeichenkette je Zeile der Datei
};

struct Ace {
    std::uint8_t side = 0;   // 0 deutsch, 1 alliiert
    std::uint8_t nation = 0; // ANNAHME: 0 Deutschland, 1 Britannien, 2 Frankreich, 4 Kanada, 5 USA
    std::uint8_t kills = 0;
    std::string name;        // "Manfred von Richthofen"
    std::string shortName;   // "von Richthofen", fuer den Titel "VON RICHTHOFEN'S PLANES"
    std::array<std::string, 7> bio;   // Lebenslauf, Zeilen der Datei (auch leere)
    std::array<std::string, 2> taunt; // "You're facing off against ..."
    std::vector<AcePlane> planes;     // aus APLANE.DAT
};

// ACE.DAT: Datensaetze zu 1 + 92 Byte, jeder beginnt mit 0xFE (u8 Seite, u8 Nation, u8 Abschuesse,
// u16 Position des Textblocks, Rest Laufbahn), danach 0xFD und die Textbloecke mit je genau 11
// nullterminierten Zeichenketten. APLANE.DAT: je Ass eine u16-Position (ab Ende der Tabelle), je
// Flugzeug ein Byte Flugzeugnummer, nullterminierte Zeilen, 0xFD; ein weiteres 0xFD beendet das Ass.
std::vector<Ace> parseAces(ByteView aceDat, ByteView aplaneDat);

// Eintrag in FIGHTER.DAT zur Flugzeugnummer, -1 wenn es keinen gibt. Nummern 12..17 sind keine
// Jaeger (ANNAHME: die alliierten Zwei- und Mehrsitzer).
int fighterIndex(std::uint8_t type);

// Reihenfolge der Liste wie im Original (ps_017 bis ps_022): erst die deutschen, dann die
// alliierten Asse, je Seite nach Abschuessen absteigend. Belegt ist auch die Reihenfolge bei
// Gleichstand (Lothar vor Boelcke, MacLaren vor Guynemer): Sie entsteht durch Auswahlsortieren, das
// bei gleichen Werten den letzten nimmt und tauscht.
std::vector<std::size_t> aceListOrder(const std::vector<Ace>& aces);

} // namespace rb
