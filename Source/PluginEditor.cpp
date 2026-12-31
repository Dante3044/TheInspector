#include "PluginEditor.h"
#include <BinaryData.h>

#include <array>

namespace
{
juce::Image load (const char* data, int size) { return juce::ImageCache::getFromMemory (data, size); }
#define INSPECTOR_IMAGE(name) load (BinaryData::name##_png, BinaryData::name##_pngSize)

// Coordenadas = referencia (1152 x 864) menos el origen del recorte (144, 36)
const juce::Point<int> screenOrigin { 306 - 144, 288 - 36 };
const juce::Rectangle<int> keyButton { 428 - 144, 710 - 36, 120, 68 };
const juce::Rectangle<int> bpmButton { 605 - 144, 710 - 36, 120, 68 };
const juce::Point<int> keyLed { 382 - 144, 743 - 36 }, bpmLed { 769 - 144, 743 - 36 };
constexpr float centreX = 578.0f - 144.0f;

const juce::Colour phosphor (0xff86f7a0), ghost (0x1456c878);

//==============================================================================
// Tipografia de 14 segmentos
enum : int { A = 1, B = 2, C = 4, D = 8, E = 16, F = 32, G1 = 64, G2 = 128,
             H = 256, I = 512, J = 1024, K = 2048, L = 4096, M = 8192 };

int segmentsFor (juce::juce_wchar c)
{
    switch (c)
    {
        case '0': return A|B|C|D|E|F|J|K;       case '1': return B|C|J;
        case '2': return A|B|G1|G2|E|D;         case '3': return A|B|C|D|G2;
        case '4': return F|G1|G2|B|C;           case '5': return A|F|G1|G2|C|D;
        case '6': return A|F|E|D|C|G1|G2;       case '7': return A|B|C;
        case '8': return A|B|C|D|E|F|G1|G2;     case '9': return A|B|C|D|F|G1|G2;
        case 'A': return E|F|A|B|C|G1|G2;       case 'B': return A|B|C|D|I|L|G2;
        case 'C': return A|F|E|D;               case 'D': return A|B|C|D|I|L;
        case 'E': return A|F|E|D|G1|G2;         case 'F': return A|F|E|G1;
        case 'G': return A|F|E|D|C|G2;          case 'H': return F|E|B|C|G1|G2;
        case 'I': return A|D|I|L;               case 'J': return B|C|D|E;
        case 'K': return F|E|G1|J|M;            case 'L': return F|E|D;
        case 'M': return F|E|B|C|H|J;           case 'N': return F|E|B|C|H|M;
        case 'O': return A|B|C|D|E|F;           case 'P': return A|B|F|E|G1|G2;
        case 'Q': return A|B|C|D|E|F|M;         case 'R': return A|B|F|E|G1|G2|M;
        case 'S': return A|F|G1|G2|C|D;         case 'T': return A|I|L;
        case 'U': return F|E|D|C|B;             case 'V': return F|E|K|J;
        case 'W': return F|E|B|C|K|M;           case 'X': return H|J|K|M;
        case 'Y': return H|J|L;                 case 'Z': return A|J|K|D;
        case '-': return G1|G2;                 case '/': return J|K;
        case '#': return G1|G2|I|L|B|C|D;       default:  return 0;
    }
}

// Ligera curvatura de tubo: las lineas se arquean alrededor del centro
juce::Point<float> curve (juce::Point<float> p)
{
    const float dx = (p.x - centreX) / 270.0f;
    const float dy = (p.y - 418.0f) / 165.0f;
    return { p.x, p.y + dy * dx * dx * 5.0f };
}

void addSegment (juce::Path& path, juce::Point<float> a, juce::Point<float> b, float thickness)
{
    const auto d = b - a;
    const float length = d.getDistanceFromOrigin();
    if (length < 0.1f)
        return;

    const auto u = d / length;
    const juce::Point<float> n (-u.y * thickness * 0.5f, u.x * thickness * 0.5f);
    const auto start = a + u * (thickness * 0.12f), end = b - u * (thickness * 0.12f);
    const auto s = start + u * (thickness * 0.5f), e = end - u * (thickness * 0.5f);

    path.startNewSubPath (curve (start));
    path.lineTo (curve (s + n));
    path.lineTo (curve (e + n));
    path.lineTo (curve (end));
    path.lineTo (curve (e - n));
    path.lineTo (curve (s - n));
    path.closeSubPath();
}

void addGlyph (juce::Path& path, int mask, float x, float y, float w, float h, float t)
{
    const float slant = h * 0.06f;
    const auto pt = [=] (float u, float v) { return juce::Point<float> (x + u * w + (1.0f - v) * slant, y + v * h); };
    const std::array<std::pair<juce::Point<float>, juce::Point<float>>, 14> lines {{
        { pt (0, 0), pt (1, 0) },        { pt (1, 0), pt (1, 0.5f) },     { pt (1, 0.5f), pt (1, 1) },
        { pt (0, 1), pt (1, 1) },        { pt (0, 0.5f), pt (0, 1) },     { pt (0, 0), pt (0, 0.5f) },
        { pt (0, 0.5f), pt (0.5f, 0.5f) }, { pt (0.5f, 0.5f), pt (1, 0.5f) }, { pt (0, 0), pt (0.5f, 0.5f) },
        { pt (0.5f, 0), pt (0.5f, 0.5f) }, { pt (1, 0), pt (0.5f, 0.5f) },    { pt (0.5f, 0.5f), pt (0, 1) },
        { pt (0.5f, 0.5f), pt (0.5f, 1) }, { pt (0.5f, 0.5f), pt (1, 1) } }};

    for (int i = 0; i < 14; ++i)
        if ((mask & (1 << i)) != 0)
            addSegment (path, lines[(size_t) i].first, lines[(size_t) i].second, t);
}

void glow (juce::Graphics& g, const juce::Path& path, float alpha)
{
    for (const auto& [stroke, a] : { std::pair { 11.0f, 0.04f }, std::pair { 6.0f, 0.09f }, std::pair { 2.5f, 0.20f } })
    {
        g.setColour (phosphor.withAlpha (a * alpha));
        g.strokePath (path, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    g.setColour (phosphor.withAlpha (alpha));
    g.fillPath (path);
}

/** Texto centrado. El punto decimal va adosado al caracter anterior. */
void drawText (juce::Graphics& g, const juce::String& text, float y, float h, float maxWidth,
               float thickness, bool showGhost)
{
    float units = 0.0f;
    for (int i = 0; i < text.length(); ++i)
        units += text[i] == '.' ? 0.3f : (text[i] == ' ' ? 0.7f : 1.0f);

    const float cell = juce::jmin (h * 0.68f, maxWidth / juce::jmax (1.0f, units));
    const float w = cell * (showGhost ? 0.74f : 0.66f);
    float x = centreX - units * cell * 0.5f + (cell - w) * 0.5f - h * 0.03f;

    juce::Path lit, unlit;
    for (int i = 0; i < text.length(); ++i)
    {
        const auto c = text[i];

        if (c == '.')
        {
            lit.addEllipse (juce::Rectangle<float> (thickness * 1.2f, thickness * 1.2f)
                                .withCentre (curve ({ x + cell * 0.04f, y + h })));
            x += cell * 0.3f;
            continue;
        }

        if (c != ' ')
        {
            if (showGhost)
                addGlyph (unlit, segmentsFor ('8'), x, y, w, h, thickness);

            addGlyph (lit, segmentsFor (c), x, y, w, h, thickness);
        }

        x += c == ' ' ? cell * 0.7f : cell;
    }

    g.setColour (ghost);
    g.fillPath (unlit);
    glow (g, lit, 1.0f);
}
}

//==============================================================================
InspectorView::InspectorView (InspectorProcessor& p)
    : processor (p),
      chassis (INSPECTOR_IMAGE (chassis)),
      screenClean (INSPECTOR_IMAGE (screen_clean)),
      keyDown (INSPECTOR_IMAGE (key_down)),
      bpmDown (INSPECTOR_IMAGE (bpm_down)),
      led (INSPECTOR_IMAGE (led_green))
{
    // Lineas de barrido y vineta, precalculadas
    scanlines = juce::Image (juce::Image::ARGB, screenClean.getWidth(), screenClean.getHeight(), true);
    {
        juce::Graphics g (scanlines);
        // recorte ovalado y difuminado: sin bordes visibles dentro del cristal
        const auto area = scanlines.getBounds().reduced (30).toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.14f));

        for (float y = area.getY(); y < area.getBottom(); y += 4.0f)
        {
            const float t = (y - area.getCentreY()) / (area.getHeight() * 0.5f);
            const float inset = 14.0f + 50.0f * t * t * t * t;
            const auto line = juce::Rectangle<float> (area.getX() + inset, y, area.getWidth() - 2.0f * inset, 1.5f);
            juce::ColourGradient fade (juce::Colours::transparentBlack, line.getX(), y,
                                       juce::Colours::transparentBlack, line.getRight(), y, false);
            fade.addColour (0.12, juce::Colours::black.withAlpha (0.14f));
            fade.addColour (0.88, juce::Colours::black.withAlpha (0.14f));
            g.setGradientFill (fade);
            g.fillRect (line);
        }
    }

