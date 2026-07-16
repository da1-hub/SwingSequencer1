#pragma once
#include <JuceHeader.h>
#include <array>
#include <map>
#include <vector>

// Reference grid width matching the UI prototype (pixels)
static constexpr double GW_REFERENCE = 602.0;

// Maps group letter A-J to index 0-9; returns -1 for "none"
static inline int groupIndex(const juce::String& g)
{
    if (g.isEmpty() || g == "none") return -1;
    return (int)(g[0] - 'A');
}

struct NoteData
{
    double t    = 0.0;   // normalized start time [0..1]
    double dur  = 0.0;   // normalized duration   [0..1]
    int    pitch = 60;
    int    vel   = 100;
    int    group = -1;   // -1 = none, 0=A .. 9=J
};

struct GroupParams
{
    float sw  = 0.0f;   // swing displacement -60..+60 (px in reference space)
    float anc = 50.0f;  // anchor 0..100 (% of loop width)
    float lc  = 0.0f;   // left curve -4..+4
    float rc  = 0.0f;   // right curve -4..+4
    int   alt = 0;      // 0=none, 1=inout, 2=outin
};

//==============================================================================
class SwingSequencerProcessor : public juce::AudioProcessor
{
public:
    SwingSequencerProcessor();
    ~SwingSequencerProcessor() override;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==========================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SAS ONE"; }
    bool   acceptsMidi()  const override { return true;  }
    bool   producesMidi() const override { return true;  }
    bool   isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int  getNumPrograms()    override { return 1; }
    int  getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& dest) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==========================================================================
    // Called from PluginEditor on the message thread when JS sends state update
    void applyStateFromJS (const juce::var& state);

    // Called by editor when JS page finishes loading — pushes saved state to UI
    juce::var getStateAsVar() const;
    std::atomic<bool> stateNeedsUISync { false };

    // For the editor timer to read current playhead position safely
    struct PlayheadSnapshot
    {
        double loopT    = 0.0;
        double bpm      = 120.0;
        bool   isPlaying = false;
    };
    PlayheadSnapshot getPlayheadSnapshot() const;

    // Input note highlight masks — written on audio thread, read by editor timer
    // Two 64-bit masks cover all 128 MIDI notes (lo = 0-63, hi = 64-127)
    struct InputNoteMasks { uint64_t lo = 0, hi = 0; };
    InputNoteMasks getInputNoteMasks() const noexcept
    {
        return { inputNoteMaskLo.load (std::memory_order_relaxed),
                 inputNoteMaskHi.load (std::memory_order_relaxed) };
    }

private:
    // Swing math — normalized time domain
    double applySwing (double t, int groupIdx, int noteIndex) const;

    // State protected by stateLock
    mutable juce::SpinLock stateLock;
    std::vector<NoteData>      notes;
    std::array<GroupParams, 10> groups;
    int  bars      = 2;
    bool anchorOff = true;

    // Playhead snapshot written by audio thread, read by editor timer
    std::atomic<double> atomicLoopT    { 0.0 };
    std::atomic<double> atomicBpm      { 120.0 };
    std::atomic<bool>   atomicPlaying  { false };

    // UI-controlled flags (set from message thread, read on audio thread)
    std::atomic<bool>   loopSequence   { true  };  // false = play once then stop
    std::atomic<bool>   monitorOn      { false };  // pass incoming MIDI through
    std::atomic<bool>   recordOn       { false };  // record incoming MIDI notes

    // Tracks which notes are currently sounding to send note-offs
    struct ActiveNote { int pitch; int channel; };
    std::vector<ActiveNote> activeNotes;

    // For MIDI record: maps pitch → loopT at NoteOn (audio thread only)
    std::map<int, double> recordingNotes;

    // Bitmasks for currently-held input notes (for piano key highlight in UI)
    std::atomic<uint64_t> inputNoteMaskLo { 0 };  // MIDI notes 0-63
    std::atomic<uint64_t> inputNoteMaskHi { 0 };  // MIDI notes 64-127

    double currentSampleRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SwingSequencerProcessor)
};
