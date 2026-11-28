#include "PluginEditor.h"
#include "BinaryData.h"
#include <iostream>

using namespace kal;

void kalimbaReturnFocusToHost (void* nativeHandle);   // HostFocus.cpp

namespace
{
int paramIndex (const juce::String& id)
{
    for (int i = 0; i < kNumParams; ++i) if (id == paramTable()[(size_t) i].id) return i;
    return -1;
}
// Set the environment variable KALIMBA_TRACE to log what the page asks of the plugin.
bool tracing() { static const bool on = juce::SystemStats::getEnvironmentVariable ("KALIMBA_TRACE", {}).isNotEmpty(); return on; }
void trace (const juce::String& s) { if (tracing()) std::cerr << "[kalimba] " << s << std::endl; }
std::vector<std::byte> bytes (const char* data, int size)
{
    std::vector<std::byte> v ((size_t) size);
    std::memcpy (v.data(), data, (size_t) size);
    return v;
}
}

KalimbaAudioProcessorEditor::KalimbaAudioProcessorEditor (KalimbaAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    lastSent.fill (-1.0e9f);
    web = std::make_unique<juce::WebBrowserComponent> (makeOptions());
    addAndMakeVisible (*web);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio (1000.0 / 582.0);     // the page is one fixed design, scaled as a whole
    setResizeLimits (800, 466, 2000, 1164);
    setSize (1100, 640);
    web->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
    startTimerHz (30);
}

KalimbaAudioProcessorEditor::~KalimbaAudioProcessorEditor()
{
    stopTimer();
    for (int i = 0; i < kNumParams; ++i)
        if (inGesture[(size_t) i]) if (auto* prm = proc.apvts.getParameter (paramTable()[(size_t) i].id)) prm->endChangeGesture();
}

juce::WebBrowserComponent::Options KalimbaAudioProcessorEditor::makeOptions()
{
    using Web = juce::WebBrowserComponent;
    const auto dataFolder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("KalimbaEngineWebView");

    return Web::Options()
        .withBackend (Web::Options::Backend::webview2)
        .withWinWebView2Options (Web::Options::WinWebView2().withUserDataFolder (dataFolder).withBackgroundColour (juce::Colour (0xffd8ccb9)).withStatusBarDisabled())
        .withNativeIntegrationEnabled()
        .withKeepPageLoadedWhenBrowserIsHidden()
        .withResourceProvider ([this] (const juce::String& path) { return provide (path); })
        .withNativeFunction ("ready", [this] (const juce::Array<juce::var>&, Completion done)
        {
            pageReady = true; trace ("ready");
            lastStateGen = proc.stateGeneration();
            for (int i = 0; i < kNumParams; ++i) if (paramTable()[(size_t) i].kind != 3) lastSent[(size_t) i] = proc.apvts.getRawParameterValue (paramTable()[(size_t) i].id)->load();
            done (snapshot());
        })
        .withNativeFunction ("setParam", [this] (const juce::Array<juce::var>& a, Completion done)
        {
            const int i = a.size() >= 2 ? paramIndex (a[0].toString()) : -1;
            if (i >= 0 && paramTable()[(size_t) i].kind != 3)
                if (auto* prm = proc.apvts.getParameter (paramTable()[(size_t) i].id))
                {
                    const float v = prm->convertTo0to1 ((float) (double) a[1]);
                    trace ("setParam " + a[0].toString() + " " + a[1].toString());
                    lastSent[(size_t) i] = prm->convertFrom0to1 (v);
                    if (inGesture[(size_t) i]) prm->setValueNotifyingHost (v);
                    else { prm->beginChangeGesture(); prm->setValueNotifyingHost (v); prm->endChangeGesture(); }
                }
            done ({});
        })
        .withNativeFunction ("gesture", [this] (const juce::Array<juce::var>& a, Completion done)
        {
            const int i = a.size() >= 2 ? paramIndex (a[0].toString()) : -1;
            if (i >= 0 && paramTable()[(size_t) i].kind != 3)
                if (auto* prm = proc.apvts.getParameter (paramTable()[(size_t) i].id))
                {
                    const bool on = (bool) a[1];
                    if (on && ! inGesture[(size_t) i]) { prm->beginChangeGesture(); inGesture[(size_t) i] = true; }
                    else if (! on && inGesture[(size_t) i]) { prm->endChangeGesture(); inGesture[(size_t) i] = false; }
                }
            done ({});
        })
        .withNativeFunction ("setTine", [this] (const juce::Array<juce::var>& a, Completion done)
        {
            if (a.size() >= 3) { proc.setTine ((int) a[0], (float) (double) a[1], (juce::uint32) (juce::int64) (double) a[2]); trace ("setTine " + a[0].toString() + " " + a[1].toString() + " " + a[2].toString()); }
            done ({});
        })
        .withNativeFunction ("noteOn", [this] (const juce::Array<juce::var>& a, Completion done)
        {
            if (a.size() >= 2) { proc.uiNote ((int) a[0], (float) (double) a[1], true); trace ("noteOn " + a[0].toString() + " " + a[1].toString()); }
            done ({});
        })
        .withNativeFunction ("noteOff", [this] (const juce::Array<juce::var>& a, Completion done)
        {
            if (a.size() >= 1) proc.uiNote ((int) a[0], 0.0f, false);
            done ({});
        })
        .withNativeFunction ("uiState", [this] (const juce::Array<juce::var>& a, Completion done)
        {
            if (a.size() >= 3) { proc.uiBase.store (juce::jlimit (12, 84, (int) a[0])); proc.uiPreset.store ((int) a[1]); proc.uiLink.store ((int) a[2] != 0 ? 1 : 0); }
            done ({});
        })
        .withNativeFunction ("copyText", [] (const juce::Array<juce::var>& a, Completion done)
        {
            if (a.size() >= 1) juce::SystemClipboard::copyTextToClipboard (a[0].toString());
            done ({});
        })
        .withNativeFunction ("pasteText", [] (const juce::Array<juce::var>&, Completion done) { done (juce::SystemClipboard::getTextFromClipboard()); })
        .withNativeFunction ("releaseFocus", [this] (const juce::Array<juce::var>&, Completion done) { returnFocusToHost(); done ({}); })
        .withNativeFunction ("panic", [this] (const juce::Array<juce::var>&, Completion done) { proc.panic(); done ({}); });
}

