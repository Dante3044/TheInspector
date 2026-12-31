#pragma once

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <vector>

/*  Detector de tonalidad. No es seguro para el hilo de audio: se usa desde el hilo de analisis.
    Perfil de clases de altura a partir de picos espectrales con peso armonico,
    supresion de transitorios por mediana temporal, estimacion de afinacion,
    acumulacion larga y comparacion con perfiles mayor/menor.                      */
class KeyDetector
{
public:
    void prepare (double sampleRate);
    void reset();                   // sesion nueva
    void newSection();              // tras una pausa o salto: el pasado pesa menos
    void process (const float* mono, int numSamples);

    int getKey() const noexcept             { return currentKey; }      // -1 = sin lectura; 0..11 mayor, 12..23 menor
    float getConfidence() const noexcept    { return confidence; }

    static juce::String keyName (int key);

private:
    static constexpr int fftOrder = 13, fftSize = 1 << fftOrder, hop = fftSize / 4, medianFrames = 5;

    void analyseFrame();
    void decide();

    double rate = 12000.0;
    int factor = 4, phase = 0;
    std::array<juce::dsp::IIR::Filter<float>, 4> antialias;

    juce::dsp::FFT fft { fftOrder };
    std::vector<float> ring, window, work;
    std::array<std::vector<float>, medianFrames> history;
    std::vector<float> steady;
    int ringPos = 0, filled = 0, sinceHop = 0, historyPos = 0, historyCount = 0;

    std::array<double, 12> chroma {}, bass {};
    double tuningSin = 0.0, tuningCos = 0.0, tonalSeconds = 0.0, challengerSeconds = 0.0;
    int currentKey = -1, challenger = -1;
    float confidence = 0.0f;
};
