#include "PluginProcessor.h"
#include "PluginEditor.h"

ClubLightShowProcessor::ClubLightShowProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    for (auto& s : spectrum)
        s.store (0.f);
    peakSpec.fill (1.0e-3f);
}

void ClubLightShowProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    ring.fill (0.f);
    ringPos = hopCounter = 0;
    hopsSinceBeat = 1000;
}

bool ClubLightShowProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return out == layouts.getMainInputChannelSet();
}

void ClubLightShowProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int n = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, n);

    // tempo / pozycja z hosta (FL Studio je podaje)
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            hostPlaying.store (pos->getIsPlaying());
            if (auto bpm = pos->getBpm())
                hostBpm.store (*bpm);
            if (auto ppq = pos->getPpqPosition())
            {
                hostPpq.store (*ppq);
                hostPpqValid.store (true);
            }
            else
                hostPpqValid.store (false);
        }
    }

    lastBlockMs.store (juce::Time::getMillisecondCounter());

    if (buffer.getNumChannels() == 0)
        return;

    // Audio NIE jest modyfikowane - tylko je czytamy.
    const float* l = buffer.getReadPointer (0);
    const float* r = buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : l;

    for (int i = 0; i < n; ++i)
    {
        ring[(size_t) ringPos] = 0.5f * (l[i] + r[i]);
        ringPos = (ringPos + 1) & (fftSize - 1);

        if (++hopCounter >= hopSize)
        {
            hopCounter = 0;
            analyse();
        }
    }
}

void ClubLightShowProcessor::analyse()
{
    for (int i = 0; i < fftSize; ++i)
        fftData[(size_t) i] = ring[(size_t) ((ringPos + i) & (fftSize - 1))];
    std::fill (fftData.begin() + fftSize, fftData.end(), 0.f);

    window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
    fft.performFrequencyOnlyForwardTransform (fftData.data());

    const float binHz = (float) (sr / (double) fftSize);

    auto bandMag = [&] (float f0, float f1)
    {
        const int lo = juce::jlimit (1, fftSize / 2 - 2, (int) std::floor (f0 / binHz));
        const int hi = juce::jlimit (lo + 1, fftSize / 2, (int) std::ceil (f1 / binHz));
        float sum = 0.f;
        for (int k = lo; k < hi; ++k)
            sum += fftData[(size_t) k];
        return sum / (float) (hi - lo) / ((float) fftSize * 0.25f);
    };

    // Normalizacja do wolno opadającego szczytu - wizualizacja działa tak samo
    // niezależnie od głośności utworu.
    auto norm = [] (float v, float& peak)
    {
        peak = juce::jmax (v, peak * 0.9985f, 1.0e-4f);
        return juce::jlimit (0.f, 1.f, v / peak);
    };

    const float bassRaw = bandMag (35.f, 140.f);

    bass.store   (std::pow (norm (bassRaw,                    peakBass),   1.5f));
    lowMid.store (std::pow (norm (bandMag (140.f, 500.f),     peakLowMid), 1.5f));
    mid.store    (std::pow (norm (bandMag (500.f, 4000.f),    peakMid),    1.5f));
    high.store   (std::pow (norm (bandMag (4000.f, 14000.f),  peakHigh),   1.5f));

    for (int b = 0; b < numSpectrumBands; ++b)
    {
        const float f0 = 40.f * std::pow (400.f, (float) b / (float) numSpectrumBands);
        const float f1 = 40.f * std::pow (400.f, (float) (b + 1) / (float) numSpectrumBands);
        const float v = norm (bandMag (f0, f1), peakSpec[(size_t) b]);
        spectrum[(size_t) b].store (v * v);
    }

    // Prosty detektor kicka: skok energii basu względem średniej kroczącej
    bassAvg += 0.05f * (bassRaw - bassAvg);
    ++hopsSinceBeat;
    const int minGap = (int) (0.20 * sr / hopSize); // min. 200 ms między kickami
    if (hopsSinceBeat > minGap && bassRaw > bassAvg * 1.35f && bassRaw > 0.25f * peakBass)
    {
        beatCount.fetch_add (1);
        hopsSinceBeat = 0;
    }
}

juce::AudioProcessorEditor* ClubLightShowProcessor::createEditor()
{
    return new ClubLightShowEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ClubLightShowProcessor();
}
