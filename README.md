# The Inspector (ASTRAX)

Analizador de tonalidad y tempo. **Solo Windows x64, VST3.** C++17 / JUCE 8.0.13.

## Compilar en GitHub
1. Crea un repositorio nuevo y sube el contenido de esta carpeta.
2. Comprueba que exista `.github/workflows/build-windows.yml`. Si no se subió, créalo en GitHub y pega su contenido.
3. En **Actions**, descarga `The-Inspector-Windows-x64`.
4. Copia `The Inspector.vst3` a `C:\Program Files\Common Files\VST3\` y reescanea en FL Studio.

## Uso
Ponlo en el mixer y reproduce. **KEY** o **BPM** activan su motor; solo uno a la vez.
Pulsar el activo vuelve a STANDBY. Cada vez que armas un motor empieza una lectura nueva.

| Indicador | Significado |
|---|---|
| WAITING | No llega audio |
| LISTENING | Hay audio, todavía sin lectura |
| ANALYZING | Leyendo y refinando |
| HOLD | Silencio o pausa: se conserva el último resultado |

## Consejos de lectura
- KEY: usa material armónico (bajo, acordes, melodía). Dale 15–30 s; no sirve con batería sola.
- BPM: usa batería o la mezcla. Rango 70–180: fuera de él verás el doble o la mitad.
- Son estimaciones. Las relativas mayor/menor son el caso más ambiguo.

## Estructura
    Source/PluginProcessor.*   audio -> FIFO sin bloqueos -> hilo de análisis -> atómicos
    Source/PluginEditor.*      chasis, pantalla CRT y botones
    Source/Dsp/                KeyDetector y BpmDetector
    Assets/                    PNG incrustados (generados con tools/make_assets.py)
    Tests/                     tonalidades y tempos conocidos, exclusividad, HOLD, estado

JUCE tiene licencia propia (AGPLv3 o comercial).