    setSize (width, height);
    refresh();
    startTimerHz (30);
}

void InspectorView::refresh()
{
    const auto newEngine = processor.getEngine();
    const bool signal = processor.hasSignal();
    juce::String newReading, newCaption, newStatus;

    if (newEngine == Engine::key)
    {
        const int key = processor.getKey();
        newReading = key >= 0 ? KeyDetector::keyName (key) : juce::String ("---");
        newCaption = "MUSICAL KEY";
        newStatus = key >= 0 ? (signal ? "ANALYZING" : "HOLD") : (signal ? "LISTENING" : "WAITING");
    }
    else if (newEngine == Engine::bpm)
    {
        const float bpm = processor.getBpm();

        if (bpm > 0.0f)
        {
            const float whole = std::round (bpm);
            newReading = juce::String (std::abs (bpm - whole) < 0.2f ? whole : bpm, 1);
        }
        else
        {
            newReading = "---";
        }

        newCaption = "BPM";
        newStatus = bpm > 0.0f ? (signal ? "ANALYZING" : "HOLD") : (signal ? "LISTENING" : "WAITING");
    }

    if (newEngine != engine || newReading != reading || newStatus != status)
    {
        engine = newEngine;
        reading = newReading;
        caption = newCaption;
        status = newStatus;
        dimStatus = ! signal;
        repaint();
    }
}

