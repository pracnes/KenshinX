#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

//==============================================================================
// WaveformView
WaveformView::WaveformView (SlicerProcessor& p) : proc (p)
{
    addAndMakeVisible (scrollBar);
    scrollBar.setAutoHide (true);
    scrollBar.addListener (this);
}

WaveformView::~WaveformView()
{
    scrollBar.removeListener (this);
}

void WaveformView::resized()
{
    scrollBar.setBounds (0, getHeight() - kBar, getWidth(), kBar);
    peaksVersion = -1;
    buildPaper();
}

// Papel washi: degradado calido + fibras al azar (se dibuja una sola vez por tamano)
void WaveformView::buildPaper()
{
    const int w = getWidth(), h = drawHeight();
    if (w <= 0 || h <= 0) { paper = {}; return; }

    paper = juce::Image (juce::Image::RGB, w, h, false);
    juce::Graphics g (paper);

    g.setGradientFill (juce::ColourGradient (Kx::paper.brighter (0.05f), (float) w * 0.5f, (float) h * 0.5f,
                                             Kx::paperDark, 0.0f, 0.0f, true));
    g.fillAll();

    juce::Random rnd (42);
    for (int i = 0; i < 500; ++i)
    {
        const float x = rnd.nextFloat() * (float) w;
        const float y = rnd.nextFloat() * (float) h;
        const float len = 4.0f + rnd.nextFloat() * 14.0f;
        const float ang = rnd.nextFloat() * juce::MathConstants<float>::twoPi;
        g.setColour (juce::Colour (0xff6b5a3a).withAlpha (0.05f + rnd.nextFloat() * 0.06f));
        g.drawLine (x, y, x + std::cos (ang) * len, y + std::sin (ang) * len, 1.0f);
    }
}

void WaveformView::ensureView()
{
    const int len = proc.getNumSamples();
    const int ver = proc.sampleVersion.load();
    if (ver != viewVersion || viewLen <= 0)
    {
        viewVersion = ver;
        viewStart = 0;
        viewLen = juce::jmax (1, len);
        updateScrollBar();
    }
}

void WaveformView::clampView()
{
    const int len = juce::jmax (1, proc.getNumSamples());
    viewLen = juce::jlimit (juce::jmin (256, len), len, viewLen);
    viewStart = juce::jlimit (0, len - viewLen, viewStart);
}

void WaveformView::updateScrollBar()
{
    scrollBar.setRangeLimits (0.0, (double) proc.getNumSamples());
    scrollBar.setCurrentRange ((double) viewStart, (double) viewLen, juce::dontSendNotification);
}

void WaveformView::scrollBarMoved (juce::ScrollBar*, double newRangeStart)
{
    viewStart = (int) newRangeStart;
    clampView();
    repaint();
}

void WaveformView::rebuildPeaksIfNeeded()
{
    const int w = getWidth();
    const int ver = proc.sampleVersion.load();
    if (w <= 0 || (ver == peaksVersion && w == peaksWidth && viewStart == peaksStart && viewLen == peaksLen))
        return;

    peaksVersion = ver;
    peaksWidth = w;
    peaksStart = viewStart;
    peaksLen = viewLen;
    peaks.assign ((size_t) w, { 0.0f, 0.0f });

    const auto& buf = proc.getSampleBuffer();
    const juce::int64 len = buf.getNumSamples();
    if (len == 0) return;

    for (int x = 0; x < w; ++x)
    {
        const juce::int64 a = viewStart + (juce::int64) x * viewLen / w;
        const juce::int64 b = std::max (a + 1, viewStart + (juce::int64) (x + 1) * viewLen / w);
        const juce::int64 stride = std::max<juce::int64> (1, (b - a) / 64);

        float mn = 1.0f, mx = -1.0f;
        for (int ch = 0; ch < buf.getNumChannels(); ++ch)
        {
            const float* d = buf.getReadPointer (ch);
            for (juce::int64 i = a; i < b && i < len; i += stride)
            {
                mn = std::min (mn, d[i]);
                mx = std::max (mx, d[i]);
            }
        }
        if (mn > mx) { mn = 0.0f; mx = 0.0f; }
        peaks[(size_t) x] = { mn, mx };
    }
}

