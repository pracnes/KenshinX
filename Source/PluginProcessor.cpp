#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace
{
    // lectura con interpolacion lineal; fuera de rango = silencio
    inline float readInterp (const float* s, int len, double p)
    {
        if (p < 0.0 || p >= (double) (len - 1)) return 0.0f;
        const int i = (int) p;
        const float f = (float) (p - (double) i);
        return s[i] + (s[i + 1] - s[i]) * f;
    }
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout SlicerProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;

    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "gain", 1 }, "Gain",
                                                  NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "attack", 1 }, "Attack",
                                                  NormalisableRange<float> (0.0f, 500.0f, 0.1f, 0.4f), 1.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release",
                                                  NormalisableRange<float> (5.0f, 2000.0f, 0.1f, 0.4f), 30.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "pitch", 1 }, "Pitch",
                                                  NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "oneshot", 1 }, "One-shot", true));

    // tempo / time-stretch
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "warp", 1 }, "Warp", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "hostsync", 1 }, "DAW Sync", true));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "srcbpm", 1 }, "Sample BPM",
                                                  NormalisableRange<float> (40.0f, 220.0f, 0.01f), 120.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "tgtbpm", 1 }, "Tempo",
                                                  NormalisableRange<float> (40.0f, 220.0f, 0.01f), 120.0f));
    return l;
}

SlicerProcessor::SlicerProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    formatManager.registerBasicFormats();

    hann.resize ((size_t) kGrain);
    for (int n = 0; n < kGrain; ++n)
        hann[(size_t) n] = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * (float) n / (float) kGrain));
}

void SlicerProcessor::prepareToPlay (double sampleRate, int)
{
    hostSampleRate = sampleRate;
    const juce::ScopedLock sl (lock);
    for (auto& v : voices)
    {
        v.adsr.setSampleRate (sampleRate);
        v.active = false;
    }
}

bool SlicerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

juce::AudioProcessorEditor* SlicerProcessor::createEditor() { return new SlicerEditor (*this); }

//==============================================================================
// Carga de audio
bool SlicerProcessor::loadFile (const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));

    if (reader == nullptr || reader->lengthInSamples <= 0
        || reader->lengthInSamples > (juce::int64) (reader->sampleRate * 60.0 * 20.0)) // max 20 min
        return false;

    const int len = (int) reader->lengthInSamples;
    const int chans = (int) juce::jmin<unsigned int> (reader->numChannels, 2u);

    juce::AudioBuffer<float> tmp (chans, len);
    reader->read (&tmp, 0, len, 0, true, true);

    {
        const juce::ScopedLock sl (lock);
        for (auto& v : voices) v.active = false;
        sampleBuffer = std::move (tmp);
        fileSampleRate = reader->sampleRate;
        samplePath = file.getFullPathName();
        markers = { 0 };
        resetSliceParams();
        numSamples = len;
    }

    ++sampleVersion;
    ++markerVersion;
    lastSlice = -1;
    selectedSlice = 0;
    return true;
}

juce::String SlicerProcessor::getSampleName() const
{
    const juce::ScopedLock sl (lock);
    const auto stem = juce::File (samplePath).getFileNameWithoutExtension();
    return juce::File::createLegalFileName (stem.isEmpty() ? juce::String ("sample") : stem);
}

//==============================================================================
// Marcadores / slices
void SlicerProcessor::resetSliceParams()
{
    sliceParams.assign (markers.size(), SliceParams {});
}

void SlicerProcessor::normaliseMarkers (std::vector<int>& m) const
{
    const int len = sampleBuffer.getNumSamples();
    m.push_back (0);
    m.erase (std::remove_if (m.begin(), m.end(), [len] (int x) { return x < 0 || x >= len; }), m.end());
    std::sort (m.begin(), m.end());
    m.erase (std::unique (m.begin(), m.end()), m.end());
    if (m.empty() || m.front() != 0) m.insert (m.begin(), 0);
    if ((int) m.size() > kMaxSlices) m.resize ((size_t) kMaxSlices);
}

