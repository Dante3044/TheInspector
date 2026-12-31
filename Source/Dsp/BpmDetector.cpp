#include "BpmDetector.h"

#include <algorithm>
#include <cmath>

void BpmDetector::prepare (double sampleRate)
{
    factor = juce::jmax (1, juce::roundToInt (sampleRate / 11025.0));
    rate = sampleRate / factor;
    envRate = rate / hop;

    envelope.assign ((size_t) (envRate * 12.0), 0.0f);
    centred.assign (envelope.size(), 0.0f);
    acf.assign ((size_t) (envRate * 8.0), 0.0f);   // hasta 8 s de retardo para afinar

    for (int i = 0; i < fftSize; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) fftSize);

    reset();
}

void BpmDetector::newSection()
{
    ring.fill (0.0f);
    previous.fill (0.0f);
    std::fill (envelope.begin(), envelope.end(), 0.0f);
    phase = ringPos = sinceHop = sinceEstimate = envPos = envCount = 0;
    accumulator = 0.0f;
    recentPos = recentCount = disagreements = 0;
}

void BpmDetector::reset()
{
    newSection();
    held = confidence = 0.0f;
}

void BpmDetector::process (const float* mono, int numSamples)
{
    for (int n = 0; n < numSamples; ++n)
    {
        accumulator += mono[n];   // promedio por bloques: antialias suficiente para detectar ataques

        if (++phase < factor)
            continue;

        ring[(size_t) ringPos] = accumulator / (float) factor;
        accumulator = 0.0f;
        phase = 0;
        ringPos = (ringPos + 1) % fftSize;

        if (++sinceHop >= hop)
        {
            sinceHop = 0;
            analyseFrame();
        }
    }
}