int WaveformView::xToSample (float x) const
{
    const int len = proc.getNumSamples();
    if (len <= 0 || getWidth() <= 0) return 0;
    const double s = (double) viewStart + (double) x / (double) getWidth() * (double) viewLen;
    return juce::jlimit (0, len - 1, (int) s);
}

float WaveformView::sampleToX (int s) const
{
    if (viewLen <= 0) return 0.0f;
    return (float) ((double) (s - viewStart) / (double) viewLen * (double) getWidth());
}

int WaveformView::hitMarker (float x) const
{
    const auto mk = proc.getMarkers();
    for (int i = 1; i < (int) mk.size(); ++i)   // el marcador 0 no se toca
        if (std::abs (sampleToX (mk[(size_t) i]) - x) <= 6.0f)
            return i;
    return -1;
}

void WaveformView::paint (juce::Graphics& g)
{
    ensureView();

    const float w = (float) getWidth(), h = (float) drawHeight(), mid = h * 0.5f;

    if (paper.isValid()) g.drawImageAt (paper, 0, 0);
    else                 g.fillAll (Kx::paper);

    const int len = proc.getNumSamples();
    if (len == 0)
    {
        g.setColour (Kx::ink.withAlpha (0.8f));
        g.setFont (Kx::serif (17.0f).withExtraKerningFactor (0.08f));
        g.drawText ("ARRASTRA UN AUDIO AQUI O PULSA CARGAR", 0, 0, getWidth(), drawHeight(), juce::Justification::centred);
    }
    else
    {
        rebuildPeaksIfNeeded();

        const auto mk = proc.getMarkers();
        const int last = proc.lastSlice.load();
        const int sel = proc.selectedSlice.load();

        // regiones de cada slice: el que suena brilla en jade (aura)
        for (int i = 0; i < (int) mk.size(); ++i)
        {
            const float x0 = sampleToX (mk[(size_t) i]);
            const float x1 = (i + 1 < (int) mk.size()) ? sampleToX (mk[(size_t) i + 1]) : sampleToX (len);
            if (x1 < 0.0f || x0 > w) continue;

            if (i == last)           g.setColour (Kx::jade.withAlpha (0.32f));
            else if (i % 2 == 0)     g.setColour (Kx::crimson.withAlpha (0.06f));
            else                     g.setColour (Kx::ink.withAlpha (0.05f));
            g.fillRect (x0, 0.0f, x1 - x0, h);

            if (i == sel)   // slice seleccionado: tajo carmesi arriba
            {
                g.setColour (Kx::crimson);
                g.fillRect (x0, 0.0f, x1 - x0, 4.0f);
            }
        }

        // linea central
        g.setColour (Kx::ink.withAlpha (0.3f));
        g.drawHorizontalLine ((int) mid, 0.0f, w);

        // forma de onda en tinta sumi
        for (int x = 0; x < (int) peaks.size(); ++x)
        {
            const float top = mid - peaks[(size_t) x].second * mid;
            const float bot = mid - peaks[(size_t) x].first * mid;
            g.setColour (Kx::ink.withAlpha (0.14f));
            g.drawVerticalLine (x - 1, top - 1.0f, bot + 1.0f);
            g.drawVerticalLine (x + 1, top - 1.0f, bot + 1.0f);
            g.setColour (Kx::ink);
            g.drawVerticalLine (x, top, bot);
        }

        // marcadores: cortes carmesi con rombo
        g.setFont (Kx::font (11.0f));
        for (int i = 0; i < (int) mk.size(); ++i)
        {
            const float x = sampleToX (mk[(size_t) i]);
            if (x < -12.0f || x > w + 12.0f) continue;

            g.setColour (Kx::crimson);
            g.fillRect (x - 1.0f, 0.0f, 2.0f, h);

            juce::Path diamond;
            diamond.startNewSubPath (x, 0.0f);
            diamond.lineTo (x + 6.0f, 7.0f);
            diamond.lineTo (x, 14.0f);
            diamond.lineTo (x - 6.0f, 7.0f);
            diamond.closeSubPath();
            g.fillPath (diamond);
            g.setColour (Kx::ink);
            g.strokePath (diamond, juce::PathStrokeType (1.0f));

            g.setColour (Kx::crimsonDark);
            g.drawText (juce::String (i + 1), (int) x + 8, 3, 30, 14, juce::Justification::left);
        }
    }

    // marco: tinta + filete dorado
    g.setColour (Kx::ink);
    g.drawRect (0, 0, getWidth(), drawHeight(), 3);
    g.setColour (Kx::gold.withAlpha (0.8f));
    g.drawRect (3, 3, getWidth() - 6, drawHeight() - 6, 1);
}

