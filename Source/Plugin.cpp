#include "PbPlugin.h"
#include "SaturationDsp.h"

using namespace juce;

namespace
{
    StringArray typeNames() { return { "Tape", "Tube", "Transistor" }; }
}

/** FH Saturation (einfach): Drive, Typ, Tone, Mix - ohne Latenz, mit Pegelausgleich. */
class SaturationProcessor : public pb::Processor
{
public:
    SaturationProcessor() : pb::Processor (createLayout()) {}

    static pb::Layout createLayout()
    {
        pb::Layout layout;
        layout.add (pb::floatParam ("drive", "param.drive", 0.0f, SaturationDsp::maxDriveDb, 6.0f, "dB", 0.0f, 1));
        layout.add (pb::choiceParam ("type", "param.type", typeNames(), 0));
        layout.add (pb::floatParam ("tone", "param.tone", -100.0f, 100.0f, 0.0f, "%", 0.0f, 0));
        layout.add (pb::percentParam ("mix", "param.mix", 1.0f));
        return layout;
    }

    StringArray getEditorParameters() const override { return { "drive", "type", "tone", "mix" }; }
    std::unique_ptr<Component> createDisplay() override;
    Colour getPluginColour() const override { return Colour (0xFFFB923C); }
    // Werks-Presets: je Kategorie von sanft bis extrem. Nur Abweichungen vom Standard
    // (Drive 6 dB, Typ Tape, Tone 0, Mix 100 %). Typ: 0 Tape, 1 Tube, 2 Transistor.
    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "Bus", "Master Band",             { { "drive", 2 }, { "tone", -5 } } },
            { "Bus", "Bus anwärmen",            { { "drive", 4 } } },

            { "Gesang", "Gesang Röhre",         { { "type", 1 }, { "drive", 6 }, { "tone", 10 } } },
            { "Gesang", "Gesang dichter",       { { "type", 1 }, { "drive", 12 }, { "mix", 60 } } },

            { "Drums", "Drums auf Band",        { { "drive", 9 } } },
            { "Drums", "Drums angeknackst",     { { "type", 2 }, { "drive", 14 }, { "tone", 15 }, { "mix", 70 } } },

            { "Bass", "Bass Röhre",             { { "type", 1 }, { "drive", 8 }, { "tone", -15 } } },
            { "Bass", "Bass Transistor",        { { "type", 2 }, { "drive", 12 } } },

            { "Kreativ", "Überfahren",          { { "type", 2 }, { "drive", 24 }, { "tone", 30 } } },
        };
    }

    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
    }

    void resetDsp() override { dsp.reset(); }

    void processDsp (AudioBuffer<float>& buffer) override { dsp.process (buffer, currentSettings()); }

    SaturationDsp::Settings currentSettings() const
    {
        SaturationDsp::Settings s;
        s.driveDb = param ("drive");
        s.type = (int) param ("type");
        s.tone = param ("tone") / 100.0f;
        s.mix = param ("mix");
        return s;
    }

    const SaturationDsp& getDsp() const { return dsp; }

private:
    SaturationDsp dsp;
};

/** Anzeige: welche Obertöne ein Sinus mit -6 dBFS bekommt (2. bis 9., in dB zur Grundwelle), dazu der Klirrfaktor. */
class SaturationDisplay : public pb::Display, private Timer
{
public:
    explicit SaturationDisplay (SaturationProcessor& p) : processor (p) { startTimerHz (15); }

    void paintBackground (Graphics& g, Rectangle<float> area, const ds::AluTheme& t, Colour) override
    {
        Rectangle<float> plot, labels;
        layout (area, plot, labels);

        g.setColour (t.scale);
        g.setFont (ds::alu::scaleFont());
        g.drawText (pb::tr ("label.harmonics"), area.reduced (12.0f, 8.0f).withHeight (14.0f), Justification::topLeft);

        for (float db : { -20.0f, -40.0f, -60.0f })
        {
            g.setColour (t.grid);
            g.fillRect (Rectangle<float> (plot.getX() + 44.0f, yFor (plot, db), plot.getWidth() - 44.0f, 1.0f));
            g.setColour (t.scale);
            g.drawText (ds::alu::withRealMinus (String ((int) db) + " dB"),
                        Rectangle<float> (plot.getX(), yFor (plot, db) - 7.0f, 42.0f, 14.0f), Justification::centredLeft);
        }
        g.setColour (t.gridStrong);
        g.fillRect (Rectangle<float> (plot.getX() + 44.0f, plot.getBottom(), plot.getWidth() - 44.0f, 1.0f));

        const auto bars = plot.withTrimmedLeft (44.0f);
        const auto barLabels = labels.withTrimmedLeft (44.0f);
        const float slot = bars.getWidth() / (float) count;
        g.setColour (t.scale);
        for (int k = firstH; k <= lastH; ++k)
            g.drawText (String (k), Rectangle<float> (bars.getX() + slot * (float) (k - firstH), barLabels.getY(), slot, barLabels.getHeight()),
                        Justification::centred);
    }

