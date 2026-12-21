#include "render/mesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <iterator>
#include <map>
#include <tuple>

namespace rb {

namespace {

constexpr double kPi = 3.14159265358979323846;

// ANNAHME (frei gewaehlt, nach Augenschein): Rumpfquerschnitt als Superellipse |x/w|^n + |z/h|^n = 1,
// Rundung n, Ecken je Ring, groesster Abstand der Ringe; Profil NACA 4-stellig.
constexpr double kRoundness = 2.4;
constexpr int kRing = 24;
constexpr double kStationStep = 8;
constexpr double kSmoothing = 18;  // halbe Fensterbreite, Laengsverlauf des Rumpfs geglaettet
constexpr int kChord = 10;          // Profilpunkte je Seite
constexpr double kSpanStep = 10;
constexpr double kWingThickness = 0.09, kWingCamber = 0.035, kCamberAt = 0.4;
constexpr double kTailThickness = 0.07;
constexpr double kDecalLift = 0.5, kDecalEdge = 5;
// Raeder, Propeller und Spanndraehte (ANNAHME, frei gewaehlt): Reifen als Wulst mit 22 % des Radius,
// Radscheibe leicht gewoelbt; der Reifen ist dunkelgrau (67), weil das Schwarz des Originals (192) in
// Echtfarben keine Rundung zeigt. Zweiblattpropeller aus Holz (Farbe 40), groesste Blatttiefe 13 %
// des Radius, Steigungswinkel 20 Grad bei drei Vierteln des Radius, Blatt 55 Grad aus der Senkrechten (genug Abstand zum Boden).
// Spanndraehte in Farbe 65, immer 1 Pixel breit.
constexpr double kTireTube = 0.22;
constexpr std::uint8_t kTireColor = 67, kWoodColor = 40, kWireColor = 65;
// Streben (ANNAHME): Tropfenprofil 7 Einheiten tief, 35 % davon dick, Vorderkante in Flugrichtung.
constexpr double kStrutChord = 7, kStrutThickness = 0.35;
constexpr double kNarrowChord = 12; // schmalere ebene Flaechen sind Streben (Profil wie oben)
constexpr double kBladeChord = 0.13, kBladePitch = 20 * kPi / 180, kBladeAngle = 55 * kPi / 180;

// Vorlagen des Nutzers (Dreiseitenansichten in referenz/flugzeuge/<MODELL>/): Masse und Lage bleiben
// wie im Spiel, die Formen kommen aus der Zeichnung.

// Rumpfschnitt als Rechteck (halbe Breite, Ober- und Unterkante wie im Original) mit elliptisch
// gerundeten oberen und unteren Ecken; Halbachsen in Anteilen der halben Breite (oben 1 / 1 =
// Halbkreis, alle 0 = Kasten). Zwischen den Stationen linear.
struct Querschnitt {
    double y, topX, topZ, botX, botZ;
};
// Halberstadt D. II (HALBD2), Dreiseitenansicht des Nutzers (22.12.2026). Massstab: Nasenspitze (y 86)
// bis Hinterkante des Ruders (y -358) 2305 Pixel, 0,193 Einheiten je Pixel; damit A-A bei y 78, B-B bei
// -92, C-C bei -230, Ende der Stringer auf dem Ruecken (Seitenansicht) bei -208.
// - A-A vermessen: oben eine halbe Ellipse ueber die ganze Breite, 0,6 halbe Breiten hoch; unten
//   Viertelkreise mit 0,45 halben Breiten. B-B: oben Halbkreis (0,9 halbe Breiten hoch), unten scharfe
//   Ecken. C-C: Rechteck mit scharfen Ecken.
// - ANNAHME: Form A-A von der Nase bis zum Cockpit (aufliegende Flaeche des Originals, y 3..-50), ueber
//   dem Cockpit linear zu B-B; von B-B bis zum Ende der Stringer linear zum Kasten.
constexpr Querschnitt kHalbD2Schnitte[] = {
    {86, 1, 0.6, 0.45, 0.45}, {3, 1, 0.6, 0.45, 0.45}, {-50, 1, 0.9, 0, 0}, {-92, 1, 0.9, 0, 0}, {-208, 0, 0, 0, 0}};

// Reihenmotor oben in der Nase (grob, Wunsch des Nutzers): ueber der Rumpfkante stehen die Zylinder
// (einzeln, unten breiter als oben, so dass Seitenflaechen schraeg stehen), darueber ein durchgehendes
// Band der Zylinderkoepfe; aus ihm fuehren Stutzen je Zylinder nach oben in den Sammler. Der Sammler
// biegt vorn senkrecht in den Rumpf ab, steigt nach hinten an und traegt den flachen Schornstein, der
// nach oben und aussen steigt. Laengen in Einheiten des Spiels, Hoehen absolut.
struct Reihenmotor {
    int cylinders;
    double yFront, yBack, cylLength;           // Zylinderreihe laengs, Laenge eines Zylinders
    double halfBottom, halfTop, cylTop;        // halbe Breite unten (Rumpfkante) und oben, Oberkante
    double core;                               // Kern zwischen den Zylindern, Anteil der Breite
    double headFront, headTop;                 // Kopfband: vorn bis headFront, von cylTop bis headTop
    double stubR, x, pipeR;                    // Stutzen, Sammler: Lage quer und Radius
    double bendY, frontY, frontZ, rearY, rearZ; // Fallrohr vorn bei bendY; Achse durch (frontY, frontZ), (rearY, rearZ)
    double stackYFront, stackYBack, stackTopYFront, stackTopYBack, stackTopZ, stackTopX, stackThick;
    std::uint8_t cylinderColor, headColor, exhaustColor;
    double zAt(double y) const { return frontZ + (y - frontY) * (rearZ - frontZ) / (rearY - frontY); }
};
// Halberstadt D. II (Mercedes D. II, sechs Zylinder), Seiten-, Drauf- und Vorderansicht der Zeichnung,
// 0,193 Einheiten je Pixel, Hoehen zusaetzlich mit 0,88 (Hoehe des Oberfluegels: Spiel z 50, Zeichnung
// 57 Einheiten ueber der Propellerachse). Zylinder in der Draufsicht von 45 bis 225 Pixel hinter der
// Nasenspitze (y 77,3..42,6), je 0,83 der Teilung lang; in der Seitenansicht stehen sie von der
// Rumpfkante bis 149 Pixel ueber der Achse (z 25,3), darueber das Kopfband bis 169 Pixel (z 28,7), vorn
// ab 24 Pixel hinter der Nasenspitze (y 81,4). Vorderansicht: Block 98 Pixel breit (halbe Breite 8,5
// bis 10,4, ANNAHME: mittig mit halber Breite 8 an der Rumpfkante, oben 6, die schraegen Seiten der
// Zeichnung); die Rippen links daneben (Vergaser?) fehlen. Sammler in der Seitenansicht: Mitte 200 Pixel
// ueber der Achse 24 Pixel hinter der Nasenspitze (y 81,4, z 33,8), 224 Pixel ueber der Achse 160 Pixel
// dahinter (y 55,1, z 37,9), etwa 15 Pixel dick (Radius 1,4); Fallrohr 9 Pixel hinter der Nasenspitze
// (y 84,3); Stutzen etwa 12 Pixel breit (Radius 1,1). Schornstein: unten so lang wie in der
// Seitenansicht (120 Pixel, 23 Einheiten), oben 50 Pixel (10), Oberkante 410 Pixel ueber der Achse
// (z 70), in der Vorderansicht 75 Pixel rechts der Mitte (x 14,5) und 30 Pixel dick (5,8). Er steht in
// der Zeichnung vor der Vorderkante des Oberfluegels; laengs nach ihr gesetzt (Vorderkante Spiel y 50,
// Zeichnung y 40,6: 9,4 nach vorn). ANNAHME: Sammler und Stutzen bei x 3,5, Stutzen gerade statt
// gebogen, Sammler hinten bis zum letzten Stutzen; Farben aus dem Grauverlauf der Palette: Zylinder 77,
// Kopfband 74, Auspuff 67; Zylinder 1 Einheit unter die tiefste Stelle des Rumpfs darunter versenkt;
// zwischen den Zylindern ein Kern mit 75 % der Breite (Spalten 1 Einheit breit, 2 tief).
constexpr Reihenmotor kMercedesD2{6,   77.3, 42.6, 4.8,  8,    6,    25.3, 0.75, 81.4, 28.7, 1.1, 3.5, 1.4,
                                  84.3, 81.4, 33.8, 55.1, 37.9, 73.4, 50.4, 61.4, 52.4, 70,  14.5, 5.8, 77, 74, 67};

// Anbauteile nach der Zeichnung (grob): Kasten mit Unter- und Oberkante je an beiden Enden (vorn y1,
// hinten y0); Unterkante kBisRumpf: bis 1 Einheit unter den Rumpf. Oben halbe Breite hwTop (0: wie
// unten). Rohr gerade von a nach b.
constexpr double kBisRumpf = -1e4;
// Feld auf einer Tragflaeche (Kuehler in der Flaeche): Rechteck x0..x1, y0..y1 in der Ebene z der
// Flaeche des Originals, auf Ober- und Unterseite des Profils gelegt.
struct Flaechenfeld {
    double x0, x1, y0, y1, z;
    std::uint8_t color;
};
struct Kasten {
    double xc, hw, y0, y1, zb0, zb1, zt0, zt1, hwTop;
    std::uint8_t color;
};
struct Rohr {
    double x0, y0, z0, x1, y1, z1, r;
    std::uint8_t color;
};

struct Vorlage {
    const char* name;
    // Tragflaechenprofil als NACA-4-Naeherung des gezeichneten Schnitts: Dicke, Woelbung, Lage der
    // groessten Woelbung (Sehnenanteile).
    double wingThickness, wingCamber, camberAt;
    double tailThickness;
    // Rumpf: Querschnitt rund (Kreis, unten flach) bis y = roundTo, dann linear zum Kasten des
    // Originals, ab y = boxFrom ganz Kasten.
    double roundTo, boxFrom;
    int mgPart; // Bauteil des Originals, das das MG darstellt (-1: keins)
    // Propeller ohne Haube: Abstand der Blattmitte vor dem Rumpf nach der Zeichnung (0: wie die
    // Bogenstriche des Originals).
    double propAhead;
    // Leitwerksumriss: Ecken gerundet bis 45 % der kuerzeren Kante, hoechstens cornerCap Einheiten.
    double cornerCap;
    // Rumpf als Folge von Querschnitten (statt roundTo/boxFrom); hinter flatBelow flach schattiert.
    const Querschnitt* schnitte = nullptr;
    std::size_t schnittCount = 0;
    double flatBelow = 0;
    // Nabe nach der Zeichnung (hubRadius > 0): Zylinder vom Rumpf bis hubFront vor die Blattmitte,
    // davor die Mutter; sonst Welle und Nabe nach kShaft/kHub... .
    double hubRadius = 0, hubFront = 0, nutRadius = 0, nutLength = 0;
    const Reihenmotor* motor = nullptr;
    // MG ohne Bauteil im Original (mgPart -1): Lage quer, hinteres Ende und Laenge nach der Zeichnung
    // (mgLength > 0), Formen wie beim Eindecker (kMg...), Farbe mgColor.
    // mgDia > 0: Durchmesser des Kuehlmantels nach der Zeichnung statt kMgJacketDia; mgBracket > 0:
    // vorn ein Halter waagrecht vom Mantel zum Motorblock bis zu dieser Entfernung von der Mitte.
    double mgX = 0, mgYBack = 0, mgLength = 0, mgDia = 0, mgBracket = 0;
    std::uint8_t mgColor = 0;
    // mgTwin: zweites MG gespiegelt bei -mgX; mgZ != 0: Mitte des Mantels nach der Zeichnung statt auf
    // dem Rumpf; mgJacket > 0: Anteil des Mantels an der Laenge statt kMgJacket.
    bool mgTwin = false;
    double mgZ = 0, mgJacket = 0;
    // Haube als Spitze r ~ (Abstand von der Spitze)^spinnerPower (0: Halbellipsoid bis zum Ring des Originals;
    // < 0: stumpfes Halbellipsoid bis in die Spitze des Originals)
    double spinnerPower = 0;
    const Kasten* kaesten = nullptr;
    std::size_t kastenCount = 0;
    const Rohr* rohre = nullptr;
    std::size_t rohrCount = 0;
    // spinnerBase > 0: Grundring der Haube als Anteil des vorderen Rumpfrings; dazwischen bleibt vorn
    // der Ring der Motorhaube als Stirnflaeche stehen.
    double spinnerBase = 0;
    const Flaechenfeld* felder = nullptr;
    std::size_t feldCount = 0;
};
// Fokker Eindecker (FOKE3), Dreiseitenansicht des Nutzers (21.12.2026):
// - Profil D-D vermessen: Dicke 5,2 % bei 25-40 %, Woelbung 4 % bei 40 %, Unterseite fast gerade
//   (Abweichung der NACA-Naeherung hoechstens 0,6 % der Sehne, nur an der Nase).
// - Schnitt A-A hinter der Haube: Kreis, unten flach bei 0,45 Radien unter der Mitte (dort 0,9 Radien
//   breit); die Haube hat in der Vorderansicht dieselbe Form. B-B Rechteck, C-C flaches Rechteck: dort
//   gilt der Schnitt des Originals.
// - Leitwerk als flaches Stahlrohrgeruest mit Stoff gezeichnet. ANNAHME: Dicke 3 % der Sehne.
// - Rund bis zum Ende der Blechverkleidung (Seitenansicht, y = -30). ANNAHME: Uebergang zum Kasten
//   bis y = -94, wo im Original die abgeschraegte obere Kante endet.
// - MG (Wunsch des Nutzers, grob): ANNAHME, dass Bauteil 12 des Originals das MG ist (dunkler Streifen
//   in Farbe 69 oben auf dem Rumpf, y 28..-31, x -3..0; die Zeichnung zeigt das MG an dieser Stelle).
//   Laenge und Lage aus dem Streifen, Formen aus der Zeichnung (siehe kMg...).
// - Propeller (Wunsch des Nutzers: Achse kuerzer, nach der Seitenansicht): Blattmitte 33,5 Pixel vor
//   der Haube, bei 0,19 Einheiten je Pixel (Mittel aus Gesamtlaenge Haube bis Ruder und Laenge des MG)
//   6,4 Einheiten. Abweichung vom Spiel, dessen Bogenstriche 7..10 Einheiten vor der Haube liegen.
// Halberstadt D. II, weiter (siehe kHalbD2Schnitte):
// - Profil D-D vermessen: Dicke 4,3 % bei 20-30 %, Woelbung 4,3 % bei 40 %.
// - Leitwerk flach (Stahlrohr). ANNAHME: Dicke 3 % wie beim Eindecker.
// - Ecken des Hoehenleitwerks in der Draufsicht mit etwa 30 Pixel Radius gerundet: hoechstens
//   6 Einheiten.
// - Propeller: Blattmitte 42 Pixel vor der Nasenspitze, 8,1 Einheiten (die Bogenstriche des Spiels
//   liegen an der Nasenspitze). Nabe: Zylinder von der Nasenspitze bis 55 Pixel davor (10,6 Einheiten,
//   also 2,5 vor der Blattmitte), 57 Pixel hoch (Radius 5,5); davor die Mutter, 33 Pixel hoch
//   (Radius 3,2) und 14 Pixel lang (2,7).
// Albatros D. II, Dreiseitenansicht des Nutzers (21.12.2026, referenz/flugzeuge/ALBA_D2/): Seitenansicht
// Spinnerspitze (Spiel y 117) bis Hinterkante des Seitenruders (y -340) 2245 Pixel, 0,2036 Einheiten je
// Pixel; Hoehen ohne Korrektur (Oberfluegel: Zeichnung z 60, Spiel 65; Haube vorn: Zeichnung z 30,5 wie
// die Rumpfoberkante des Spiels). Schnitte vermessen (halbe Breiten): A-A (y 93) Kreis; B-B (y -96) oben
// halbe Ellipse 0,9 hoch, gerade Seiten, unten flacher Bogen 0,4 hoch; C-C (y -227) ebenso. ANNAHME:
// linear dazwischen, vor A-A Kreis, hinter C-C wie C-C; ueberall weich schattiert.
constexpr Querschnitt kAlbaD2Schnitte[] = {{90, 1, 1, 1, 1}, {-96, 1, 0.9, 1, 0.4}, {-227, 1, 0.9, 1, 0.4}};
// Anbauteile der Albatros D. II (grob, Formen und Lage aus der Zeichnung). Querlagen (x) aus Vorder- und
// Draufsicht sind mit kAlbaD2Quer gestreckt: Der Rumpf ist in der Zeichnung +-30,5 breit, im Spiel +-36
// (Hoehen und Laengen passen ohne Korrektur). ANNAHME: alles am Rumpf wird mit ihm breiter.
// - Motor zwischen den MG: Draufsicht Zylinderkoepfe y 84,4..34,5 auf der Mitte; als Block x +-6 vom
//   Rumpf bis z 44,5 (Unterkante des Behaelters), Farbe 77.
// - Behaelter ueber dem Motor (Seitenansicht: Dach von z 47,5 bei y 90 ueber 55,2 bei y 59,5 bis 50 bei
//   y 33 auf einer Linie z 44,5, Deckel bis z 59 bei y 60,2..55,5; Vorderansicht nachgemessen (Hinweis des
//   Nutzers: ein breiter Block nimmt dem Piloten die Sicht, die Vorderansicht zeigt keinen): nur ein
//   schmaler Aufbau, Kanten x -3,7 und 2,0 bei der Mittellinie -0,6, also x +-2,85 zwischen z 46 und 54;
//   die 11 Einheiten der ersten Messung schlossen den Bogen des Motors darunter ein). ANNAHME:
//   Wasserbehaelter, Farbe 74; Deckel x +-1,8. Das duenne senkrechte Rohr backbords daneben fehlt.
// - Kuehler an beiden Rumpfseiten (Vorderansicht schraffiert x 29,5..44,8, z -8..20,4, innen buendig an
//   der Rumpfseite; Seitenansicht y -7,6..14,8, z -6,1..20,4). ANNAHME: Farbe 70.
// - Auspuff steuerbords (Draufsicht: Stutzen biegen von den Zylindern nach aussen bis 75 Pixel neben der
//   Mitte, x 15; Vorderansicht: Rohr waagrecht in z 33 bis x 25, dann abwaerts bis x 49, dort z 26, etwa
//   27 Pixel dick). ANNAHME: Sammler laengs bei x 14, z 33 (Radius 2,2) von y 84 bis 28, sechs gerade
//   Stutzen (Radius 1,1) aus dem Motor auf Hoehe der Zylinder, Austritt bei y 28 (unter der Vorderkante
//   der oberen Flaeche, in der Draufsicht verdeckt) nach aussen (Radius 2,7), Farbe 67.
constexpr double kAlbaD2Quer = 36 / 30.5;
constexpr double kAlbaD2Kuehler = (29.5 + 44.8) / 2 * kAlbaD2Quer, kAlbaD2KuehlerB = (44.8 - 29.5) / 2 * kAlbaD2Quer;
constexpr Kasten kAlbaD2Kaesten[] = {
    {0, 6 * kAlbaD2Quer, 33, 88, kBisRumpf, kBisRumpf, 44.5, 44.5, 0, 77},
    {0, 2.85 * kAlbaD2Quer, 59.5, 88, 44.5, 44.5, 55.2, 48, 0, 74},
    {0, 2.85 * kAlbaD2Quer, 33, 59.5, 44.5, 44.5, 50, 55.2, 0, 74},
    {0, 1.8 * kAlbaD2Quer, 55.5, 60.2, 54, 54, 59, 59, 0, 74},
    {kAlbaD2Kuehler, kAlbaD2KuehlerB, -7.6, 14.8, -6.1, -6.1, 20.4, 20.4, 0, 70},
    {-kAlbaD2Kuehler, kAlbaD2KuehlerB, -7.6, 14.8, -6.1, -6.1, 20.4, 20.4, 0, 70},
};
constexpr double kAlbaD2Sammler = 14 * kAlbaD2Quer, kAlbaD2Stutzen = 5 * kAlbaD2Quer;
constexpr Rohr kAlbaD2Rohre[] = {
    {kAlbaD2Sammler, 84, 33, kAlbaD2Sammler, 28, 33, 2.2, 67},
    {kAlbaD2Sammler, 28, 33, 25 * kAlbaD2Quer, 28, 33, 2.7, 67},
    {25 * kAlbaD2Quer, 28, 33, 49 * kAlbaD2Quer, 28, 26, 2.7, 67},
    {kAlbaD2Stutzen, 80.2, 33, kAlbaD2Sammler, 80.2, 33, 1.1, 67},
    {kAlbaD2Stutzen, 71.9, 33, kAlbaD2Sammler, 71.9, 33, 1.1, 67},
    {kAlbaD2Stutzen, 63.6, 33, kAlbaD2Sammler, 63.6, 33, 1.1, 67},
    {kAlbaD2Stutzen, 55.4, 33, kAlbaD2Sammler, 55.4, 33, 1.1, 67},
    {kAlbaD2Stutzen, 47.1, 33, kAlbaD2Sammler, 47.1, 33, 1.1, 67},
    {kAlbaD2Stutzen, 38.7, 33, kAlbaD2Sammler, 38.7, 33, 1.1, 67},
};
// Albatros D. III, Dreiseitenansicht des Nutzers (21.12.2026, referenz/flugzeuge/ALBA_D3/, 973 x 1024
// Pixel): Seitenansicht Spinnerspitze bis Hinterkante des Seitenruders 450 Pixel; Hoehen 1,0156 Einheiten
// je Pixel ueber der Achse (Spinnermitte z 3; Abstand der Flaechen in der Vorderansicht 94 Pixel, im
// Spiel 95). Der Spinner der Zeichnung ist 18 lang, der des Spiels 27: Laengen werden daher von der
// Vorderkante der Motorhaube (Zeichnung y 99, Spiel 90) bis zur Hinterkante des Ruders (-340) gestreckt
// (y = -340 + (y_Zeichnung + 340) * 0,9795). Querlagen mit 36/31 = 1,16 (Rumpf in der Vorderansicht +-31,
// im Spiel +-36), ANNAHME wie bei der D. II.
// - Schnitte an den sieben Marken (halbe Breiten): bei y 72 Kreis (oben offen fuer den Motor); 14 oben
//   Ellipse 0,73 hoch, gerade Seiten, unten Bogen 0,35; -49 oben 0,9, unten 0,3; -99 oben 0,95, unten
//   0,55; -166 oben 0,8, unten 0,55; -233 oben 0,7, unten 0,4 (der siebte Schnitt ist der Hecksporn mit
//   Flossen). ANNAHME: linear dazwischen, vorn Kreis, hinten wie der letzte.
// - Kein Profilschnitt gezeichnet: ANNAHME Profil wie D. II (4,5 % dick, 4,7 % Woelbung bei 40 %).
// - Vorderansicht: Spinner Radius 21 im Ring der Motorhaube bis 25,5 (Grundring 0,82 des Rumpfrings),
//   keine Kuehler am Rumpf; Seitenansicht: Spinner stumpf, eine halbe Ellipse (gemessen 0,39 / 0,5 / 0,73 /
//   0,96 des Grundradius bei 6 / 17 / 28 / 44 % der Laenge hinter der Spitze; Ellipse 0,33 / 0,55 / 0,69 /
//   0,83). Laenge wie im Spiel (y 90 bis 117).
// - Zwei MG: Vorderansicht Kugeln bei x +-11,4 (gestreckt 13,2), Seitenansicht Mantel mit Schlitzen
//   z 39,5..46,1 (Mitte 42,8) von y 85,5 bis 19,1. ANNAHME: Mantel 79 % der Laenge wie bei der D. II,
//   also 84 lang, hinten bei y 1,5; 5,5 dick.
// - Motor: Draufsicht sechs Zylinderkoepfe y 25,6..81,1 auf der Mitte; ANNAHME Block x +-5 (gestreckt
//   5,8) vom Rumpf bis z 41, darauf das Band der Koepfe x +-3,5 bis z 43,5 (Seitenansicht Kipphebel
//   z 40..43,5).
// - Auspuff steuerbords (Draufsicht Stutzen zu einem Sammler neben dem Motor, Vorderansicht Rohr
//   waagrecht in z 30..35 bis x 25, dann nach aussen bis x 49,5 bei z 29). ANNAHME wie D. II: Sammler
//   bei x 18 (gestreckt 20,9), z 33 von y 81 bis 24, sechs gerade Stutzen, Austritt bei y 24 (Draufsicht:
//   hinteres Ende des Sammlers y 23) mit Knick bei x 29 bis x 57,4, z 27; Farbe 67.
// - Wasserrohr (Seitenansicht schraeg von y 70,4 / z 44,8 zur Unterseite der oberen Flaeche bei y 18,8 /
//   z 63,4; Vorderansicht senkrecht auf der Mitte), Radius 1,2 (ANNAHME), Farbe 67.
// - Kuehler in der oberen Flaeche (Draufsicht schwarzes Rechteck steuerbords x 19,3..45,7, gestreckt
//   22,4..53; 17,5 % bis 55,7 % der Flaechentiefe hinter der Vorderkante, im Spiel y 31..-14,8), Farbe 65.
//   Der Einfuellstutzen davor (Vorderansicht 10 hoch ueber der Flaeche) fehlt: er ragte 12 Einheiten ueber
//   die hoechste Stelle des Originals (z 65), die Ausdehnung des Spiels soll bleiben.
constexpr Querschnitt kAlbaD3Schnitte[] = {{72.4, 1, 1, 1, 1},      {14.0, 1, 0.73, 1, 0.35}, {-49.4, 1, 0.9, 1, 0.3},
                                           {-98.5, 1, 0.95, 1, 0.55}, {-166, 1, 0.8, 1, 0.55}, {-232.7, 1, 0.7, 1, 0.4}};
constexpr double kAlbaD3Quer = 36 / 31.0;
constexpr Kasten kAlbaD3Kaesten[] = {
    {0, 5 * kAlbaD3Quer, 25.6, 81.1, kBisRumpf, kBisRumpf, 41, 41, 0, 77},
    {0, 3.5 * kAlbaD3Quer, 25.6, 81.1, 41, 41, 43.5, 43.5, 0, 74},
};
constexpr double kAlbaD3Sammler = 18 * kAlbaD3Quer, kAlbaD3Stutzen = 5 * kAlbaD3Quer;
constexpr Rohr kAlbaD3Rohre[] = {
    {kAlbaD3Sammler, 81, 33, kAlbaD3Sammler, 24, 33, 2.2, 67},
    {kAlbaD3Sammler, 24, 33, 25 * kAlbaD3Quer, 24, 33, 2.7, 67},
    {25 * kAlbaD3Quer, 24, 33, 49.5 * kAlbaD3Quer, 24, 27, 2.7, 67},
    {kAlbaD3Stutzen, 76.5, 33, kAlbaD3Sammler, 76.5, 33, 1.1, 67},
    {kAlbaD3Stutzen, 67.2, 33, kAlbaD3Sammler, 67.2, 33, 1.1, 67},
    {kAlbaD3Stutzen, 58.0, 33, kAlbaD3Sammler, 58.0, 33, 1.1, 67},
    {kAlbaD3Stutzen, 48.7, 33, kAlbaD3Sammler, 48.7, 33, 1.1, 67},
    {kAlbaD3Stutzen, 39.5, 33, kAlbaD3Sammler, 39.5, 33, 1.1, 67},
    {kAlbaD3Stutzen, 30.2, 33, kAlbaD3Sammler, 30.2, 33, 1.1, 67},
    {0, 70.4, 44.8, 0, 18.8, 63.4, 1.2, 67},
};
constexpr Flaechenfeld kAlbaD3Felder[] = {{19.3 * kAlbaD3Quer, 45.7 * kAlbaD3Quer, -14.8, 31, 65, 65}};
constexpr Vorlage kVorlagen[] = {
    {"FOKE3", 0.052, 0.04, 0.4, 0.03, -30, -94, 12, 6.4, 1e9},
    {"HALBD2", 0.043, 0.043, 0.4, 0.03, 0, 0, -1, 8.1, 6, kHalbD2Schnitte, std::size(kHalbD2Schnitte), -208, 5.5, 2.5, 3.2, 2.7, &kMercedesD2,
     15.8, 10.7, 64.3, 3.9, 5, 69},
    // Albatros D. II: Profil D-D 4,5 % dick, 4,7 % Woelbung bei 40 %; Leitwerk flach (ANNAHME 3 %), rund
    // (Ecken bis 45 % der kuerzeren Kante); Spinner spitz (r ~ Abstand^0,48); Vorderansicht: Spinner
    // Radius 21, darum der Ring der Motorhaube bis 26 (Grundring 0,81 des vorderen Rumpfrings); zwei MG
    // (Vorderansicht: Muendungen x +-10,6, z 40,7; Seitenansicht: Mantel mit Schlitzen z 38..44,5 von
    // y 87,5 bis 33,7). ANNAHME: MG 68 Einheiten lang (LMG 08/15, 1,1 m bei 62 Einheiten je Meter nach der
    // Rumpflaenge), hinten bei y 19,5, Mantel 79 % der Laenge, 5,5 dick.
    {"ALBA_D2", 0.045, 0.047, 0.4, 0.03, 0, 0, -1, 0, 1e9, kAlbaD2Schnitte, std::size(kAlbaD2Schnitte), -1e4, 0, 0, 0, 0, nullptr,
     10.6 * kAlbaD2Quer, 19.5, 68, 5.5, 0, 69, true, 41, 0.79, 0.48, kAlbaD2Kaesten, std::size(kAlbaD2Kaesten), kAlbaD2Rohre,
     std::size(kAlbaD2Rohre), 21.0 / 26},
    {"ALBA_D3", 0.045, 0.047, 0.4, 0.03, 0, 0, -1, 0, 1e9, kAlbaD3Schnitte, std::size(kAlbaD3Schnitte), -1e4, 0, 0, 0, 0, nullptr,
     11.4 * kAlbaD3Quer, 1.5, 84, 5.5, 0, 69, true, 42.8, 0.79, -1, kAlbaD3Kaesten, std::size(kAlbaD3Kaesten), kAlbaD3Rohre,
     std::size(kAlbaD3Rohre), 21.0 / 25.5, kAlbaD3Felder, std::size(kAlbaD3Felder)}};
// MG nach der Seiten- und Draufsicht des Eindeckers, in Anteilen der Laenge des Originalstreifens:
// vorn der Kuehlmantel (60 %, Durchmesser 11 %), dahinter das Gehaeuse (40 %, 8 % hoch, 8 % breit),
// vorn ragt die Muendung 6 % heraus (Durchmesser 3 %). ANNAHME: Gehaeuse 1 Einheit in den Rumpf versenkt.
constexpr double kMgJacket = 0.60, kMgJacketDia = 0.11, kMgBoxHeight = 0.08, kMgBoxWidth = 0.08;
constexpr double kMgMuzzle = 0.06, kMgMuzzleDia = 0.03;
// Propellerachse ohne Propellerhaube (Wunsch des Nutzers): Welle vom Rumpf bis zur Nabe, Nabe mit
// Mutter vorn. ANNAHME (frei gewaehlt): Welle 3 %, Nabe 12 % des Propellerradius im Radius, Nabe
// 8 % lang, Mutter halb so dick und 5 % lang; Metallfarbe 65 wie die Spanndraehte.
constexpr double kShaft = 0.03, kHubRadius = 0.12, kHubLength = 0.08, kNutLength = 0.05;
constexpr std::uint8_t kMetalColor = 65;
constexpr double kBraceTube = 1.4; // Ruderstreben der Halberstadt (Zeichnung: 15 Pixel, 0,193 Einheiten je Pixel)
constexpr double kCutDepth = 0.436; // A-A: Kreis bis 0,436 Radien unter der Mitte (Breite 0,9 Radien)

const Vorlage* vorlageOf(const std::string& name) {
    for (const Vorlage& v : kVorlagen)
        if (name == v.name) return &v;
    return nullptr;
}

Vec3 pointOf(const Part& p, std::size_t i) {
    const Point3& q = p.points.at(i);
    return {double(q.x), double(q.y), double(q.z)};
}

Vec3 newell(const std::vector<Vec3>& pts) {
    Vec3 n;
    for (std::size_t i = 0; i < pts.size(); ++i) {
        const Vec3 a = pts[i], b = pts[(i + 1) % pts.size()];
        n.x += (a.y - b.y) * (a.z + b.z);
        n.y += (a.z - b.z) * (a.x + b.x);
        n.z += (a.x - b.x) * (a.y + b.y);
    }
    return n;
}

double spow(double v, double e) { return v < 0 ? -std::pow(-v, e) : std::pow(v, e); }

struct Builder {
    Mesh m;
    std::function<bool(Vec3)> flatAt; // gesetzt: grid schattiert Flaechen mit diesem Mittelpunkt flach