void WaveformView::mouseDown (const juce::MouseEvent& e)
{
    if (proc.getNumSamples() == 0 || e.position.y > (float) drawHeight()) return;
    ensureView();

    const int hit = hitMarker (e.position.x);

    if (e.mods.isPopupMenu() || e.mods.isCtrlDown())
    {
        if (hit > 0) proc.removeMarker (hit);
        repaint();
        return;
    }

    if (hit > 0)
    {
        dragIndex = hit;
        return;
    }

    // click en un slice: lo selecciona y lo dispara por el mismo camino que el MIDI
    const int idx = proc.sliceAt (xToSample (e.position.x));
    proc.selectedSlice = idx;
    auditionNote = SlicerProcessor::kFirstNote + idx;
    proc.keyboardState.noteOn (1, auditionNote, 0.9f);
}

void WaveformView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragIndex > 0)
    {
        proc.moveMarker (dragIndex, xToSample (e.position.x));
        repaint();
    }
}

void WaveformView::mouseUp (const juce::MouseEvent&)
{
    if (auditionNote >= 0)
    {
        proc.keyboardState.noteOff (1, auditionNote, 0.0f);
        auditionNote = -1;
    }
    dragIndex = -1;
}

void WaveformView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (proc.getNumSamples() == 0 || e.position.y > (float) drawHeight()) return;
    ensureView();

    if (hitMarker (e.position.x) < 0)
    {
        proc.addMarker (xToSample (e.position.x));
        repaint();
    }
}

void WaveformView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wd)
{
    if (proc.getNumSamples() <= 0) return;
    ensureView();

    const bool horizontal = e.mods.isShiftDown() || std::abs (wd.deltaX) > std::abs (wd.deltaY);

    if (horizontal)
    {
        const float d = std::abs (wd.deltaX) > std::abs (wd.deltaY) ? wd.deltaX : wd.deltaY;
        viewStart -= (int) (d * (float) viewLen * 0.6f);
    }
    else
    {
        // zoom manteniendo fijo el punto bajo el cursor
        const double frac = juce::jlimit (0.0, 1.0, (double) e.position.x / (double) juce::jmax (1, getWidth()));
        const double anchor = (double) viewStart + frac * (double) viewLen;
        const double factor = std::pow (0.7, (double) wd.deltaY * 6.0);   // rueda arriba = acercar
        viewLen = juce::roundToInt ((double) viewLen * factor);
        clampView();
        viewStart = (int) (anchor - frac * (double) viewLen);
    }

    clampView();
    updateScrollBar();
    repaint();
}

void WaveformView::filesDropped (const juce::StringArray& files, int, int)
{
    if (files.size() == 1) proc.loadFile (juce::File (files[0]));
    repaint();
}

