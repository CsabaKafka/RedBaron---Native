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
// ANNAHME: Nicht sichtbare Zonen tragen die haeufigste gemessene Farbe des Flugzeugs. Muster
// innerhalb einer Zone (Udets roter Streifen am Eindecker, Bishops blaue Streifen, das Rot an Balls
// S.E.5a) lassen sich mit sechs Zonen nicht darstellen.
struct AceLivery {
    const char* ace;
    int type;
    std::array<std::uint8_t, 6> zones;
};
inline constexpr AceLivery kAceLiveries[] = {
    {"Manfred von Richthofen", 20, {35, 26, 26, 31, 26, 26}}, // ps_028 Albatros D. III, Zone 2, 5 nicht sichtbar
    {"Manfred von Richthofen", 23, {35, 26, 26, 31, 26, 26}}, // ps_029 Albatros D. Va, Zone 2, 5 nicht sichtbar
    {"Manfred von Richthofen", 21, {35, 35, 35, 31, 27, 35}}, // ps_030 Fokker Dr. I, Zone 1, 5 nicht sichtbar
    {"Ernst Udet", 18, {47, 47, 47, 47, 38, 47}}, // ps_031 Fokker Eindecker, Zone 1, 3, 5 nicht sichtbar
    {"Ernst Udet", 20, {111, 102, 111, 107, 100, 111}}, // ps_032 Albatros D. III, Zone 5 nicht sichtbar
    {"Ernst Udet", 23, {111, 102, 111, 107, 100, 111}}, // ps_033 Albatros D. Va, Zone 5 nicht sichtbar
    {"Ernst Udet", 21, {111, 111, 111, 111, 103, 111}}, // ps_034 Fokker Dr. I, Zone 1, 3, 5 nicht sichtbar
    {"Ernst Udet", 24, {35, 26, 35, 31, 26, 26}}, // ps_035 Fokker D. VII, Zone 5 nicht sichtbar
    {"Erich Loewenhardt", 21, {23, 23, 23, 23, 15, 23}}, // ps_036 Fokker Dr. I, Zone 1, 5 nicht sichtbar
    {"Erich Loewenhardt", 24, {23, 14, 14, 23, 14, 14}}, // ps_037 Fokker D. VII, Zone 2, 5 nicht sichtbar
    {"Werner Voss", 19, {47, 38, 99, 99, 38, 99}}, // ps_038 Albatros D. II, Zone 5 nicht sichtbar
    {"Werner Voss", 20, {87, 81, 81, 99, 14, 81}}, // ps_039 Albatros D. III, Zone 2, 5 nicht sichtbar
    {"Werner Voss", 22, {79, 73, 79, 79, 73, 79}}, // ps_040 Pfalz D. III, Zone 5 nicht sichtbar
    {"Werner Voss", 21, {79, 79, 79, 79, 74, 79}}, // ps_041 Fokker Dr. I, Zone 1, 5 nicht sichtbar
    {"Rudolf Berthold", 24, {111, 102, 102, 111, 102, 102}}, // ps_042 Fokker D. VII, Zone 2, 5 nicht sichtbar
    {"Lothar von Richthofen", 20, {23, 14, 26, 31, 26, 26}}, // ps_043 Albatros D. III, Zone 2, 5 nicht sichtbar
    {"Lothar von Richthofen", 23, {23, 14, 26, 31, 26, 26}}, // ps_044 Albatros D. Va, Zone 2, 5 nicht sichtbar
    {"Lothar von Richthofen", 21, {23, 27, 35, 31, 27, 27}}, // ps_045 Fokker Dr. I, Zone 1, 5 nicht sichtbar
    {"Lothar von Richthofen", 24, {75, 66, 26, 31, 26, 26}}, // ps_046 Fokker D. VII, Zone 2, 5 nicht sichtbar
    {"Oswald Boelcke", 18, {47, 47, 47, 47, 38, 47}}, // ps_047 Fokker Eindecker, Zone 1, 3, 5 nicht sichtbar
    {"Oswald Boelcke", 19, {47, 38, 99, 99, 36, 99}}, // ps_048 Albatros D. II, Zone 5 nicht sichtbar
    {"Ritter von Schleich", 23, {75, 66, 75, 75, 66, 75}}, // ps_049 Albatros D. Va, Zone 5 nicht sichtbar
    {"Karl Degelow", 24, {111, 102, 102, 111, 102, 102}}, // ps_050 Fokker D. VII, Zone 2, 5 nicht sichtbar
    {"Hermann Goering", 20, {87, 81, 79, 75, 66, 66}}, // ps_051 Albatros D. III, Zone 5 nicht sichtbar
    {"Hermann Goering", 23, {87, 81, 79, 75, 66, 66}}, // ps_052 Albatros D. Va, Zone 5 nicht sichtbar
    {"Hermann Goering", 24, {87, 81, 81, 87, 81, 81}}, // ps_053 Fokker D. VII, Zone 2, 5 nicht sichtbar
    {"Max Immelmann", 18, {99, 99, 99, 99, 93, 99}}, // ps_054 Fokker Eindecker, Zone 1, 3, 5 nicht sichtbar
    {"Rene Fonck", 5, {99, 96, 99, 99, 93, 99}}, // ps_055 Spad 7, Zone 2, 5 nicht sichtbar
    {"Edward Mannock", 2, {87, 87, 87, 79, 75, 87}}, // ps_056 Nieuport 17, Zone 1, 5 nicht sichtbar
    {"Edward Mannock", 6, {99, 90, 90, 95, 90, 90}}, // ps_057 S. E. 5a, Zone 2, 5 nicht sichtbar
    {"William Bishop", 2, {87, 87, 87, 79, 75, 87}}, // ps_058 Nieuport 17, Zone 1, 5 nicht sichtbar
    {"William Bishop", 6, {111, 102, 90, 95, 90, 90}}, // ps_059 S. E. 5a, Zone 2, 5 nicht sichtbar
    {"Raymond Collishaw", 3, {99, 90, 99, 95, 90, 90}}, // ps_060 Sopwith Pup, Zone 5 nicht sichtbar
    {"Raymond Collishaw", 4, {75, 70, 75, 75, 75, 75}}, // ps_061 Sopwith Triplane, Zone 3, 5 nicht sichtbar
    {"Raymond Collishaw", 7, {99, 90, 99, 95, 90, 90}}, // ps_062 Sopwith Camel, Zone 5 nicht sichtbar
    {"James McCudden", 6, {99, 90, 90, 95, 90, 90}}, // ps_063 S. E. 5a, Zone 2, 5 nicht sichtbar
    {"Donald Maclaren", 7, {99, 90, 99, 95, 90, 90}}, // ps_064 Sopwith Camel, Zone 5 nicht sichtbar
    {"Georges Guynemer", 2, {87, 87, 87, 87, 81, 87}}, // ps_065 Nieuport 17, Zone 1, 5 nicht sichtbar
    {"Georges Guynemer", 5, {23, 18, 23, 23, 14, 23}}, // ps_066 Spad 7, Zone 5 nicht sichtbar
    {"William George Barker", 9, {99, 90, 99, 95, 90, 90}}, // ps_067 Sopwith Snipe, Zone 5 nicht sichtbar
    {"Charles Nungesser", 2, {87, 87, 87, 79, 75, 87}}, // ps_068 Nieuport 17, Zone 1, 5 nicht sichtbar
    {"Albert Ball", 2, {87, 87, 87, 79, 75, 87}}, // ps_069 Nieuport 17, Zone 1, 5 nicht sichtbar
    {"Albert Ball", 6, {87, 81, 81, 95, 90, 81}}, // ps_070 S. E. 5a, Zone 2, 5 nicht sichtbar
    {"Roderic Stanley Dallas", 7, {99, 90, 99, 95, 90, 90}}, // ps_071 Sopwith Camel, Zone 5 nicht sichtbar
    {"Edward Rickenbacker", 8, {99, 96, 99, 99, 93, 99}}, // ps_072 Spad 13, Zone 2, 5 nicht sichtbar
    {"Frank Luke", 8, {99, 96, 99, 99, 93, 99}}, // ps_073 Spad 13, Zone 2, 5 nicht sichtbar
    {"Lanoe Hawker", 1, {102, 90, 90, 95, 90, 90}}, // ps_074 Airco D. H. 2, Zone 1, 2, 5 nicht sichtbar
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
