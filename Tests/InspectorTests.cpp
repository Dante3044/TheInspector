// Senales sinteticas de tonalidad y tempo conocidos + comportamiento del plugin.
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <cstdio>
#include <vector>

namespace
{
int failures = 0;
constexpr double fs = 44100.0;

void check (bool ok, const juce::String& what)
{
    std::printf ("%s  %s\n", ok ? "OK   " : "FALLO", what.toRawUTF8());
    failures += ok ? 0 : 1;
}

void addNote (std::vector<float>& out, double start, double seconds, int midi, float level)
{
    const double f = 440.0 * std::pow (2.0, (midi - 69) / 12.0);
    const int first = (int) (start * fs), length = (int) (seconds * fs);

    for (int n = 0; n < length && first + n < (int) out.size(); ++n)
    {
        const double t = n / fs;
        const double env = juce::jmin (1.0, t / 0.01) * juce::jmin (1.0, (seconds - t) / 0.03) * std::exp (-t * 0.8);
        double v = 0.0;
        for (int h = 1; h <= 5; ++h)
            v += std::sin (juce::MathConstants<double>::twoPi * f * h * t) / (h * h);
        out[(size_t) (first + n)] += level * (float) (v * env);
    }
}

void addKick (std::vector<float>& out, double start)
{
    double phase = 0.0;
    for (int n = 0; n < (int) (0.18 * fs) && (int) (start * fs) + n < (int) out.size(); ++n)
    {
        const double t = n / fs;
        phase += (50.0 + 90.0 * std::exp (-t * 30.0)) / fs;
        out[(size_t) ((int) (start * fs) + n)] += 0.7f * (float) (std::sin (juce::MathConstants<double>::twoPi * phase) * std::exp (-t * 22.0));
    }
}

void addNoise (std::vector<float>& out, juce::Random& r, double start, double decay, float level)
{
    for (int n = 0; n < (int) (0.12 * fs) && (int) (start * fs) + n < (int) out.size(); ++n)
        out[(size_t) ((int) (start * fs) + n)] += level * (r.nextFloat() - 0.5f) * (float) std::exp (-n / fs * decay);
}

std::vector<float> drums (double bpm, double seconds)
{
    std::vector<float> out ((size_t) (seconds * fs), 0.0f);
    juce::Random r (7);
    const double beat = 60.0 / bpm;

    for (int i = 0; i * beat < seconds; ++i)
    {
        addKick (out, i * beat);
        if (i % 2 == 1)
            addNoise (out, r, i * beat, 30.0, 0.5f);
        for (int s = 0; s < 4; ++s)
            addNoise (out, r, i * beat + s * beat / 4.0, 120.0, 0.12f);
    }
    return out;
}

/** Progresion de acordes con bajo; con bateria para probar el rechazo de transitorios. */
std::vector<float> progression (const std::vector<std::vector<int>>& chords, const std::vector<int>& roots, int transpose)
{
    auto out = drums (120.0, 24.0);
    for (auto& v : out)
        v *= 0.4f;

    for (int bar = 0; bar < 12; ++bar)
    {
        const auto i = (size_t) bar % chords.size();
        for (int note : chords[i])
            addNote (out, bar * 2.0, 1.95, note + transpose, 0.12f);
        addNote (out, bar * 2.0, 1.95, roots[i] + transpose, 0.22f);
    }
    return out;
}

template <typename Detector>
void feed (Detector& d, const std::vector<float>& signal)
{
    d.prepare (fs);
    for (size_t p = 0; p < signal.size(); p += 512)
        d.process (signal.data() + p, (int) juce::jmin ((size_t) 512, signal.size() - p));
}

void set (InspectorProcessor& p, const char* id, bool on)
{
    p.apvts.getParameter (id)->setValueNotifyingHost (on ? 1.0f : 0.0f);
}

/** Envia audio al procesador mas o menos a velocidad cuadruple. */
void play (InspectorProcessor& p, const std::vector<float>& signal)
{
    juce::MidiBuffer midi;
    bool untouched = true;

    for (size_t pos = 0; pos + 2048 <= signal.size(); pos += 2048)
    {
        juce::AudioBuffer<float> buffer (2, 2048);
        for (int ch = 0; ch < 2; ++ch)
            buffer.copyFrom (ch, 0, signal.data() + pos, 2048);

        p.processBlock (buffer, midi);
        untouched = untouched && std::abs (buffer.getSample (1, 100) - signal[pos + 100]) < 1.0e-9f;
        juce::Thread::sleep (11);
    }

    juce::Thread::sleep (200);
    check (untouched, "el audio pasa sin modificarse");
}

void snapshot (InspectorEditor& editor, const juce::String& name)
{
    editor.view.refresh();
    const auto image = editor.view.createComponentSnapshot (editor.view.getLocalBounds(), true, 1.0f);
    juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile (name);
    file.deleteFile();
    juce::FileOutputStream stream (file);
    juce::PNGImageFormat().writeImageToStream (image, stream);
}
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;