//==============================================================================
// SlicerEditor
SlicerEditor::SlicerEditor (SlicerProcessor& p)
    : AudioProcessorEditor (&p), proc (p), wave (p)
{
    setLookAndFeel (&laf);
    setSize (900, 700);
    addAndMakeVisible (wave);

    for (auto* b : { &loadBtn, &grid8, &grid16, &autoBtn, &clearBtn, &expWavBtn, &expMidiBtn,
                     &detectBtn, &halfBtn, &dblBtn })
        addAndMakeVisible (*b);

    // ---- fila 1 ----
    loadBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Elige un audio", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile()) proc.loadFile (f);
                              });
    };
    grid8.onClick    = [this] { proc.chopGrid (8); };
    grid16.onClick   = [this] { proc.chopGrid (16); };
    autoBtn.onClick  = [this] { proc.chopTransients ((float) sens.getValue()); };
    clearBtn.onClick = [this] { proc.clearMarkers(); };

    expWavBtn.onClick = [this]
    {
        if (proc.getNumSamples() == 0) return;
        chooser = std::make_unique<juce::FileChooser> ("Carpeta para los slices",
                                                       juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto dir = fc.getResult();
                                  if (dir == juce::File()) return;

                                  int n = 0;
                                  const bool ok = proc.exportSlicesWav (dir, n);
                                  juce::AlertWindow::showMessageBoxAsync (
                                      ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                                      "Kenshin X",
                                      ok ? juce::String (n) + " slices exportados a:\n" + dir.getFullPathName()
                                         : juce::String ("No se pudo exportar."));
                              });
    };

    expMidiBtn.onClick = [this]
    {
        if (proc.getNumSamples() == 0) return;
        const auto def = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                             .getChildFile (proc.getSampleName() + "_slices.mid");
        chooser = std::make_unique<juce::FileChooser> ("Guardar MIDI de los slices", def, "*.mid");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f == juce::File()) return;

                                  const bool ok = proc.exportMidi (f.withFileExtension ("mid"));
                                  juce::AlertWindow::showMessageBoxAsync (
                                      ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                                      "Kenshin X",
                                      ok ? juce::String ("MIDI guardado. Cada slice queda en su posicion original, a ")
                                               + juce::String (proc.apvts.getRawParameterValue ("srcbpm")->load(), 2) + " BPM."
                                         : juce::String ("No se pudo guardar el MIDI."));
                              });
    };

    // umbral del auto-chop (mayor = menos cortes)
    sens.setSliderStyle (juce::Slider::LinearHorizontal);
    sens.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 44, 20);
    sens.setRange (0.3, 4.0, 0.05);
    sens.setValue (1.5);
    addAndMakeVisible (sens);
    addAndMakeVisible (sensLabel);

    // ---- fila 2: tempo ----
    for (auto* s : { &bpmSlider, &tempoSlider })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::TextBoxLeft, false, 60, 20);
        s->setNumDecimalPlacesToDisplay (2);
        addAndMakeVisible (*s);
    }
    addAndMakeVisible (bpmLabel);
    addAndMakeVisible (tempoLabel);
    addAndMakeVisible (warpToggle);
    addAndMakeVisible (syncToggle);

    detectBtn.onClick = [this]
    {
        const double bpm = proc.detectBpm();
        if (bpm > 0.0)
            setSrcBpm (bpm);
        else
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Kenshin X",
                                                    "No pude detectar el tempo. Ajusta el BPM a mano.");
    };
    halfBtn.onClick = [this] { setSrcBpm ((double) proc.apvts.getRawParameterValue ("srcbpm")->load() * 0.5); };
    dblBtn.onClick  = [this] { setSrcBpm ((double) proc.apvts.getRawParameterValue ("srcbpm")->load() * 2.0); };

    // ---- pads 1..16 -> notas C1..D#2 (placas tipo credencial) ----
    for (size_t i = 0; i < pads.size(); ++i)
    {
        auto& pad = pads[i];
        pad.setButtonText (juce::String ((int) i + 1));
        pad.getProperties().set ("plate", true);
        pad.setColour (juce::TextButton::buttonColourId, Kx::paper);
        pad.setColour (juce::TextButton::buttonOnColourId, Kx::jade);
        pad.setColour (juce::TextButton::textColourOffId, Kx::ink);
        pad.setColour (juce::TextButton::textColourOnId, Kx::ink);
        addAndMakeVisible (pad);

        pad.onStateChange = [this, i]
        {
            const bool down = pads[i].isDown();
            const int note = SlicerProcessor::kFirstNote + (int) i;
            if (down && ! padDown[i])
            {
                proc.selectedSlice = (int) i;
                proc.keyboardState.noteOn (1, note, 0.9f);
            }
            else if (! down && padDown[i])
            {
                proc.keyboardState.noteOff (1, note, 0.0f);
            }
            padDown[i] = down;
        };
    }

    // ---- knobs ----
    auto setupKnob = [this] (juce::Slider& s, juce::Label& l, const juce::String& text, const juce::String& suffix)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
        s.setTextValueSuffix (suffix);
        l.setText (text, juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (s);
        addAndMakeVisible (l);
        l.attachToComponent (&s, false);
    };
    setupKnob (gain,    gainL,    "GAIN",    " dB");
    setupKnob (attack,  attackL,  "ATTACK",  " ms");
    setupKnob (release, releaseL, "RELEASE", " ms");
    setupKnob (pitch,   pitchL,   "PITCH",   " st");
    addAndMakeVisible (oneShot);

    setupKnob (sPitch,   sPitchL,   "PITCH",   " st");
    setupKnob (sGain,    sGainL,    "GAIN",    " dB");
    setupKnob (sAttack,  sAttackL,  "ATTACK",  "");
    setupKnob (sRelease, sReleaseL, "RELEASE", "");
    addAndMakeVisible (reverse);

    sPitch.setRange (-24.0, 24.0, 0.01);
    sGain.setRange (-24.0, 12.0, 0.1);
    sAttack.setRange (-1.0, 500.0, 0.1);
    sRelease.setRange (-1.0, 1000.0, 0.1);
    sPitch.setDoubleClickReturnValue (true, 0.0);
    sGain.setDoubleClickReturnValue (true, 0.0);
    sAttack.setDoubleClickReturnValue (true, -1.0);
    sRelease.setDoubleClickReturnValue (true, -1.0);

    // valores negativos = "usar el global"
    auto negText = [] (double v) { return v < 0.0 ? juce::String ("GLOBAL") : juce::String (v, 1) + " ms"; };
    auto negParse = [] (const juce::String& t) { return t.containsIgnoreCase ("g") ? -1.0 : t.getDoubleValue(); };
    for (auto* s : { &sAttack, &sRelease })
    {
        s->textFromValueFunction = negText;
        s->valueFromTextFunction = negParse;
    }

    auto pushSlice = [this]
    {
        if (refreshing) return;
        SliceParams sp;
        sp.pitch = (float) sPitch.getValue();
        sp.gain = (float) sGain.getValue();
        sp.attack = (float) sAttack.getValue();
        sp.release = (float) sRelease.getValue();
        sp.reverse = reverse.getToggleState();
        proc.setSliceParams (proc.selectedSlice.load(), sp);
    };
    for (auto* s : { &sPitch, &sGain, &sAttack, &sRelease })
        s->onValueChange = pushSlice;
    reverse.onClick = pushSlice;

    gainA    = std::make_unique<SA> (proc.apvts, "gain", gain);
    attackA  = std::make_unique<SA> (proc.apvts, "attack", attack);
    releaseA = std::make_unique<SA> (proc.apvts, "release", release);
    pitchA   = std::make_unique<SA> (proc.apvts, "pitch", pitch);
    bpmA     = std::make_unique<SA> (proc.apvts, "srcbpm", bpmSlider);
    tempoA   = std::make_unique<SA> (proc.apvts, "tgtbpm", tempoSlider);
    oneShotA = std::make_unique<BA> (proc.apvts, "oneshot", oneShot);
    warpA    = std::make_unique<BA> (proc.apvts, "warp", warpToggle);
    syncA    = std::make_unique<BA> (proc.apvts, "hostsync", syncToggle);

    refreshSliceControls();
    startTimerHz (30);
}

