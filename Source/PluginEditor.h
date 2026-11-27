#pragma once

#include "PluginProcessor.h"
#include "KenshinLookAndFeel.h"
#include <array>

//==============================================================================
// Forma de onda sobre "papel washi", con marcadores, zoom y scroll
//   - Click en un slice: lo selecciona y lo escuchas (mientras mantienes)
//   - Doble click: agrega marcador
//   - Arrastrar marcador: lo mueve (con snap a zero-crossing)
//   - Click derecho / Ctrl+click sobre marcador: lo borra
//   - Rueda del mouse: zoom. Shift + rueda (o gesto horizontal): scroll
//   - Arrastrar un archivo de audio encima: lo carga
class WaveformView : public juce::Component,
                     public juce::FileDragAndDropTarget,
                     private juce::ScrollBar::Listener
{
public:
    explicit WaveformView (SlicerProcessor& p);
    ~WaveformView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override { return files.size() == 1; }
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    static constexpr int kBar = 12;   // alto de la barra de scroll

    void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;
    void ensureView();
    void clampView();
    void updateScrollBar();
    void buildPaper();
    void rebuildPeaksIfNeeded();
    int   drawHeight() const { return getHeight() - kBar; }
    int   xToSample (float x) const;
    float sampleToX (int s) const;
    int   hitMarker (float x) const;

    SlicerProcessor& proc;
    juce::ScrollBar scrollBar { false };
    juce::Image paper;

    int viewStart = 0, viewLen = 0, viewVersion = -1;

    std::vector<std::pair<float, float>> peaks;
    int peaksVersion = -1, peaksWidth = -1, peaksStart = -1, peaksLen = -1;

    int dragIndex = -1;
    int auditionNote = -1;
};

//==============================================================================
class SlicerEditor : public juce::AudioProcessorEditor,
                     private juce::Timer
{
public:
    explicit SlicerEditor (SlicerProcessor&);
    ~SlicerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshSliceControls();
    void buildPanelTexture();
    void setSrcBpm (double bpm);
    std::array<float, 6> computeNen (int numSlices);

    KenshinLookAndFeel laf;   // primero: se destruye al final
    SlicerProcessor& proc;
    WaveformView wave;

    // fila 1
    juce::TextButton loadBtn { "CARGAR" }, grid8 { "GRID 8" }, grid16 { "GRID 16" },
                     autoBtn { "AUTO-CHOP" }, clearBtn { "LIMPIAR" },
                     expWavBtn { "EXPORT WAV" }, expMidiBtn { "EXPORT MIDI" };
    juce::Label sensLabel { {}, "UMBRAL" };
    juce::Slider sens;

    // fila 2: tempo
    juce::Label bpmLabel { {}, "BPM" }, tempoLabel { {}, "TEMPO" };
    juce::Slider bpmSlider, tempoSlider;
    juce::TextButton detectBtn { "DETECTAR" }, halfBtn { "/2" }, dblBtn { "x2" };
    juce::ToggleButton warpToggle { "WARP" }, syncToggle { "DAW SYNC" };

    std::array<juce::TextButton, 16> pads;
    std::array<bool, 16> padDown {};

    // panel global
    juce::Slider gain, attack, release, pitch;
    juce::Label gainL, attackL, releaseL, pitchL;
    juce::ToggleButton oneShot { "ONE-SHOT" };

    // panel del slice seleccionado
    juce::Slider sPitch, sGain, sAttack, sRelease;
    juce::Label sPitchL, sGainL, sAttackL, sReleaseL;
    juce::ToggleButton reverse { "REVERSE" };
    bool refreshing = false;
    int shownSel = -1, shownMv = -1, shownSv = -1;

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SA> gainA, attackA, releaseA, pitchA, bpmA, tempoA;
    std::unique_ptr<BA> oneShotA, warpA, syncA;

    juce::Rectangle<int> panel, globalBox, sliceBox, nenBox;
    juce::Image panelTex;
    std::array<float, 6> nenShown {};
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SlicerEditor)
};