    std::uint32_t add(Vec3 p) {
        m.pos.push_back(p);
        m.nrm.push_back({});
        return static_cast<std::uint32_t>(m.pos.size() - 1);
    }

    // Flaeche mit Ausrichtung nach hint; smooth: Normale zaehlt fuer die Ecken.
    void face(std::vector<std::uint32_t> v, Vec3 hint, const MeshFace& style, bool smooth) {
        std::vector<Vec3> pts;
        for (auto i : v) pts.push_back(m.pos[i]);
        Vec3 n = newell(pts);
        if (dot(n, hint) < 0) {
            std::reverse(v.begin(), v.end());
            n = -n;
        }
        MeshFace f = style;
        f.v = std::move(v);
        f.facing = normalized(n);
        f.smooth = smooth;
        if (smooth)
            for (auto i : f.v) m.nrm[i] = m.nrm[i] + n; // nach Flaeche gewichtet
        m.faces.push_back(std::move(f));
    }

    // Vierecke zwischen benachbarten Reihen und Spalten eines Eckenrasters.
    template <class Hint, class Style>
    void grid(const std::vector<std::vector<std::uint32_t>>& g, bool wrap, Hint hint, Style style) {
        for (std::size_t r = 0; r + 1 < g.size(); ++r) {
            const std::size_t cols = g[r].size();
            for (std::size_t c = 0; c < (wrap ? cols : cols - 1); ++c) {
                const std::size_t c1 = (c + 1) % cols;
                std::vector<std::uint32_t> v{g[r][c], g[r][c1], g[r + 1][c1], g[r + 1][c]};
                Vec3 centre;
                for (auto i : v) centre = centre + m.pos[i] * 0.25;
                const bool smooth = !flatAt || !flatAt(centre);
                face(std::move(v), hint(centre, r, c), style(centre), smooth);
            }
        }
    }