SlicerEditor::~SlicerEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void SlicerEditor::setSrcBpm (double bpm)
{
    if (auto* p = proc.apvts.getParameter ("srcbpm"))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jlimit (40.0, 220.0, bpm)));
}

void SlicerEditor::refreshSliceControls()
{
    refreshing = true;
    const auto sp = proc.getSliceParams (proc.selectedSlice.load());
    sPitch.setValue (sp.pitch, juce::dontSendNotification);
    sGain.setValue (sp.gain, juce::dontSendNotification);
    sAttack.setValue (sp.attack, juce::dontSendNotification);
    sRelease.setValue (sp.release, juce::dontSendNotification);
    reverse.setToggleState (sp.reverse, juce::dontSendNotification);
    refreshing = false;
    repaint (panel);
}

// "Carta Nen": hexagono con 6 valores (gain, attack, release, pitch, BPM, cantidad de slices)
std::array<float, 6> SlicerEditor::computeNen (int numSlices)
{
    auto norm = [this] (const char* id)
    {
        if (auto* p = proc.apvts.getParameter (id)) return p->getValue();
        return 0.0f;
    };
    return { norm ("gain"), norm ("attack"), norm ("release"), norm ("pitch"), norm ("srcbpm"),
             (float) juce::jmin (numSlices, SlicerProcessor::kMaxSlices) / (float) SlicerProcessor::kMaxSlices };
}