void BpmDetector::analyseFrame()
{
    for (int i = 0; i < fftSize; ++i)
        work[(size_t) i] = ring[(size_t) ((ringPos + i) % fftSize)] * window[(size_t) i];

    std::fill (work.begin() + fftSize, work.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform (work.data(), true);

    const double binHz = rate / fftSize;
    std::array<float, 3> flux {};
    std::array<int, 3> count {};

    for (int b = 1; b < fftSize / 2; ++b)
    {
        const double f = b * binHz;
        const size_t band = f < 150.0 ? 0 : (f < 2000.0 ? 1 : 2);
        const float level = std::log1p (20.0f * work[(size_t) b]);
        flux[band] += juce::jmax (0.0f, level - previous[(size_t) b]);
        previous[(size_t) b] = level;
        ++count[band];
    }

    const float onset = 1.0f * flux[0] / (float) juce::jmax (1, count[0])
                      + 0.8f * flux[1] / (float) juce::jmax (1, count[1])
                      + 0.15f * flux[2] / (float) juce::jmax (1, count[2]);

    envelope[(size_t) envPos] = onset;
    envPos = (envPos + 1) % (int) envelope.size();
    envCount = juce::jmin (envCount + 1, (int) envelope.size());

    if (++sinceEstimate >= (int) (envRate * 0.5) && envCount >= (int) (envRate * 4.0))
    {
        sinceEstimate = 0;
        estimate();
    }
}

void BpmDetector::estimate()
{
    const int size = (int) envelope.size();
    const int start = (envPos - envCount + size) % size;
    const int half = (int) (envRate * 0.25);

    // quitar la media local y quedarse con los picos
    double sum = 0.0;
    int lo = 0, hi = 0;
    for (int i = 0; i < envCount; ++i)
    {
        while (hi < juce::jmin (envCount, i + half))
            sum += envelope[(size_t) ((start + hi++) % size)];
        while (lo < i - half)
            sum -= envelope[(size_t) ((start + lo++) % size)];

        centred[(size_t) i] = juce::jmax (0.0f, envelope[(size_t) ((start + i) % size)] - (float) (sum / (hi - lo)));
    }

    const int maxLag = juce::jmin ((int) acf.size() - 1, envCount * 2 / 3);
    for (int lag = 0; lag <= maxLag; ++lag)
    {
        double s = 0.0;
        for (int i = lag; i < envCount; ++i)
            s += (double) centred[(size_t) i] * centred[(size_t) (i - lag)];

        acf[(size_t) lag] = (float) (s / (envCount - lag));
    }

    if (acf[0] <= 1.0e-7f)
        return;

    // valor maximo en una pequena vecindad, para tolerar el redondeo de cada armonico
    const auto at = [this, maxLag] (float lag)
    {
        const int i = (int) lag;
        if (i >= maxLag)
            return 0.0f;

        const float f = lag - (float) i;
        return acf[(size_t) i] * (1.0f - f) + acf[(size_t) i + 1] * f;
    };

    float bestBpm = 0.0f, bestScore = 0.0f, bestRaw = 0.0f;
    for (float bpm = minBpm; bpm <= maxBpm; bpm += 0.05f)
    {
        const float lag = (float) envRate * 60.0f / bpm;
        float raw = 0.0f, weights = 0.0f;

        for (int k = 1; k <= 4; ++k)
        {
            if (lag * (float) k >= (float) maxLag)
                break;

            const float w = 1.0f / (float) k;
            raw += w * at (lag * (float) k);
            weights += w;
        }

        if (weights <= 0.0f)
            continue;

        raw /= weights;
        const float octaves = std::log2 (bpm / 125.0f);
        const float score = raw * std::exp (-0.5f * octaves * octaves / (0.7f * 0.7f));

        if (score > bestScore)
        {
            bestScore = score;
            bestRaw = raw;
            bestBpm = bpm;
        }
    }

    const float strength = bestRaw / acf[0];
    if (bestBpm <= 0.0f || strength < 0.08f)
        return;

    // Afinado: el pico del multiplo mas lejano del periodo divide el error de redondeo
    const float coarse = (float) envRate * 60.0f / bestBpm;
    float lag = coarse;

    for (int k = 2; k <= 16; k *= 2)
    {
        const int centre = juce::roundToInt (lag * (float) k);
        if (centre + 4 >= maxLag)
            break;

        int peak = centre - 3;
        for (int i = centre - 2; i <= centre + 3; ++i)
            if (acf[(size_t) i] > acf[(size_t) peak])
                peak = i;

        const float a = acf[(size_t) peak - 1], b = acf[(size_t) peak], c = acf[(size_t) peak + 1];
        const float curve = a - 2.0f * b + c;
        const float shift = curve < 0.0f ? juce::jlimit (-0.5f, 0.5f, 0.5f * (a - c) / curve) : 0.0f;
        lag = ((float) peak + shift) / (float) k;
    }

    if (std::abs (lag - coarse) < coarse * 0.02f)
        bestBpm = (float) envRate * 60.0f / lag;

    recent[(size_t) recentPos] = bestBpm;
    recentPos = (recentPos + 1) % (int) recent.size();
    recentCount = juce::jmin (recentCount + 1, (int) recent.size());

    if (recentCount < 3)
        return;

    auto sorted = recent;
    std::sort (sorted.begin(), sorted.begin() + recentCount);
    const float median = sorted[(size_t) (recentCount / 2)];

    float cluster = 0.0f;
    int members = 0;
    for (int i = 0; i < recentCount; ++i)
        if (std::abs (sorted[(size_t) i] - median) <= median * 0.015f)
        {
            cluster += sorted[(size_t) i];
            ++members;
        }

    if (members < 3 || members * 2 < recentCount)
        return;

    cluster /= (float) members;
    confidence = juce::jlimit (0.0f, 1.0f, strength * 2.0f);

    if (held <= 0.0f)
    {
        held = cluster;
    }
    else if (std::abs (cluster - held) < 1.5f)
    {
        held += 0.25f * (cluster - held);
        disagreements = 0;
    }
    else
    {
        // un salto a doble o mitad necesita mucha mas insistencia
        const float ratio = cluster / held;
        const bool octave = std::abs (ratio - 2.0f) < 0.05f || std::abs (ratio - 0.5f) < 0.02f;

        if (++disagreements >= (octave ? 12 : 4))
        {
            held = cluster;
            disagreements = 0;
        }
    }
}