    Mesh finish() {
        for (auto& n : m.nrm) n = normalized(n);
        return std::move(m);
    }
};

// --- Rumpf ---------------------------------------------------------------------------------------

using Point2 = std::pair<double, double>; // x, z eines Rumpfschnitts

struct Station {
    double y = 0, w = 0, top = 0, bot = 0;
    // Kastenrumpf: Umriss des Schnitts als Ring (x, z), gleich viele Ecken in jeder Station, Ecke k in
    // Richtung 2*pi*k/n von der Achse (0, zc) aus, 0 = oben, dann nach rechts. Leer = Superellipse.
    std::vector<Point2> ring;
    double zc() const { return (top + bot) / 2; }
    double hz() const { return (top - bot) / 2; }
};

// Laengsverlauf: Stationen nach y absteigend (Nase zuerst), linear dazwischen.
struct Profile {
    std::vector<Station> st;
    Station at(double y) const {
        if (y >= st.front().y) return st.front();
        if (y <= st.back().y) return st.back();
        for (std::size_t i = 0; i + 1 < st.size(); ++i)
            if (y <= st[i].y && y >= st[i + 1].y) {
                const Station &a = st[i], &b = st[i + 1];
                const double t = a.y == b.y ? 0 : (a.y - y) / (a.y - b.y);
                Station s{y, a.w + t * (b.w - a.w), a.top + t * (b.top - a.top), a.bot + t * (b.bot - a.bot), {}};
                if (a.ring.size() == b.ring.size())
                    for (std::size_t k = 0; k < a.ring.size(); ++k)
                        s.ring.push_back({a.ring[k].first + t * (b.ring[k].first - a.ring[k].first),
                                          a.ring[k].second + t * (b.ring[k].second - a.ring[k].second)});
                return s;
            }
        return st.back();
    }
};

Vec3 ringPoint(const Station& s, double theta) {
    return {s.w * spow(std::sin(theta), 2 / kRoundness), s.y, s.zc() + s.hz() * spow(std::cos(theta), 2 / kRoundness)};
}

// Abstand vom Punkt (cx, cz) in Richtung (dx, dz) (Laenge 1) bis zum Rand des Rings; -1 ohne Treffer.
double rayRing(const std::vector<Point2>& ring, double cx, double cz, double dx, double dz) {
    double best = -1;
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const auto [ax, az] = ring[i];
        const auto [bx, bz] = ring[(i + 1) % ring.size()];
        const double ex = bx - ax, ez = bz - az, den = dx * ez - dz * ex;
        if (std::abs(den) < 1e-12) continue;
        const double t = ((ax - cx) * ez - (az - cz) * ex) / den, u = ((ax - cx) * dz - (az - cz) * dx) / den;
        if (t >= 0 && u >= -1e-9 && u <= 1 + 1e-9 && t > best) best = t;
    }
    return best;
}

// Punkt der neuen Rumpfoberflaeche in Richtung des Originalpunkts p, von der Rumpfachse aus.
Vec3 onFuselage(const Profile& pr, Vec3 p, double lift) {
    const Station s = pr.at(p.y);
    const double dx = p.x, dz = p.z - s.zc();
    if (s.w < 0.5 || s.hz() < 0.5 || (std::abs(dx) < 1e-9 && std::abs(dz) < 1e-9)) return p;
    const Vec3 d = normalized({dx, 0, dz});
    if (!s.ring.empty()) {
        const double t = rayRing(s.ring, 0, s.zc(), d.x, d.z);
        if (t < 0) return p;
        return {d.x * (t + lift), p.y, s.zc() + d.z * (t + lift)};
    }
    const double r = std::pow(std::pow(std::abs(dx / s.w), kRoundness) + std::pow(std::abs(dz / s.hz()), kRoundness), -1 / kRoundness);
    return {dx * r + d.x * lift, p.y, s.zc() + dz * r + d.z * lift};
}

// Oberseite des Rumpfs ueber der Stelle x (senkrecht von oben); neben dem Rumpf dessen Mittelhoehe.
double hullTopAt(const Profile& pr, double x, double y) {
    const Station s = pr.at(y);
    if (s.ring.empty()) {
        const double u = std::abs(x) / std::max(s.w, 1e-9);
        if (u >= 1) return s.zc();
        return s.zc() + s.hz() * std::pow(1 - std::pow(u, kRoundness), 1 / kRoundness);
    }
    double z = -1e30;
    for (std::size_t i = 0; i < s.ring.size(); ++i) {
        const auto [ax, az] = s.ring[i];
        const auto [bx, bz] = s.ring[(i + 1) % s.ring.size()];
        if ((ax - x) * (bx - x) > 0 || ax == bx) continue;
        z = std::max(z, az + (bz - az) * (x - ax) / (bx - ax));
    }
    return z > -1e29 ? z : s.zc();
}

// Seitenwand des Rumpfs in der Hoehe z (side +1 rechts, -1 links).
Vec3 fuselageSide(const Profile& pr, double y, double z, double side) {
    const Station s = pr.at(y);
    if (!s.ring.empty()) {
        double x = 0;
        for (std::size_t i = 0; i < s.ring.size(); ++i) {
            const auto [ax, az] = s.ring[i];
            const auto [bx, bz] = s.ring[(i + 1) % s.ring.size()];
            if ((az - z) * (bz - z) > 0 || az == bz) continue;
            x = std::max(x, side * (ax + (bx - ax) * (z - az) / (bz - az)));
        }
        return {side * x, y, z};
    }
    const double dz = std::min(1.0, std::abs(z - s.zc()) / std::max(s.hz(), 1e-6));
    return {side * s.w * std::pow(1 - std::pow(dz, kRoundness), 1 / kRoundness), y, z};
}

// Ring einer Superellipse (runde Motorhaube vor einem Kastenrumpf), Ecken wie bei Station::ring.
std::vector<Point2> roundRing(const Station& s, int n) {
    std::vector<Point2> r;
    for (int k = 0; k < n; ++k) {
        const double th = 2 * kPi * k / n, sx = std::sin(th), cz = std::cos(th);
        double d = 0;
        if (s.w >= 0.5 && s.hz() >= 0.5)
            d = std::pow(std::pow(std::abs(sx / s.w), kRoundness) + std::pow(std::abs(cz / s.hz()), kRoundness), -1 / kRoundness);
        r.push_back({sx * d, s.zc() + cz * d});
    }
    return r;
}

// Ring nach Schnitt A-A des Eindeckers: Kreis mit Radius w, oben buendig mit top; unter der Mitte
// laeuft er bis kCutDepth Radien weiter, darunter senkrecht (ANNAHME fuer hoehere Schnitte), unten
// flach bei bot. Abgetastet wie Station::ring.
std::vector<Point2> cutCircleRing(const Station& s, int n) {
    const double R = s.w, zm = s.top - R;
    if (R < 0.5 || s.top - s.bot < 1) return roundRing(s, n);
    std::vector<Point2> right; // rechte Haelfte von oben nach unten
    constexpr int steps = 48;
    const double phiCut = std::acos(-kCutDepth);
    const double phiEnd = s.bot >= zm - kCutDepth * R ? std::acos(std::clamp((s.bot - zm) / R, -1.0, 1.0)) : phiCut;
    for (int k = 0; k <= steps; ++k) {
        const double phi = phiEnd * k / steps;
        right.push_back({R * std::sin(phi), zm + R * std::cos(phi)});
    }
    if (right.back().second > s.bot + 1e-9) right.push_back({right.back().first, s.bot});
    std::vector<Point2> outline = right;
    for (std::size_t i = right.size(); i-- > 1;) outline.push_back({-right[i].first, right[i].second});
    std::vector<Point2> r;
    for (int j = 0; j < n; ++j) {
        const double th = 2 * kPi * j / n, dx = std::sin(th), dz = std::cos(th);
        const double t = rayRing(outline, 0, s.zc(), dx, dz);
        if (t < 0) return roundRing(s, n);
        r.push_back({dx * t, s.zc() + dz * t});
    }
    return r;
}

// Ring eines Rechtecks mit elliptisch gerundeten Ecken (Querschnitt), abgetastet wie Station::ring.
std::vector<Point2> roundedRectRing(const Station& s, const Querschnitt& q, int n) {
    const double w = s.w, h = s.top - s.bot;
    if (w < 0.5 || h < 1) return roundRing(s, n);
    double tx = std::min(q.topX * w, w), tz = q.topZ * w, bx = std::min(q.botX * w, w), bz = q.botZ * w;
    if (tz + bz > h) { // zu hoch fuer den Schnitt: beide Rundungen gleich verkleinern
        const double k = h / (tz + bz);
        tz *= k, bz *= k;
    }
    std::vector<Point2> right; // rechte Haelfte von oben nach unten
    constexpr int steps = 16;
    for (int k = 0; k <= steps; ++k) {
        const double phi = kPi / 2 * k / steps;
        right.push_back({w - tx + tx * std::sin(phi), s.top - tz + tz * std::cos(phi)});
    }
    for (int k = 0; k <= steps; ++k) {
        const double phi = kPi / 2 + kPi / 2 * k / steps;
        right.push_back({w - bx + bx * std::sin(phi), s.bot + bz + bz * std::cos(phi)});
    }
    std::vector<Point2> outline;
    if (right.front().first > 1e-9) outline.push_back({0, s.top});
    outline.insert(outline.end(), right.begin(), right.end());
    if (right.back().first > 1e-9) outline.push_back({0, s.bot});
    for (std::size_t i = outline.size(); i-- > 0;)
        if (outline[i].first > 1e-9) outline.push_back({-outline[i].first, outline[i].second});
    std::vector<Point2> r;
    for (int j = 0; j < n; ++j) {
        const double th = 2 * kPi * j / n, dx = std::sin(th), dz = std::cos(th);
        const double t = rayRing(outline, 0, s.zc(), dx, dz);
        if (t < 0) return roundRing(s, n);
        r.push_back({dx * t, s.zc() + dz * t});
    }
    return r;
}

Querschnitt schnittAt(const Querschnitt* q, std::size_t n, double y) {
    if (y >= q[0].y) return q[0];
    for (std::size_t i = 0; i + 1 < n; ++i)
        if (y >= q[i + 1].y) {
            const double t = (q[i].y - y) / (q[i].y - q[i + 1].y);
            auto mix = [&](double a, double b) { return a + t * (b - a); };
            return {y, mix(q[i].topX, q[i + 1].topX), mix(q[i].topZ, q[i + 1].topZ), mix(q[i].botX, q[i + 1].botX), mix(q[i].botZ, q[i + 1].botZ)};
        }
    return q[n - 1];
}

// Ring aus dem Schnitt des Originals: konvexe Huelle der Schnittpunkte (beidseitig gespiegelt, die
// Modelle sind symmetrisch), abgetastet in n Richtungen von (0, zc).
std::vector<Point2> polygonRing(std::vector<Point2> pts, double zc, int n) {
    const std::size_t m = pts.size();
    for (std::size_t i = 0; i < m; ++i) pts.push_back({-pts[i].first, pts[i].second});
    std::sort(pts.begin(), pts.end());
    pts.erase(std::unique(pts.begin(), pts.end()), pts.end());
    if (pts.size() < 3) return {};
    auto cross = [](Point2 o, Point2 a, Point2 b) {
        return (a.first - o.first) * (b.second - o.second) - (a.second - o.second) * (b.first - o.first);
    };
    std::vector<Point2> h(2 * pts.size());
    std::size_t k = 0;
    for (std::size_t i = 0; i < pts.size(); ++i) {
        while (k >= 2 && cross(h[k - 2], h[k - 1], pts[i]) <= 0) --k;
        h[k++] = pts[i];
    }
    for (std::size_t i = pts.size() - 1, t = k + 1; i > 0; --i) {
        while (k >= t && cross(h[k - 2], h[k - 1], pts[i - 1]) <= 0) --k;
        h[k++] = pts[i - 1];
    }
    h.resize(k - 1);
    if (h.size() < 3) return {};
    std::vector<Point2> r;
    for (int j = 0; j < n; ++j) {
        const double th = 2 * kPi * j / n, dx = std::sin(th), dz = std::cos(th);
        const double t = rayRing(h, 0, zc, dx, dz);
        if (t < 0) return {};
        r.push_back({dx * t, zc + dz * t});
    }
    return r;
}

bool insidePolygon2(const std::vector<std::pair<double, double>>& poly, double x, double y, double tol) {
    bool in = false;
    double best = 1e30;
    for (std::size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const auto [xi, yi] = poly[i];
        const auto [xj, yj] = poly[j];
        if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) in = !in;
        const double ex = xj - xi, ey = yj - yi, l2 = ex * ex + ey * ey;
        const double t = l2 > 0 ? std::clamp(((x - xi) * ex + (y - yi) * ey) / l2, 0.0, 1.0) : 0;
        best = std::min(best, std::hypot(x - xi - t * ex, y - yi - t * ey));
    }
    return in || best <= tol;
}

// Liegt x auf dem ebenen Polygon (innerhalb tol)? Liefert den Abstand zur Ebene oder -1.
double onPolygon(const std::vector<Vec3>& poly, Vec3 x, double tol) {
    const Vec3 n = normalized(newell(poly));
    const double dist = std::abs(dot(n, x - poly[0]));
    // In die Ebene mit der kleinsten Verzerrung projizieren.
    const double ax = std::abs(n.x), ay = std::abs(n.y), az = std::abs(n.z);
    auto proj = [&](Vec3 p) {
        if (ax >= ay && ax >= az) return std::pair{p.y, p.z};
        if (ay >= az) return std::pair{p.x, p.z};
        return std::pair{p.x, p.y};
    };
    std::vector<std::pair<double, double>> q;
    for (const auto& p : poly) q.push_back(proj(p));
    const auto [px, py] = proj(x);
    return insidePolygon2(q, px, py, tol) ? dist : -1;
}

// Schnitt eines Strahls mit einem ebenen Polygon: t oder -1.
double rayPolygon(const std::vector<Vec3>& poly, Vec3 a, Vec3 d) {
    const Vec3 n = normalized(newell(poly));
    const double den = dot(n, d);
    if (std::abs(den) < 1e-9) return -1;
    const double t = dot(n, poly[0] - a) / den;
    if (t <= 0) return -1;
    return onPolygon(poly, a + d * t, 0.5) >= 0 ? t : -1;
}

// Dreiecke eines konvexen Polygons, fein unterteilt (Kantenlaenge hoechstens edge).
std::vector<std::array<Vec3, 3>> subdivide(const std::vector<Vec3>& poly, double edge) {
    std::vector<std::array<Vec3, 3>> out;
    for (std::size_t i = 1; i + 1 < poly.size(); ++i) {
        const Vec3 a = poly[0], b = poly[i], c = poly[i + 1];
        const double l = std::max({std::sqrt(dot(b - a, b - a)), std::sqrt(dot(c - b, c - b)), std::sqrt(dot(a - c, a - c))});
        const int n = std::clamp(static_cast<int>(std::ceil(l / edge)), 1, 40);
        auto p = [&](int u, int v) { return a + (b - a) * (double(u) / n) + (c - a) * (double(v) / n); };
        for (int u = 0; u < n; ++u)
            for (int v = 0; u + v < n; ++v) {
                out.push_back({p(u, v), p(u + 1, v), p(u, v + 1)});
                if (u + v + 1 < n) out.push_back({p(u + 1, v), p(u + 1, v + 1), p(u, v + 1)});
            }
    }
    return out;
}

// --- Tragflaechen und Leitwerke ------------------------------------------------------------------

enum class Axis { X, Z }; // Ebene x = const (Seitenleitwerk) oder z = const (Tragflaeche, Hoehenleitwerk)

