// Zeichenelemente der Originalmenues: Tafel mit Farbverlauf, Knoepfe, Praegeschrift, Leisten.
// Alles aus den DOSBox-Screenshots in referenz/ vermessen, nicht aus Spieldaten gelesen
// (ANNAHME, docs/OFFEN.md). Farben sind Indizes der Palette MAINMENU.PAL.
#pragma once
#include <cstdint>
#include <string_view>
#include <vector>

#include "render/framebuffer.h"

namespace rb {

// Rechteck mit eingeschlossenen Kanten, wie in den Screenshots vermessen.
struct Box {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool contains(int x, int y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
};

// Farbe des diagonalen Verlaufs (226..237) an (x, y); (ax, ay) ist der Bezugspunkt der Flaeche.
std::uint8_t menuGradient(int x, int y, int ax, int ay);
void fillGradient(Framebuffer& fb, const Box& b, int ax, int ay);
void drawHLine(Framebuffer& fb, int x0, int x1, int y, std::uint8_t c);
// Rahmenlinie eines Rechtecks; die Ecken gehoeren zur oberen und unteren Linie.
void drawRing(Framebuffer& fb, const Box& b, std::uint8_t top, std::uint8_t bottom, std::uint8_t sides);

// Tafel: drei Rahmenlinien und Verlauf, Bezugspunkt ist die linke obere Ecke.
void drawPanel(Framebuffer& fb, const Box& b);
// Waagerechte Leiste aus drei Linien (224, 228, 232) ab Zeile y.
void drawGroove(Framebuffer& fb, int x0, int x1, int y);
// Titelschild mit Praegeschrift in Farbe 208; Text links oben bei (x, top + 2).
void drawTitlePlate(Framebuffer& fb, const Font& font, std::string_view text, int x, int top);
// Praegeschrift der Titel: Schrift 208, darueber Licht 227, darunter Schatten 235; Text links oben bei (x, y).
void drawEmbossedTitle(Framebuffer& fb, const Font& font, std::string_view text, int x, int y);
// Knopf; hot = Mauszeiger darueber. sideInset > 0: breiter Knopf wie im Dialog VIEW WHOSE AIRPLANES?
// (ps_015), das Schriftfeld liegt um sideInset weiter innen, daneben Flaeche 228 fuer Hoheitszeichen.
void drawButton(Framebuffer& fb, const Font& font, const Box& b, std::string_view text, bool hot,
                int sideInset = 0);
// Dialogtafel wie in ps_015: Rahmen wie drawPanel, Flaeche einfarbig 228.
void drawDialogPanel(Framebuffer& fb, const Box& b);
// Eingepraegte Schrift wie in ps_015 und ps_017: Oberkanten 234, Schrift 231, Schatten darunter 225.
// bold: jede Glyphe zweimal, um 1 Pixel versetzt, Vorschub + 1 (Dialogtitel, Ueberschrift der
// Ass-Liste); sonst normal (Lebenslauf). Nur ASCII. Text links oben bei (x, y).
void drawEngravedText(Framebuffer& fb, const Font& font, std::string_view text, int x, int y, bool bold);
// Titelleiste von VIEW AIRPLANES und der Ass-Liste: Leiste 48..271 mit Verlauf, Fluegel PARTS 11
// und 12, links und rechts das Bild emblem aus PARTS (Hoheitszeichen oder Kupferscheibe), Titel in
// Praegeschrift um x = 161 zentriert. parts muss mindestens 13 Bilder und emblem enthalten.
void drawTitleBar(Framebuffer& fb, const std::vector<Image>& parts, int emblem, const Font& font,
                  std::string_view title);
// Bild mit Farbindex 0 als durchsichtig, wahlweise waagerecht gespiegelt.
void drawSprite(Framebuffer& fb, const Image& im, int x, int y, bool mirror = false);

} // namespace rb