// Patron de olas (seigaiha) sobre tinta, dibujado una sola vez
void SlicerEditor::buildPanelTexture()
{
    if (panel.isEmpty()) { panelTex = {}; return; }

    const int w = panel.getWidth(), h = panel.getHeight();
    panelTex = juce::Image (juce::Image::ARGB, w, h, true);
    juce::Graphics g (panelTex);
    g.fillAll (Kx::inkSoft);

    const float r = 20.0f;
    for (int j = 0; (float) j * r * 0.5f < (float) h + r; ++j)
    {
        for (int i = -1; (float) i * r * 2.0f < (float) w + r * 2.0f; ++i)
        {
            const float cx = (float) i * r * 2.0f + ((j % 2) != 0 ? r : 0.0f);
            const float cy = (float) j * r * 0.5f;

            g.setColour (Kx::inkSoft);   // tapa los anillos de la fila anterior
            g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);

            g.setColour (Kx::gold.withAlpha (0.14f));
            for (int k = 1; k <= 3; ++k)
            {
                const float rr = r * (float) k / 3.0f;
                g.drawEllipse (cx - rr, cy - rr, rr * 2.0f, rr * 2.0f, 1.0f);
            }
        }
    }

    // vineta para que los knobs resalten
    g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, (float) w * 0.5f, (float) h * 0.5f,
                                             Kx::ink.withAlpha (0.65f), 0.0f, 0.0f, true));
    g.fillAll();
}

