#pragma once
// Famous Aces: livery and horizon per ace, measured in the screenshots ps_028 to ps_074 (one image per airplane of an
// ace, same order as the list of aces).
#include <array>
#include <cstdint>

namespace rb {

// Livery zones 0..5 per airplane of an ace. Ace: name from ACE.DAT; type: airplane number from APLANE.DAT. Measured as
// for VIEW AIRPLANES: camera fitted to outline and shadow of the screenshot, then for every zone the most frequent
// color under its pixels. The original shades every face (several tones of a color row per zone); here every zone
// carries its most frequent tone. Zone 5 is only visible on the S.E.5a (cowling) and the D.H.2 (side of the nacelle);
// it lies in front of hangar and trees and was therefore measured without masking the background. Zone 2 is the upper
// side of the upper wing (in front of sky, hangar and hills). Measured without a background mask; background is
// whatever most screenshots with the same horizon show at the same place. The original shows barely visible wings seen
// edge-on (triplanes, wing tips) in the darkest tone of the color row; that is shading and not the color of the zone.
// ASSUMPTION: zones that are not visible carry the most frequent color measured on the airplane. Patterns within a zone
// (Udet's red stripe on the Eindecker, Bishop's blue stripes, the red on Ball's S.E.5a) do not come from the livery but
// from the marking group (marking). Markings: switch 2 selects a group of parts in the model (emblems of individual
// aces, such as Udet's "LO" on the Fokker D. VII or Voss's heart). Every image was rendered with each group and without
// one and compared with the screenshot, close cases were checked by eye. Without marking (-1) are all ace airplanes
// whose screenshot shows none of the groups, and all images of VIEW AIRPLANES.
struct AceLivery {
    const char* ace;
    int type;
    std::array<std::uint8_t, 6> zones;
    int marking; // marking group of the model (switch 2), -1 = none
};
inline constexpr AceLivery kAceLiveries[] = {
    {"Manfred von Richthofen", 20, {35, 26, 35, 31, 26, 31}, -1}, // ps_028 Albatros D. III, zone 5 not visible
    {"Manfred von Richthofen", 23, {35, 26, 35, 31, 26, 31}, -1}, // ps_029 Albatros D. Va, zone 5 not visible
    {"Manfred von Richthofen", 21, {35, 35, 35, 31, 27, 35}, -1}, // ps_030 Fokker Dr. I, zone 1, 5 not visible
    {"Ernst Udet", 18, {47, 47, 47, 47, 38, 47}, 0}, // ps_031 Fokker Eindecker, zone 1, 3, 5 not visible
    {"Ernst Udet", 20, {111, 102, 111, 107, 100, 107}, 1}, // ps_032 Albatros D. III, zone 5 not visible
    {"Ernst Udet", 23, {111, 102, 111, 107, 100, 107}, 1}, // ps_033 Albatros D. Va, zone 5 not visible
    {"Ernst Udet", 21, {111, 111, 111, 107, 103, 111}, 0}, // ps_034 Fokker Dr. I, zone 1, 5 not visible, zone 3 =
                                                           // middle wing
    {"Ernst Udet", 24, {35, 26, 35, 31, 26, 26}, 0}, // ps_035 Fokker D. VII, zone 5 not visible
    {"Erich Loewenhardt", 21, {23, 23, 23, 23, 15, 23}, -1}, // ps_036 Fokker Dr. I, zone 1, 5 not visible
    {"Erich Loewenhardt", 24, {23, 14, 23, 23, 14, 23}, -1}, // ps_037 Fokker D. VII, zone 5 not visible
    {"Werner Voss", 19, {47, 38, 99, 99, 38, 99}, -1}, // ps_038 Albatros D. II, zone 5 not visible
    {"Werner Voss", 20, {87, 81, 99, 99, 14, 99}, 0}, // ps_039 Albatros D. III, zone 5 not visible
    {"Werner Voss", 22, {79, 73, 79, 79, 73, 79}, 0}, // ps_040 Pfalz D. III, zone 5 not visible
    {"Werner Voss", 21, {79, 79, 79, 79, 74, 79}, -1}, // ps_041 Fokker Dr. I, zone 1, 5 not visible
    {"Rudolf Berthold", 24, {111, 102, 111, 111, 102, 111}, 2}, // ps_042 Fokker D. VII, zone 5 not visible
    {"Lothar von Richthofen", 20, {23, 14, 35, 31, 26, 31}, -1}, // ps_043 Albatros D. III, zone 5 not visible
    {"Lothar von Richthofen", 23, {23, 14, 35, 31, 26, 31}, -1}, // ps_044 Albatros D. Va, zone 5 not visible
    {"Lothar von Richthofen", 21, {23, 27, 35, 31, 27, 27}, -1}, // ps_045 Fokker Dr. I, zone 1, 5 not visible
    {"Lothar von Richthofen", 24, {75, 66, 35, 31, 26, 31}, -1}, // ps_046 Fokker D. VII, zone 5 not visible
    {"Oswald Boelcke", 18, {47, 47, 47, 47, 38, 47}, -1}, // ps_047 Fokker Eindecker, zone 1, 3, 5 not visible
    {"Oswald Boelcke", 19, {47, 38, 99, 99, 36, 99}, -1}, // ps_048 Albatros D. II, zone 5 not visible
    {"Ritter von Schleich", 23, {75, 66, 75, 75, 66, 75}, -1}, // ps_049 Albatros D. Va, zone 5 not visible
    {"Karl Degelow", 24, {111, 102, 111, 111, 102, 111}, 1}, // ps_050 Fokker D. VII, zone 5 not visible
    {"Hermann Goering", 20, {87, 81, 79, 75, 66, 75}, -1}, // ps_051 Albatros D. III, zone 5 not visible
    {"Hermann Goering", 23, {87, 81, 79, 75, 66, 75}, -1}, // ps_052 Albatros D. Va, zone 5 not visible
    {"Hermann Goering", 24, {87, 81, 87, 87, 81, 87}, -1}, // ps_053 Fokker D. VII, zone 5 not visible
    {"Max Immelmann", 18, {99, 99, 99, 99, 93, 99}, -1}, // ps_054 Fokker Eindecker, zone 1, 3, 5 not visible
    {"Rene Fonck", 5, {99, 96, 99, 99, 93, 99}, -1}, // ps_055 Spad 7, zone 5 not visible
    {"Edward Mannock", 2, {87, 87, 87, 79, 75, 87}, -1}, // ps_056 Nieuport 17, zone 1, 5 not visible
    {"Edward Mannock", 6, {99, 90, 99, 95, 90, 90}, 0}, // ps_057 S. E. 5a, zone 5 = cowling
    {"William Bishop", 2, {87, 87, 87, 79, 75, 87}, 0}, // ps_058 Nieuport 17, zone 1, 5 not visible
    {"William Bishop", 6, {111, 102, 99, 95, 90, 102}, 2}, // ps_059 S. E. 5a, zone 5 = cowling
    {"Raymond Collishaw", 3, {99, 90, 99, 95, 90, 95}, -1}, // ps_060 Sopwith Pup, zone 5 not visible
    {"Raymond Collishaw", 4, {75, 70, 75, 79, 75, 75}, -1}, // ps_061 Sopwith Triplane, zone 5 not visible, zone 3 =
                                                            // middle wing
    {"Raymond Collishaw", 7, {99, 90, 99, 95, 90, 95}, -1}, // ps_062 Sopwith Camel, zone 5 not visible
    {"James McCudden", 6, {99, 90, 99, 95, 90, 90}, 1}, // ps_063 S. E. 5a, zone 5 = cowling
    {"Donald Maclaren", 7, {99, 90, 99, 95, 90, 95}, -1}, // ps_064 Sopwith Camel, zone 5 not visible
    {"Georges Guynemer", 2, {87, 87, 87, 87, 81, 87}, -1}, // ps_065 Nieuport 17, zone 1, 5 not visible
    {"Georges Guynemer", 5, {23, 18, 23, 23, 14, 23}, -1}, // ps_066 Spad 7, zone 5 not visible
    {"William George Barker", 9, {99, 90, 99, 95, 90, 95}, -1}, // ps_067 Sopwith Snipe, zone 5 not visible
    {"Charles Nungesser", 2, {87, 87, 87, 79, 75, 87}, 1}, // ps_068 Nieuport 17, zone 1, 5 not visible
    {"Albert Ball", 2, {87, 87, 87, 79, 75, 87}, -1}, // ps_069 Nieuport 17, zone 1, 5 not visible
    {"Albert Ball", 6, {87, 81, 99, 95, 90, 26}, 3}, // ps_070 S. E. 5a, zone 5 = cowling
    {"Roderic Stanley Dallas", 7, {99, 90, 99, 95, 90, 95}, -1}, // ps_071 Sopwith Camel, zone 5 not visible
    {"Edward Rickenbacker", 8, {99, 96, 99, 99, 93, 99}, 1}, // ps_072 Spad 13, zone 5 not visible
    {"Frank Luke", 8, {99, 96, 99, 99, 93, 99}, -1}, // ps_073 Spad 13, zone 5 not visible
    {"Lanoe Hawker", 1, {102, 95, 99, 95, 90, 89}, -1}, // ps_074 Airco D. H. 2, zone 1 not visible, zone 4 and 5 =
                                                        // nacelle
};

// Confirmed (ps_023 to ps_074): the horizon row depends on the ace, not on the airplane; for one ace it is the same
// with every airplane (presumably the ace's airfield).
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