    // ---- Tonalidad ----
    const std::vector<std::vector<int>> minor { { 60, 63, 67 }, { 65, 68, 72 }, { 67, 71, 74 }, { 60, 63, 67 } };  // i iv V i
    const std::vector<int> minorRoots { 36, 41, 43, 36 };
    const std::vector<std::vector<int>> major { { 60, 64, 67 }, { 65, 69, 72 }, { 67, 71, 74 }, { 60, 64, 67 } };  // I IV V I
    const std::vector<int> majorRoots { 36, 41, 43, 36 };

    int correct = 0;
    for (int shift = 0; shift < 12; ++shift)
        for (bool isMinor : { false, true })
        {
            KeyDetector d;
            feed (d, progression (isMinor ? minor : major, isMinor ? minorRoots : majorRoots, shift));
            const int expected = shift + (isMinor ? 12 : 0);

            if (d.getKey() == expected)
                ++correct;
            else
                std::printf ("      esperado %s, leido %s\n", KeyDetector::keyName (expected).toRawUTF8(),
                             KeyDetector::keyName (d.getKey()).toRawUTF8());
        }
    check (correct >= 22, "tonalidad: " + juce::String (correct) + "/24 progresiones correctas");

    // ---- Tempo ----
    for (double bpm : { 75.0, 90.0, 100.0, 120.0, 128.0, 140.0, 150.0, 174.0 })
    {
        BpmDetector d;
        feed (d, drums (bpm, 16.0));
        check (std::abs (d.getBpm() - bpm) < 0.6,
               "tempo " + juce::String (bpm, 0) + " -> " + juce::String (d.getBpm(), 2));
    }

    // ---- Plugin ----
    InspectorProcessor p;
    p.setPlayConfigDetails (2, 2, fs, 2048);
    p.prepareToPlay (fs, 2048);
    check (p.getEngine() == Engine::standby, "arranca en STANDBY");

    std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor());
    auto& editor = dynamic_cast<InspectorEditor&> (*base);
    snapshot (editor, "ui_standby.png");

    p.toggle (Engine::bpm);
    play (p, drums (128.0, 12.0));
    check (std::abs (p.getBpm() - 128.0f) < 0.6f && p.getKey() < 0, "solo BPM: " + juce::String (p.getBpm(), 2));
    snapshot (editor, "ui_bpm.png");

    const float held = p.getBpm();
    play (p, std::vector<float> ((size_t) (fs * 3.0), 0.0f));
    juce::Thread::sleep (700);
    check (std::abs (p.getBpm() - held) < 0.001f && ! p.hasSignal(), "en silencio se conserva la lectura");

    p.toggle (Engine::key);
    check (p.getEngine() == Engine::key && p.apvts.getRawParameterValue (ids::bpmActive)->load() < 0.5f,
           "KEY apaga BPM");
    play (p, progression (minor, minorRoots, 0));
    check (p.getKey() == 12, "solo KEY: " + KeyDetector::keyName (p.getKey()));
    snapshot (editor, "ui_key.png");

    juce::MemoryBlock state;
    p.getStateInformation (state);
    InspectorProcessor restored;
    restored.setStateInformation (state.getData(), (int) state.getSize());
    check (restored.getEngine() == Engine::key && restored.getKey() == 12, "se restaura modo y lectura");

    set (p, ids::bpmActive, true);      // automatizacion: gana el ultimo
    check (p.getEngine() == Engine::bpm, "el ultimo parametro activado manda");
    p.toggle (Engine::bpm);
    check (p.getEngine() == Engine::standby
               && p.apvts.getRawParameterValue (ids::keyActive)->load() < 0.5f
               && p.apvts.getRawParameterValue (ids::bpmActive)->load() < 0.5f,
           "pulsar el activo vuelve a STANDBY");

    base.reset();
    p.releaseResources();
    return failures == 0 ? 0 : 1;
}