void SlicerEditor::paint (juce::Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight();

    // fondo: tinta -> vino
    g.setGradientFill (juce::ColourGradient (Kx::ink, 0.0f, 0.0f, Kx::wine, 0.0f, h, false));
    g.fillAll();

    // tajo grande y tenue detras del header
    g.saveState();
    g.reduceClipRegion (juce::Rectangle<int> (0, 0, getWidth(), 66));
    g.setColour (Kx::crimson.withAlpha (0.10f));
    g.fillPath (Kx::slash ({ w * 0.30f, 70.0f }, { w * 0.66f, -8.0f }, 30.0f));
    g.restoreState();

    // titulo
    const auto titleFont = Kx::serif (36.0f).withExtraKerningFactor (0.08f);
    g.setFont (titleFont);
    g.setColour (Kx::crimsonDark);
    g.drawText ("KENSHIN", 18, 8, 400, 40, juce::Justification::left);
    g.setColour (Kx::paper);
    g.drawText ("KENSHIN", 16, 6, 400, 40, juce::Justification::left);

    juce::GlyphArrangement ga;
    ga.addLineOfText (titleFont, "KENSHIN", 0.0f, 0.0f);
    const float tw = ga.getBoundingBox (0, -1, true).getWidth();

    // emblema X: dos tajos cruzados
    const float ex = 16.0f + tw + 30.0f, ey = 28.0f;
    const juce::Point<float> a1 (ex - 17.0f, ey - 20.0f), a2 (ex + 17.0f, ey + 20.0f);
    const juce::Point<float> b1 (ex + 17.0f, ey - 20.0f), b2 (ex - 17.0f, ey + 20.0f);
    for (const auto& pr : { std::make_pair (a1, a2), std::make_pair (b1, b2) })
    {
        const auto s = Kx::slash (pr.first, pr.second, 9.0f);
        g.setColour (Kx::crimson);
        g.fillPath (s);
        g.setColour (Kx::ink);
        g.strokePath (s, juce::PathStrokeType (1.2f));
        g.setColour (Kx::gold.withAlpha (0.55f));
        g.drawLine (pr.first.x + 3.0f, pr.first.y + 3.5f, pr.second.x - 3.0f, pr.second.y - 3.5f, 1.0f);
    }

    g.setFont (Kx::font (12.0f).withExtraKerningFactor (0.3f));
    g.setColour (Kx::gold);
    g.drawText ("BY PURO SAMPLING", 18, 44, 320, 16, juce::Justification::left);

    // carta Nen (hexagono con los 6 valores)
    if (! nenBox.isEmpty())
    {
        const auto c = nenBox.getCentre().toFloat();
        const float R = 24.0f;
        auto vertex = [&] (int i, float rad)
        {
            const float ang = juce::MathConstants<float>::twoPi * (float) i / 6.0f - juce::MathConstants<float>::halfPi;
            return juce::Point<float> (c.x + rad * std::cos (ang), c.y + rad * std::sin (ang));
        };

        auto polygon = [&] (float rad)
        {
            juce::Path p;
            for (int i = 0; i < 6; ++i)
            {
                if (i == 0) p.startNewSubPath (vertex (i, rad));
                else        p.lineTo (vertex (i, rad));
            }
            p.closeSubPath();
            return p;
        };

        g.setColour (Kx::gold.withAlpha (0.25f));
        g.strokePath (polygon (R * 0.5f), juce::PathStrokeType (1.0f));
        for (int i = 0; i < 6; ++i)
            g.drawLine (c.x, c.y, vertex (i, R).x, vertex (i, R).y, 1.0f);

        juce::Path aura;
        for (int i = 0; i < 6; ++i)
        {
            const auto v = vertex (i, R * (0.15f + 0.85f * nenShown[(size_t) i]));
            if (i == 0) aura.startNewSubPath (v);
            else        aura.lineTo (v);
        }
        aura.closeSubPath();
        g.setColour (Kx::jade.withAlpha (0.30f));
        g.fillPath (aura);
        g.setColour (Kx::jade);
        g.strokePath (aura, juce::PathStrokeType (1.5f));

        g.setColour (Kx::gold);
        g.strokePath (polygon (R), juce::PathStrokeType (1.6f));
        for (int i = 0; i < 6; ++i)
        {
            const auto v = vertex (i, R);
            g.fillEllipse (v.x - 2.0f, v.y - 2.0f, 4.0f, 4.0f);
        }
    }

    // linea de horizonte dorada con rombo carmesi al centro
    g.setColour (Kx::gold);
    g.fillRect (14.0f, 62.0f, w - 28.0f, 2.0f);
    g.setColour (Kx::gold.withAlpha (0.4f));
    g.fillRect (14.0f, 66.0f, w - 28.0f, 1.0f);
    {
        juce::Path d;
        const float cx = w * 0.5f;
        d.startNewSubPath (cx, 57.0f);
        d.lineTo (cx + 8.0f, 63.0f);
        d.lineTo (cx, 69.0f);
        d.lineTo (cx - 8.0f, 63.0f);
        d.closeSubPath();
        g.setColour (Kx::crimson);
        g.fillPath (d);
        g.setColour (Kx::gold);
        g.strokePath (d, juce::PathStrokeType (1.2f));
    }

    // panel de knobs
    if (! panel.isEmpty())
    {
        if (panelTex.isValid()) g.drawImageAt (panelTex, panel.getX(), panel.getY());
        else                    g.fillRect (panel);

        g.setColour (Kx::goldDim);
        g.drawRect (panel, 1);

        // etiquetas de grupo: tiras de papel con barra carmesi
        auto tag = [&] (const juce::Rectangle<int>& box, const juce::String& text, float width)
        {
            juce::Rectangle<float> t ((float) box.getX() + 6.0f, (float) panel.getY() + 3.0f, width, 16.0f);
            g.setColour (Kx::paper);
            g.fillRect (t);
            auto label = t;
            g.setColour (Kx::crimson);
            g.fillRect (label.removeFromLeft (5.0f));
            g.setColour (Kx::ink);
            g.setFont (Kx::font (11.0f).withExtraKerningFactor (0.2f));
            g.drawText (text, label.toNearestInt(), juce::Justification::centred);
        };
        tag (globalBox, "GLOBAL", 76.0f);
        tag (sliceBox, "SLICE " + juce::String (proc.selectedSlice.load() + 1).paddedLeft ('0', 2), 92.0f);

        g.setColour (Kx::goldDim);
        g.drawVerticalLine (sliceBox.getX() - 2, (float) panel.getY() + 4.0f, (float) panel.getBottom() - 4.0f);
    }
}

