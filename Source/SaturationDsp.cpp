#include "SaturationDsp.h"

SaturationDsp::SaturationDsp()
{
    // Ausgleichstabelle: Effektivwert eines Sinus mit -12 dBFS durch die Kennlinie (ohne Gleichanteil)
    constexpr int n = 256;
    constexpr double amplitude = 0.25;
    for (int type = 0; type < numTypes; ++type)
        for (int step = 0; step <= tableSteps; ++step)
        {
            const double gain = juce::Decibels::decibelsToGain (maxDriveDb * step / tableSteps);
            double sum = 0.0, sumSq = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const double v = shape (type, (float) (gain * amplitude * std::sin (juce::MathConstants<double>::twoPi * i / n)));
                sum += v;
                sumSq += v * v;
            }
            const double mean = sum / n;
            const double rmsOut = std::sqrt (juce::jmax (1.0e-12, sumSq / n - mean * mean));
            compTable[(size_t) type][(size_t) step] = (float) (amplitude / std::sqrt (2.0) / rmsOut);
        }
}

float SaturationDsp::compensation (int type, float drive) const noexcept
{
    const float pos = juce::jlimit (0.0f, (float) tableSteps, drive / maxDriveDb * (float) tableSteps);
    const int i = juce::jmin ((int) pos, tableSteps - 1);
    const float f = pos - (float) i;
    const auto& t = compTable[(size_t) juce::jlimit (0, numTypes - 1, type)];
    return t[(size_t) i] + f * (t[(size_t) i + 1] - t[(size_t) i]);
}

void SaturationDsp::prepare (double sr, int, int)
{
    sampleRate = sr;
    for (auto* v : { &driveDb, &tone, &mix, &typeFade })
        v->reset (sr, 0.02);
    // Kippfilter: TPT-Einpol-Tiefpass bei 1 kHz (G = g / (1 + g)), Nullstelle bei Nyquist -> saubere Trennung
    const double g = std::tan (juce::MathConstants<double>::pi * 1000.0 / sr);
    toneCoeff = (float) (g / (1.0 + g));
    dcCoeff = (float) std::exp (-juce::MathConstants<double>::twoPi * 5.0 / sr);
    reset();
}

void SaturationDsp::reset()
{
    for (int ch = 0; ch < 2; ++ch)
        toneState[ch] = dcIn[ch] = dcOut[ch] = 0.0f;
    firstBlock = true;
}

void SaturationDsp::process (juce::AudioBuffer<float>& buffer, const Settings& s)
{
    const int type = juce::jlimit (0, numTypes - 1, s.type);
    driveDb.setTargetValue (juce::jlimit (0.0f, maxDriveDb, s.driveDb));
    tone.setTargetValue (juce::jlimit (-1.0f, 1.0f, s.tone));
    mix.setTargetValue (juce::jlimit (0.0f, 1.0f, s.mix));

    if (firstBlock)   // beim Laden nicht von den Startwerten hergleiten
    {
        for (auto* v : { &driveDb, &tone, &mix })
            v->setCurrentAndTargetValue (v->getTargetValue());
        currentType = previousType = type;
        typeFade.setCurrentAndTargetValue (1.0f);
        firstBlock = false;
    }
    else if (type != currentType)
    {
        previousType = currentType;
        currentType = type;
        typeFade.setCurrentAndTargetValue (0.0f);
        typeFade.setTargetValue (1.0f);
    }

    const int numCh = juce::jmin (2, buffer.getNumChannels());
    const int n = buffer.getNumSamples();

    for (int i = 0; i < n; ++i)
    {
        const float dDb = driveDb.getNextValue(), t = tone.getNextValue(), m = mix.getNextValue(), fade = typeFade.getNextValue();
        const float g = juce::Decibels::decibelsToGain (dDb);
        const float compNow = compensation (currentType, dDb);
        const float compPrev = fade < 1.0f ? compensation (previousType, dDb) : 0.0f;
        const float lowGain = juce::Decibels::decibelsToGain (-6.0f * t), highGain = juce::Decibels::decibelsToGain (6.0f * t);

        for (int ch = 0; ch < numCh; ++ch)
        {
            const float in = buffer.getSample (ch, i);
            float y = shape (currentType, g * in) * compNow;
            if (fade < 1.0f)
                y = fade * y + (1.0f - fade) * shape (previousType, g * in) * compPrev;

            // Gleichanteil entfernen (Tube ist unsymmetrisch)
            const float hp = y - dcIn[ch] + dcCoeff * dcOut[ch];
            dcIn[ch] = y;
            dcOut[ch] = hp;

            // Tone: tief und hoch gegenläufig, bei 0 exakt neutral
            const float v = toneCoeff * (hp - toneState[ch]);
            const float low = v + toneState[ch];
            toneState[ch] = low + v;
            const float wet = low * lowGain + (hp - low) * highGain;

            buffer.setSample (ch, i, (1.0f - m) * in + m * wet);
        }
    }

    for (int ch = 0; ch < 2; ++ch)
        if (std::abs (dcOut[ch]) < 1.0e-20f) dcOut[ch] = 0.0f;
}
