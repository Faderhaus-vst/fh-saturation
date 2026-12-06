// FH Saturation: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: FH Kit\I18N.md.
// Preset-Namen: Schlüssel = bisheriger deutscher Name (steht so in gespeicherten Projekten), nie ändern.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter (Host und Editor). Typ-Einträge Tape/Transistor sind in beiden Sprachen gleich, Tube heißt deutsch Röhre (Schema 7a).
        { "Tube",              "Tube",               "Röhre" },
        { "param.drive", "Drive", "Drive" },
        { "param.type",  "Type",  "Typ" },
        { "param.tone",  "Tone",  "Tone" },
        { "param.mix",   "Mix",   "Mix" },

        // Anzeige
        { "label.harmonics", "HARMONICS AT −6 dBFS", "OBERTÖNE BEI −6 dBFS" },
        { "label.thd",       "THD {0} %",            "Klirrfaktor {0} %" },

        // Werks-Presets (Kategorien Gesang, Kreativ stehen im Kit)
        { "Master Band",       "Master Tape",        "Master Band" },
        { "Bus anwärmen",      "Warm Bus",           "Bus anwärmen" },
        { "Gesang Röhre",      "Vocal Tube",         "Gesang Röhre" },
        { "Gesang dichter",    "Denser Vocals",      "Gesang dichter" },
        { "Drums auf Band",    "Drums on Tape",      "Drums auf Band" },
        { "Drums angeknackst", "Cracked Drums",      "Drums angeknackst" },
        { "Bass Röhre",        "Bass Tube",          "Bass Röhre" },
        { "Bass Transistor",   "Bass Transistor",    "Bass Transistor" },
        { "Überfahren",        "Overdriven",         "Überfahren" },
    };
    return table;
}
