#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"

/** Lienzo en pixeles del chasis recortado (864 x 796); el editor solo lo escala. */
class InspectorView final : public juce::Component,
                            private juce::Timer
{
public:
    static constexpr int width = 864, height = 796;

    explicit InspectorView (InspectorProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

    void refresh();   // lee el estado del procesador

private:
    void timerCallback() override       { refresh(); }
    void paintScreen (juce::Graphics&);
    static Engine buttonAt (juce::Point<int>);

    InspectorProcessor& processor;
    juce::Image chassis, screenClean, keyDown, bpmDown, led, scanlines;

    Engine engine = Engine::standby;
    juce::String reading, caption, status;
    bool dimStatus = false;
};

class InspectorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit InspectorEditor (InspectorProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

    InspectorView view;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InspectorEditor)
};