    void paintContent (Graphics& g, Rectangle<float> area, const ds::AluTheme& t, Colour pc) override
    {
        const auto s = processor.currentSettings();

        // eine Periode, DFT der Harmonischen
        constexpr int n = 512;
        std::array<float, n> y {};
        for (int i = 0; i < n; ++i)
            y[(size_t) i] = processor.getDsp().staticTransfer (s.type, s.driveDb,
                                                               0.5f * (float) std::sin (MathConstants<double>::twoPi * i / n));
        auto harmonic = [&] (int k)
        {
            double re = 0.0, im = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const double w = MathConstants<double>::twoPi * k * i / n;
                re += y[(size_t) i] * std::cos (w);
                im += y[(size_t) i] * std::sin (w);
            }
            return 2.0 * std::sqrt (re * re + im * im) / n;
        };
        const double fundamental = jmax (1.0e-9, harmonic (1));
        double distortionSq = 0.0;
        std::array<float, lastH + 1> levels {};
        for (int k = firstH; k <= lastH; ++k)
        {
            const double a = harmonic (k);
            distortionSq += a * a;
            levels[(size_t) k] = (float) Decibels::gainToDecibels (a / fundamental, -100.0);
        }
        const double thd = 100.0 * std::sqrt (distortionSq) / fundamental;

        drawStatus (g, area, pb::tr ("label.thd", String (thd, thd < 10.0 ? 2 : 1)));   // Statuszeile (Schema 7a, Kit)

        Rectangle<float> plot, labels;
        layout (area, plot, labels);
        const auto bars = plot.withTrimmedLeft (44.0f);
        const float slot = bars.getWidth() / (float) count;
        for (int k = firstH; k <= lastH; ++k)
        {
            const float x = bars.getX() + slot * (float) (k - firstH);
            const float top = yFor (plot, levels[(size_t) k]);
            // schwache Obertöne (unter −72 dB) als flacher Balken in ledOff (Schema 7a), sonst pc mit Glow
            const bool weak = levels[(size_t) k] < weakDb;
            const float h = weak ? 6.0f : jmax (6.0f, bars.getBottom() - top);
            const auto bar = Rectangle<float> (x + slot * 0.25f, bars.getBottom() - h, slot * 0.5f, h);
            Path p;
            p.addRoundedRectangle (bar.getX(), bar.getY(), bar.getWidth(), bar.getHeight(), 3.0f, 3.0f, true, true, false, false);
            if (weak)
            {
                g.setColour (t.ledOff);
                g.fillPath (p);
            }
            else
                ds::alu::fillGlow (g, p, pc, 2.2f);
        }
    }

private:
    static constexpr int firstH = 2, lastH = 9, count = lastH - firstH + 1;
    static constexpr float floorDb = -80.0f;
    static constexpr float weakDb = -72.0f;

    static void layout (Rectangle<float> area, Rectangle<float>& plot, Rectangle<float>& labels)
    {
        plot = area.reduced (16.0f, 10.0f).withTrimmedTop (14.0f);
        labels = plot.removeFromBottom (16.0f);
    }

    static float yFor (Rectangle<float> plot, float db) { return plot.getY() + plot.getHeight() * jlimit (0.0f, 1.0f, db / floorDb); }

    void timerCallback() override { repaint(); }

    SaturationProcessor& processor;
};

std::unique_ptr<Component> SaturationProcessor::createDisplay() { return std::make_unique<SaturationDisplay> (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SaturationProcessor(); }
