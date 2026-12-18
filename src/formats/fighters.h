// FIGHTER.DAT (Flugzeugliste) und FTEXT.DAT (Beschreibungen) fuer VIEW AIRPLANES.
// Aufbau aus den Dateien erschlossen, siehe docs/FORMATE.md.
#pragma once
#include <array>
#include <string>
#include <vector>

#include "formats/bytes.h"

namespace rb {

struct Fighter {
    std::string name;   // wie im Titel angezeigt, z. B. "Spad 7"
    std::uint8_t design = 0; // ANNAHME: 0 Doppeldecker, 1 Dreidecker, 2 Eindecker, 3 Druckpropeller
    // Byte 3..8 des Eintrags. Byte 3 und 4: Einfuehrung, Monat und Jahr - 1900 (belegt als
    // Sortierschluessel, siehe fighterListOrder; ANNAHME: Monat ab 0 = Januar). Rest offen.
    std::array<std::uint8_t, 6> values{};
    std::string text;   // Beschreibung; die Zeilenenden der Datei sind durch Leerzeichen ersetzt
};

// FIGHTER.DAT: n Eintraege zu 9 Byte (u16 Namensposition ab Ende der Tabelle, u8 Bauart, 6 Byte),
// danach n nullterminierte Namen. n steht nicht in der Datei: ANNAHME, n ist die einzige Zahl, bei
// der die Namensliste genau n Namen enthaelt und alle Positionen auf einen Namensanfang zeigen.
// FTEXT.DAT: n u16-Positionen ab Ende der Tabelle, Texte mit 0 als Zeilenende. Ein Text reicht bis
// zum naechsten Textanfang oder Dateiende.
std::vector<Fighter> parseFighters(ByteView fighterDat, ByteView ftextDat);

// Reihenfolge der Flugzeuge einer Seite in VIEW AIRPLANES. Belegt (ps_075 bis ps_096): Auswahl-
// sortieren nach Einfuehrung (Jahr * 12 + Monat) aufsteigend, bei Gleichstand gewinnt der erste
// Eintrag; die Tauschschritte erklaeren den einzigen Gleichstand (Sopwith Pup vor Nieuport 17).
// indices: Eintraege der Seite in Tabellenreihenfolge.
std::vector<std::size_t> fighterListOrder(const std::vector<Fighter>& fighters, std::vector<std::size_t> indices);

} // namespace rb
