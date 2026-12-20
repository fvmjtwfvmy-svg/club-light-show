#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>

// Efekt "przezroczysty": dźwięk przechodzi bez zmian, a wtyczka tylko go analizuje
// (pasma, kick/beat, tempo i pozycja z hosta) i oddaje wyniki edytorowi (wizualizacji).
class ClubLightShowProcessor : public juce::AudioProcessor
{
public:
    static constexpr int numSpectrumBands = 32;

    ClubLightShowProcessor();
    ~ClubLightShowProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    using juce::AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Club Light Show"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    // Wyniki analizy (zapisywane w wątku audio, czytane przez edytor)
    std::atomic<float> bass { 0.f }, lowMid { 0.f }, mid { 0.f }, high { 0.f };
    std::atomic<int> beatCount { 0 };
    std::atomic<double> hostBpm { 128.0 }, hostPpq { 0.0 };
    std::atomic<bool> hostPlaying { false }, hostPpqValid { false };
    std::atomic<juce::uint32> lastBlockMs { 0 };
    std::array<std::atomic<float>, numSpectrumBands> spectrum;

private:
    static constexpr int fftOrder = 11;
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr int hopSize = 512;

    void analyse();

    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::array<float, fftSize> ring {};
    std::array<float, fftSize * 2> fftData {};
    int ringPos = 0, hopCounter = 0;
    double sr = 44100.0;

    float peakBass = 1.0e-3f, peakLowMid = 1.0e-3f, peakMid = 1.0e-3f, peakHigh = 1.0e-3f;
    std::array<float, numSpectrumBands> peakSpec {};
    float bassAvg = 0.f;
    int hopsSinceBeat = 1000;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClubLightShowProcessor)
};
