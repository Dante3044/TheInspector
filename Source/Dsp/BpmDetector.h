#pragma once

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <vector>

/*  Estimador de tempo (70-180 BPM). Se usa desde el hilo de analisis.
    Flujo espectral por bandas (bombo, caja/medios-graves; agudos con poco peso),
    autocorrelacion con peine de armonicos y suavizado por mediana.                 */
class BpmDetector
{
public:
    void prepare (double sampleRate);
    void reset();
    void newSection();
    void process (const float* mono, int numSamples);

    float getBpm() const noexcept           { return held; }        // 0 = sin lectura
    float getConfidence() const noexcept    { return confidence; }

private:
    static constexpr int fftOrder = 9, fftSize = 1 << fftOrder, hop = 64;
    static constexpr float minBpm = 70.0f, maxBpm = 180.0f;

    void analyseFrame();
    void estimate();

    double rate = 11025.0, envRate = 172.0;
    int factor = 4, phase = 0;
    float accumulator = 0.0f;

    juce::dsp::FFT fft { fftOrder };
    std::array<float, fftSize> ring {}, window {};
    std::array<float, fftSize * 2> work {};
    std::array<float, fftSize / 2> previous {};
    int ringPos = 0, sinceHop = 0, sinceEstimate = 0;

    std::vector<float> envelope, centred, acf;
    int envPos = 0, envCount = 0;

    std::array<float, 9> recent {};
    int recentPos = 0, recentCount = 0, disagreements = 0;
    float held = 0.0f, confidence = 0.0f;
};
