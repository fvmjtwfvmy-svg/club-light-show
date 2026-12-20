#pragma once
#include <JuceHeader.h>
#include <array>
#include <vector>
#include "PluginProcessor.h"

class ClubLightShowEditor : public juce::AudioProcessorEditor,
                            private juce::Timer
{
public:
    explicit ClubLightShowEditor (ClubLightShowProcessor&);
    ~ClubLightShowEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override {}
    void mouseDown (const juce::MouseEvent&) override;   // klik = następna scena

private:
    struct Person { float x, scale, phase; int row; bool hands; };

    void timerCallback() override;
    void updateState (float dt);

    ClubLightShowProcessor& proc;

    // wygładzone wartości z analizy
    float bass = 0.f, lowMid = 0.f, mid = 0.f, high = 0.f, flash = 0.f;
    std::array<float, ClubLightShowProcessor::numSpectrumBands> spectrumS {};

    int lastBeatCount = 0;
    double beatPos = 0.0;      // pozycja w ćwierćnutach (beatach)
    double elapsed = 0.0;
    double lastTick = 0.0;
    bool playing = false;

    int sceneSlot = 0, manualOffset = 0;
    float sceneT = 0.f, sceneBright = 0.f;

    std::vector<Person> crowd;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClubLightShowEditor)
};