// Ebene eines Vielecks: d = plane + tiltS * s + tiltY * y mit d = z (Achse Z, s = x) oder d = x
// (Achse X, s = z). Leicht geneigte Ebenen (bis 15 Grad, Abweichung hoechstens 1 Einheit) zaehlen
// mit, etwa das Hoehenleitwerk des Dreideckers.
struct Plane {
    Axis axis = Axis::Z;
    double plane = 0, tiltS = 0, tiltY = 0;
    bool operator<(const Plane& o) const { return std::tie(axis, plane, tiltS, tiltY) < std::tie(o.axis, o.plane, o.tiltS, o.tiltY); }
};

bool fitPlane(const std::vector<Vec3>& poly, Axis axis, Plane& out) {
    auto sd = [&](Vec3 p) { return axis == Axis::Z ? std::array<double, 3>{p.x, p.y, p.z} : std::array<double, 3>{p.z, p.y, p.x}; };
    bool same = true;
    for (const auto& p : poly) same = same && sd(p)[2] == sd(poly[0])[2];
    out = {axis, sd(poly[0])[2], 0, 0};
    if (same) return true;
    // kleinste Quadrate fuer d = a + b s + c y
    double m[3][4] = {};
    for (const auto& p : poly) {
        const auto [s, y, d] = sd(p);
        const double r[3] = {1, s, y};
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) m[i][j] += r[i] * r[j];
            m[i][3] += r[i] * d;
        }
    }
    for (int c = 0; c < 3; ++c) { // Gauss mit Pivotsuche
        int piv = c;
        for (int r = c + 1; r < 3; ++r)
            if (std::abs(m[r][c]) > std::abs(m[piv][c])) piv = r;
        if (std::abs(m[piv][c]) < 1e-9) return false;
        for (int k = 0; k < 4; ++k) std::swap(m[c][k], m[piv][k]);
        for (int r = 0; r < 3; ++r) {
            if (r == c) continue;
            const double f = m[r][c] / m[c][c];
            for (int k = 0; k < 4; ++k) m[r][k] -= f * m[c][k];
        }
    }
    out.plane = m[0][3] / m[0][0];
    out.tiltS = m[1][3] / m[1][1];
    out.tiltY = m[2][3] / m[2][2];
    if (std::hypot(out.tiltS, out.tiltY) > std::tan(15 * kPi / 180)) return false;
    for (const auto& p : poly) {
        const auto [s, y, d] = sd(p);
        if (std::abs(out.plane + out.tiltS * s + out.tiltY * y - d) > 1) return false;
    }
    return true;
}

bool planeOf(const std::vector<Vec3>& poly, Plane& out) {
    if (poly.size() < 3) return false;
    bool sameX = true, sameZ = true;
    for (const auto& p : poly) {
        sameX = sameX && p.x == poly[0].x;
        sameZ = sameZ && p.z == poly[0].z;
    }
    if (sameZ) return fitPlane(poly, Axis::Z, out);
    if (sameX) return fitPlane(poly, Axis::X, out);
    return fitPlane(poly, Axis::Z, out) || fitPlane(poly, Axis::X, out);
}

struct Surface {
    Axis axis = Axis::Z;
    double plane = 0, tiltS = 0, tiltY = 0;
    std::vector<std::vector<std::pair<double, double>>> polys; // (Spannweite s, Laengsachse y)
    MeshFace style;
    double thickness = kTailThickness, camber = 0, camberAt = kCamberAt;
    bool wing = false; // Tragflaeche (sonst Leitwerk oder Verkleidung)

    double smin() const {
        double v = 1e30;
        for (const auto& p : polys)
            for (const auto& q : p) v = std::min(v, q.first);
        return v;
    }
    double smax() const {
        double v = -1e30;
        for (const auto& p : polys)
            for (const auto& q : p) v = std::max(v, q.first);
        return v;
    }
    // Profilsehne bei s: vorn yhi, hinten ylo. false, wenn s ausserhalb liegt.
    bool chord(double s, double& ylo, double& yhi) const {
        ylo = 1e30;
        yhi = -1e30;
        for (const auto& p : polys)
            for (std::size_t i = 0; i < p.size(); ++i) {
                const auto [s0, y0] = p[i];
                const auto [s1, y1] = p[(i + 1) % p.size()];
                if (s0 == s1) {
                    if (std::abs(s0 - s) < 1e-6) {
                        ylo = std::min({ylo, y0, y1});
                        yhi = std::max({yhi, y0, y1});
                    }
                    continue;
                }
                if ((s0 - s) * (s1 - s) > 0) continue;
                const double y = y0 + (y1 - y0) * (s - s0) / (s1 - s0);
                ylo = std::min(ylo, y);
                yhi = std::max(yhi, y);
            }
        return ylo <= yhi;
    }
    // u: 0 = Vorderkante, 1 = Hinterkante; Rueckgabe in Sehnenlaengen.
    static double halfThickness(double t, double u) {
        return 5 * t * (0.2969 * std::sqrt(u) - 0.1260 * u - 0.3516 * u * u + 0.2843 * u * u * u - 0.1036 * u * u * u * u);
    }
    // Woelbungslinie, um die halbe Woelbung abgesenkt: das Profil liegt mittig um die Originalebene.
    double meanLine(double u) const {
        if (camber == 0) return 0;
        const double p = camberAt;
        const double m = u < p ? camber / (p * p) * (2 * p * u - u * u) : camber / ((1 - p) * (1 - p)) * (1 - 2 * p + 2 * p * u - u * u);
        return m - camber / 2;
    }
    double at(double s, double y) const { return plane + tiltS * s + tiltY * y; } // Mittelebene
    Vec3 place(double s, double y, double d) const { return axis == Axis::Z ? Vec3{s, y, d} : Vec3{d, y, s}; }
    Vec3 normalDir() const { return axis == Axis::Z ? Vec3{0, 0, 1} : Vec3{1, 0, 0}; }
    Vec3 spanDir() const { return axis == Axis::Z ? Vec3{1, 0, 0} : Vec3{0, 0, 1}; }
    // Punkt auf der Oberseite (side +1) oder Unterseite (-1) ueber (s, y).
    Vec3 onSurface(double s, double y, int side, double lift) const {
        double ylo, yhi;
        if (!chord(s, ylo, yhi)) return place(s, y, at(s, y) + side * lift);
        const double c = std::max(yhi - ylo, 1e-6);
        const double u = std::clamp((yhi - y) / c, 0.0, 1.0);
        return place(s, y, at(s, y) + (meanLine(u) + side * halfThickness(thickness, u)) * c + side * lift);
    }
};

// Ecken eines Umrisses abrunden: quadratische Bezierkurve zwischen zwei Punkten auf den Nachbarkanten,
// je 45 % der kuerzeren Kante (hoechstens cap) von der Ecke entfernt (so beruehren sich benachbarte
// Rundungen nicht).
// Ecken mit keep(i) bleiben spitz.
std::vector<std::pair<double, double>> roundCorners(const std::vector<std::pair<double, double>>& p,
                                                    const std::function<bool(std::size_t)>& keep, double cap) {
    constexpr int steps = 6;
    std::vector<std::pair<double, double>> out;
    const std::size_t n = p.size();
    for (std::size_t i = 0; i < n; ++i) {
        const auto [ax, ay] = p[(i + n - 1) % n];
        const auto [bx, by] = p[i];
        const auto [cx, cy] = p[(i + 1) % n];
        const double la = std::hypot(ax - bx, ay - by), lc = std::hypot(cx - bx, cy - by);
        if (keep(i) || la < 1e-6 || lc < 1e-6) {
            out.push_back(p[i]);
            continue;
        }
        const double t = std::min(0.45 * std::min(la, lc), cap);
        const double px = bx + (ax - bx) * t / la, py = by + (ay - by) * t / la;
        const double qx = bx + (cx - bx) * t / lc, qy = by + (cy - by) * t / lc;
        for (int k = 0; k <= steps; ++k) {
            const double u = double(k) / steps, w0 = (1 - u) * (1 - u), w1 = 2 * u * (1 - u), w2 = u * u;
            out.push_back({w0 * px + w1 * bx + w2 * qx, w0 * py + w1 * by + w2 * qy});
        }
    }
    return out;
}

// Vielecke einer Flaeche, die eine Kante gemeinsam haben, zu einem Umriss vereinen (Seitenruder des
// Eindeckers: Neuneck und Dreieck).
std::vector<std::vector<std::pair<double, double>>> mergeShared(std::vector<std::vector<std::pair<double, double>>> polys) {
    auto same = [](std::pair<double, double> a, std::pair<double, double> c) { return std::hypot(a.first - c.first, a.second - c.second) < 0.5; };
    for (bool merged = true; merged;) {
        merged = false;
        for (std::size_t i = 0; i < polys.size() && !merged; ++i)
            for (std::size_t j = 0; j < polys.size() && !merged; ++j) {
                if (i == j) continue;
                const auto &P = polys[i], &Q = polys[j];
                const std::size_t n = P.size(), m = Q.size();
                for (std::size_t k = 0; k < n && !merged; ++k) {
                    const auto a = P[k], c = P[(k + 1) % n]; // Kante a -> c von P
                    std::size_t qa = m, qc = m;
                    for (std::size_t t = 0; t < m; ++t) {
                        if (same(Q[t], a)) qa = t;
                        if (same(Q[t], c)) qc = t;
                    }
                    if (qa == m || qc == m) continue;
                    const bool forward = (qa + 1) % m == qc, backward = (qc + 1) % m == qa;
                    if (!forward && !backward) continue;
                    std::vector<std::pair<double, double>> out;
                    for (std::size_t t = 0; t < n; ++t) out.push_back(P[(k + 1 + t) % n]); // c ... a
                    // Weg in Q von a nach c ohne die gemeinsame Kante, ohne die Enden
                    for (std::size_t t = 1; t + 1 < m; ++t) out.push_back(forward ? Q[(qa + m - t) % m] : Q[(qa + t) % m]);
                    polys[i] = std::move(out);
                    polys.erase(polys.begin() + static_cast<std::ptrdiff_t>(j));
                    merged = true;
                }
            }
    }
    return polys;
}

void buildSurface(Builder& b, const Surface& sf) {
    const double s0 = sf.smin(), s1 = sf.smax();
    if (s1 - s0 < 1) return;
    std::vector<double> ss;
    for (const auto& p : sf.polys)
        for (const auto& q : p) ss.push_back(q.first);
    std::sort(ss.begin(), ss.end());
    ss.erase(std::unique(ss.begin(), ss.end(), [](double a, double c) { return std::abs(a - c) < 0.01; }), ss.end());
    std::vector<double> st;
    for (std::size_t i = 0; i + 1 < ss.size(); ++i) {
        const int n = std::max(1, static_cast<int>(std::ceil((ss[i + 1] - ss[i]) / kSpanStep)));
        for (int k = 0; k < n; ++k) st.push_back(ss[i] + (ss[i + 1] - ss[i]) * k / n);
    }
    st.push_back(ss.back());
    st.front() += 0.02; // Enden knapp innen, damit die Sehne eindeutig ist
    st.back() -= 0.02;

    std::vector<double> us(kChord + 1);
    for (int k = 0; k <= kChord; ++k) us[static_cast<std::size_t>(k)] = (1 - std::cos(kPi * k / kChord)) / 2;
    // Profilschleife: Oberseite von der Hinterkante zur Vorderkante, dann Unterseite zurueck.
    std::vector<std::pair<double, int>> loop;
    for (int k = kChord; k >= 0; --k) loop.push_back({us[static_cast<std::size_t>(k)], +1});
    for (int k = 1; k <= kChord; ++k) loop.push_back({us[static_cast<std::size_t>(k)], -1});

    std::vector<std::vector<std::uint32_t>> g;
    std::vector<double> chords;
    for (double s : st) {
        double ylo, yhi;
        if (!sf.chord(s, ylo, yhi)) continue;
        const double c = yhi - ylo;
        std::vector<std::uint32_t> row;
        for (const auto& [u, side] : loop)
            row.push_back(b.add(sf.place(s, yhi - u * c, sf.at(s, yhi - u * c) + (sf.meanLine(u) + side * Surface::halfThickness(sf.thickness, u)) * c)));
        g.push_back(std::move(row));
        chords.push_back(c);
    }
    if (g.size() < 2) return;
    const Vec3 nd = sf.normalDir();
    const auto half = static_cast<std::size_t>(kChord);
    b.grid(g, false, [&](Vec3, std::size_t, std::size_t c) { return c < half ? nd : -nd; }, [&](Vec3) { return sf.style; });
    // Endflaechen, wo die Sehne nicht auf null zulaeuft.
    const Vec3 sd = sf.spanDir();
    for (const bool last : {false, true}) {
        if ((last ? chords.back() : chords.front()) < 1) continue;
        std::vector<std::uint32_t> cap;
        for (auto i : (last ? g.back() : g.front())) cap.push_back(b.add(b.m.pos[i]));
        b.face(std::move(cap), last ? sd : -sd, sf.style, false);
    }
}

// Rad: Drehkoerper um die x-Achse durch centre; Profil aus Radscheibe (Farbe disc) und Reifen.
void buildWheel(Builder& b, Vec3 centre, double radius, std::uint8_t disc) {
    const double tube = kTireTube * radius, rim = radius - 2 * tube, hubBulge = tube * 0.9;
    // Profilpunkte (Abstand zur Achse, Versatz in x), von der Nabe aussen ueber den Reifen zur Nabe innen.
    std::vector<std::pair<double, double>> diskOut, tire, diskIn;
    // Reifenquerschnitt: Kreis um (rim + tube, 0); er beginnt und endet bei 150 Grad, wo die Scheibe
    // ansetzt (0 Grad = aeusserster Umfang).
    constexpr int dn = 4, tn = 12;
    constexpr double join = 150 * kPi / 180;
    const double rimJ = rim + tube * (1 + std::cos(join)), dxJ = tube * std::sin(join);
    for (int i = 0; i <= dn; ++i) {
        const double t = double(i) / dn; // Scheibe: zur Nabe hin gewoelbt
        diskOut.push_back({rimJ * t, dxJ + (hubBulge - dxJ) * (1 - t * t)});
    }
    for (int i = 0; i <= tn; ++i) {
        const double psi = join - 2 * join * i / tn;
        tire.push_back({rim + tube + tube * std::cos(psi), tube * std::sin(psi)});
    }
    for (int i = dn; i >= 0; --i) {
        const double t = double(i) / dn;
        diskIn.push_back({rimJ * t, -(dxJ + (hubBulge - dxJ) * (1 - t * t))});
    }
    MeshFace discStyle, tireStyle;
    discStyle.color = disc;
    tireStyle.color = kTireColor;
    discStyle.bias = tireStyle.bias = 0.3;
    auto revolve = [&](const std::vector<std::pair<double, double>>& prof, const MeshFace& st) {
        std::vector<std::vector<std::uint32_t>> g;
        for (const auto& [rho, dx] : prof) {
            std::vector<std::uint32_t> row;
            for (int k = 0; k < kRing; ++k) {
                const double a = 2 * kPi * k / kRing;
                row.push_back(b.add({centre.x + dx, centre.y + rho * std::cos(a), centre.z + rho * std::sin(a)}));
            }
            g.push_back(std::move(row));
        }
        b.grid(g, true, [&](Vec3 c, std::size_t, std::size_t) {
            const Vec3 r{0, c.y - centre.y, c.z - centre.z};
            return normalized(r) + Vec3{c.x - centre.x, 0, 0} * (1.0 / std::max(tube, 1e-6));
        }, [&](Vec3) { return st; });
    };
    revolve(diskOut, discStyle);
    revolve(tire, tireStyle);
    revolve(diskIn, discStyle);
}

// Zweiblattpropeller in der Ebene y = hub.y, Drehachse parallel zu y.
// Drehkoerper um eine Achse parallel zu y durch (cx, cz). Profil (Radius, y) von hinten nach vorn; jeder
// Abschnitt bekommt eigene Ecken (Kanten zwischen Mantel und Deckel bleiben scharf).
void buildLathe(Builder& b, double cx, double cz, const std::vector<std::pair<double, double>>& prof, const MeshFace& style) {
    constexpr int n = 16;
    for (std::size_t i = 0; i + 1 < prof.size(); ++i) {
        const auto [r0, y0] = prof[i];
        const auto [r1, y1] = prof[i + 1];
        const double nr = y1 - y0, ny = -(r1 - r0); // Normale des Abschnitts im Profil (nach aussen)
        std::vector<std::vector<std::uint32_t>> g(2);
        for (int k = 0; k < n; ++k) {
            const double th = 2 * kPi * k / n, sx = std::sin(th), cz2 = std::cos(th);
            g[0].push_back(b.add({cx + r0 * sx, y0, cz + r0 * cz2}));
            g[1].push_back(b.add({cx + r1 * sx, y1, cz + r1 * cz2}));
        }
        b.grid(g, true, [&](Vec3 c, std::size_t, std::size_t) { return Vec3{(c.x - cx) * nr, ny * 10, (c.z - cz) * nr}; },
               [&](Vec3) { return style; });
    }
}

