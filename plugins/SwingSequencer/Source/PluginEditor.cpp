#include "PluginEditor.h"
#include <BinaryData.h>

SwingSequencerEditor::SwingSequencerEditor (SwingSequencerProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    auto options = juce::WebBrowserComponent::Options{}
        .withKeepPageLoadedWhenBrowserIsHidden()
        .withNativeIntegrationEnabled()
#if JUCE_WINDOWS
        .withBackend (juce::WebBrowserComponent::Options::Backend::webview2)
        .withWinWebView2Options (
            juce::WebBrowserComponent::Options::WinWebView2{}
                .withUserDataFolder (juce::File::getSpecialLocation (
                    juce::File::SpecialLocationType::tempDirectory)
                    .getChildFile ("SASONE"))
                .withStatusBarDisabled()
                .withBuiltInErrorPageDisabled())
#endif
        // JS → C++: state sent whenever user edits the grid
        .withEventListener ("stateUpdate", [this](const juce::var& data)
        {
            processor.applyStateFromJS (data);
        })
        // JS → C++: JS page finished loading, push any saved state back
        .withEventListener ("editorReady", [this](const juce::var&)
        {
            webBrowser->emitEventIfBrowserIsVisible ("initialState",
                                                     processor.getStateAsVar());
            processor.stateNeedsUISync.store (false, std::memory_order_relaxed);
        })
        // JS → C++: zoom menu changed — resize the editor window to match
        .withEventListener ("setWindowSize", [this](const juce::var& data)
        {
            const int w = juce::jlimit (300, 2000, (int)data["w"]);
            const int h = juce::jlimit (200, 2000, (int)data["h"]);
            setSize (w, h);
        })
        .withResourceProvider (
            [](const juce::String& url) -> std::optional<juce::WebBrowserComponent::Resource>
            {
                if (url == "/" || url.isEmpty() || url == "/index.html")
                {
                    return juce::WebBrowserComponent::Resource {
                        std::vector<std::byte> (
                            reinterpret_cast<const std::byte*> (BinaryData::index_html),
                            reinterpret_cast<const std::byte*> (BinaryData::index_html)
                                + BinaryData::index_htmlSize),
                        "text/html"
                    };
                }
                return std::nullopt;
            },
            juce::WebBrowserComponent::getResourceProviderRoot());

    webBrowser = std::make_unique<juce::WebBrowserComponent>(options);
    addAndMakeVisible (*webBrowser);

    webBrowser->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());

    setSize (1080, 960);
    setResizable (false, false);

    startTimerHz (60);
}

SwingSequencerEditor::~SwingSequencerEditor()
{
    stopTimer();
}

//==============================================================================
void SwingSequencerEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1a1a1a));
}

void SwingSequencerEditor::resized()
{
    if (webBrowser)
        webBrowser->setBounds (getLocalBounds());
}

//==============================================================================
void SwingSequencerEditor::timerCallback()
{
    if (webBrowser == nullptr) return;

    // If state was restored from a DAW project while the editor was open,
    // push it to JS now that the page is visible.
    if (processor.stateNeedsUISync.load (std::memory_order_relaxed))
    {
        webBrowser->emitEventIfBrowserIsVisible ("initialState",
                                                 processor.getStateAsVar());
        processor.stateNeedsUISync.store (false, std::memory_order_relaxed);
    }

    const auto snap = processor.getPlayheadSnapshot();

    if (snap.isPlaying)
    {
        juce::DynamicObject::Ptr obj = new juce::DynamicObject();
        obj->setProperty ("loopT", snap.loopT);
        obj->setProperty ("bpm",   snap.bpm);
        webBrowser->emitEventIfBrowserIsVisible ("playhead", juce::var (obj.get()));
    }

    if (snap.isPlaying != lastIsPlaying)
    {
        lastIsPlaying = snap.isPlaying;
        juce::DynamicObject::Ptr obj = new juce::DynamicObject();
        obj->setProperty ("isPlaying", snap.isPlaying);
        webBrowser->emitEventIfBrowserIsVisible ("transport", juce::var (obj.get()));
    }

    // Emit input-note highlight mask when it changes
    const auto masks = processor.getInputNoteMasks();
    if (masks.lo != lastInputMaskLo || masks.hi != lastInputMaskHi)
    {
        lastInputMaskLo = masks.lo;
        lastInputMaskHi = masks.hi;

        juce::Array<juce::var> active;
        for (int i = 0; i < 64; ++i)
            if (masks.lo & (1ULL << i)) active.add (i);
        for (int i = 0; i < 64; ++i)
            if (masks.hi & (1ULL << i)) active.add (i + 64);

        juce::DynamicObject::Ptr obj = new juce::DynamicObject();
        obj->setProperty ("notes", juce::var (active));
        webBrowser->emitEventIfBrowserIsVisible ("inputNotes", juce::var (obj.get()));
    }
}
