// Messprogramm für FH Saturation - läuft im Release-CI, Release nur wenn alles grün ist.
#include "SaturationDsp.h"
#include "PbTest.h"

using namespace pbtest;

int main()
{
    Report r ("FH Saturation");
    constexpr double sr = 48000.0;
    const juce::StringArray names { "Tape", "Tube", "Transistor" };

    auto make = [&] { auto d = std::make_unique<SaturationDsp>(); d->prepare (sr, 512, 2); return d; };
    auto settings = [] (int type, float driveDb)
    {
        SaturationDsp::Settings s;
        s.type = type;
        s.driveDb = driveDb;
        return s;
    };
    auto harmonicDb = [&] (const Buffer& b, int k)
    {
        return toDb (magnitudeAt (b, 1000.0 * k, sr, 0, 12000, 36000)) - toDb (magnitudeAt (b, 1000.0, sr, 0, 12000, 36000));
    };
    auto thdDb = [&] (const Buffer& b)
    {
        double sum = 0.0;
        for (int k = 2; k <= 9; ++k)
            sum += juce::square ((double) magnitudeAt (b, 1000.0 * k, sr, 0, 12000, 36000));
        return toDb ((float) std::sqrt (sum)) - toDb (magnitudeAt (b, 1000.0, sr, 0, 12000, 36000));
    };

    // Drive 0, leiser Sinus (-40 dBFS): unverändert, Latenz 0
    {
        auto x = sine (1000.0, 1.0, sr, 0.01f);
        make()->process (x, settings (SaturationDsp::tape, 0.0f));
        const float level = toDb (magnitudeAt (x, 1000.0, sr, 0, 12000, 36000));
        // Der Pegelausgleich ist auf -12 dBFS geeicht; ganz leise Signale liegen daher minimal (+0,1 dB) höher
        r.check (near (level, -40.0f, 0.25f), "Drive 0 dB, -40 dBFS: Pegel " + fmt (level) + " dB (soll -40 +-0,25)");

        auto imp = impulse (4096, 100);
        imp.applyGain (0.01f);
        make()->process (imp, settings (SaturationDsp::tube, 12.0f));
        r.check (indexOfPeak (imp) == 100, "Latenz 0 Samples");
    }

    // Pegelausgleich: -12 dBFS Sinus behält bei jedem Typ und Drive seinen Effektivpegel
    {
        float worst = 0.0f;
        juce::String where;
        for (int type = 0; type < SaturationDsp::numTypes; ++type)
            for (float drive : { 0.0f, 6.0f, 12.0f, 24.0f })
            {
                auto x = sine (1000.0, 1.0, sr, 0.25f);
                make()->process (x, settings (type, drive));
                const float dev = rmsDb (x, 12000, 36000) - toDb (0.25f / std::sqrt (2.0f));
                if (std::abs (dev) > std::abs (worst))
                {
                    worst = dev;
                    where = names[type] + " +" + juce::String ((int) drive) + " dB";
                }
            }
        r.check (std::abs (worst) < 0.3f, "Pegelausgleich: -12 dBFS bleibt -12 dBFS (größte Abweichung " + fmt (worst) + " dB, " + where + ")");
    }

    // Obertöne: Tape/Transistor nur ungerade, Tube auch gerade; mehr Drive -> mehr Klirren
    {
        for (int type = 0; type < SaturationDsp::numTypes; ++type)
        {
            auto lo = sine (1000.0, 1.0, sr, 0.5f), hi = lo;
            make()->process (lo, settings (type, 3.0f));
            make()->process (hi, settings (type, 18.0f));
            const float h2 = harmonicDb (hi, 2), h3 = harmonicDb (hi, 3);
            const bool evenOk = type == SaturationDsp::tube ? h2 > -30.0f : h2 < -80.0f;
            r.check (evenOk && h3 > -40.0f && thdDb (hi) > thdDb (lo) + 6.0f,
                     names[type] + ": 2. Oberton " + fmt (h2, 1) + " dB, 3. " + fmt (h3, 1) + " dB; Klirren " + fmt (thdDb (lo), 1)
                         + " -> " + fmt (thdDb (hi), 1) + " dB (+3 -> +18 dB Drive)");
        }
    }

    // Tone -100 %: Tiefen +6 dB, Höhen -6 dB (leises Signal, linearer Bereich)
    {
        Buffer x (2, 48000);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 48000; ++i)
                x.setSample (ch, i, 0.01f * (float) (std::sin (juce::MathConstants<double>::twoPi * 50.0 * i / sr)
                                                     + std::sin (juce::MathConstants<double>::twoPi * 15000.0 * i / sr)));
        auto s = settings (SaturationDsp::tape, 0.0f);
        s.tone = -1.0f;
        make()->process (x, s);
        const float lo = toDb (magnitudeAt (x, 50.0, sr, 0, 9600, 38400)) + 40.0f;
        const float hi = toDb (magnitudeAt (x, 15000.0, sr, 0, 9600, 38400)) + 40.0f;
        r.check (near (lo, 6.15f, 0.5f) && near (hi, -5.85f, 0.5f), "Tone -100 %: 50 Hz " + fmt (lo, 1) + " dB, 15 kHz " + fmt (hi, 1) + " dB (soll +6 / -6)");
    }

    // Typwechsel und Drive-Sprung im laufenden Sinus: kein Knackser
    {
        auto dsp = make();
        auto x = sine (100.0, 0.3, sr, 0.5f);
        Buffer a (x.getArrayOfWritePointers(), 2, 0, 5160), b (x.getArrayOfWritePointers(), 2, 5160, 4800),
               c (x.getArrayOfWritePointers(), 2, 9960, x.getNumSamples() - 9960);
        dsp->process (a, settings (SaturationDsp::tape, 0.0f));
        dsp->process (b, settings (SaturationDsp::tube, 0.0f));
        dsp->process (c, settings (SaturationDsp::transistor, 0.0f));
        const float natural = (float) (juce::MathConstants<double>::twoPi * 100.0 / sr * 0.5);
        r.check (maxStep (x) < 1.5f * natural, "Typwechsel (Tape -> Tube -> Transistor) ohne Knackser (größter Schritt " + fmt (maxStep (x), 4) + ")");

        // Drive 0 -> 24 dB: kein Schritt größer als im eingeschwungenen Zustand bei 24 dB
        auto steady = sine (100.0, 0.3, sr, 0.5f);
        make()->process (steady, settings (SaturationDsp::transistor, 24.0f));
        auto jump = sine (100.0, 0.3, sr, 0.5f);
        auto dsp2 = make();
        Buffer j1 (jump.getArrayOfWritePointers(), 2, 0, 5160), j2 (jump.getArrayOfWritePointers(), 2, 5160, jump.getNumSamples() - 5160);
        dsp2->process (j1, settings (SaturationDsp::transistor, 0.0f));
        dsp2->process (j2, settings (SaturationDsp::transistor, 24.0f));
        const float steadyStep = maxStep (Buffer (steady.getArrayOfWritePointers(), 2, 4800, 9600));
        r.check (maxStep (jump) <= steadyStep * 1.05f, "Drive-Sprung 0 -> 24 dB ohne Knackser (" + fmt (maxStep (jump), 4) + " zu " + fmt (steadyStep, 4) + ")");
    }

    // Mix 0: unverändert; Stille bleibt still; lautes Rauschen ohne ungültige Werte
    {
        auto x = noise (0.5, sr, 0.5f);
        const auto original = x;
        auto s = settings (SaturationDsp::tube, 24.0f);
        s.mix = 0.0f;
        make()->process (x, s);
        float diff = 0.0f;
        for (int i = 0; i < x.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (x.getSample (1, i) - original.getSample (1, i)));
        r.check (diff < 1.0e-7f, "Mix 0 %: Signal unverändert");

        float worst = 0.0f;
        bool finite = true;
        for (int type = 0; type < SaturationDsp::numTypes; ++type)
        {
            auto dsp = make();
            auto loud = noise (0.5, sr, 1.0f);
            dsp->process (loud, settings (type, 24.0f));
            finite = finite && allFinite (loud);
            auto q = silence (0.5, sr);
            dsp->process (q, settings (type, 24.0f));
            worst = juce::jmax (worst, peak (q, 24000));
        }
        r.check (finite, "lautes Rauschen, +24 dB: keine ungültigen Werte");
        r.check (worst < 1.0e-4f, "Stille bleibt still (Restpegel nach 0,5 s " + fmt (toDb (worst), 1) + " dB)");
    }

    // Einschalten mit Standardwerten: 1 kHz bei -18 dBFS wird nicht deutlich lauter (< 1 dB)
    {
        float worst = -100.0f;
        juce::String where;
        for (int type = 0; type < SaturationDsp::numTypes; ++type)
        {
            auto x = sine (1000.0, 1.0, sr, juce::Decibels::decibelsToGain (-18.0f));
            auto s = SaturationDsp::Settings {};
            s.type = type;
            make()->process (x, s);
            const float gain = rmsDb (x, 12000, 36000) - toDb (juce::Decibels::decibelsToGain (-18.0f) / std::sqrt (2.0f));
            if (gain > worst)
            {
                worst = gain;
                where = names[type];
            }
        }
        r.check (worst < 1.0f, "Standard-Drive, -18 dBFS: höchstens " + fmt (worst, 2) + " dB lauter (" + where + ", soll < 1)");
    }

    return r.finish();
}