void SlicerEditor::resized()
{
    nenBox = { getWidth() - 14 - 56, 4, 56, 56 };

    auto area = getLocalBounds().reduced (14);
    area.removeFromTop (58); // header

    // fila 1: archivo / chop / export / umbral
    auto row1 = area.removeFromTop (28);
    for (auto* b : { &loadBtn, &grid8, &grid16, &autoBtn, &clearBtn })
    {
        b->setBounds (row1.removeFromLeft (86));
        row1.removeFromLeft (6);
    }
    row1.removeFromLeft (6);
    for (auto* b : { &expWavBtn, &expMidiBtn })
    {
        b->setBounds (row1.removeFromLeft (104));
        row1.removeFromLeft (6);
    }
    row1.removeFromLeft (4);
    sensLabel.setBounds (row1.removeFromLeft (64));
    sens.setBounds (row1);

    area.removeFromTop (8);

    // fila 2: tempo / warp
    auto row2 = area.removeFromTop (28);
    bpmLabel.setBounds (row2.removeFromLeft (44));
    bpmSlider.setBounds (row2.removeFromLeft (190));
    row2.removeFromLeft (6);
    detectBtn.setBounds (row2.removeFromLeft (90));
    row2.removeFromLeft (6);
    halfBtn.setBounds (row2.removeFromLeft (36));
    row2.removeFromLeft (6);
    dblBtn.setBounds (row2.removeFromLeft (36));
    row2.removeFromLeft (14);
    warpToggle.setBounds (row2.removeFromLeft (92));
    syncToggle.setBounds (row2.removeFromLeft (122));
    tempoLabel.setBounds (row2.removeFromLeft (64));
    tempoSlider.setBounds (row2);

    area.removeFromTop (10);

    panel = area.removeFromBottom (160);
    area.removeFromBottom (10);
    auto padRow = area.removeFromBottom (52);
    area.removeFromBottom (10);
    wave.setBounds (area);

    const int pw = padRow.getWidth() / 16;
    for (auto& pad : pads)
        pad.setBounds (padRow.removeFromLeft (pw).reduced (2));

    // panel: dos grupos iguales (global | slice), cada uno con 4 knobs + 1 columna de toggle
    auto inner = panel.reduced (6, 0);
    inner.removeFromTop (18); // etiqueta del grupo
    globalBox = inner.removeFromLeft (inner.getWidth() / 2);
    sliceBox = inner;

    auto layoutGroup = [] (juce::Rectangle<int> g, juce::Slider* knobs[4], juce::ToggleButton& toggle)
    {
        g.removeFromTop (26);                 // espacio para las etiquetas de los knobs
        auto toggleCol = g.removeFromRight (112);
        const int kw = g.getWidth() / 4;
        for (int i = 0; i < 4; ++i)
            knobs[i]->setBounds (g.removeFromLeft (kw).reduced (4));
        toggle.setBounds (toggleCol.reduced (8, 38));
    };

    juce::Slider* globalKnobs[4] = { &gain, &attack, &release, &pitch };
    juce::Slider* sliceKnobs[4]  = { &sPitch, &sGain, &sAttack, &sRelease };
    layoutGroup (globalBox, globalKnobs, oneShot);
    layoutGroup (sliceBox, sliceKnobs, reverse);

    buildPanelTexture();
}

void SlicerEditor::timerCallback()
{
    const int n = (int) proc.getMarkers().size();
    int sel = proc.selectedSlice.load();
    if (sel >= n)
    {
        sel = juce::jmax (0, n - 1);
        proc.selectedSlice = sel;
    }

    const int mv = proc.markerVersion.load(), sv = proc.sampleVersion.load();
    if (sel != shownSel || mv != shownMv || sv != shownSv)
    {
        shownSel = sel;
        shownMv = mv;
        shownSv = sv;
        refreshSliceControls();
    }

    // placas: ambar = seleccionado, jade = sonando
    const int last = proc.lastSlice.load();
    for (size_t i = 0; i < pads.size(); ++i)
    {
        pads[i].setEnabled ((int) i < n);
        pads[i].setToggleState ((int) i == last, juce::dontSendNotification);
        pads[i].setColour (juce::TextButton::buttonColourId, (int) i == sel ? Kx::gold : Kx::paper);
    }

    // con DAW SYNC activo el tempo lo marca el DAW
    const bool sync = syncToggle.getToggleState();
    tempoSlider.setEnabled (! sync);
    tempoSlider.setAlpha (sync ? 0.4f : 1.0f);

    // carta Nen: solo se repinta si cambia algun valor
    const auto nen = computeNen (n);
    if (nen != nenShown)
    {
        nenShown = nen;
        repaint (nenBox);
    }

    wave.repaint();
}
