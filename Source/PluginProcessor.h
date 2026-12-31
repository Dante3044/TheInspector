#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <vector>

#include "Dsp/BpmDetector.h"
#include "Dsp/KeyDetector.h"

namespace ids
{
inline constexpr auto keyActive = "key_active";
inline constexpr auto bpmActive = "bpm_active";
}

enum class Engine { standby = 0, key = 1, bpm = 2 };

/*  Hilos:
    audio    -> copia la senal (mono) a una FIFO sin bloqueos; no toca la salida.
    analisis -> consume la FIFO, ejecuta SOLO el motor activo y publica en atomicos.
    mensajes -> la interfaz lee los atomicos; un temporizador mantiene la exclusividad. */
class InspectorProcessor final : public juce::AudioProcessor,
                                 private juce::AudioProcessorValueTreeState::Listener,
                                 private juce::Thread,
                                 private juce::Timer
{
public:
    InspectorProcessor();
    ~InspectorProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                     { return true; }
    const juce::String getName() const override         { return "The Inspector"; }
    bool acceptsMidi() const override                   { return false; }
    bool producesMidi() const override                  { return false; }
    double getTailLengthSeconds() const override        { return 0.0; }
    int getNumPrograms() override                       { return 1; }
    int getCurrentProgram() override                    { return 0; }
    void setCurrentProgram (int) override               {}
    const juce::String getProgramName (int) override    { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Interfaz (hilo de mensajes)
    void toggle (Engine);
    Engine getEngine() const noexcept       { return static_cast<Engine> (engine.load()); }
    int getKey() const noexcept             { return heldKey.load(); }
    float getBpm() const noexcept           { return heldBpm.load(); }
    bool hasSignal() const noexcept;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void parameterChanged (const juce::String&, float) override;
    void run() override;
    void timerCallback() override;
    void setParameter (const char*, bool);

    static constexpr int fifoSize = 1 << 19;
    juce::AbstractFifo fifo { fifoSize };
    std::vector<float> fifoData = std::vector<float> ((size_t) fifoSize, 0.0f);

    std::atomic<int> engine { 0 };
    std::atomic<juce::uint32> session { 0 };     // nuevo armado
    std::atomic<juce::uint32> jumps { 0 };       // reinicio o salto del transporte
    std::atomic<int> heldKey { -1 };
    std::atomic<float> heldBpm { 0.0f };
    std::atomic<juce::uint32> lastSignalMs { 0 };

    KeyDetector keyDetector;
    BpmDetector bpmDetector;

    bool wasPlaying = false;            // solo hilo de audio
    juce::int64 expectedPosition = -1;  // solo hilo de audio

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InspectorProcessor)
};
