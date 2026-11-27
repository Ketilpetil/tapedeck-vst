#pragma once

#include <juce_core/juce_core.h>
#include <vector>
#include <utility>

//==============================================================================
// TrTheme — tema/palett for GUI. .trtheme-filer er enkel tekst:
//   ; kommentar
//   bgDeep=#14171b
//   text=ffdcd8c8        (aarrggbb eller #rrggbb — alfa antas ff ved #rrggbb)
// Ukjente nøkler ignoreres, ugyldige linjer telles i parseTheme.
//==============================================================================
namespace tr {

juce::String serializeTheme (const struct ThemePalette& p);

struct ThemePalette
{
    juce::String name { "Soviet wave" };
    juce::uint32 bgDeep   = 0xff14171b; // vindusbakgrunn
    juce::uint32 timeline = 0xff0e1114; // tidslinje
    juce::uint32 panel    = 0xff2f363c; // sporhoder / paneler (basefarge)
    juce::uint32 panelAlt = 0xff3b434d; // knapper / felter
    juce::uint32 line     = 0xff4d5661; // rammer / linjer
    juce::uint32 inset    = 0xff171b20; // innfelte felter (bølgeform, rutenett)
    juce::uint32 text     = 0xffdcd8c8; // hovedtekst
    juce::uint32 textDim  = 0xff8e939c; // dempet tekst
    juce::uint32 amber    = 0xffd9962e; // CRT-rav (aksent)
    juce::uint32 amberHot = 0xffffb347; // varm aksent
    juce::uint32 brick    = 0xffb0532f; // mute/rød

    bool operator== (const ThemePalette& o) const { return serializeTheme (*this) == serializeTheme (o); }
    bool operator!= (const ThemePalette& o) const { return ! (*this == o); }
};

ThemePalette defaultPalette();

// Navn + serialisert tekst for hvert innebygde tema.
std::vector<std::pair<juce::String, juce::String>> builtinThemes();

// Parse .trtheme-tekst. Returnerer true hvis minst én nøkkel ble lest.
// invalidLines får antall linjer som ikke kunne tolkes.
bool parseTheme (const juce::String& text, ThemePalette& out, int& invalidLines);

// "#rrggbb", "rrggbb", "#aarrggbb", "aarrggbb" -> uint32. isOk=false ved ugyldig.
juce::uint32 colourFromHex (const juce::String& s, bool& isOk);
juce::String hexFromColour (juce::uint32 argb, bool withAlpha);

} // namespace tr