void InspectorView::paint (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImageAt (chassis, 0, 0);

    if (engine == Engine::standby)
        return;                         // el arte original ya muestra STANDBY / SELECT FUNCTION

    paintScreen (g);

    const bool isKey = engine == Engine::key;
    const auto button = isKey ? keyButton : bpmButton;
    g.drawImageAt (isKey ? keyDown : bpmDown, button.getX(), button.getY());

    const auto lamp = isKey ? keyLed : bpmLed;
    g.drawImageAt (led, lamp.x - 24, lamp.y - 24);
}

void InspectorView::paintScreen (juce::Graphics& g)
{
    g.drawImageAt (screenClean, screenOrigin.x, screenOrigin.y);

    // indicador de estado, arriba a la derecha
    const float alpha = dimStatus ? 0.6f : 1.0f;
    g.setColour (phosphor.withAlpha (alpha));
    g.setFont (juce::Font (juce::FontOptions (19.0f)));
    g.drawText (status, juce::Rectangle<int> (480, 268, 180, 24), juce::Justification::centredRight);

    const int textWidth = juce::roundToInt (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), status));
    juce::Path mark;
    mark.addRoundedRectangle (juce::Rectangle<float> ((float) (660 - textWidth - 22), 277.0f, 13.0f, 6.0f), 3.0f);
    glow (g, mark, alpha);

    drawText (g, reading, 336.0f, 100.0f, 430.0f, 10.0f, true);
    drawText (g, caption, 476.0f, 44.0f, 380.0f, 4.4f, false);

    g.drawImageAt (scanlines, screenOrigin.x, screenOrigin.y);
}

Engine InspectorView::buttonAt (juce::Point<int> p)
{
    if (keyButton.contains (p)) return Engine::key;
    if (bpmButton.contains (p)) return Engine::bpm;
    return Engine::standby;
}

void InspectorView::mouseDown (const juce::MouseEvent& e)
{
    const auto target = buttonAt (e.getPosition());

    if (target != Engine::standby && e.mods.isLeftButtonDown())
    {
        processor.toggle (target);
        refresh();
    }
}

void InspectorView::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (buttonAt (e.getPosition()) != Engine::standby ? juce::MouseCursor::PointingHandCursor
                                                                   : juce::MouseCursor::NormalCursor);
}

//==============================================================================
InspectorEditor::InspectorEditor (InspectorProcessor& p)
    : AudioProcessorEditor (&p), view (p)
{
    addAndMakeVisible (view);
    setResizable (true, false);
    setResizeLimits (InspectorView::width * 2 / 5, InspectorView::height * 2 / 5,
                     InspectorView::width, InspectorView::height);
    getConstrainer()->setFixedAspectRatio ((double) InspectorView::width / InspectorView::height);
    setSize (475, 438);   // 55 %: compacto en FL Studio
}

void InspectorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff101010));   // lo que asoma alrededor del chasis
}

void InspectorEditor::resized()
{
    const float scale = juce::jmin ((float) getWidth() / InspectorView::width,
                                    (float) getHeight() / InspectorView::height);
    view.setTransform (juce::AffineTransform::scale (scale));
}
