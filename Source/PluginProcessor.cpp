#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace kal;

juce::AudioProcessorValueTreeState::ParameterLayout KalimbaAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    const auto names = [] (const char* const* list, int n) { juce::StringArray a; for (int i = 0; i < n; ++i) a.add (list[i]); return a; };

    for (int i = 0; i < kNumParams; ++i)
    {
        const auto& p = paramTable()[(size_t) i];
        const juce::ParameterID id { p.id, 1 };
        if (p.kind == 3) continue;   // internal (pitch wheel)
        if (p.kind == 1)
        {
            juce::StringArray choices;
            if (i == pExciter) choices = names (exciterNames(), 5);
            else if (i == pResonator) choices = names (resonatorNames(), 12);
            else if (i == pBody) choices = names (bodyNames(), 7);
            else if (i == pDriveType) choices = names (driveNames(), 3);
            else choices = juce::StringArray { "Into the body", "On the output" };
            layout.add (std::make_unique<juce::AudioParameterChoice> (id, p.name, choices, (int) p.def));
        }
        else if (p.kind == 2)
        {
            layout.add (std::make_unique<juce::AudioParameterBool> (id, p.name, p.def != 0));
        }
        else
        {
            juce::NormalisableRange<float> range ((float) p.min, (float) p.max);
            if (i == pDecay) range.setSkewForCentre (2.0f);
            if (i == pRevDecay) range.setSkewForCentre (4.0f);
            layout.add (std::make_unique<juce::AudioParameterFloat> (id, p.name, range, (float) p.def));
        }
    }
    return layout;
}

KalimbaAudioProcessor::KalimbaAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (int i = 0; i < kNumParams; ++i)
        raw[(size_t) i] = paramTable()[(size_t) i].kind == 3 ? nullptr : apvts.getRawParameterValue (paramTable()[(size_t) i].id);
    for (int n = 0; n < 128; ++n) { tineAmt[(size_t) n].store (0.0f); tineSeedV[(size_t) n].store ((juce::uint32) (n * 7919 + 1)); held[(size_t) n].store (0); }
    for (auto& s : scope) s.store (0.0f);
}

void KalimbaAudioProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    uiMidi.reset (sampleRate);
    keyDown.fill (false); sustained.fill (false); pedal = false;
    for (auto& h : held) h.store (0);
    tinesDirty.store (true);
}

bool KalimbaAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void KalimbaAudioProcessor::setTine (int note, float amount, juce::uint32 seed)
{
    note &= 127;
    tineAmt[(size_t) note].store (juce::jlimit (0.0f, 1.0f, amount));
    tineSeedV[(size_t) note].store (seed);
    tinesDirty.store (true);
}

void KalimbaAudioProcessor::uiNote (int note, float velocity, bool on)
{
    auto m = on ? juce::MidiMessage::noteOn (1, juce::jlimit (0, 127, note), juce::jlimit (0.01f, 1.0f, velocity))
                : juce::MidiMessage::noteOff (1, juce::jlimit (0, 127, note));
    m.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
    uiMidi.addMessageToQueue (m);
}

void KalimbaAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        const int n = m.getNoteNumber();
        keyDown[(size_t) n] = true; sustained[(size_t) n] = false; held[(size_t) n].store (1);
        engine.noteOn (n, juce::jlimit (0.01, 1.0, (double) m.getFloatVelocity()));
    }
    else if (m.isNoteOff())
    {
        const int n = m.getNoteNumber();
        keyDown[(size_t) n] = false;
        if (pedal) sustained[(size_t) n] = true;
        else { engine.noteOff (n); held[(size_t) n].store (0); }
    }
    else if (m.isSustainPedalOn()) pedal = true;
    else if (m.isSustainPedalOff())
    {
        pedal = false;
        for (int n = 0; n < 128; ++n)
            if (sustained[(size_t) n]) { sustained[(size_t) n] = false; if (! keyDown[(size_t) n]) { engine.noteOff (n); held[(size_t) n].store (0); } }
    }
    else if (m.isPitchWheel()) engine.setParam (pPitchBend, (m.getPitchWheelValue() - 8192) / 8192.0 * 2.0);   // +/- 2 semitones
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        for (int n = 0; n < 128; ++n) { engine.noteOff (n); keyDown[(size_t) n] = false; sustained[(size_t) n] = false; held[(size_t) n].store (0); }
        if (m.isAllSoundOff()) engine.reset();
    }
}

void KalimbaAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples(), numCh = buffer.getNumChannels();
    if (numCh == 0 || numSamples == 0) { midi.clear(); return; }

    for (int i = 0; i < kNumParams; ++i)
        if (raw[(size_t) i] != nullptr) engine.setParam (i, (double) raw[(size_t) i]->load());

    if (tinesDirty.exchange (false))
        for (int n = 0; n < 128; ++n) engine.setTine (n, tineAmt[(size_t) n].load(), tineSeedV[(size_t) n].load());

    if (panicFlag.exchange (false))
    {
        engine.reset(); keyDown.fill (false); sustained.fill (false);
        for (auto& h : held) h.store (0);
    }

    uiBuffer.clear();
    uiMidi.removeNextBlockOfMessages (uiBuffer, numSamples);
    midi.addEvents (uiBuffer, 0, numSamples, 0);

    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
    juce::HeapBlock<float> spare; if (R == nullptr) { spare.allocate ((size_t) numSamples, true); R = spare.get(); }

    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, numSamples, meta.samplePosition);
        if (at > pos) { engine.process (L + pos, R + pos, at - pos); pos = at; }
        handleMidi (meta.getMessage());
    }
    if (pos < numSamples) engine.process (L + pos, R + pos, numSamples - pos);

    if (numCh == 1) for (int i = 0; i < numSamples; ++i) L[i] = 0.5f * (L[i] + R[i]);
    for (int ch = 2; ch < numCh; ++ch) buffer.clear (ch, 0, numSamples);

    int w = scopeWrite.load (std::memory_order_relaxed);
    for (int i = 0; i < numSamples; i += 2) { scope[(size_t) w].store (0.5f * (L[i] + R[i]), std::memory_order_relaxed); w = (w + 1) & (scopeSize - 1); }
    scopeWrite.store (w, std::memory_order_relaxed);

    midi.clear();
}

void KalimbaAudioProcessor::readScope (float* dest, int count) const
{
    // find a rising zero crossing so the picture holds still, then copy the samples after it
    const int w = scopeWrite.load (std::memory_order_relaxed);
    const int span = count * 4; int start = (w - span - 600 + scopeSize * 2) & (scopeSize - 1);
    for (int i = 0; i < 500; ++i)
    {
        const float a = scope[(size_t) ((start + i) & (scopeSize - 1))].load (std::memory_order_relaxed);
        const float b = scope[(size_t) ((start + i + 1) & (scopeSize - 1))].load (std::memory_order_relaxed);
        if (a < 0.0f && b >= 0.0f) { start = (start + i + 1) & (scopeSize - 1); break; }
    }
    for (int i = 0; i < count; ++i) dest[i] = scope[(size_t) ((start + i * 4) & (scopeSize - 1))].load (std::memory_order_relaxed);
}

//==============================================================================
void KalimbaAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("TINES"), nullptr);
    juce::String data;
    for (int n = 0; n < 128; ++n)
    {
        const float a = tineAmt[(size_t) n].load();
        if (a > 0.0f) data << n << ":" << juce::String (a, 5) << ":" << juce::String ((juce::int64) tineSeedV[(size_t) n].load()) << ";";
    }
    juce::ValueTree t ("TINES");
    t.setProperty ("data", data, nullptr);
    t.setProperty ("uiBase", uiBase.load(), nullptr);
    t.setProperty ("uiPreset", uiPreset.load(), nullptr);
    t.setProperty ("uiLink", uiLink.load(), nullptr);
    state.appendChild (t, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void KalimbaAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto state = juce::ValueTree::fromXml (*xml);
    const auto t = state.getChildWithName ("TINES");
    for (int n = 0; n < 128; ++n) { tineAmt[(size_t) n].store (0.0f); tineSeedV[(size_t) n].store ((juce::uint32) (n * 7919 + 1)); }
    if (t.isValid())
    {
        for (const auto& item : juce::StringArray::fromTokens (t.getProperty ("data").toString(), ";", ""))
        {
            const auto f = juce::StringArray::fromTokens (item, ":", "");
            if (f.size() == 3) setTine (f[0].getIntValue(), f[1].getFloatValue(), (juce::uint32) f[2].getLargeIntValue());
        }
        uiBase.store (juce::jlimit (12, 84, (int) t.getProperty ("uiBase", 48)));
        uiPreset.store ((int) t.getProperty ("uiPreset", -1));
        uiLink.store ((int) t.getProperty ("uiLink", 1) != 0 ? 1 : 0);
    }
    apvts.replaceState (state);
    tinesDirty.store (true);
    stateGen.fetch_add (1);
}

juce::AudioProcessorEditor* KalimbaAudioProcessor::createEditor() { return new KalimbaAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KalimbaAudioProcessor(); }