// Drehkoerper um eine senkrechte Achse durch (cx, cy). Profil (Radius, z) von unten nach oben.
void buildLatheZ(Builder& b, double cx, double cy, const std::vector<std::pair<double, double>>& prof, const MeshFace& style) {
    constexpr int n = 12;
    for (std::size_t i = 0; i + 1 < prof.size(); ++i) {
        const auto [r0, z0] = prof[i];
        const auto [r1, z1] = prof[i + 1];
        const double nr = z1 - z0, nz = -(r1 - r0);
        std::vector<std::vector<std::uint32_t>> g(2);
        for (int k = 0; k < n; ++k) {
            const double th = 2 * kPi * k / n, sx = std::sin(th), sy = std::cos(th);
            g[0].push_back(b.add({cx + r0 * sx, cy + r0 * sy, z0}));
            g[1].push_back(b.add({cx + r1 * sx, cy + r1 * sy, z1}));
        }
        b.grid(g, true, [&](Vec3 c, std::size_t, std::size_t) { return Vec3{(c.x - cx) * nr, (c.y - cy) * nr, nz * 10}; },
               [&](Vec3) { return style; });
    }
}

// Koerper aus acht Ecken: 0..3 unten, 4..7 oben, jeweils im gleichen Umlauf; flache Seiten.
void buildBlock(Builder& b, const std::array<Vec3, 8>& P, const MeshFace& style) {
    Vec3 mid;
    for (const Vec3& p : P) mid = mid + p * 0.125;
    const int quads[6][4] = {{0, 1, 2, 3}, {4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}};
    for (const auto& q : quads) {
        std::vector<std::uint32_t> v;
        Vec3 c;
        for (int k = 0; k < 4; ++k) v.push_back(b.add(P[static_cast<std::size_t>(q[k])])), c = c + P[static_cast<std::size_t>(q[k])] * 0.25;
        b.face(std::move(v), c - mid, style, false);
    }
}

// Quader mit flachen Seiten.
void buildBox(Builder& b, Vec3 lo, Vec3 hi, const MeshFace& style) {
    auto P = [&](int i) { return Vec3{i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z}; };
    const int quads[6][4] = {{0, 2, 6, 4}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 1, 3, 2}, {4, 5, 7, 6}};
    const Vec3 hints[6] = {{-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}};
    for (int f = 0; f < 6; ++f) {
        std::vector<std::uint32_t> v;
        for (int k = 0; k < 4; ++k) v.push_back(b.add(P(quads[f][k])));
        b.face(std::move(v), hints[f], style, false);
    }
}

void buildPropeller(Builder& b, Vec3 hub, double radius) {
    MeshFace st;
    st.color = kWoodColor;
    st.bias = 0.3;
    const double pitch = 2 * kPi * 0.75 * radius * std::tan(kBladePitch); // Steigung
    constexpr int spans = 14, chordN = 6;
    for (int blade = 0; blade < 2; ++blade) {
        const double phi = kBladeAngle + kPi * blade;
        const Vec3 e{std::sin(phi), 0, std::cos(phi)}; // Blattachse
        const Vec3 t{std::cos(phi), 0, -std::sin(phi)}; // Drehrichtung
        const Vec3 a{0, 1, 0};
        std::vector<std::vector<std::uint32_t>> g;
        for (int i = 0; i <= spans; ++i) {
            const double x = 0.12 + 0.88 * (1 - std::cos(kPi / 2 * i / spans)); // zur Spitze dichter
            const double r = std::min(1.0, x) * radius;
            const double beta = std::atan(pitch / (2 * kPi * std::max(r, 1.0)));
            double width = std::sqrt(std::max(0.0, 1 - std::pow((x - 0.6) / 0.62, 2)));
            if (x > 0.88) width *= std::sqrt(std::max(0.0, 1 - std::pow((x - 0.88) / 0.12, 2)));
            const double c = std::max(kBladeChord * radius * width, 0.01);
            const double thick = 0.25 - 0.17 * (x - 0.12) / 0.88; // Dicke im Verhaeltnis zur Tiefe
            const Vec3 chordDir = t * std::cos(beta) + a * std::sin(beta); // zur Vorderkante
            const Vec3 up = a * std::cos(beta) - t * std::sin(beta);        // Saugseite nach vorn
            const Vec3 centre = hub + e * r;
            std::vector<std::uint32_t> row;
            for (int k = 0; k <= 2 * chordN; ++k) {
                const bool upper = k <= chordN;
                const double u = (1 - std::cos(kPi * (upper ? chordN - k : k - chordN) / chordN)) / 2;
                const double h = Surface::halfThickness(thick, u) * c * (upper ? 1 : -1) + 0.02 * c * std::sin(kPi * u);
                row.push_back(b.add(centre + chordDir * (c * (0.4 - u)) + up * h));
            }
            g.push_back(std::move(row));
        }
        b.grid(g, false, [&](Vec3, std::size_t, std::size_t k) { return k < static_cast<std::size_t>(chordN) ? a : -a; },
               [&](Vec3) { return st; });
    }
}

// Strebe von a nach c als Rohr mit Tropfenprofil. Darunter bleibt die Linie des Originals (1 Pixel),
// damit die Strebe auch dort sichtbar ist, wo das Rohr schmaler als ein Pixel waere.
// tube > 0: rundes Rohr mit diesem Radius statt des Tropfenprofils.
void buildStrut(Builder& b, Vec3 a, Vec3 c, const MeshFace& style, double tube = 0) {
    MeshFace line = style;
    line.thin = true;
    line.v = {b.add(a), b.add(c)};
    b.m.faces.push_back(line);
    const Vec3 axis = normalized(c - a);
    if (dot(c - a, c - a) < 1) return;
    Vec3 chord = Vec3{0, 1, 0} - axis * axis.y; // Flugrichtung quer zur Strebe
    if (dot(chord, chord) < 1e-4) chord = Vec3{1, 0, 0} - axis * axis.x;
    chord = normalized(chord);
    const Vec3 side = normalized(cross(axis, chord));
    constexpr int n = 6;
    std::vector<std::pair<double, int>> loop; // (u, Seite), Hinterkante -> Vorderkante -> Hinterkante
    for (int k = n; k >= 0; --k) loop.push_back({(1 - std::cos(kPi * k / n)) / 2, +1});
    for (int k = 1; k < n; ++k) loop.push_back({(1 - std::cos(kPi * k / n)) / 2, -1});
    MeshFace st = style;
    st.bias = 0.3;
    std::vector<std::vector<std::uint32_t>> g;
    for (const Vec3 end : {a, c}) {
        std::vector<std::uint32_t> row;
        for (const auto& [u, sd] : loop)
            row.push_back(tube > 0 ? b.add(end + chord * (tube * std::cos(kPi * u)) + side * (sd * tube * std::sin(kPi * u)))
                                   : b.add(end + chord * (kStrutChord * (0.35 - u)) + side * (sd * kStrutChord * Surface::halfThickness(kStrutThickness, u))));
        g.push_back(std::move(row));
    }
    const Vec3 mid = (a + c) * 0.5;
    b.grid(g, true, [&](Vec3 p, std::size_t, std::size_t) { const Vec3 r = p - mid; return r - axis * dot(r, axis); }, [&](Vec3) { return st; });
    for (int e = 0; e < 2; ++e) { // Enden (meist in Flaeche oder Rumpf verborgen)
        std::vector<std::uint32_t> cap;
        for (auto i : g[static_cast<std::size_t>(e)]) cap.push_back(b.add(b.m.pos[i]));
        b.face(std::move(cap), e == 0 ? -axis : axis, st, false);
    }
}

std::pair<double, double> to2(const Surface& sf, Vec3 p) { return sf.axis == Axis::Z ? std::pair{p.x, p.y} : std::pair{p.z, p.y}; }

// Originalflaeche als eigenes Stueck des Netzes uebernehmen.
void copyFace(Builder& b, const Part& part, const Face& f) {
    MeshFace mf;
    mf.color = f.color1;
    mf.zone = f.zone;
    mf.switchId = part.switchId;
    mf.group = f.group;
    if (f.normal >= 0) mf.facing = pointOf(part, static_cast<std::size_t>(f.normal));
    for (auto i : f.indices) mf.v.push_back(b.add(pointOf(part, i)));
    b.m.faces.push_back(std::move(mf));
}

void addDecal(Builder& b, const std::vector<Vec3>& poly, const Part& part, const Face& f, Vec3 outward,
              const std::function<Vec3(Vec3)>& onto) {
    MeshFace style;
    style.color = f.color1;
    style.zone = f.zone;
    style.switchId = part.switchId;
    style.group = f.group;
    style.bias = 1.0;
    for (const auto& t : subdivide(poly, kDecalEdge)) {
        std::vector<std::uint32_t> v;
        for (const auto& p : t) v.push_back(b.add(onto(p)));
        b.face(std::move(v), outward, style, false);
    }
}

} // namespace