int SlicerProcessor::snapToZero (int pos, int range) const
{
    const int len = sampleBuffer.getNumSamples();
    if (len < 2) return pos;

    const float* d = sampleBuffer.getReadPointer (0);
    int best = juce::jlimit (0, len - 1, pos);
    float bestAbs = std::abs (d[best]);

    for (int k = -range; k <= range; ++k)
    {
        const int i = pos + k;
        if (i < 0 || i >= len) continue;
        const float a = std::abs (d[i]);
        if (a < bestAbs) { bestAbs = a; best = i; }
    }
    return best;
}

std::vector<int> SlicerProcessor::getMarkers() const
{
    const juce::ScopedLock sl (lock);
    return markers;
}

int SlicerProcessor::sliceAt (int samplePos) const
{
    const juce::ScopedLock sl (lock);
    auto it = std::upper_bound (markers.begin(), markers.end(), samplePos);
    return juce::jmax (0, (int) std::distance (markers.begin(), it) - 1);
}

void SlicerProcessor::addMarker (int samplePos)
{
    {
        const juce::ScopedLock sl (lock);
        const int len = sampleBuffer.getNumSamples();
        if (len == 0 || (int) markers.size() >= kMaxSlices) return;

        const int p = snapToZero (samplePos, 256);
        if (p >= len - 64) return;
        for (int m : markers)
            if (std::abs (m - p) < 64) return;

        auto it = std::upper_bound (markers.begin(), markers.end(), p);
        const auto idx = it - markers.begin();
        markers.insert (it, p);
        sliceParams.insert (sliceParams.begin() + idx, SliceParams {});
    }
    ++markerVersion;
}

int SlicerProcessor::moveMarker (int index, int samplePos)
{
    const juce::ScopedLock sl (lock);
    if (index <= 0 || index >= (int) markers.size()) return 0;

    const int len = sampleBuffer.getNumSamples();
    const int lo = markers[(size_t) index - 1] + 64;
    const int hi = (index + 1 < (int) markers.size() ? markers[(size_t) index + 1] : len) - 64;
    if (hi < lo) return markers[(size_t) index];

    int p = snapToZero (juce::jlimit (lo, hi, samplePos), 256);
    p = juce::jlimit (lo, hi, p);
    markers[(size_t) index] = p;
    return p;
}

void SlicerProcessor::removeMarker (int index)
{
    {
        const juce::ScopedLock sl (lock);
        if (index <= 0 || index >= (int) markers.size()) return;
        markers.erase (markers.begin() + index);
        sliceParams.erase (sliceParams.begin() + index);
    }
    ++markerVersion;
}

void SlicerProcessor::clearMarkers()
{
    {
        const juce::ScopedLock sl (lock);
        markers = { 0 };
        resetSliceParams();
    }
    ++markerVersion;
}

void SlicerProcessor::chopGrid (int divisions)
{
    {
        const juce::ScopedLock sl (lock);
        const int len = sampleBuffer.getNumSamples();
        if (len == 0 || divisions < 1) return;

        std::vector<int> m;
        for (int i = 0; i < divisions; ++i)
            m.push_back (snapToZero ((int) ((juce::int64) i * len / divisions), 256));

        normaliseMarkers (m);
        markers = std::move (m);
        resetSliceParams();
    }
    ++markerVersion;
}

// Envolvente de energia (RMS) -> subida positiva entre frames
std::vector<float> SlicerProcessor::onsetEnvelope (int hop, int win) const
{
    const int len = sampleBuffer.getNumSamples();
    const int chans = sampleBuffer.getNumChannels();
    const int frames = juce::jmax (0, (len - win) / hop);

    std::vector<const float*> src;
    for (int c = 0; c < chans; ++c) src.push_back (sampleBuffer.getReadPointer (c));

    std::vector<float> env ((size_t) frames, 0.0f), diff ((size_t) frames, 0.0f);
    for (int f = 0; f < frames; ++f)
    {
        const int base = f * hop;
        double sum = 0.0;
        for (int i = 0; i < win; ++i)
        {
            float x = 0.0f;
            for (int c = 0; c < chans; ++c) x += src[(size_t) c][base + i];
            x /= (float) chans;
            sum += (double) x * x;
        }
        env[(size_t) f] = (float) std::sqrt (sum / win);
    }

    for (int f = 1; f < frames; ++f)
        diff[(size_t) f] = std::max (0.0f, env[(size_t) f] - env[(size_t) f - 1]);

    return diff;
}

