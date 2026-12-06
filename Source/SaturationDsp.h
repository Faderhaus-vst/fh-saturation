#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>

/** DSP von FH Saturation (einfache Fassung): Drive, Typ (Tape/Tube/Transistor), Tone, Mix.
    Pegelausgleich: ein Sinus mit -12 dBFS behält bei jedem Drive seinen Effektivpegel.
    Ohne Latenz, ohne Oversampling; alle Regler geglättet, Typwechsel wird überblendet. */
class SaturationDsp
{
public:
    enum Type { tape = 0, tube, transistor, numTypes };
    static constexpr float maxDriveDb = 24.0f;

    struct Settings
    {
        float driveDb = 6.0f;    // 0..24 dB
        int type = tape;
        float tone = 0.0f;       // -1 (dunkel) .. +1 (hell), Kippfilter um 1 kHz, +-6 dB
        float mix = 1.0f;        // 0..1
    };

    SaturationDsp();

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    /** Verarbeitet den Block an Ort und Stelle. Einstellungen werden pro Block übernommen und geglättet. */
    void process (juce::AudioBuffer<float>&, const Settings&);

    /** Kennlinien: Steigung 1 und Wert 0 im Nullpunkt (leise Signale bleiben unverändert). */
    static float shape (int type, float x) noexcept
    {
        switch (type)
        {
            case tube:   // unsymmetrisch -> gerade Obertöne
            {
                constexpr float b = 0.3f;
                const float tb = std::tanh (b);
                return (std::tanh (x + b) - tb) / (1.0f - tb * tb);
            }
            case transistor:   // härteres Knie, ungerade Obertöne
            {
                const float x2 = x * x;
                return x / std::sqrt (std::sqrt (1.0f + x2 * x2));
            }
            default: return std::tanh (x);   // Tape: weich, symmetrisch
        }
    }

    /** Ausgleichsfaktor (Ausgang), damit -12 dBFS Sinus seinen Pegel behält. */
    float compensation (int type, float driveDb) const noexcept;

    /** Ganze Kette ohne Filter (für die Anzeige): Drive -> Kennlinie -> Ausgleich. */
    float staticTransfer (int type, float drive, float x) const noexcept
    {
        return shape (type, juce::Decibels::decibelsToGain (drive) * x) * compensation (type, drive);
    }

private:
    static constexpr int tableSteps = 96;   // 0,25-dB-Schritte
    std::array<std::array<float, tableSteps + 1>, numTypes> compTable {};

    double sampleRate = 44100.0;
    juce::SmoothedValue<float> driveDb { 6.0f }, tone { 0.0f }, mix { 1.0f }, typeFade { 1.0f };
    int currentType = tape, previousType = tape;
    float toneCoeff = 0.0f, dcCoeff = 0.0f;
    float toneState[2] {}, dcIn[2] {}, dcOut[2] {};
    bool firstBlock = true;
};