std::optional<Mesh> remodel(const std::string& name, const Model& m, bool force) {
    // Verfeinert werden vorerst nur Albatros D. II und D. III (Wunsch des Nutzers, 21.12.2026: die
    // uebrigen zeigen wieder das Original und kommen einzeln nacheinander hinzu), dazu Eindecker und Halberstadt
    // nach den Dreiseitenansichten des Nutzers (kVorlagen). Die Regeln fuer die
    // anderen deutschen Flugzeuge bleiben erhalten; --dump-model baut jedes Modell mit force um.
    static const char* const kDetailedModels[] = {"ALBA_D2", "ALBA_D3", "FOKE3", "HALBD2"};
    // ANNAHME (Vorbild, nicht aus den Daten): Fokker Dr. I, D. VII und D. VIII hatten freitragende
    // Flaechen ohne Spanndraehte.
    static const char* const kCantilever[] = {"FOKDR1", "FOKD7", "FOKD8"};
    // Kastenrumpf (Hinweis des Nutzers: Fokker Eindecker und Dr. I hatten keinen runden Rumpf): Hinter
    // der Motorhaube folgt der Querschnitt dem Schnitt des Originals statt einer Superellipse.
    static const char* const kBoxFuselage[] = {"FOKE3", "FOKDR1"};
    bool known = force, cantilever = false, box = false;
    for (const char* n : kDetailedModels) known = known || name == n;
    for (const char* n : kCantilever) cantilever = cantilever || name == n;
    for (const char* n : kBoxFuselage) box = box || name == n;
    if (!known || m.details.empty()) return std::nullopt;
    const Vorlage* vorlage = vorlageOf(name);
    const Detail& d = m.details.back();
    if (d.parts.empty()) return std::nullopt;
    Builder b;
    auto note = [&](const std::string& t) { b.m.report += t + "\n"; };
    auto polyOf = [](const Part& p, const Face& f) {
        std::vector<Vec3> v;
        for (auto i : f.indices) v.push_back(pointOf(p, i));
        return v;
    };
    auto centreOf = [](const std::vector<Vec3>& poly) {
        Vec3 c;
        for (const auto& p : poly) c = c + p * (1.0 / poly.size());
        return c;
    };
    const std::size_t none = d.parts.size();

    // Rumpf: das Bauteil ohne Schalter mit den meisten Flaechen in Zone 4 (Rumpf). Dazu kommen Bauteile
    // ohne Schalter und ohne Linien, deren Vielecke ueberwiegend in Zone 5 (Motorhaube) liegen, beide
    // Seiten umfassen und an den Rumpf reichen (Bug von Halberstadt, Siemens, D. VIII). Ein Bauteil nur
    // aus Zone 5 vor dem Rumpf ist dagegen die Propellerhaube.
    std::size_t main = none;
    int mainCount = 0;
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        const Part& p = d.parts[pi];
        if (p.switchId != -1) continue;
        int n = 0;
        for (const Face& f : p.faces) n += f.indices.size() >= 3 && f.group == 0 && f.zone == 4;
        if (n > mainCount) mainCount = n, main = pi;
    }
    if (main == none || mainCount < 3) return std::nullopt;
    double mainFront = -1e30;
    for (const Face& f : d.parts[main].faces)
        if (f.indices.size() >= 3)
            for (auto i : f.indices) mainFront = std::max(mainFront, double(d.parts[main].points.at(i).y));
    std::vector<bool> isBody(d.parts.size(), false);
    isBody[main] = true;
    auto zone5Only = [](const Part& p) {
        bool ok = !p.faces.empty();
        for (const Face& f : p.faces) ok = ok && f.zone == 5 && f.indices.size() >= 3;
        return ok;
    };
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        const Part& p = d.parts[pi];
        if (pi == main || p.switchId != -1 || p.faces.empty()) continue;
        int polys = 0, cowl = 0;
        bool lines = false;
        double xmin = 1e30, xmax = -1e30, ymin = 1e30;
        for (const Face& f : p.faces) {
            if (f.indices.size() < 3) {
                lines = true;
                continue;
            }
            ++polys;
            cowl += f.zone == 5;
            for (auto i : f.indices) {
                xmin = std::min(xmin, double(p.points.at(i).x));
                xmax = std::max(xmax, double(p.points.at(i).x));
                ymin = std::min(ymin, double(p.points.at(i).y));
            }
        }
        if (lines || polys == 0 || 2 * cowl < polys || xmin >= 0 || xmax <= 0 || ymin > mainFront + 1) continue;
        if (zone5Only(p) && ymin >= mainFront - 1) continue; // Propellerhaube
        isBody[pi] = true;
    }
    struct BodyFace {
        const Part* part;
        const Face* f;
        std::vector<Vec3> pts;
    };
    std::vector<BodyFace> bodyFaces;
    std::string bodyParts;
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        if (!isBody[pi]) continue;
        bodyParts += " " + std::to_string(pi);
        for (const Face& f : d.parts[pi].faces) bodyFaces.push_back({&d.parts[pi], &f, polyOf(d.parts[pi], f)});
    }

    // Flaechen, deren Ecken alle auf einer groesseren Rumpfflaeche liegen (Cockpit), liegen auf; die
    // uebrigen bilden die Huelle. Den Laengsverlauf liefern Schnitte der Huelle bei festem y: halbe
    // Breite, Ober- und Unterkante des Schnitts.
    auto areaOf = [](const std::vector<Vec3>& poly) { return std::sqrt(dot(newell(poly), newell(poly))); };
    std::vector<const BodyFace*> hull, inset;
    for (const BodyFace& bf : bodyFaces) {
        if (bf.pts.size() < 3 || bf.f->group != 0) continue;
        bool lies = false;
        for (const BodyFace& o : bodyFaces) {
            if (&o == &bf || o.pts.size() < 3 || o.f->group != 0 || areaOf(o.pts) <= areaOf(bf.pts)) continue;
            bool all = true;
            for (const Vec3& p : bf.pts) {
                const double dist = onPolygon(o.pts, p, 1.0);
                all = all && dist >= 0 && dist <= 1.5;
            }
            lies = lies || all;
        }
        (lies ? inset : hull).push_back(&bf);
    }
    auto sectionAt = [&](double y, Station& s, std::vector<Point2>* pts = nullptr) {
        s = {y, 0, -1e30, 1e30, {}};
        auto take = [&](Vec3 p) {
            s.w = std::max(s.w, std::abs(p.x));
            s.top = std::max(s.top, p.z);
            s.bot = std::min(s.bot, p.z);
            if (pts) pts->push_back({p.x, p.z});
        };
        for (const BodyFace* f : hull)
            for (std::size_t i = 0; i < f->pts.size(); ++i) {
                const Vec3 a = f->pts[i], c = f->pts[(i + 1) % f->pts.size()];
                if (a.y == y) take(a);
                if ((a.y - y) * (c.y - y) < 0) take(a + (c - a) * ((y - a.y) / (c.y - a.y)));
            }
        return s.top >= s.bot;
    };
    std::vector<double> breaks;
    for (const BodyFace* f : hull)
        for (const Vec3& p : f->pts) breaks.push_back(p.y);
    std::sort(breaks.rbegin(), breaks.rend());
    breaks.erase(std::unique(breaks.begin(), breaks.end()), breaks.end());
    if (breaks.size() < 2) return std::nullopt;
    Profile raw;
    for (std::size_t i = 0; i < breaks.size(); ++i) {
        const int fill = i + 1 < breaks.size() ? std::max(1, static_cast<int>(std::ceil((breaks[i] - breaks[i + 1]) / 4))) : 1;
        for (int k = 0; k < fill; ++k) {
            Station s;
            if (sectionAt(i + 1 < breaks.size() ? breaks[i] - (breaks[i] - breaks[i + 1]) * k / fill : breaks[i], s)) raw.st.push_back(s);
        }
    }
    if (raw.st.size() < 3) return std::nullopt;
    const double yFront = raw.st.front().y, yTail = raw.st.back().y;
    {
        std::string t = "Rumpf (Bauteile" + bodyParts + "): Schnitte";
        for (double y : breaks) {
            Station st;
            if (sectionAt(y, st))
                t += " y" + std::to_string(int(st.y)) + "(b" + std::to_string(int(st.w)) + " z" + std::to_string(int(st.bot)) + ".." + std::to_string(int(st.top)) + ")";
        }
        note(t + ", Huelle " + std::to_string(hull.size()) + ", aufliegend " + std::to_string(inset.size()));
    }
    // Kastenrumpf: Die Motorhaube (Huellflaechen in Zone 5) bleibt rund, dahinter ist jeder Schnitt der
    // Umriss des Originals (konvexe Huelle der Schnittpunkte). Ecken je Ring frei gewaehlt (ANNAHME).
    constexpr int kBoxRing = 96;
    double cowlBack = 1e30; // hinteres Ende der Motorhaube
    for (const BodyFace* f : hull)
        if (f->f->zone == 5)
            for (const Vec3& p : f->pts) cowlBack = std::min(cowlBack, p.y);
    auto boxRing = [&](double y) {
        Station s;
        std::vector<Point2> pts;
        if (!sectionAt(y, s, &pts)) return std::vector<Point2>{};
        if (vorlage && vorlage->schnitte) return roundedRectRing(s, schnittAt(vorlage->schnitte, vorlage->schnittCount, y), kBoxRing);
        if (vorlage) { // Vorlage: rund nach Schnitt A-A, dann Uebergang zum Kasten des Originals
            const double round = std::clamp((y - vorlage->boxFrom) / (vorlage->roundTo - vorlage->boxFrom), 0.0, 1.0);
            auto c = cutCircleRing(s, kBoxRing);
            if (round >= 1) return c;
            auto r = polygonRing(std::move(pts), s.zc(), kBoxRing);
            if (r.empty()) return c;
            for (std::size_t j = 0; j < r.size(); ++j)
                r[j] = {r[j].first + round * (c[j].first - r[j].first), r[j].second + round * (c[j].second - r[j].second)};
            return r;
        }
        if (y > cowlBack) return roundRing(s, kBoxRing);
        auto r = polygonRing(std::move(pts), s.zc(), kBoxRing);
        return r.empty() ? roundRing(s, kBoxRing) : r;
    };
    box = box || vorlage;
    if (vorlage && vorlage->schnitte)
        note("Vorlage " + std::string(vorlage->name) + ": Rumpf aus " + std::to_string(vorlage->schnittCount) + " Querschnitten");
    else if (vorlage)
        note("Vorlage " + std::string(vorlage->name) + ": Rumpf rund bis y" + std::to_string(int(vorlage->roundTo)) + ", Kasten ab y" +
             std::to_string(int(vorlage->boxFrom)));
    else if (box)
        note(cowlBack < 1e30 ? "Kastenrumpf hinter der Haube ab y" + std::to_string(int(cowlBack)) : "Kastenrumpf ohne Haube");
    Profile pr;
    const int count = std::max(2, static_cast<int>(std::ceil((yFront - yTail) / kStationStep)));
    for (int i = 0; i <= count; ++i) {
        const double y = yFront - (yFront - yTail) * i / count;
        Station acc{y, 0, 0, 0, {}};
        constexpr int taps = 13;
        std::vector<Point2> ring(box ? kBoxRing : 0);
        int rings = 0;
        for (int k = 0; k < taps; ++k) {
            const double yy = std::clamp(y + kSmoothing * (2.0 * k / (taps - 1) - 1), yTail, yFront);
            const Station s = raw.at(yy);
            acc.w += s.w / taps;
            acc.top += s.top / taps;
            acc.bot += s.bot / taps;
            if (!box) continue;
            const auto r = boxRing(yy);
            if (r.size() != ring.size()) continue;
            for (std::size_t j = 0; j < r.size(); ++j)
                ring[j] = {ring[j].first + r[j].first, ring[j].second + r[j].second};
            ++rings;
        }
        if (box) {
            for (auto& p : ring) p = {p.first / std::max(1, rings), p.second / std::max(1, rings)};
            acc.ring = rings > 0 ? std::move(ring) : roundRing(acc, kBoxRing);
        }
        if (i == count) { // hinten laeuft der Rumpf wie im Original in eine Kante aus
            acc.w = 0;
            for (auto& p : acc.ring) p.first = 0;
        }
        pr.st.push_back(acc);
    }
    // Spitze Nase im Original (vorn schmaler als 1 Einheit, etwa die Halberstadt ohne Propellerhaube):
    // Die Glaettung liesse vorn einen offenen Ring. Vor der zweiten Station wird der Rumpf eine Kuppel
    // (Viertelellipse) bis zur Spitze; die Mitte der Spitze bleibt in der Hoehe der geglaetteten Station.
    if (raw.st.front().w < 1 && pr.st.size() > 2) {
        const Station base = pr.st[1];
        const double tipZ = pr.st[0].zc();
        std::vector<Station> dome;
        constexpr int steps = 8;
        for (int j = steps; j >= 1; --j) { // von der Spitze nach hinten
            const double u = double(j) / steps, k = std::sqrt(std::max(0.0, 1 - u * u));
            const double zc = base.zc() + (tipZ - base.zc()) * u;
            Station st{base.y + (yFront - base.y) * u, base.w * k, zc + base.hz() * k, zc - base.hz() * k, {}};
            for (const auto& [x, z] : base.ring) st.ring.push_back({x * k, zc + (z - base.zc()) * k});
            dome.push_back(std::move(st));
        }
        pr.st.erase(pr.st.begin());
        pr.st.insert(pr.st.begin(), dome.begin(), dome.end());
        note("Nase: Kuppel bis y" + std::to_string(int(yFront)));
    }
    double bodyBottom = 1e30;
    for (const Station& st : pr.st) bodyBottom = std::min(bodyBottom, st.bot);
    std::vector<std::vector<Vec3>> hullPolys;
    for (const BodyFace* f : hull) hullPolys.push_back(f->pts);
    auto bodyStyle = [&](Vec3 c) { // Farbe der Originalflaeche, die der Strahl von der Achse trifft
        const Station s = pr.at(c.y);
        const Vec3 a{0, c.y, s.zc()}, dir = normalized({c.x, 0, c.z - s.zc()});
        std::size_t best = 0;
        double bt = 1e30;
        for (std::size_t i = 0; i < hullPolys.size(); ++i) {
            const double t = rayPolygon(hullPolys[i], a, dir);
            if (t > 0 && t < bt) bt = t, best = i;
        }
        if (bt == 1e30) { // kein Treffer: naechster Flaechenmittelpunkt
            for (std::size_t i = 0; i < hullPolys.size(); ++i) {
                const Vec3 m0 = centreOf(hullPolys[i]);
                const double dd = dot(m0 - c, m0 - c);
                if (dd < bt) bt = dd, best = i;
            }
        }
        MeshFace st;
        st.color = hull[best]->f->color1;
        st.zone = hull[best]->f->zone;
        st.bias = 0.3;
        return st;
    };
    std::vector<std::vector<std::uint32_t>> g;
    for (const Station& s : pr.st) {
        std::vector<std::uint32_t> row;
        if (!s.ring.empty())
            for (const auto& [x, z] : s.ring) row.push_back(b.add({x, s.y, z}));
        else
            for (int k = 0; k < kRing; ++k) row.push_back(b.add(ringPoint(s, 2 * kPi * k / kRing)));
        g.push_back(std::move(row));
    }
    // Kastenrumpf: flache Seiten mit sichtbaren Kanten, nur Haube und Uebergang weich schattiert.
    if (vorlage) b.flatAt = [&](Vec3 c) { return c.y < (vorlage->schnitte ? vorlage->flatBelow : vorlage->boxFrom); };
    else if (box) b.flatAt = [&](Vec3 c) { return c.y < cowlBack - kSmoothing; };
    b.grid(g, true, [&](Vec3 c, std::size_t, std::size_t) { return Vec3{c.x, 0, c.z - pr.at(c.y).zc()}; }, bodyStyle);
    b.flatAt = nullptr;

    // Propellerhaube: Bauteil nur aus Zone 5 vor dem Rumpf. Runde Spitze vom vorderen Rumpfring bis
    // zur Spitze des Originals.
    std::size_t spinner = none;
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        const Part& p = d.parts[pi];
        if (isBody[pi] || !zone5Only(p)) continue;
        double ymin = 1e30;
        for (const Face& f : p.faces)
            for (auto i : f.indices) ymin = std::min(ymin, double(p.points.at(i).y));
        if (ymin >= yFront - 1) spinner = pi;
    }
    const Station front = pr.st.front();
    Vec3 hub{0, front.y, front.zc()}; // Propellernabe
    note(spinner < none ? "Haube: Bauteil " + std::to_string(spinner) : "Haube: keine");
    const BodyFace* plate = nullptr; // groesste Originalflaeche vorn am Rumpf
    for (const BodyFace* f : hull) {
        bool all = true;
        for (const Vec3& p : f->pts) all = all && p.y == yFront;
        if (all && (!plate || areaOf(f->pts) > areaOf(plate->pts))) plate = f;
    }
    if (spinner == none) { // ohne Propellerhaube: vorn offen, Stirnflaeche wie im Original schliessen
        if (plate && !g.empty()) {
            MeshFace st;
            st.color = plate->f->color1;
            st.zone = plate->f->zone;
            st.bias = 0.3;
            const std::uint32_t c = b.add({0, front.y, front.zc()});
            const auto& ring = g.front();
            for (std::size_t k = 0; k < ring.size(); ++k) {
                const std::uint32_t a = b.add(b.m.pos[ring[k]]), e = b.add(b.m.pos[ring[(k + 1) % ring.size()]]);
                b.face({a, e, c}, {0, 1, 0}, st, false);
            }
            note("Stirnflaeche: Farbe " + std::to_string(plate->f->color1));
        }
    }
    if (spinner < none) {
        const Part& p = d.parts[spinner];
        double ymax = -1e30;
        for (const Face& f : p.faces)
            for (auto i : f.indices) ymax = std::max(ymax, double(p.points.at(i).y));
        Vec3 tip;
        int n = 0;
        for (const Face& f : p.faces)
            for (auto i : f.indices)
                if (p.points.at(i).y == ymax) tip = tip + pointOf(p, i), ++n;
        tip = tip * (1.0 / std::max(1, n));
        double rt = 0;
        for (const Face& f : p.faces)
            for (auto i : f.indices)
                if (p.points.at(i).y == ymax) rt = std::max(rt, std::hypot(p.points.at(i).x - tip.x, p.points.at(i).z - tip.z));
        const double r0 = std::max({front.w, front.hz(), 1.0});
        const double q = std::min(1.0, rt / r0);
        MeshFace st;
        st.color = p.faces.front().color1;
        st.zone = p.faces.front().zone;
        st.bias = 0.3;
        std::vector<std::vector<std::uint32_t>> sg;
        const double power = vorlage ? vorlage->spinnerPower : 0;
        const double baseK = vorlage && vorlage->spinnerBase > 0 ? vorlage->spinnerBase : 1;
        const int steps = power != 0 ? 16 : 8;
        // Mit Haubenring so viele Ecken wie der vordere Rumpfring, damit der Ring beide genau verbindet
        const int nS = baseK < 1 && !g.empty() ? static_cast<int>(g.front().size()) : kRing;
        for (int j = 0; j <= steps; ++j) {
            // Vorlage: spitze Haube nach der Zeichnung, Ringe zur Spitze hin dichter; sonst Halbellipsoid
            const double s = power != 0 ? 1 - std::pow(1 - double(j) / (steps + 1), 2) : double(j) / steps;
            const double k = baseK * (power > 0   ? std::pow(1 - s, power)
                                      : power < 0 ? std::sqrt(std::max(0.0, 1 - s * s))
                                                  : std::sqrt(1 - s * s * (1 - q * q)));
            const Station ring{front.y + (tip.y - front.y) * s, front.w * k, 0, 0};
            const double zc = front.zc() + (tip.z - front.zc()) * s, hz = front.hz() * k;
            std::vector<std::uint32_t> row;
            for (int c = 0; c < nS; ++c)
                row.push_back(b.add(ringPoint({ring.y, ring.w, zc + hz, zc - hz}, 2 * kPi * c / nS)));
            sg.push_back(std::move(row));
        }
        hub = {tip.x, front.y + 0.35 * (tip.y - front.y), front.zc() + 0.35 * (tip.z - front.zc())};
        const Vec3 axisTip{tip.x, tip.y + (power != 0 ? 0 : rt * 0.6), tip.z};
        b.grid(sg, true, [&](Vec3 c, std::size_t, std::size_t) { return Vec3{c.x - tip.x, 0.3, c.z - tip.z}; }, [&](Vec3) { return st; });
        const std::uint32_t apex = b.add(axisTip);
        for (int c = 0; c < nS; ++c) {
            const auto& last = sg.back();
            b.face({last[static_cast<std::size_t>(c)], last[static_cast<std::size_t>((c + 1) % nS)], apex}, {0, 1, 0}, st, true);
        }
        if (baseK < 1 && !g.empty() && g.front().size() == sg.front().size()) {
            // Ring der Motorhaube zwischen Rumpf und Haube, Farbe der vorderen Originalflaeche (sonst der Haube)
            MeshFace ring = st;
            if (plate) ring.color = plate->f->color1, ring.zone = plate->f->zone;
            const auto& outer = g.front();
            const auto& inner = sg.front();
            for (std::size_t c = 0; c < outer.size(); ++c) {
                const std::size_t e = (c + 1) % outer.size();
                const std::uint32_t o0 = b.add(b.m.pos[outer[c]]), o1 = b.add(b.m.pos[outer[e]]);
                const std::uint32_t i0 = b.add(b.m.pos[inner[c]]), i1 = b.add(b.m.pos[inner[e]]);
                b.face({o0, o1, i1, i0}, {0, 1, 0}, ring, false);
            }
            note("Haubenring: Farbe " + std::to_string(ring.color) + ", Haube " + std::to_string(baseK) + " des Rumpfrings");
        }
    }

    // Cockpit und andere Flaechen auf dem Rumpf
    auto ontoBody = [&](Vec3 p) { return onFuselage(pr, p, kDecalLift); };
    auto outwardOf = [&](const std::vector<Vec3>& poly) {
        const Vec3 c = centreOf(poly);
        return Vec3{c.x, 0, c.z - pr.at(c.y).zc()};
    };
    for (const BodyFace* f : inset) addDecal(b, f->pts, *f->part, *f->f, outwardOf(f->pts), ontoBody);
    for (const BodyFace& bf : bodyFaces) {
        if (bf.pts.size() == 2) {
            MeshFace st;
            st.color = bf.f->color1;
            st.zone = bf.f->zone;
            st.switchId = bf.part->switchId;
            st.group = bf.f->group;
            buildStrut(b, bf.pts[0], bf.pts[1], st);
        } else if (bf.pts.size() < 3 || bf.f->group != 0) {
            copyFace(b, *bf.part, *bf.f);
        }
    }
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi)
        if (isBody[pi])
            for (const Disc& c : d.parts[pi].discs) b.m.discs.push_back({b.add(pointOf(d.parts[pi], c.point)), double(c.radius), c.color, -1, 0});

    auto onHull = [&](const std::vector<Vec3>& poly) {
        for (const auto& v : poly) {
            bool near = false;
            for (const auto& h : hullPolys) {
                const double dist = onPolygon(h, v, 1.5);
                near = near || (dist >= 0 && dist <= 2.5);
            }
            if (!near) return false;
        }
        return true;
    };
    // Raeder: ebene Vielecke ohne Zone mit mindestens 6 Ecken in einer Ebene x = const unter dem Rumpf.
    auto wheelOf = [&](const Part& p, const Face& f, Vec3& centre, double& radius) {
        if (f.indices.size() < 6 || f.zone >= 0) return false;
        const std::vector<Vec3> poly = polyOf(p, f);
        for (const auto& v : poly)
            if (v.x != poly[0].x) return false;
        centre = centreOf(poly);
        if (centre.z >= bodyBottom) return false;
        double zmin = 1e30;
        radius = 0;
        for (const auto& v : poly) radius += std::hypot(v.y - centre.y, v.z - centre.z) / poly.size(), zmin = std::min(zmin, v.z);
        centre.z = zmin + radius; // steht wie das Original auf dem Boden
        return true;
    };

    // Ebene Flaechen werden Tragflaechen, Leitwerke und Verkleidungen: Vielecke mit Lackierzone, dazu
    // Vielecke ohne Zone, die weder Rad noch Abzeichen sind (nicht am Rumpf, nicht auf einer anderen
    // Flaeche, nicht in einem groesseren Vieleck derselben Ebene), etwa das weisse Ruder des
    // Eindeckers oder die Brettstreben des Dreideckers.
    struct Key {
        std::size_t part;
        std::uint8_t group;
        Plane pl;
        bool operator<(const Key& o) const { return std::tie(part, group, pl) < std::tie(o.part, o.group, o.pl); }
    };
    std::map<Key, Surface> surfaces;
    auto addSurface = [&](std::size_t pi, const Face& f, const std::vector<Vec3>& poly, const Plane& pl) {
        Surface& sf = surfaces[{pi, f.group, pl}];
        sf.axis = pl.axis;
        sf.plane = pl.plane;
        sf.tiltS = pl.tiltS;
        sf.tiltY = pl.tiltY;
        std::vector<std::pair<double, double>> q;
        for (const auto& v : poly) q.push_back(to2(sf, v));
        sf.polys.push_back(std::move(q));
        sf.style.color = f.color1;
        sf.style.zone = f.zone;
        sf.style.switchId = d.parts[pi].switchId;
        sf.style.group = f.group;
        sf.style.bias = 0.3;
    };
    auto planeDist = [](const Surface& sf, Vec3 v) {
        const auto [s, y] = to2(sf, v);
        return std::abs((sf.axis == Axis::Z ? v.z : v.x) - sf.at(s, y));
    };
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        if (isBody[pi] || pi == spinner) continue;
        for (const Face& f : d.parts[pi].faces) {
            if (f.indices.size() < 3 || f.zone < 0) continue;
            const auto poly = polyOf(d.parts[pi], f);
            Plane pl;
            if (planeOf(poly, pl)) addSurface(pi, f, poly, pl);
        }
    }
    auto surfaceUnder = [&](const std::vector<Vec3>& poly) -> const Surface* {
        Plane pl;
        if (!planeOf(poly, pl)) return nullptr;
        const Vec3 c = centreOf(poly);
        for (const auto& [k, sf] : surfaces) {
            if (sf.axis != pl.axis || planeDist(sf, c) > 1) continue;
            const auto [s, y] = to2(sf, c);
            for (const auto& q : sf.polys)
                if (insidePolygon2(q, s, y, 0.5)) return &sf;
        }
        return nullptr;
    };
    std::vector<const Face*> roots;
    {
        std::vector<std::tuple<std::size_t, const Face*, std::vector<Vec3>, Plane>> found;
        for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
            const Part& p = d.parts[pi];
            if (isBody[pi] || pi == spinner || (p.switchId != -1 && p.switchId != 1)) continue;
            for (const Face& f : p.faces) {
                if (f.indices.size() < 3 || f.zone >= 0) continue;
                const auto poly = polyOf(p, f);
                Plane pl;
                Vec3 wc;
                double wr;
                if (!planeOf(poly, pl) || wheelOf(p, f, wc, wr) || onHull(poly) || surfaceUnder(poly)) continue;
                Surface probe;
                probe.axis = pl.axis;
                probe.plane = pl.plane;
                probe.tiltS = pl.tiltS;
                probe.tiltY = pl.tiltY;
                const Vec3 c = centreOf(poly);
                const auto [cs, cy] = to2(probe, c);
                const double area = std::sqrt(dot(newell(poly), newell(poly)));
                bool inner = false;
                for (const Face& o : p.faces) {
                    if (&o == &f || o.indices.size() < 3 || o.group != f.group) continue;
                    const auto op = polyOf(p, o);
                    if (std::sqrt(dot(newell(op), newell(op))) <= area) continue;
                    bool flat = true;
                    for (const auto& v : op) flat = flat && planeDist(probe, v) <= 1;
                    if (!flat) continue;
                    std::vector<std::pair<double, double>> q;
                    for (const auto& v : op) q.push_back(to2(probe, v));
                    inner = inner || insidePolygon2(q, cs, cy, 0.5);
                }
                if (!inner) found.emplace_back(pi, &f, poly, pl);
            }
        }
        for (const auto& [pi, f, poly, pl] : found) {
            addSurface(pi, *f, poly, pl);
            roots.push_back(f);
        }
    }
    for (auto& [k, sf] : surfaces) {
        sf.wing = sf.axis == Axis::Z && sf.smax() - sf.smin() > 0.35 * m.radius;
        note("Flaeche: Bauteil " + std::to_string(k.part) + " Alternative " + std::to_string(k.group) + (sf.axis == Axis::Z ? " z=" : " x=") +
             std::to_string(int(std::lround(sf.plane))) + (sf.tiltS != 0 || sf.tiltY != 0 ? " geneigt" : "") + " Spannweite " +
             std::to_string(int(sf.smin())) + ".." + std::to_string(int(sf.smax())) + (sf.wing ? " Tragflaeche" : " Leitwerk") + " Farbe " +
             std::to_string(sf.style.color) + " Zone " + std::to_string(sf.style.zone));
        // Schmale Flaechen (Brettstreben des Dreideckers, Kufen) bekommen das Tropfenprofil der Streben.
        double maxChord = 0;
        for (int j = 1; j < 16; ++j) {
            double ylo, yhi;
            if (sf.chord(sf.smin() + (sf.smax() - sf.smin()) * j / 16, ylo, yhi)) maxChord = std::max(maxChord, yhi - ylo);
        }
        sf.thickness = sf.wing ? (vorlage ? vorlage->wingThickness : kWingThickness)
                               : maxChord < kNarrowChord ? kStrutThickness : (vorlage ? vorlage->tailThickness : kTailThickness);
        sf.camber = sf.wing ? (vorlage ? vorlage->wingCamber : kWingCamber) : 0;
        if (vorlage) sf.camberAt = vorlage->camberAt;
        // Vorlage: Leitwerk mit runden Umrissen wie in der Zeichnung. Vielecke mit gemeinsamer Kante
        // werden ein Umriss; spitz bleiben nur Ecken an der Rumpfmitte (Wurzel des Hoehenleitwerks).
        if (vorlage && !sf.wing && maxChord >= kNarrowChord) {
            sf.polys = mergeShared(sf.polys);
            for (auto& p : sf.polys) {
                const auto q = p;
                p = roundCorners(q, [&](std::size_t i) { return sf.axis == Axis::Z && std::abs(q[i].first) < 0.5; }, vorlage->cornerCap);
            }
        }
        buildSurface(b, sf);
    }

    // Propeller: Bauteile mit Schalter 0 (im Original Bogenstriche als Bewegungsunschaerfe). Radius:
    // weitester Punkt ihrer Striche von der Drehachse.
    double propRadius = 0;
    for (const Part& p : d.parts)
        if (p.switchId == 0)
            for (const Face& f : p.faces)
                for (auto i : f.indices) propRadius = std::max(propRadius, std::hypot(p.points.at(i).x - hub.x, p.points.at(i).z - hub.z));
    if (spinner == none && propRadius > 0) {
        // Ohne Propellerhaube sitzt der Propeller wie die Bogenstriche des Originals vor dem Rumpf
        // (Eindecker: y 70..73, Rumpf vorn bei 63; mit Vorlage nach der Zeichnung) und haengt an einer Achse.
        double sum = 0;
        int n = 0;
        for (const Part& p : d.parts)
            if (p.switchId == 0)
                for (const Face& f : p.faces)
                    for (auto i : f.indices) sum += p.points.at(i).y, ++n;
        if (vorlage && vorlage->propAhead > 0) hub.y = front.y + vorlage->propAhead;
        else if (n > 0 && sum / n > hub.y) hub.y = sum / n;
        MeshFace st;
        st.color = kMetalColor;
        st.bias = 0.3;
        if (vorlage && vorlage->hubRadius > 0) {
            const double rh = vorlage->hubRadius, yf = hub.y + vorlage->hubFront, rn = vorlage->nutRadius;
            buildLathe(b, hub.x, hub.z, {{0, front.y - 1}, {rh, front.y - 1}, {rh, yf}, {rn, yf}, {rn, yf + vorlage->nutLength},
                                         {0, yf + vorlage->nutLength}}, st);
        } else {
            const double rs = kShaft * propRadius, rh = kHubRadius * propRadius, lh = kHubLength * propRadius, ln = kNutLength * propRadius;
            buildLathe(b, hub.x, hub.z, {{rs, front.y - 1}, {rs, hub.y - lh / 2}, {0, hub.y - lh / 2}}, st);
            buildLathe(b, hub.x, hub.z, {{0, hub.y - lh / 2}, {rh, hub.y - lh / 2}, {rh, hub.y + lh / 2}, {rh / 2, hub.y + lh / 2},
                                         {rh / 2, hub.y + lh / 2 + ln}, {0, hub.y + lh / 2 + ln}}, st);
        }
    }
    if (propRadius > 0) buildPropeller(b, hub, propRadius);
    note("Propeller: Radius " + std::to_string(int(propRadius)) + ", Nabe y" + std::to_string(int(hub.y)) + " z" + std::to_string(int(hub.z)));

    // Spanndraehte im Original (Eindecker): Linien, die an einer Tragflaeche ausserhalb des Rumpfs
    // enden und flacher als 1 : 2 verlaufen. Alle Linien dieser Farbe im selben Bauteil gelten als
    // Draht, auch in der Schadensvariante.
    auto onWing = [&](Vec3 v) {
        for (const auto& [k, sf] : surfaces) {
            if (!sf.wing || k.group != 0 || planeDist(sf, v) > 2 || std::abs(v.x) <= 60) continue;
            const auto [s, y] = to2(sf, v);
            for (const auto& q : sf.polys)
                if (insidePolygon2(q, s, y, 1)) return true;
        }
        return false;
    };
    std::vector<std::pair<std::size_t, std::uint8_t>> dataWires; // (Bauteil, Farbe)
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        const Part& p = d.parts[pi];
        if (isBody[pi] || p.switchId == 0) continue;
        for (const Face& f : p.faces) {
            if (f.indices.size() != 2 || f.group != 0) continue;
            const Vec3 a = pointOf(p, f.indices[0]), c = pointOf(p, f.indices[1]);
            if (std::abs(a.x - c.x) >= 2 * std::abs(a.z - c.z) && (onWing(a) || onWing(c)) &&
                std::find(dataWires.begin(), dataWires.end(), std::pair{pi, f.color1}) == dataWires.end())
                dataWires.push_back({pi, f.color1});
        }
    }

    // Schmaler Viereckstreifen (Pylon des Eindeckers): Strebe ueber die Mitten der kurzen Kanten.
    auto stripStrut = [&](const Part& p, const Face& f, const std::vector<Vec3>& poly) {
        if (poly.size() != 4) return false;
        auto len = [&](std::size_t i) {
            const Vec3 e = poly[(i + 1) % 4] - poly[i % 4];
            return std::sqrt(dot(e, e));
        };
        for (std::size_t i = 0; i < 2; ++i) {
            const double shortEdge = std::max(len(i), len(i + 2)), longEdge = std::min(len(i + 1), len(i + 3));
            if (shortEdge > kStrutChord || longEdge < 3 * shortEdge) continue;
            MeshFace st;
            st.color = f.color1;
            st.zone = f.zone;
            st.switchId = p.switchId;
            st.group = f.group;
            buildStrut(b, (poly[i] + poly[i + 1]) * 0.5, (poly[i + 2] + poly[(i + 3) % 4]) * 0.5, st);
            return true;
        }
        return false;
    };
    int strutCount = 0, wireCount = 0;
    const std::size_t mgPart = vorlage && vorlage->mgPart >= 0 ? static_cast<std::size_t>(vorlage->mgPart) : none;
    // MG: Laenge und Lage aus dem Streifen des Originals (Eindecker) oder aus der Vorlage (Halberstadt)
    struct {
        bool on = false;
        double x = 0, y0 = 0, y1 = 0;
        std::uint8_t color = 0;
        std::int8_t zone = -1;
    } mg;
    if (mgPart < none && !d.parts[mgPart].faces.empty()) { // MG statt des Streifens
        const Part& p = d.parts[mgPart];
        const Face& f = p.faces.front();
        double x0 = 1e30, x1 = -1e30;
        mg.y0 = 1e30, mg.y1 = -1e30;
        for (auto i : f.indices) {
            x0 = std::min(x0, double(p.points.at(i).x)), x1 = std::max(x1, double(p.points.at(i).x));
            mg.y0 = std::min(mg.y0, double(p.points.at(i).y)), mg.y1 = std::max(mg.y1, double(p.points.at(i).y));
        }
        mg = {true, (x0 + x1) / 2, mg.y0, mg.y1, f.color1, f.zone};
    } else if (vorlage && vorlage->mgLength > 0) {
        mg = {true, vorlage->mgX, vorlage->mgYBack, vorlage->mgYBack + vorlage->mgLength, vorlage->mgColor, -1};
    }
    if (mg.on) {
        const double len = mg.y1 - mg.y0, x = mg.x, y0 = mg.y0, y1 = mg.y1;
        const double hw = kMgBoxWidth * len / 2;
        // hoechste und tiefste Stelle des Rumpfs unter einem Stueck des MG (Breite +-w)
        auto surf = [&](double ya, double yb, double w, bool high) {
            double z = high ? -1e30 : 1e30;
            for (const double y : {ya, (ya + yb) / 2, yb})
                for (const double xx : {x - w, x, x + w}) z = high ? std::max(z, hullTopAt(pr, xx, y)) : std::min(z, hullTopAt(pr, xx, y));
            return z;
        };
        MeshFace st;
        st.color = mg.color;
        st.zone = mg.zone;
        st.bias = 0.3;
        const double dia = vorlage && vorlage->mgDia > 0 ? vorlage->mgDia : kMgJacketDia * len;
        const double share = vorlage && vorlage->mgJacket > 0 ? vorlage->mgJacket : kMgJacket;
        const double yj = y1 - share * len, rj = dia / 2, rm = kMgMuzzleDia / kMgJacketDia * dia / 2;
        const double zj = vorlage && vorlage->mgZ != 0 ? vorlage->mgZ : surf(yj, y1, 0, true) + rj; // Mantel liegt auf dem Rumpf auf
        const double zb = surf(y0, yj, hw, false) - 1;
        const double zt = vorlage && vorlage->mgZ != 0 ? zj + 1.2 * rj : surf(y0, yj, hw, true) + kMgBoxHeight * len;
        for (const double xm : vorlage && vorlage->mgTwin ? std::vector<double>{x, -x} : std::vector<double>{x}) {
            buildLathe(b, xm, zj, {{0, yj}, {rj, yj}, {rj, y1}, {rm, y1}, {rm, y1 + kMgMuzzle * len}, {0, y1 + kMgMuzzle * len}}, st);
            buildBox(b, {xm - hw, y0, zb}, {xm + hw, yj, zt}, st);
            if (vorlage && vorlage->mgBracket > 0) { // Halter vorn: vom Mantel waagrecht zum Motorblock
                const double yb = y1 - 0.6, side = xm < 0 ? -1.0 : 1.0; // ANNAHME: auf Hoehe des vordersten Zylinders
                buildStrut(b, {xm, yb, zj}, {side * vorlage->mgBracket, yb, zj}, st, rj * 0.35);
            }
        }
        note(std::string(vorlage && vorlage->mgTwin ? "MG (zwei): x+-" : "MG: x") + std::to_string(int(x)) + " y" + std::to_string(int(y0)) + ".." + std::to_string(int(y1)) + " Mantel z" + std::to_string(int(zj)));
    }
    if (vorlage && vorlage->motor) { // Reihenmotor mit Auspuff nach der Zeichnung
        const Reihenmotor& mo = *vorlage->motor;
        MeshFace cyl, head, pipe;
        cyl.color = mo.cylinderColor;
        head.color = mo.headColor;
        pipe.color = mo.exhaustColor;
        cyl.bias = head.bias = pipe.bias = 0.3; // nur knapp dahinter liegende Flaechen duerfen darueber
        // Unterkante unter der tiefsten Stelle des Rumpfs unter dem Block (an den Aussenkanten liegt
        // der Rumpf tiefer als in der Mitte; sonst bliebe dort ein Spalt unter dem Block)
        auto bottomAt = [&](double y0, double y1, double half) {
            double z = 1e30;
            for (const double y : {y0, (y0 + y1) / 2, y1})
                for (const double x : {-half, -half / 2, 0.0, half / 2, half}) z = std::min(z, hullTopAt(pr, x, y));
            return z - 1;
        };
        const double pitch = (mo.yFront - mo.yBack) / mo.cylinders;
        auto block = [&](double y0, double y1, double z0, double hb, double z1, double ht, const MeshFace& st) {
            buildBlock(b, {Vec3{-hb, y0, z0}, Vec3{hb, y0, z0}, Vec3{hb, y1, z0}, Vec3{-hb, y1, z0}, Vec3{-ht, y0, z1}, Vec3{ht, y0, z1}, Vec3{ht, y1, z1},
                           Vec3{-ht, y1, z1}},
                       st);
        };
        for (int k = 0; k < mo.cylinders; ++k) {
            const double y = mo.yFront - pitch * (k + 0.5), y0 = y - mo.cylLength / 2, y1 = y + mo.cylLength / 2;
            block(y0, y1, bottomAt(y0, y1, mo.halfBottom), mo.halfBottom, mo.cylTop, mo.halfTop, cyl);
        }
        // Kern zwischen den Zylindern (Kurbelgehaeuse/Wassermantel): die Spalten sind nur so tief wie
        // der Abstand zum Kern, man sieht nicht hindurch
        const double coreB = mo.halfBottom * mo.core, coreT = mo.halfTop * mo.core;
        block(mo.yBack, mo.yFront, bottomAt(mo.yBack, mo.yFront, coreB), coreB, mo.cylTop, coreT, cyl);
        block(mo.yBack, mo.headFront, mo.cylTop, mo.halfTop, mo.headTop, mo.halfTop * 0.8, head);
        const double yEnd = mo.yBack + pitch * 0.5 - mo.stubR; // Sammler hinten bis hinter den letzten Stutzen
        const Vec3 bend{mo.x, mo.bendY, mo.zAt(mo.bendY)}, rear{mo.x, yEnd, mo.zAt(yEnd)};
        // Fallrohr vorn in den Rumpf, Sammler (an der Biegung um den Radius ueberlappend), Stutzen
        buildStrut(b, {mo.x, mo.bendY, hullTopAt(pr, mo.x, mo.bendY) - 1}, bend + Vec3{0, 0, mo.pipeR}, pipe, mo.pipeR);
        buildStrut(b, bend + Vec3{0, mo.pipeR, 0}, rear, pipe, mo.pipeR);
        for (int k = 0; k < mo.cylinders; ++k) {
            const double y = mo.yFront - pitch * (k + 0.5);
            buildStrut(b, {mo.x, y, mo.headTop - 0.5}, {mo.x, y, mo.zAt(y)}, pipe, mo.stubR);
        }
        const double t = mo.stackThick / 2, xb = mo.x, xt = mo.stackTopX;
        const double zf = mo.zAt(mo.stackYFront), zb = mo.zAt(mo.stackYBack);
        buildBlock(b, {Vec3{xb - t, mo.stackYBack, zb}, Vec3{xb + t, mo.stackYBack, zb}, Vec3{xb + t, mo.stackYFront, zf}, Vec3{xb - t, mo.stackYFront, zf},
                       Vec3{xt - t, mo.stackTopYBack, mo.stackTopZ}, Vec3{xt + t, mo.stackTopYBack, mo.stackTopZ},
                       Vec3{xt + t, mo.stackTopYFront, mo.stackTopZ}, Vec3{xt - t, mo.stackTopYFront, mo.stackTopZ}},
                   pipe);
        note("Motor: " + std::to_string(mo.cylinders) + " Zylinder bis z" + std::to_string(int(mo.headTop)) + ", Sammler z" +
             std::to_string(int(mo.zAt(mo.bendY))) + ".." + std::to_string(int(mo.zAt(yEnd))));
    }
    if (vorlage && (vorlage->kastenCount > 0 || vorlage->rohrCount > 0)) { // Anbauteile nach der Zeichnung
        for (std::size_t i = 0; i < vorlage->kastenCount; ++i) {
            const Kasten& k = vorlage->kaesten[i];
            MeshFace st;
            st.color = k.color;
            st.bias = 0.3;
            auto bottom = [&](double z, double y) { // bis 1 Einheit unter die tiefste Stelle des Rumpfs darunter
                if (z > kBisRumpf / 2) return z;
                double lo = 1e30;
                for (const double yy : {y, (k.y0 + k.y1) / 2})
                    for (const double xx : {k.xc - k.hw, k.xc - k.hw / 2, k.xc, k.xc + k.hw / 2, k.xc + k.hw}) lo = std::min(lo, hullTopAt(pr, xx, yy));
                return lo - 1;
            };
            const double zb0 = bottom(k.zb0, k.y0), zb1 = bottom(k.zb1, k.y1), ht = k.hwTop > 0 ? k.hwTop : k.hw;
            buildBlock(b, {Vec3{k.xc - k.hw, k.y0, zb0}, Vec3{k.xc + k.hw, k.y0, zb0}, Vec3{k.xc + k.hw, k.y1, zb1}, Vec3{k.xc - k.hw, k.y1, zb1},
                           Vec3{k.xc - ht, k.y0, k.zt0}, Vec3{k.xc + ht, k.y0, k.zt0}, Vec3{k.xc + ht, k.y1, k.zt1}, Vec3{k.xc - ht, k.y1, k.zt1}},
                       st);
        }
        for (std::size_t i = 0; i < vorlage->rohrCount; ++i) {
            const Rohr& r = vorlage->rohre[i];
            MeshFace st;
            st.color = r.color;
            st.bias = 0.3;
            buildStrut(b, {r.x0, r.y0, r.z0}, {r.x1, r.y1, r.z1}, st, r.r);
        }
        note("Anbauteile: " + std::to_string(vorlage->kastenCount) + " Kaesten, " + std::to_string(vorlage->rohrCount) + " Rohre");
    }
    // Felder auf Tragflaechen (Vorlage): wie Abzeichen auf Ober- und Unterseite des Profils, mit Schalter und
    // Alternative der Flaeche (bei gebrochener Flaeche verschwindet das Feld mit ihr).
    for (std::size_t i = 0; vorlage && i < vorlage->feldCount; ++i) {
        const Flaechenfeld& fd = vorlage->felder[i];
        const std::vector<Vec3> rect{{fd.x0, fd.y0, fd.z}, {fd.x1, fd.y0, fd.z}, {fd.x1, fd.y1, fd.z}, {fd.x0, fd.y1, fd.z}};
        const Surface* sf = surfaceUnder(rect);
        if (!sf) {
            note("Flaechenfeld ohne Flaeche bei x" + std::to_string(int(fd.x0)));
            continue;
        }
        MeshFace st = sf->style;
        st.color = fd.color;
        st.zone = -1;
        st.bias = 1.0;
        for (int side : {+1, -1})
            for (const auto& t : subdivide(rect, kDecalEdge)) {
                std::vector<std::uint32_t> v;
                for (const auto& q : t) {
                    const auto [fs, fy] = to2(*sf, q);
                    v.push_back(b.add(sf->onSurface(fs, fy, side, kDecalLift)));
                }
                b.face(std::move(v), sf->normalDir() * side, st, false);
            }
        note("Flaechenfeld: x" + std::to_string(int(fd.x0)) + ".." + std::to_string(int(fd.x1)) + " Farbe " + std::to_string(fd.color));
    }
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        const Part& p = d.parts[pi];
        if (isBody[pi] || pi == spinner || pi == mgPart || (p.switchId == 0 && propRadius > 0)) continue;
        for (const Face& f : p.faces) {
            Vec3 wc;
            double wr;
            if (wheelOf(p, f, wc, wr)) {
                note("Rad: Bauteil " + std::to_string(pi) + " x" + std::to_string(int(wc.x)) + " Radius " + std::to_string(int(wr)));
                buildWheel(b, wc, wr, f.color1);
                continue;
            }
            const std::vector<Vec3> poly = polyOf(p, f);
            Plane pl;
            if (f.indices.size() >= 3 && f.zone >= 0 && planeOf(poly, pl)) continue; // schon Flaeche
            if (std::find(roots.begin(), roots.end(), &f) != roots.end()) continue;
            if (f.indices.size() >= 3 && f.zone < 0) {
                if (const Surface* sf = surfaceUnder(poly)) { // Kreuz oder Abzeichen auf einer Flaeche
                    int sides[2] = {+1, -1};
                    int n = 2;
                    if (f.normal >= 0) {
                        const double a = dot(pointOf(p, static_cast<std::size_t>(f.normal)), sf->normalDir());
                        sides[0] = a >= 0 ? +1 : -1;
                        n = 1;
                    }
                    note("Abzeichen auf Flaeche: Bauteil " + std::to_string(pi) + " Farbe " + std::to_string(f.color1));
                    for (int k = 0; k < n; ++k) {
                        const int side = sides[k];
                        addDecal(b, poly, p, f, sf->normalDir() * side, [&](Vec3 v) {
                            const auto [s, y] = to2(*sf, v);
                            return sf->onSurface(s, y, side, kDecalLift);
                        });
                    }
                    continue;
                }
                if (onHull(poly)) { // Abzeichen am Rumpf
                    note("Abzeichen am Rumpf: Bauteil " + std::to_string(pi) + " Farbe " + std::to_string(f.color1));
                    addDecal(b, poly, p, f, outwardOf(poly), ontoBody);
                    continue;
                }
            }
            if (f.indices.size() == 2) {
                MeshFace st;
                st.color = f.color1;
                st.zone = f.zone;
                st.switchId = p.switchId;
                st.group = f.group;
                if (std::find(dataWires.begin(), dataWires.end(), std::pair{pi, f.color1}) != dataWires.end()) {
                    st.wire = true; // Spanndraht aus dem Original, 1 Pixel
                    st.v = {b.add(poly[0]), b.add(poly[1])};
                    b.m.faces.push_back(std::move(st));
                    ++wireCount;
                } else {
                    // Vorlage: Streben fast laengs (Ruderstreben der Halberstadt) als duennes Rohr wie in
                    // der Zeichnung (dort 15 Pixel breit, Radius 1,4); das Tropfenprofil stuende quer.
                    const Vec3 dir = poly[1] - poly[0];
                    const bool lengthwise = std::abs(dir.y) > 0.7 * std::sqrt(dot(dir, dir));
                    buildStrut(b, poly[0], poly[1], st, vorlage && lengthwise ? kBraceTube : 0);
                    ++strutCount;
                }
                continue;
            }
            if (stripStrut(p, f, poly)) {
                ++strutCount;
                continue;
            }
            note("unveraendert: Bauteil " + std::to_string(pi) + " Flaeche @" + std::to_string(f.offset) + " Ecken " +
                 std::to_string(f.indices.size()) + " Farbe " + std::to_string(f.color1) + " Zone " + std::to_string(f.zone));
            copyFace(b, p, f);
        }
        for (const Disc& c : p.discs) b.m.discs.push_back({b.add(pointOf(p, c.point)), double(c.radius), c.color, -1, 0});
    }
    note("Streben " + std::to_string(strutCount) + ", Draehte aus dem Original " + std::to_string(wireCount));

    // Spanndraehte (nicht in den Daten, Wunsch des Nutzers; ANNAHME nach dem ueblichen Muster eines
    // verspannten Doppeldeckers): Befestigungspunkte sind die Enden der Streben aus dem Original.
    // Je Seite laufen Tragdraehte von der Unterflaeche am Rumpf zu den oberen Enden der
    // Flaechenstreben, Landedraehte von den oberen Enden der Baldachinstreben zu den Fuessen der
    // Flaechenstreben; zwischen den vorderen Fahrwerksstreben ein Kreuz.
    double upper = -1e30, lower = 1e30;
    for (const auto& [k, sf] : surfaces)
        if (sf.wing && k.group == 0) upper = std::max(upper, sf.plane), lower = std::min(lower, sf.plane);
    if (cantilever || !dataWires.empty()) {
        note(cantilever ? "Draehte: keine (freitragend)" : "Draehte: aus dem Original");
    } else if (upper > lower) {
        struct End {
            Vec3 p;
            std::int16_t sw;
        };
        std::vector<End> strutTop, strutFoot, cabaneTop, gearTop, gearFoot;
        struct Strut {
            End top, foot;
        };
        std::vector<Strut> struts; // Flaechenstreben als Paare (oberes und unteres Ende)
        auto addEnd = [](std::vector<End>& list, End e) { // gemeinsame Enden (V-Streben) nur einmal
            for (const End& o : list)
                if (dot(o.p - e.p, o.p - e.p) < 0.25) return;
            list.push_back(e);
        };
        for (const Part& p : d.parts) {
            if (p.switchId == 0) continue;
            for (const Face& f : p.faces) {
                if (f.indices.size() != 2 || f.group != 0) continue;
                Vec3 a = pointOf(p, f.indices[0]), c = pointOf(p, f.indices[1]);
                if (a.z < c.z) std::swap(a, c); // a oben
                if (std::abs(a.z - upper) < 4 && std::abs(c.z - lower) < 4 && std::abs(a.x) > 60) {
                    addEnd(strutTop, {a, p.switchId});
                    addEnd(strutFoot, {c, p.switchId});
                    bool seen = false;
                    for (const Strut& s : struts) seen = seen || (dot(s.top.p - a, s.top.p - a) < 0.25 && dot(s.foot.p - c, s.foot.p - c) < 0.25);
                    if (!seen) struts.push_back({{a, p.switchId}, {c, p.switchId}});
                } else if (std::abs(a.z - upper) < 4 && c.z < upper - 20 && std::abs(c.x) < 60) {
                    addEnd(cabaneTop, {a, p.switchId});
                } else if (c.z < bodyBottom - 20) {
                    gearTop.push_back({a, p.switchId});
                    gearFoot.push_back({c, p.switchId});
                }
            }
        }
        note("Draehte: Ebenen z" + std::to_string(int(lower)) + "/" + std::to_string(int(upper)) + ", Flaechenstreben " + std::to_string(strutTop.size()) +
             "/" + std::to_string(strutFoot.size()) + ", Baldachin " + std::to_string(cabaneTop.size()) + ", Fahrwerk " + std::to_string(gearTop.size()));
        auto wire = [&](Vec3 from, Vec3 to, std::int16_t sw) {
            MeshFace f;
            f.color = kWireColor;
            f.switchId = sw;
            f.wire = true;
            f.v = {b.add(from), b.add(to)};
            b.m.faces.push_back(std::move(f));
        };
        // Je Seite: Felder nach dem Abstand der Streben von der Mitte (Gruppen innerhalb 20 Einheiten);
        // im inneren Feld Tragdraehte von der Rumpfseite zu den oberen Enden und Landedraehte vom
        // Baldachin zu den Fuessen, in jedem weiteren Feld ein Kreuz zwischen den Streben derselben
        // Ebene (vorn/hinten: naechstes y). Vorbild: Vorderansicht der Halberstadt D. II (ein Kreuz je
        // Feld und Seite); zuvor liefen Draehte vom Rumpf und vom Baldachin zu allen Streben.
        int dataWiresBuilt = 0;
        for (const double side : {-1.0, 1.0}) {
            std::vector<std::vector<const Strut*>> bays;
            std::vector<const Strut*> mine;
            for (const Strut& s : struts)
                if ((s.top.p.x < 0) == (side < 0)) mine.push_back(&s);
            std::sort(mine.begin(), mine.end(), [](const Strut* l, const Strut* r) { return std::abs(l->top.p.x) < std::abs(r->top.p.x); });
            for (const Strut* s : mine) {
                if (bays.empty() || std::abs(s->top.p.x) - std::abs(bays.back().front()->top.p.x) > 20) bays.emplace_back();
                bays.back().push_back(s);
            }
            if (bays.empty()) continue;
            auto nearestY = [](const std::vector<const Strut*>& bay, double y) {
                const Strut* best = bay.front();
                for (const Strut* s : bay)
                    if (std::abs(s->top.p.y - y) < std::abs(best->top.p.y - y)) best = s;
                return best;
            };
            for (const Strut* s : bays.front()) wire(fuselageSide(pr, s->top.p.y, lower, side), s->top.p, s->top.sw), ++dataWiresBuilt;
            std::vector<const End*> cab;
            for (const End& c : cabaneTop)
                if ((c.p.x < 0) == (side < 0)) cab.push_back(&c);
            if (cab.size() == bays.front().size()) { // je Ebene ein Baldachinende
                for (const End* c : cab) wire(c->p, nearestY(bays.front(), c->p.y)->foot.p, nearestY(bays.front(), c->p.y)->foot.sw), ++dataWiresBuilt;
            } else {
                for (const End* c : cab)
                    for (const Strut* s : bays.front()) wire(c->p, s->foot.p, s->foot.sw), ++dataWiresBuilt;
            }
            for (std::size_t k = 1; k < bays.size(); ++k)
                for (const Strut* s : bays[k]) {
                    const Strut* in = nearestY(bays[k - 1], s->top.p.y);
                    wire(in->foot.p, s->top.p, s->top.sw);
                    wire(in->top.p, s->foot.p, s->foot.sw);
                    dataWiresBuilt += 2;
                }
        }
        note("Draehte an den Streben: " + std::to_string(dataWiresBuilt));
        // vorderste Fahrwerksstrebe je Seite
        auto frontGear = [&](bool left) {
            int best = -1;
            for (std::size_t i = 0; i < gearTop.size(); ++i)
                if ((gearTop[i].p.x < 0) == left && (best < 0 || gearTop[i].p.y > gearTop[static_cast<std::size_t>(best)].p.y)) best = static_cast<int>(i);
            return best;
        };
        const int gl = frontGear(true), gr = frontGear(false);
        if (gl >= 0 && gr >= 0) {
            wire(gearTop[static_cast<std::size_t>(gl)].p, gearFoot[static_cast<std::size_t>(gr)].p, -1);
            wire(gearTop[static_cast<std::size_t>(gr)].p, gearFoot[static_cast<std::size_t>(gl)].p, -1);
        }
    }
    return b.finish();
}

} // namespace rb