void SlicerProcessor::chopTransients (float threshold)
{
    {
        const juce::ScopedLock sl (lock);
        const int len = sampleBuffer.getNumSamples();
        const int hop = 512, win = 1024;
        if (len < win * 4) return;

        const auto diff = onsetEnvelope (hop, win);
        const int frames = (int) diff.size();
        if (frames < 3) return;

        // umbral adaptativo: media + k * desviacion
        double mean = 0.0, var = 0.0;
        for (auto d : diff) mean += d;
        mean /= frames;
        for (auto d : diff) var += (d - mean) * (d - mean);
        const double sd = std::sqrt (var / frames);
        const float thr = (float) (mean + threshold * sd);

        // picos locales con separacion minima de 50 ms
        const int minGap = std::max (1, (int) (0.05 * fileSampleRate / hop));
        std::vector<int> m { 0 };
        int lastF = -minGap;

        for (int f = 1; f < frames - 1; ++f)
        {
            const float d = diff[(size_t) f];
            if (d > thr && d >= diff[(size_t) f - 1] && d > diff[(size_t) f + 1] && f - lastF >= minGap)
            {
                m.push_back (snapToZero (f * hop + 384, 128)); // el onset cae hacia el final de la ventana
                lastF = f;
            }
        }

        normaliseMarkers (m);
        markers = std::move (m);
        resetSliceParams();
    }
    ++markerVersion;
}

SliceParams SlicerProcessor::getSliceParams (int index) const
{
    const juce::ScopedLock sl (lock);
    if (index < 0 || index >= (int) sliceParams.size()) return {};
    return sliceParams[(size_t) index];
}

void SlicerProcessor::setSliceParams (int index, const SliceParams& p)
{
    const juce::ScopedLock sl (lock);
    if (index >= 0 && index < (int) sliceParams.size())
        sliceParams[(size_t) index] = p;
}

//==============================================================================
// Deteccion de BPM: autocorrelacion de la envolvente de onsets (70 a 180 BPM)
double SlicerProcessor::detectBpm()
{
    const int len = sampleBuffer.getNumSamples();
    const int hop = 256, win = 1024;
    if (len < win + hop * 400) return 0.0;   // hace falta al menos ~2.5 s

    const auto diff = onsetEnvelope (hop, win);
    const int n = (int) diff.size();

    double mean = 0.0;
    for (auto d : diff) mean += d;
    mean /= n;

    std::vector<float> x ((size_t) n);
    for (int i = 0; i < n; ++i) x[(size_t) i] = diff[(size_t) i] - (float) mean;

    auto ac = [&] (int lag)
    {
        double s = 0.0;
        for (int i = 0; i + lag < n; ++i) s += (double) x[(size_t) i] * (double) x[(size_t) (i + lag)];
        return s / (double) (n - lag);
    };

    const double fps = fileSampleRate / hop;
    const int lagMin = (int) std::floor (fps * 60.0 / 180.0);
    const int lagMax = (int) std::ceil (fps * 60.0 / 70.0);
    if (lagMin < 2 || 2 * (lagMax + 1) >= n) return 0.0;

    std::vector<double> score ((size_t) lagMax + 2, 0.0);
    for (int lag = lagMin - 1; lag <= lagMax + 1; ++lag)
        score[(size_t) lag] = ac (lag) + 0.5 * ac (2 * lag);   // el doble del lag refuerza el pulso

    int best = lagMin;
    for (int lag = lagMin; lag <= lagMax; ++lag)
        if (score[(size_t) lag] > score[(size_t) best]) best = lag;

    // refinamiento parabolico del pico
    double delta = 0.0;
    const double y0 = score[(size_t) best - 1], y1 = score[(size_t) best], y2 = score[(size_t) best + 1];
    const double denom = y0 - 2.0 * y1 + y2;
    if (std::abs (denom) > 1.0e-12) delta = juce::jlimit (-0.5, 0.5, 0.5 * (y0 - y2) / denom);

    const double bpm = 60.0 * fps / ((double) best + delta);
    return std::round (bpm * 100.0) / 100.0;
}

