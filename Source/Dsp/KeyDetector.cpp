#include "KeyDetector.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr std::array<double, 12> majorProfile { 5.0, 2.0, 3.5, 2.0, 4.5, 4.0, 2.0, 4.5, 2.0, 3.5, 1.5, 4.0 };
// menor: mezcla natural (b6, b7), armonica (7 mayor) y melodica (6 mayor)
constexpr std::array<double, 12> minorProfile { 5.0, 2.0, 3.5, 4.5, 2.0, 4.0, 2.0, 4.5, 3.5, 2.2, 3.0, 2.8 };

double correlation (const std::array<double, 12>& values, const std::array<double, 12>& profile, int root)
{
    double mv = 0.0, mp = 0.0;
    for (int i = 0; i < 12; ++i)
    {
        mv += values[(size_t) i];
        mp += profile[(size_t) i];
    }
    mv /= 12.0;
    mp /= 12.0;

    double num = 0.0, dv = 0.0, dp = 0.0;
    for (int i = 0; i < 12; ++i)
    {
        const double a = values[(size_t) ((i + root) % 12)] - mv;
        const double b = profile[(size_t) i] - mp;
        num += a * b;
        dv += a * a;
        dp += b * b;
    }
    return dv > 1.0e-12 ? num / std::sqrt (dv * dp) : 0.0;
}
}

juce::String KeyDetector::keyName (int key)
{
    if (key < 0 || key > 23)
        return "---";

    static const char* notes[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (notes[key % 12]) + (key < 12 ? " MAJ" : " MIN");
}

void KeyDetector::prepare (double sampleRate)
{
    factor = juce::jmax (1, juce::roundToInt (sampleRate / 11025.0));
    rate = sampleRate / factor;

    const auto coeffs = juce::dsp::FilterDesign<float>::designIIRLowpassHighOrderButterworthMethod (
        (float) juce::jmin (rate * 0.38, sampleRate * 0.45), sampleRate, 8);

    for (size_t i = 0; i < antialias.size(); ++i)
        antialias[i].coefficients = coeffs[(int) i];

    ring.assign ((size_t) fftSize, 0.0f);
    work.assign ((size_t) fftSize * 2, 0.0f);
    steady.assign ((size_t) fftSize / 2, 0.0f);
    window.resize ((size_t) fftSize);

    for (auto& h : history)
        h.assign ((size_t) fftSize / 2, 0.0f);

    for (int i = 0; i < fftSize; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) fftSize);

    reset();
}

void KeyDetector::reset()
{
    for (auto& f : antialias)
        f.reset();

    std::fill (ring.begin(), ring.end(), 0.0f);
    phase = ringPos = filled = sinceHop = historyPos = historyCount = 0;
    chroma.fill (0.0);
    bass.fill (0.0);
    tuningSin = tuningCos = tonalSeconds = challengerSeconds = 0.0;
    currentKey = challenger = -1;
    confidence = 0.0f;
}

void KeyDetector::newSection()
{
    std::fill (ring.begin(), ring.end(), 0.0f);
    filled = sinceHop = historyPos = historyCount = 0;

    for (auto& v : chroma) v *= 0.3;
    for (auto& v : bass)   v *= 0.3;
    challengerSeconds = 0.0;
}

void KeyDetector::process (const float* mono, int numSamples)
{
    for (int n = 0; n < numSamples; ++n)
    {
        float x = mono[n];

        if (factor > 1)
            for (auto& f : antialias)
                x = f.processSample (x);

        if (++phase < factor)
            continue;

        phase = 0;
        ring[(size_t) ringPos] = x;
        ringPos = (ringPos + 1) % fftSize;
        filled = juce::jmin (filled + 1, fftSize);

        if (++sinceHop >= hop)
        {
            sinceHop = 0;

            if (filled >= fftSize)
                analyseFrame();
        }
    }
}

