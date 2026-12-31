#include "PluginProcessor.h"
#include "PluginEditor.h"

InspectorProcessor::InspectorProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread ("Inspector analysis"),
      apvts (*this, nullptr, "THE_INSPECTOR", createLayout())
{
    apvts.addParameterListener (ids::keyActive, this);
    apvts.addParameterListener (ids::bpmActive, this);
    startTimerHz (20);
}

InspectorProcessor::~InspectorProcessor()
{
    stopTimer();
    apvts.removeParameterListener (ids::keyActive, this);
    apvts.removeParameterListener (ids::bpmActive, this);
    stopThread (2000);
}

juce::AudioProcessorValueTreeState::ParameterLayout InspectorProcessor::createLayout()
{
    return { std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ids::keyActive, 1 }, "Key Active", false),
             std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ids::bpmActive, 1 }, "BPM Active", false) };
}

// Puede llamarse desde el hilo de audio (automatizacion): solo atomicos.
void InspectorProcessor::parameterChanged (const juce::String& id, float value)
{
    const auto mine = id == ids::keyActive ? Engine::key : Engine::bpm;

    if (value > 0.5f)
    {
        if (getEngine() != mine)
        {
            (mine == Engine::key) ? heldKey.store (-1) : heldBpm.store (0.0f);
            engine.store ((int) mine);
            ++session;
        }
    }
    else if (getEngine() == mine)
    {
        engine.store ((int) Engine::standby);
        ++session;
    }
}

void InspectorProcessor::setParameter (const char* id, bool on)
{
    auto* p = apvts.getParameter (id);

    if ((p->getValue() > 0.5f) != on)
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (on ? 1.0f : 0.0f);
        p->endChangeGesture();
    }
}

void InspectorProcessor::toggle (Engine which)
{
    const auto* mine = which == Engine::key ? ids::keyActive : ids::bpmActive;
    const auto* other = which == Engine::key ? ids::bpmActive : ids::keyActive;

    if (getEngine() == which)
    {
        setParameter (mine, false);
        setParameter (other, false);
    }
    else
    {
        setParameter (other, false);
        setParameter (mine, true);
    }
}

// Si el host deja ambos parametros en "on", se apaga el que perdio.
void InspectorProcessor::timerCallback()
{
    const auto current = getEngine();

    if (current == Engine::key)
        setParameter (ids::bpmActive, false);
    else if (current == Engine::bpm)
        setParameter (ids::keyActive, false);
}

void InspectorProcessor::prepareToPlay (double sampleRate, int)
{
    stopThread (2000);
    keyDetector.prepare (sampleRate);
    bpmDetector.prepare (sampleRate);
    fifo.reset();
    wasPlaying = false;
    expectedPosition = -1;
    startThread();
}

void InspectorProcessor::releaseResources()
{
    stopThread (2000);
}

bool InspectorProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
        && out == layouts.getMainInputChannelSet();
}

// Analizador: el audio pasa intacto.
void InspectorProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int samples = buffer.getNumSamples();
    const int channels = juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels());

    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
        {
            const bool playing = position->getIsPlaying();
            const auto time = position->getTimeInSamples();

            if (playing && time.hasValue())
            {
                if (! wasPlaying || (expectedPosition >= 0 && std::abs (*time - expectedPosition) > samples * 2 + 64))
                    ++jumps;

                expectedPosition = *time + samples;
            }

            wasPlaying = playing;
        }

    if (getEngine() == Engine::standby || channels == 0)
        return;

    const auto scope = fifo.write (juce::jmin (samples, fifo.getFreeSpace()));
    int n = 0;

    const auto copy = [&] (int start, int size)
    {
        for (int i = 0; i < size; ++i, ++n)
        {
            float sum = 0.0f;
            for (int ch = 0; ch < channels; ++ch)
                sum += buffer.getSample (ch, n);

            fifoData[(size_t) (start + i)] = sum / (float) channels;
        }
    };

    copy (scope.startIndex1, scope.blockSize1);
    copy (scope.startIndex2, scope.blockSize2);
}

void InspectorProcessor::run()
{
    std::vector<float> chunk (1024, 0.0f);
    auto seenSession = session.load() - 1;
    auto seenJumps = jumps.load();
    juce::uint32 lastLoud = 0;

    while (! threadShouldExit())
    {
        const auto currentSession = session.load();

        if (currentSession != seenSession)
        {
            seenSession = currentSession;
            seenJumps = jumps.load();
            keyDetector.reset();
            bpmDetector.reset();
            lastLoud = 0;
            fifo.read (fifo.getNumReady());   // descarta audio anterior al armado
        }

        const int ready = juce::jmin (fifo.getNumReady(), (int) chunk.size());

        if (ready == 0)
        {
            wait (8);
            continue;
        }

        {
            const auto scope = fifo.read (ready);
            std::copy_n (fifoData.begin() + scope.startIndex1, scope.blockSize1, chunk.begin());
            std::copy_n (fifoData.begin() + scope.startIndex2, scope.blockSize2, chunk.begin() + scope.blockSize1);
        }

        double energy = 0.0;
        for (int i = 0; i < ready; ++i)
            energy += (double) chunk[(size_t) i] * chunk[(size_t) i];

        const auto now = juce::Time::getMillisecondCounter();
        const bool loud = std::sqrt (energy / ready) > 0.003;    // puerta: aprox. -50 dBFS
        const bool jumped = jumps.load() != seenJumps;
        const bool afterPause = loud && lastLoud != 0 && now - lastLoud > 2000;

        if (jumped || afterPause)
        {
            seenJumps = jumps.load();
            keyDetector.newSection();
            bpmDetector.newSection();
        }

        if (loud)
        {
            lastLoud = now;
            lastSignalMs.store (juce::jmax ((juce::uint32) 1, now));
        }

        // Con silencio corto se sigue alimentando (los huecos entre golpes son ritmo);
        // pasado 1 s se congela la lectura.
        if (lastLoud == 0 || now - lastLoud > 1000)
            continue;

        const auto active = getEngine();

        if (active == Engine::key)
        {
            keyDetector.process (chunk.data(), ready);
            const int key = keyDetector.getKey();

            if (key >= 0 && session.load() == seenSession)
                heldKey.store (key);
        }
        else if (active == Engine::bpm)
        {
            bpmDetector.process (chunk.data(), ready);
            const float bpm = bpmDetector.getBpm();

            if (bpm > 0.0f && session.load() == seenSession)
                heldBpm.store (bpm);
        }
    }
}

bool InspectorProcessor::hasSignal() const noexcept
{
    const auto last = lastSignalMs.load();
    return last != 0 && juce::Time::getMillisecondCounter() - last < 600;
}

juce::AudioProcessorEditor* InspectorProcessor::createEditor()
{
    return new InspectorEditor (*this);
}

void InspectorProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("lastKey", heldKey.load(), nullptr);
    state.setProperty ("lastBpm", heldBpm.load(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void InspectorProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const auto state = juce::ValueTree::fromXml (*xml);
            apvts.replaceState (state);

            // despues de replaceState, que al armar borra la lectura
            heldKey.store (juce::jlimit (-1, 23, (int) state.getProperty ("lastKey", -1)));
            heldBpm.store (juce::jlimit (0.0f, 300.0f, (float) state.getProperty ("lastBpm", 0.0f)));
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new InspectorProcessor();
}