//==============================================================================
// Exportacion
bool SlicerProcessor::exportSlicesWav (const juce::File& folder, int& numWritten)
{
    numWritten = 0;

    juce::AudioBuffer<float> copy;
    std::vector<int> mk;
    std::vector<SliceParams> sp;
    double sr = 44100.0;

    {
        const juce::ScopedLock sl (lock);
        if (sampleBuffer.getNumSamples() == 0) return false;
        copy.makeCopyOf (sampleBuffer);
        mk = markers;
        sp = sliceParams;
        sr = fileSampleRate;
    }

    if (! folder.createDirectory().wasOk()) return false;

    const auto stem = getSampleName();
    juce::WavAudioFormat wav;
    const int len = copy.getNumSamples();

    for (int i = 0; i < (int) mk.size(); ++i)
    {
        const int s0 = mk[(size_t) i];
        const int s1 = (i + 1 < (int) mk.size()) ? mk[(size_t) i + 1] : len;
        const int n = s1 - s0;
        if (n <= 0) continue;

        juce::AudioBuffer<float> slice (copy.getNumChannels(), n);
        for (int ch = 0; ch < copy.getNumChannels(); ++ch)
            slice.copyFrom (ch, 0, copy, ch, s0, n);

        if (sp[(size_t) i].reverse) slice.reverse (0, n);

        const int fade = juce::jmin (64, n / 2);   // fundidos cortos para evitar clics
        slice.applyGainRamp (0, fade, 0.0f, 1.0f);
        slice.applyGainRamp (n - fade, fade, 1.0f, 0.0f);

        const auto f = folder.getChildFile (stem + "_slice" + juce::String (i + 1).paddedLeft ('0', 2) + ".wav");
        f.deleteFile();

        std::unique_ptr<juce::FileOutputStream> out (f.createOutputStream());
        if (out == nullptr) continue;

        std::unique_ptr<juce::AudioFormatWriter> writer (
            wav.createWriterFor (out.get(), sr, (unsigned int) slice.getNumChannels(), 24, {}, 0));

        if (writer != nullptr)
        {
            out.release();   // el writer se queda con el stream
            if (writer->writeFromAudioSampleBuffer (slice, 0, n)) ++numWritten;
        }
    }

    return numWritten > 0;
}

// MIDI con cada slice en su posicion original: tocarlo con el plugin reconstruye el loop
bool SlicerProcessor::exportMidi (const juce::File& file)
{
    std::vector<int> mk;
    double sr = 44100.0;
    int len = 0;

    {
        const juce::ScopedLock sl (lock);
        mk = markers;
        sr = fileSampleRate;
        len = sampleBuffer.getNumSamples();
    }
    if (mk.empty() || len == 0) return false;

    const double bpm = (double) apvts.getRawParameterValue ("srcbpm")->load();
    constexpr int ppq = 960;
    const double ticksPerSample = (bpm / 60.0) * (double) ppq / sr;

    juce::MidiMessageSequence track;
    track.addEvent (juce::MidiMessage::tempoMetaEvent ((int) (60000000.0 / bpm)), 0.0);

    for (int i = 0; i < (int) mk.size(); ++i)
    {
        const int note = kFirstNote + i;
        if (note > 127) break;

        const double t0 = (double) mk[(size_t) i] * ticksPerSample;
        const double t1 = (double) ((i + 1 < (int) mk.size()) ? mk[(size_t) i + 1] : len) * ticksPerSample;
        track.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), t0);
        track.addEvent (juce::MidiMessage::noteOff (1, note, (juce::uint8) 0), t1);
    }
    track.updateMatchedPairs();

    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (ppq);
    mf.addTrack (track);

    file.deleteFile();
    if (auto out = file.createOutputStream())
        return mf.writeTo (*out);

    return false;
}