void KeyDetector::analyseFrame()
{
    double energy = 0.0;
    for (int i = 0; i < fftSize; ++i)
    {
        const float s = ring[(size_t) ((ringPos + i) % fftSize)];
        work[(size_t) i] = s * window[(size_t) i];
        energy += (double) s * s;
    }

    if (std::sqrt (energy / fftSize) < 0.002)    // silencio: se conserva la lectura
        return;

    std::fill (work.begin() + fftSize, work.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform (work.data(), true);

    const int bins = fftSize / 2;
    std::copy (work.begin(), work.begin() + bins, history[(size_t) historyPos].begin());
    historyPos = (historyPos + 1) % medianFrames;
    historyCount = juce::jmin (historyCount + 1, medianFrames);

    if (historyCount < 3)
        return;

    // Mediana temporal: un golpe de bateria dura menos que una nota
    std::array<float, medianFrames> column {};
    for (int b = 0; b < bins; ++b)
    {
        for (int f = 0; f < historyCount; ++f)
            column[(size_t) f] = history[(size_t) f][(size_t) b];

        std::sort (column.begin(), column.begin() + historyCount);
        steady[(size_t) b] = column[(size_t) (historyCount / 2)];
    }

    const double binHz = rate / fftSize;
    const int first = juce::jmax (3, (int) (55.0 / binHz));
    const int last = juce::jmin (bins - 20, (int) (2100.0 / binHz));
    const float maximum = *std::max_element (steady.begin() + first, steady.begin() + last);

    if (maximum <= 0.0f)
        return;

    std::array<double, 12> frame {}, frameBass {};
    double total = 0.0;
    const double tuning = std::abs (tuningSin) + std::abs (tuningCos) > 1.0e-9
                        ? std::atan2 (tuningSin, tuningCos) / juce::MathConstants<double>::twoPi : 0.0;

    for (int b = first; b < last; ++b)
    {
        const float m = steady[(size_t) b];

        if (m <= steady[(size_t) b - 1] || m < steady[(size_t) b + 1] || m < maximum * 0.02f)
            continue;

        // el pico debe sobresalir del entorno (rechaza ruido de banda ancha)
        float surround = 0.0f;
        const int lo = juce::jmax (0, b - 16), hi = juce::jmin (bins - 1, b + 16);
        for (int k = lo; k <= hi; ++k)
            surround += steady[(size_t) k];

        if (m < 3.0f * surround / (float) (hi - lo + 1))
            continue;

        const float a = std::log (steady[(size_t) b - 1] + 1.0e-9f);
        const float c = std::log (steady[(size_t) b + 1] + 1.0e-9f);
        const float mid = std::log (m + 1.0e-9f);
        const float curve = a - 2.0f * mid + c;
        const float shift = std::abs (curve) > 1.0e-9f ? juce::jlimit (-0.5f, 0.5f, 0.5f * (a - c) / curve) : 0.0f;
        const double freq = (b + shift) * binHz;
        const double weight = std::sqrt ((double) m / maximum);

        const double midi = 69.0 + 12.0 * std::log2 (freq / 440.0);
        const double deviation = midi - std::round (midi);
        tuningSin = tuningSin * 0.9995 + weight * std::sin (juce::MathConstants<double>::twoPi * deviation);
        tuningCos = tuningCos * 0.9995 + weight * std::cos (juce::MathConstants<double>::twoPi * deviation);

        // Cada pico puede ser el armonico h de una fundamental mas grave
        double harmonicWeight = 1.0;
        for (int h = 1; h <= 4; ++h, harmonicWeight *= 0.5)
        {
            const double f0 = freq / h;
            if (f0 < 50.0)
                break;

            const double note = 69.0 + 12.0 * std::log2 (f0 / 440.0) - tuning;
            const double nearest = std::round (note);
            const double closeness = std::cos (juce::MathConstants<double>::pi * (note - nearest));
            const int pc = (((int) nearest % 12) + 12) % 12;
            const double value = weight * harmonicWeight * closeness * closeness;
            frame[(size_t) pc] += value;
            total += value;
        }

        if (freq < 260.0)
            frameBass[(size_t) ((((int) std::round (midi - tuning) % 12) + 12) % 12)] += weight;
    }

    if (total <= 1.0e-9)
        return;

    const double seconds = hop / rate;
    const double decay = std::exp (-seconds / 40.0);

    for (int i = 0; i < 12; ++i)
    {
        chroma[(size_t) i] = chroma[(size_t) i] * decay + frame[(size_t) i] / total;
        bass[(size_t) i] = bass[(size_t) i] * decay + frameBass[(size_t) i];
    }

    tonalSeconds += seconds;
    decide();
}

void KeyDetector::decide()
{
    if (tonalSeconds < 1.5)
        return;

    const double bassMax = *std::max_element (bass.begin(), bass.end());
    std::array<double, 24> scores {};

    for (int key = 0; key < 24; ++key)
    {
        const int root = key % 12;
        scores[(size_t) key] = correlation (chroma, key < 12 ? majorProfile : minorProfile, root);

        if (bassMax > 1.0e-9)   // desempata relativas mayor / menor
            scores[(size_t) key] += 0.14 * bass[(size_t) root] / bassMax;
    }

    const int best = (int) std::distance (scores.begin(), std::max_element (scores.begin(), scores.end()));

    if (scores[(size_t) best] < 0.5)
        return;

    const double seconds = hop / rate;

    if (currentKey < 0)
    {
        currentKey = best;
    }
    else if (best != currentKey && scores[(size_t) best] > scores[(size_t) currentKey] + 0.04)
    {
        if (best != challenger)
        {
            challenger = best;
            challengerSeconds = 0.0;
        }

        challengerSeconds += seconds;

        if (challengerSeconds >= 2.5)
        {
            currentKey = best;
            challengerSeconds = 0.0;
        }
    }
    else
    {
        challengerSeconds = juce::jmax (0.0, challengerSeconds - seconds);
    }

    confidence = (float) juce::jlimit (0.0, 1.0, scores[(size_t) currentKey]);
}
