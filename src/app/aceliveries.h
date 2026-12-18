#pragma once
// Famous Aces: Lackierung und Horizont je Ass, gemessen an den Screenshots ps_028 bis ps_074
// (je Flugzeug eines Asses ein Bild, Reihenfolge wie die Liste der Asse).
#include <array>
#include <cstdint>

namespace rb {

// Lackierzonen 0..5 je Flugzeug eines Asses. Ass: Name aus ACE.DAT; type: Flugzeugnummer aus
// APLANE.DAT. Gemessen wie bei VIEW AIRPLANES: Kamera an Umriss und Schatten des Screenshots
// angepasst, dann je Zone die haeufigste Farbe unter ihren Pixeln. Das Original schattiert je
// Flaeche (mehrere Toene einer Farbreihe je Zone); hier traegt jede Zone ihren haeufigsten Ton.
// Zone 5 ist nur an der S.E.5a (Motorhaube) und der D.H.2 (Seite der Gondel) zu sehen; sie liegt vor
// Hangar und Baeumen und wurde deshalb ohne Ausblendung des Hintergrunds gemessen.
// Zone 2 ist die Oberseite des oberen Fluegels (vor Himmel, Hangar und Huegeln). Gemessen ohne
// Hintergrundmaske; als Hintergrund gilt, was an derselben Stelle in den meisten Screenshots mit
// gleichem Horizont steht. Kaum sichtbare, flach von der Seite gesehene Fluegel (Dreidecker,
// Fluegelspitzen) zeigt das Original im dunkelsten Ton der Farbreihe; das ist Schattierung und nicht
// die Farbe der Zone.
// ANNAHME: Nicht sichtbare Zonen tragen die haeufigste gemessene Farbe des Flugzeugs. Muster
// innerhalb einer Zone (Udets roter Streifen am Eindecker, Bishops blaue Streifen, das Rot an Balls
// S.E.5a) liefert nicht die Lackierung, sondern die Abzeichen-Gruppe (marking).
// Abzeichen: Schalter 2 waehlt eine Bauteilgruppe des Modells (Kennzeichen einzelner Asse, etwa
// Udets "LO" an der Fokker D. VII oder Voss' Herz). Je Bild mit jeder Gruppe und ohne gerendert und
// mit dem Screenshot verglichen, die knappen Faelle mit dem Auge geprueft. Ohne Abzeichen (-1) sind
// alle Ass-Flugzeuge, deren Screenshot keine der Gruppen zeigt, und alle Bilder von VIEW AIRPLANES.
struct AceLivery {
    const char* ace;
    int type;
    std::array<std::uint8_t, 6> zones;
    int marking; // Abzeichen-Gruppe des Modells (Schalter 2), -1 = keine
};
inline constexpr AceLivery kAceLiveries[] = {
    {"Manfred von Richthofen", 20, {35, 26, 35, 31, 26, 31}, -1}, // ps_028 Albatros D. III, Zone 5 nicht sichtbar
    {"Manfred von Richthofen", 23, {35, 26, 35, 31, 26, 31}, -1}, // ps_029 Albatros D. Va, Zone 5 nicht sichtbar
    {"Manfred von Richthofen", 21, {35, 35, 35, 31, 27, 35}, -1}, // ps_030 Fokker Dr. I, Zone 1, 5 nicht sichtbar
    {"Ernst Udet", 18, {47, 47, 47, 47, 38, 47}, 0}, // ps_031 Fokker Eindecker, Zone 1, 3, 5 nicht sichtbar
    {"Ernst Udet", 20, {111, 102, 111, 107, 100, 107}, 1}, // ps_032 Albatros D. III, Zone 5 nicht sichtbar
    {"Ernst Udet", 23, {111, 102, 111, 107, 100, 107}, 1}, // ps_033 Albatros D. Va, Zone 5 nicht sichtbar
    {"Ernst Udet", 21, {111, 111, 111, 107, 103, 111}, 0}, // ps_034 Fokker Dr. I, Zone 1, 5 nicht sichtbar, Zone 3 = mittlerer Fluegel
    {"Ernst Udet", 24, {35, 26, 35, 31, 26, 26}, 0}, // ps_035 Fokker D. VII, Zone 5 nicht sichtbar
    {"Erich Loewenhardt", 21, {23, 23, 23, 23, 15, 23}, -1}, // ps_036 Fokker Dr. I, Zone 1, 5 nicht sichtbar
    {"Erich Loewenhardt", 24, {23, 14, 23, 23, 14, 23}, -1}, // ps_037 Fokker D. VII, Zone 5 nicht sichtbar
    {"Werner Voss", 19, {47, 38, 99, 99, 38, 99}, -1}, // ps_038 Albatros D. II, Zone 5 nicht sichtbar
    {"Werner Voss", 20, {87, 81, 99, 99, 14, 99}, 0}, // ps_039 Albatros D. III, Zone 5 nicht sichtbar
    {"Werner Voss", 22, {79, 73, 79, 79, 73, 79}, 0}, // ps_040 Pfalz D. III, Zone 5 nicht sichtbar
    {"Werner Voss", 21, {79, 79, 79, 79, 74, 79}, -1}, // ps_041 Fokker Dr. I, Zone 1, 5 nicht sichtbar
    {"Rudolf Berthold", 24, {111, 102, 111, 111, 102, 111}, 2}, // ps_042 Fokker D. VII, Zone 5 nicht sichtbar
    {"Lothar von Richthofen", 20, {23, 14, 35, 31, 26, 31}, -1}, // ps_043 Albatros D. III, Zone 5 nicht sichtbar
    {"Lothar von Richthofen", 23, {23, 14, 35, 31, 26, 31}, -1}, // ps_044 Albatros D. Va, Zone 5 nicht sichtbar
    {"Lothar von Richthofen", 21, {23, 27, 35, 31, 27, 27}, -1}, // ps_045 Fokker Dr. I, Zone 1, 5 nicht sichtbar
    {"Lothar von Richthofen", 24, {75, 66, 35, 31, 26, 31}, -1}, // ps_046 Fokker D. VII, Zone 5 nicht sichtbar
    {"Oswald Boelcke", 18, {47, 47, 47, 47, 38, 47}, -1}, // ps_047 Fokker Eindecker, Zone 1, 3, 5 nicht sichtbar
    {"Oswald Boelcke", 19, {47, 38, 99, 99, 36, 99}, -1}, // ps_048 Albatros D. II, Zone 5 nicht sichtbar
    {"Ritter von Schleich", 23, {75, 66, 75, 75, 66, 75}, -1}, // ps_049 Albatros D. Va, Zone 5 nicht sichtbar
    {"Karl Degelow", 24, {111, 102, 111, 111, 102, 111}, 1}, // ps_050 Fokker D. VII, Zone 5 nicht sichtbar
    {"Hermann Goering", 20, {87, 81, 79, 75, 66, 75}, -1}, // ps_051 Albatros D. III, Zone 5 nicht sichtbar
    {"Hermann Goering", 23, {87, 81, 79, 75, 66, 75}, -1}, // ps_052 Albatros D. Va, Zone 5 nicht sichtbar
    {"Hermann Goering", 24, {87, 81, 87, 87, 81, 87}, -1}, // ps_053 Fokker D. VII, Zone 5 nicht sichtbar
    {"Max Immelmann", 18, {99, 99, 99, 99, 93, 99}, -1}, // ps_054 Fokker Eindecker, Zone 1, 3, 5 nicht sichtbar
    {"Rene Fonck", 5, {99, 96, 99, 99, 93, 99}, -1}, // ps_055 Spad 7, Zone 5 nicht sichtbar
    {"Edward Mannock", 2, {87, 87, 87, 79, 75, 87}, -1}, // ps_056 Nieuport 17, Zone 1, 5 nicht sichtbar
    {"Edward Mannock", 6, {99, 90, 99, 95, 90, 90}, 0}, // ps_057 S. E. 5a, Zone 5 = Motorhaube
    {"William Bishop", 2, {87, 87, 87, 79, 75, 87}, 0}, // ps_058 Nieuport 17, Zone 1, 5 nicht sichtbar
    {"William Bishop", 6, {111, 102, 99, 95, 90, 102}, 2}, // ps_059 S. E. 5a, Zone 5 = Motorhaube
    {"Raymond Collishaw", 3, {99, 90, 99, 95, 90, 95}, -1}, // ps_060 Sopwith Pup, Zone 5 nicht sichtbar
    {"Raymond Collishaw", 4, {75, 70, 75, 79, 75, 75}, -1}, // ps_061 Sopwith Triplane, Zone 5 nicht sichtbar, Zone 3 = mittlerer Fluegel
    {"Raymond Collishaw", 7, {99, 90, 99, 95, 90, 95}, -1}, // ps_062 Sopwith Camel, Zone 5 nicht sichtbar
    {"James McCudden", 6, {99, 90, 99, 95, 90, 90}, 1}, // ps_063 S. E. 5a, Zone 5 = Motorhaube
    {"Donald Maclaren", 7, {99, 90, 99, 95, 90, 95}, -1}, // ps_064 Sopwith Camel, Zone 5 nicht sichtbar
    {"Georges Guynemer", 2, {87, 87, 87, 87, 81, 87}, -1}, // ps_065 Nieuport 17, Zone 1, 5 nicht sichtbar
    {"Georges Guynemer", 5, {23, 18, 23, 23, 14, 23}, -1}, // ps_066 Spad 7, Zone 5 nicht sichtbar
    {"William George Barker", 9, {99, 90, 99, 95, 90, 95}, -1}, // ps_067 Sopwith Snipe, Zone 5 nicht sichtbar
    {"Charles Nungesser", 2, {87, 87, 87, 79, 75, 87}, 1}, // ps_068 Nieuport 17, Zone 1, 5 nicht sichtbar
    {"Albert Ball", 2, {87, 87, 87, 79, 75, 87}, -1}, // ps_069 Nieuport 17, Zone 1, 5 nicht sichtbar
    {"Albert Ball", 6, {87, 81, 99, 95, 90, 26}, 3}, // ps_070 S. E. 5a, Zone 5 = Motorhaube
    {"Roderic Stanley Dallas", 7, {99, 90, 99, 95, 90, 95}, -1}, // ps_071 Sopwith Camel, Zone 5 nicht sichtbar
    {"Edward Rickenbacker", 8, {99, 96, 99, 99, 93, 99}, 1}, // ps_072 Spad 13, Zone 5 nicht sichtbar
    {"Frank Luke", 8, {99, 96, 99, 99, 93, 99}, -1}, // ps_073 Spad 13, Zone 5 nicht sichtbar
    {"Lanoe Hawker", 1, {102, 95, 99, 95, 90, 89}, -1}, // ps_074 Airco D. H. 2, Zone 1 nicht sichtbar, Zone 4 und 5 = Gondel
};

// Belegt (ps_023 bis ps_074): Die Horizontzeile haengt vom Ass ab, nicht vom Flugzeug; innerhalb
// eines Asses ist sie bei allen Flugzeugen gleich (vermutlich der Flugplatz des Asses).
struct AceScene {
    const char* ace;
    int horizon;
};
inline constexpr AceScene kAceScenes[] = {
    {"Manfred von Richthofen", 76},
    {"Ernst Udet", 78},
    {"Werner Voss", 76},
    {"Lothar von Richthofen", 76},
    {"Hermann Goering", 76},
    {"Oswald Boelcke", 78},
    {"Max Immelmann", 78},
    {"Erich Loewenhardt", 73},
    {"Rudolf Berthold", 76},
    {"Ritter von Schleich", 76},
    {"Karl Degelow", 76},
    {"Edward Mannock", 72},
    {"William Bishop", 72},
    {"James McCudden", 72},
    {"Albert Ball", 72},
    {"Lanoe Hawker", 75},
    {"Rene Fonck", 74},
    {"Georges Guynemer", 72},
    {"Edward Rickenbacker", 74},
    {"Frank Luke", 74},
    {"Charles Nungesser", 72},
    {"Raymond Collishaw", 73},
    {"Donald Maclaren", 73},
    {"William George Barker", 73},
    {"Roderic Stanley Dallas", 73},
};

} // namespace rb