//==============================================================================
// Audio
void SlicerProcessor::startVoice (int note, float velocity)
{
    const int idx = note - kFirstNote;
    if (idx < 0 || idx >= (int) markers.size()) return;

    const SliceParams sp = sliceParams[(size_t) idx];

    Voice* v = nullptr;
    for (auto& c : voices)
        if (! c.active) { v = &c; break; }
    if (v == nullptr) v = &voices[(size_t) (stealIndex++ % kNumVoices)];

    const double hostRate = fileSampleRate / hostSampleRate;
    const double pitch = (double) apvts.getRawParameterValue ("pitch")->load() + (double) sp.pitch;

    const double s0 = (double) markers[(size_t) idx];
    const double s1 = (idx + 1 < (int) markers.size()) ? (double) markers[(size_t) idx + 1]
                                                       : (double) sampleBuffer.getNumSamples();

    v->active = true;
    v->ending = false;
    v->note = note;
    v->vel = velocity;
    v->start = s0;
    v->end = s1;
    v->dir = sp.reverse ? -1 : 1;
    v->pos = sp.reverse ? s1 - 1.0 : s0;
    v->anchor = v->pos;
    v->ratio = hostRate * std::pow (2.0, pitch / 12.0);
    v->gain = juce::Decibels::decibelsToGain (sp.gain);

    // time-stretch: el ancla avanza al ritmo del tempo, el pitch se lee aparte
    v->warp = apvts.getRawParameterValue ("warp")->load() > 0.5f;
    const double srcBpm = juce::jmax (1.0, (double) apvts.getRawParameterValue ("srcbpm")->load());
    const bool sync = apvts.getRawParameterValue ("hostsync")->load() > 0.5f;
    const double tgtBpm = (sync && hostBpm > 0.0) ? hostBpm : (double) apvts.getRawParameterValue ("tgtbpm")->load();
    v->rate = hostRate * (tgtBpm / srcBpm);

    if (v->warp)
    {
        // el primer grano arranca en el pico de la ventana para que el ataque no se suavice
        v->grains[0] = { v->anchor, kHop, true };
        v->grains[1].on = false;
        v->nextGrain = 1;
        v->hop = kHop;
    }

    juce::ADSR::Parameters p;
    const float atk = sp.attack >= 0.0f ? sp.attack : apvts.getRawParameterValue ("attack")->load();
    const float rel = sp.release >= 0.0f ? sp.release : apvts.getRawParameterValue ("release")->load();
    p.attack = atk * 0.001f;
    p.decay = 0.0f;
    p.sustain = 1.0f;
    p.release = rel * 0.001f;
    v->adsr.setSampleRate (hostSampleRate);
    v->adsr.setParameters (p);
    v->adsr.noteOn();

    lastSlice = idx;
}

void SlicerProcessor::renderVoices (juce::AudioBuffer<float>& out, int start, int num, float gain)
{
    if (num <= 0) return;

    const int srcCh = sampleBuffer.getNumChannels();
    const int srcLen = sampleBuffer.getNumSamples();
    const int outCh = out.getNumChannels();

    for (auto& v : voices)
    {
        if (! v.active) continue;

        for (int s = 0; s < num; ++s)
        {
            const double head = v.warp ? v.anchor : v.pos;
            const bool pastEnd = v.dir > 0 ? head >= v.end : head <= v.start;
            if (! v.ending && pastEnd)
            {
                v.adsr.noteOff();
                v.ending = true;
            }

            const float env = v.adsr.getNextSample();
            if (! v.adsr.isActive())
            {
                v.active = false;
                break;
            }

            const float amp = env * v.vel * v.gain * gain;

            if (! v.warp)
            {
                if (v.pos < 0.0 || v.pos >= (double) (srcLen - 1))
                {
                    v.active = false;
                    break;
                }

                for (int ch = 0; ch < outCh; ++ch)
                    out.addSample (ch, start + s,
                                   readInterp (sampleBuffer.getReadPointer (juce::jmin (ch, srcCh - 1)), srcLen, v.pos) * amp);

                v.pos += (double) v.dir * v.ratio;
            }
            else
            {
                if (v.hop <= 0)
                {
                    v.grains[v.nextGrain] = { v.anchor, 0, true };
                    v.nextGrain ^= 1;
                    v.hop = kHop;
                }
                --v.hop;

                for (auto& g : v.grains)
                {
                    if (! g.on) continue;

                    const float w = hann[(size_t) g.n] * amp;
                    for (int ch = 0; ch < outCh; ++ch)
                        out.addSample (ch, start + s,
                                       readInterp (sampleBuffer.getReadPointer (juce::jmin (ch, srcCh - 1)), srcLen, g.pos) * w);

                    g.pos += (double) v.dir * v.ratio;
                    if (++g.n >= kGrain) g.on = false;
                }

                v.anchor += (double) v.dir * v.rate;
            }
        }
    }
}

void SlicerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int numSamplesBlock = buffer.getNumSamples();
    keyboardState.processNextMidiBuffer (midi, 0, numSamplesBlock, true);

    // tempo del DAW (en Standalone no hay)
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm())
                hostBpm = *bpm;

    const juce::ScopedTryLock sl (lock);
    if (! sl.isLocked() || sampleBuffer.getNumSamples() == 0)
        return;

    const float gain = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("gain")->load());
    const bool oneShot = apvts.getRawParameterValue ("oneshot")->load() > 0.5f;

    int pos = 0;
    for (const auto metadata : midi)
    {
        const int t = juce::jlimit (pos, numSamplesBlock, metadata.samplePosition);
        renderVoices (buffer, pos, t - pos, gain);
        pos = t;

        const auto msg = metadata.getMessage();
        if (msg.isNoteOn())
        {
            startVoice (msg.getNoteNumber(), msg.getFloatVelocity());
        }
        else if (msg.isNoteOff() && ! oneShot)
        {
            for (auto& v : voices)
                if (v.active && ! v.ending && v.note == msg.getNoteNumber())
                {
                    v.adsr.noteOff();
                    v.ending = true;
                }
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
        {
            for (auto& v : voices) v.active = false;
        }
    }
    renderVoices (buffer, pos, numSamplesBlock - pos, gain);
}

//==============================================================================
// Estado: parametros + ruta del audio + slices con sus ajustes
void SlicerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("samplePath", samplePath, nullptr);

    juce::String m;
    {
        const juce::ScopedLock sl (lock);
        for (size_t i = 0; i < markers.size(); ++i)
        {
            const auto& p = sliceParams[i];
            m << markers[i] << "," << p.pitch << "," << p.gain << "," << p.attack << ","
              << p.release << "," << (p.reverse ? 1 : 0) << ";";
        }
    }
    state.setProperty ("slices", m, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SlicerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;

    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.isValid()) return;

    apvts.replaceState (state);

    const auto path = state.getProperty ("samplePath").toString();
    if (path.isEmpty() || ! juce::File (path).existsAsFile() || ! loadFile (juce::File (path)))
        return;

    std::vector<std::pair<int, SliceParams>> items;
    for (auto& tok : juce::StringArray::fromTokens (state.getProperty ("slices").toString(), ";", ""))
    {
        auto f = juce::StringArray::fromTokens (tok, ",", "");
        if (f.isEmpty() || f[0].isEmpty()) continue;

        SliceParams sp;
        if (f.size() >= 6)
        {
            sp.pitch = f[1].getFloatValue();
            sp.gain = f[2].getFloatValue();
            sp.attack = f[3].getFloatValue();
            sp.release = f[4].getFloatValue();
            sp.reverse = f[5].getIntValue() != 0;
        }
        items.emplace_back (f[0].getIntValue(), sp);
    }

    {
        const juce::ScopedLock sl (lock);
        const int len = sampleBuffer.getNumSamples();

        items.erase (std::remove_if (items.begin(), items.end(),
                                     [len] (const auto& it) { return it.first < 0 || it.first >= len; }),
                     items.end());
        std::sort (items.begin(), items.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
        items.erase (std::unique (items.begin(), items.end(),
                                  [] (const auto& a, const auto& b) { return a.first == b.first; }),
                     items.end());
        if (items.empty() || items.front().first != 0) items.insert (items.begin(), { 0, SliceParams {} });
        if ((int) items.size() > kMaxSlices) items.resize ((size_t) kMaxSlices);

        markers.clear();
        sliceParams.clear();
        for (auto& it : items)
        {
            markers.push_back (it.first);
            sliceParams.push_back (it.second);
        }
    }
    ++markerVersion;
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SlicerProcessor(); }
