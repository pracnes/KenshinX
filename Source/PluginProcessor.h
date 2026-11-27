#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <vector>

// Ajustes propios de cada slice
struct SliceParams
{
    float pitch   = 0.0f;   // semitonos (se suman al pitch global)
    float gain    = 0.0f;   // dB (se suman al gain global)
    float attack  = -1.0f;  // ms; menor que 0 = usar el global
    float release = -1.0f;  // ms; menor que 0 = usar el global
    bool  reverse = false;
};

class SlicerProcessor : public juce::AudioProcessor
{
public:
    static constexpr int kMaxSlices = 64;
    static constexpr int kFirstNote = 36;   // C1 = slice 1
    static constexpr int kNumVoices = 16;
    static constexpr int kGrain     = 2048; // tamano de grano del time-stretch
    static constexpr int kHop       = kGrain / 2;

    SlicerProcessor();
    ~SlicerProcessor() override = default;

    // ---- AudioProcessor ----
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Kenshin X"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- Sample + slices (llamar desde el hilo de mensajes / UI) ----
    bool loadFile (const juce::File& file);
    const juce::AudioBuffer<float>& getSampleBuffer() const { return sampleBuffer; }
    int getNumSamples() const { return numSamples.load(); }
    juce::String getSampleName() const;

    std::vector<int> getMarkers() const;        // posiciones de inicio de cada slice (en samples)
    int  sliceAt (int samplePos) const;         // slice que contiene esa posicion
    void addMarker (int samplePos);
    int  moveMarker (int index, int samplePos); // devuelve la posicion final
    void removeMarker (int index);
    void clearMarkers();
    void chopGrid (int divisions);
    void chopTransients (float threshold);      // mayor umbral = menos cortes

    SliceParams getSliceParams (int index) const;
    void setSliceParams (int index, const SliceParams& p);

    // ---- BPM y exportacion ----
    double detectBpm();                                          // 0 si no pudo detectar
    bool exportSlicesWav (const juce::File& folder, int& numWritten);
    bool exportMidi (const juce::File& file);

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;      // la UI manda notas por aqui
    std::atomic<int> sampleVersion { 0 };       // sube cada vez que se carga un audio
    std::atomic<int> markerVersion { 0 };       // sube cada vez que cambian los slices
    std::atomic<int> lastSlice { -1 };          // ultimo slice disparado (para la UI)
    std::atomic<int> selectedSlice { 0 };       // slice que se edita en el panel

private:
    struct Grain
    {
        double pos = 0.0;
        int n = 0;
        bool on = false;
    };

    struct Voice
    {
        bool active = false;
        bool ending = false;
        bool warp = false;
        int note = 0;
        int dir = 1;                 // 1 normal, -1 reverse
        double pos = 0.0;            // lectura directa (modo sampler)
        double start = 0.0, end = 0.0;
        double ratio = 1.0;          // velocidad de lectura (pitch)
        double rate = 1.0;           // avance del ancla (tempo) en modo warp
        double anchor = 0.0;
        float vel = 1.0f;
        float gain = 1.0f;
        int hop = 0;
        int nextGrain = 0;
        Grain grains[2];
        juce::ADSR adsr;
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    int  snapToZero (int pos, int range) const;
    void normaliseMarkers (std::vector<int>& m) const;
    void resetSliceParams();
    std::vector<float> onsetEnvelope (int hop, int win) const;
    void startVoice (int note, float velocity);
    void renderVoices (juce::AudioBuffer<float>& out, int start, int num, float gain);

    juce::AudioFormatManager formatManager;
    juce::AudioBuffer<float> sampleBuffer;
    std::atomic<int> numSamples { 0 };
    double fileSampleRate = 44100.0;
    juce::String samplePath;
    std::vector<int> markers { 0 };
    std::vector<SliceParams> sliceParams { SliceParams {} };
    mutable juce::CriticalSection lock;

    std::array<Voice, kNumVoices> voices;
    std::vector<float> hann;
    int stealIndex = 0;
    double hostSampleRate = 44100.0;
    double hostBpm = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SlicerProcessor)
};