std::optional<juce::WebBrowserComponent::Resource> KalimbaAudioProcessorEditor::provide (const juce::String& path)
{
    using Res = juce::WebBrowserComponent::Resource;
    const auto p = path.fromLastOccurrenceOf ("/", false, false);
    if (p.isEmpty() || p == "index.html") return Res { bytes (BinaryData::index_html, BinaryData::index_htmlSize), "text/html; charset=utf-8" };
    if (p == "engine.js") return Res { bytes (BinaryData::engine_js, BinaryData::engine_jsSize), "text/javascript; charset=utf-8" };
    if (p == "face.jpg")  return Res { bytes (BinaryData::face_jpg, BinaryData::face_jpgSize), "image/jpeg" };
    if (p == "linen.jpg") return Res { bytes (BinaryData::linen_jpg, BinaryData::linen_jpgSize), "image/jpeg" };
    return std::nullopt;
}

juce::var KalimbaAudioProcessorEditor::snapshot() const
{
    auto* params = new juce::DynamicObject();
    for (int i = 0; i < kNumParams; ++i)
        if (paramTable()[(size_t) i].kind != 3)
            params->setProperty (paramTable()[(size_t) i].id, (double) proc.apvts.getRawParameterValue (paramTable()[(size_t) i].id)->load());

    auto* tines = new juce::DynamicObject();
    for (int n = 0; n < 128; ++n)
        if (proc.tineAmount (n) > 0.0f)
        {
            auto* t = new juce::DynamicObject();
            t->setProperty ("a", (double) proc.tineAmount (n));
            t->setProperty ("s", (double) proc.tineSeed (n));
            tines->setProperty (juce::String (n), juce::var (t));
        }

    auto* root = new juce::DynamicObject();
    root->setProperty ("params", juce::var (params));
    root->setProperty ("tines", juce::var (tines));
    root->setProperty ("base", proc.uiBase.load());
    root->setProperty ("preset", proc.uiPreset.load());
    root->setProperty ("link", proc.uiLink.load());
    return juce::var (root);
}

void KalimbaAudioProcessorEditor::timerCallback()
{
    returnFocusToHost();                                 // catches any click the page did not report
    if (! pageReady || web == nullptr) return;

    if (proc.stateGeneration() != lastStateGen)        // a project or preset was loaded
    {
        lastStateGen = proc.stateGeneration();
        for (int i = 0; i < kNumParams; ++i) if (paramTable()[(size_t) i].kind != 3) lastSent[(size_t) i] = proc.apvts.getRawParameterValue (paramTable()[(size_t) i].id)->load();
        web->emitEventIfBrowserIsVisible ("state", snapshot());
    }

    juce::DynamicObject::Ptr delta;                     // automation and controller moves
    for (int i = 0; i < kNumParams; ++i)
    {
        if (paramTable()[(size_t) i].kind == 3) continue;
        const float v = proc.apvts.getRawParameterValue (paramTable()[(size_t) i].id)->load();
        if (std::abs (v - lastSent[(size_t) i]) > 1.0e-6f)
        {
            lastSent[(size_t) i] = v;
            if (delta == nullptr) delta = new juce::DynamicObject();
            delta->setProperty (paramTable()[(size_t) i].id, (double) v);
        }
    }
    if (delta != nullptr) web->emitEventIfBrowserIsVisible ("params", juce::var (delta.get()));

    juce::BigInteger nowHeld;                           // light the tines being played
    for (int n = 0; n < 128; ++n) if (proc.noteIsHeld (n)) nowHeld.setBit (n);
    if (nowHeld != lastHeld)
    {
        lastHeld = nowHeld;
        juce::Array<juce::var> list;
        for (int n = 0; n < 128; ++n) if (nowHeld[n]) list.add (n);
        web->emitEventIfBrowserIsVisible ("notes", juce::var (list));
    }

    float wave[96];
    proc.readScope (wave, 96);
    juce::Array<juce::var> pts;
    pts.ensureStorageAllocated (96);
    for (float s : wave) pts.add (juce::roundToInt (s * 1000.0f) / 1000.0);
    web->emitEventIfBrowserIsVisible ("scope", juce::var (pts));
}

void KalimbaAudioProcessorEditor::returnFocusToHost()
{
    if (auto* peer = getPeer()) kalimbaReturnFocusToHost (peer->getNativeHandle());
}

void KalimbaAudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colour (0xffd8ccb9)); }
void KalimbaAudioProcessorEditor::resized() { if (web != nullptr) web->setBounds (getLocalBounds()); }
