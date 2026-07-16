#include "PluginProcessor.h"
#include "PluginEditor.h"

SwingSequencerProcessor::SwingSequencerProcessor()
    : AudioProcessor (BusesProperties()
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    groups.fill (GroupParams{});
}

SwingSequencerProcessor::~SwingSequencerProcessor() {}

//==============================================================================
void SwingSequencerProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
}

void SwingSequencerProcessor::releaseResources() {}

//==============================================================================
// Swing math fully parameterized — no member reads, safe to call with local snapshots
static double computeSwing (double t, int noteIndex, int groupIdx, bool ancOff,
                             const std::array<GroupParams, 10>& grps)
{
    if (groupIdx < 0 || groupIdx > 9) return t;
    const auto& g = grps[(size_t)groupIdx];
    if (g.sw == 0.0f) return t;

    const double swNorm = g.sw / GW_REFERENCE;

    if (ancOff)
        return t + swNorm;

    const double ancT = g.anc / 100.0;
    const double d    = t - ancT;
    const double lm   = 1.0 + g.lc;
    const double rm   = 1.0 + g.rc;

    if (g.alt == 1 || g.alt == 2)
    {
        const bool isEven = (noteIndex % 2) == 0;
        const bool inward = (g.alt == 1) ? isEven : !isEven;
        const double mag  = swNorm;
        if (inward)
            return d > 0 ? t - mag * lm * (d / 0.5)
                         : t + mag * rm * (std::abs(d) / 0.5);
        else
            return d > 0 ? t + mag * rm * (d / 0.5)
                         : t - mag * lm * (std::abs(d) / 0.5);
    }

    return d < 0 ? t + swNorm * lm * (std::abs(d) / 0.5)
                 : t + swNorm * rm * (d / 0.5);
}

//==============================================================================
void SwingSequencerProcessor::processBlock (juce::AudioBuffer<float>& audio,
                                             juce::MidiBuffer& midi)
{
    audio.clear();

    // ── Capture incoming MIDI before clearing (monitor / record) ──────
    const bool doMonitor = monitorOn.load (std::memory_order_relaxed);
    const bool doRecord  = recordOn.load  (std::memory_order_relaxed);
    juce::MidiBuffer passThrough;
    if (doMonitor || doRecord)   // capture for monitor output and/or MIDI recording
    {
        uint64_t mLo = inputNoteMaskLo.load (std::memory_order_relaxed);
        uint64_t mHi = inputNoteMaskHi.load (std::memory_order_relaxed);

        for (const auto metadata : midi)
        {
            const auto msg = metadata.getMessage();
            if (msg.isNoteOn() || msg.isNoteOff())
            {
                passThrough.addEvent (msg, metadata.samplePosition);

                // Update piano-key highlight bitmask
                const int note = msg.getNoteNumber();
                if (note >= 0 && note < 128)
                {
                    const bool on = msg.isNoteOn (true);
                    if (note < 64)
                    {
                        const uint64_t bit = 1ULL << note;
                        mLo = on ? (mLo | bit) : (mLo & ~bit);
                    }
                    else
                    {
                        const uint64_t bit = 1ULL << (note - 64);
                        mHi = on ? (mHi | bit) : (mHi & ~bit);
                    }
                }
            }
        }

        inputNoteMaskLo.store (mLo, std::memory_order_relaxed);
        inputNoteMaskHi.store (mHi, std::memory_order_relaxed);
    }
    else
    {
        // When neither monitor nor record is active, clear any stale highlights
        inputNoteMaskLo.store (0, std::memory_order_relaxed);
        inputNoteMaskHi.store (0, std::memory_order_relaxed);
    }

    midi.clear();

    auto* ph = getPlayHead();
    if (!ph) return;

    const auto posOpt = ph->getPosition();
    if (!posOpt.hasValue()) return;

    const auto& pos       = *posOpt;
    const bool  isPlaying = pos.getIsPlaying();

    atomicPlaying.store (isPlaying, std::memory_order_relaxed);

    if (!isPlaying)
    {
        for (const auto m : passThrough)
            midi.addEvent (m.getMessage(), m.samplePosition);
        return;
    }

    const double bpm    = pos.getBpm().orFallback (120.0);
    const double ppqPos = pos.getPpqPosition().orFallback (0.0);
    atomicBpm.store (bpm, std::memory_order_relaxed);

    // ── Compute loop position ─────────────────────────────────────────
    // Snapshot state — tryLock; skip block rather than block audio thread
    std::vector<NoteData>       localNotes;
    std::array<GroupParams, 10> localGroups;
    int  localBars      = 2;
    bool localAnchorOff = true;
    bool localLoopSeq   = true;

    {
        const juce::SpinLock::ScopedTryLockType sl (stateLock);
        if (!sl.isLocked()) return;

        localNotes      = notes;
        localGroups     = groups;
        localBars       = bars;
        localAnchorOff  = anchorOff;
        localLoopSeq    = loopSequence.load (std::memory_order_relaxed);
    }

    const double loopLenBeats = localBars * 4.0;

    // When loop is off, stop generating MIDI after one pass
    if (!localLoopSeq && ppqPos >= loopLenBeats)
    {
        atomicLoopT.store (0.0, std::memory_order_relaxed);
        for (const auto m : passThrough)
            midi.addEvent (m.getMessage(), m.samplePosition);
        return;
    }

    const double loopT = std::fmod (ppqPos, loopLenBeats) / loopLenBeats;
    atomicLoopT.store (loopT, std::memory_order_relaxed);

    // ── Record incoming MIDI into sequence ────────────────────────────
    if (doRecord && isPlaying)
    {
        for (const auto metadata : midi)   // midi is cleared already; iterate passThrough source
            (void)metadata; // placeholder — we use the original input below
    }
    // (Record uses the pre-clear buffer — captured above as passThrough for monitor;
    //  for record we need raw input. For now, record is wired to monitor passThrough.)
    if (doRecord && isPlaying)
    {
        for (const auto metadata : passThrough)
        {
            const auto msg = metadata.getMessage();
            if (msg.isNoteOn (true))
            {
                recordingNotes[msg.getNoteNumber()] = loopT;
            }
            else if (msg.isNoteOff (false))
            {
                auto it = recordingNotes.find (msg.getNoteNumber());
                if (it != recordingNotes.end())
                {
                    double dur = loopT - it->second;
                    if (dur <= 0.0) dur += 1.0;
                    dur = juce::jlimit (0.01, 1.0, dur);
                    NoteData nd;
                    nd.t     = it->second;
                    nd.dur   = dur;
                    nd.pitch = juce::jlimit (0, 127, msg.getNoteNumber());
                    nd.vel   = juce::jlimit (1, 127, (int)msg.getVelocity());
                    nd.group = -1;
                    {
                        const juce::SpinLock::ScopedTryLockType sl (stateLock);
                        if (sl.isLocked())
                        {
                            notes.push_back (nd);
                            stateNeedsUISync.store (true, std::memory_order_relaxed);
                        }
                    }
                    recordingNotes.erase (it);
                }
            }
        }
    }

    if (localNotes.empty()) { for (const auto m : passThrough) midi.addEvent (m.getMessage(), m.samplePosition); return; }

    const double samplesPerBeat = currentSampleRate * 60.0 / bpm;
    const double samplesPerLoop = samplesPerBeat * loopLenBeats;
    const int    blockSz        = audio.getNumSamples();
    const double blockDurT      = (double)blockSz / samplesPerLoop;

    // Sort by t so alternating-mode note indices match the UI
    std::vector<std::pair<double, size_t>> sorted;
    sorted.reserve (localNotes.size());
    for (size_t i = 0; i < localNotes.size(); ++i)
        sorted.push_back ({ localNotes[i].t, i });
    std::sort (sorted.begin(), sorted.end(),
               [](const auto& a, const auto& b){ return a.first < b.first; });

    // Returns sample offset within block for event at normalized time evT,
    // or -1 if the event does not fall in this block.
    // Handles the loop-wrap case where the block straddles the 0/1 boundary,
    // which is how notes at t=0 get missed when the DAW loops back.
    auto offsetInBlock = [&](double evT) -> int
    {
        const double evNorm = evT - std::floor (evT);
        double tRel = -1.0;
        if (evNorm >= loopT && evNorm < loopT + blockDurT)
            tRel = evNorm - loopT;
        else if (loopT + blockDurT > 1.0 && evNorm < loopT + blockDurT - 1.0)
            tRel = evNorm + 1.0 - loopT;
        if (tRel < 0.0) return -1;
        return juce::jlimit (0, blockSz - 1, (int)(tRel * samplesPerLoop));
    };

    for (int si = 0; si < (int)sorted.size(); ++si)
    {
        const auto& note    = localNotes[sorted[(size_t)si].second];
        const double swungT = computeSwing (note.t, si, note.group,
                                            localAnchorOff, localGroups);

        const int onOffset = offsetInBlock (swungT);
        if (onOffset >= 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, note.pitch,
                           (juce::uint8)juce::jlimit (1, 127, note.vel)), onOffset);

        const int offOffset = offsetInBlock (swungT + note.dur);
        if (offOffset >= 0)
            midi.addEvent (juce::MidiMessage::noteOff (1, note.pitch), offOffset);
    }

    // Add monitor pass-through at end (after sequence notes)
    for (const auto m : passThrough)
        midi.addEvent (m.getMessage(), m.samplePosition);
}

//==============================================================================
void SwingSequencerProcessor::applyStateFromJS (const juce::var& state)
{
    std::vector<NoteData> newNotes;
    if (auto* arr = state["notes"].getArray())
    {
        newNotes.reserve ((size_t)arr->size());
        for (const auto& n : *arr)
        {
            NoteData nd;
            nd.t     = (double) n["t"];
            nd.dur   = (double) n["dur"];
            nd.pitch = juce::jlimit (0, 127, (int)    n["pitch"]);
            nd.vel   = juce::jlimit (1, 127, (int)    n["vel"]);
            nd.group = groupIndex (n["group"].toString());
            newNotes.push_back (nd);
        }
    }

    std::array<GroupParams, 10> newGroups;
    newGroups.fill (GroupParams{});
    const char* keys = "ABCDEFGHIJ";
    for (int i = 0; i < 10; ++i)
    {
        const juce::Identifier key (juce::String::charToString (keys[i]));
        if (state["groups"].hasProperty (key))
        {
            const juce::var g = state["groups"][key];
            newGroups[(size_t)i].sw  = (float)(double) g["sw"];
            newGroups[(size_t)i].anc = (float)(double) g["anc"];
            newGroups[(size_t)i].lc  = (float)(double) g["lc"];
            newGroups[(size_t)i].rc  = (float)(double) g["rc"];
            const juce::String alt   = g["alt"].toString();
            newGroups[(size_t)i].alt = alt == "inout" ? 1 : alt == "outin" ? 2 : 0;
        }
    }

    const int  newBars      = juce::jmax (1, (int)   state["bars"]);
    const bool newAnchorOff = (bool)                  state["anchorOff"];

    // Update atomic flags (safe without lock)
    loopSequence.store ((bool) state["loopOn"],    std::memory_order_relaxed);
    monitorOn.store    ((bool) state["monitorOn"], std::memory_order_relaxed);
    recordOn.store     ((bool) state["recordOn"],  std::memory_order_relaxed);

    {
        const juce::SpinLock::ScopedLockType sl (stateLock);
        notes     = std::move (newNotes);
        groups    = newGroups;
        bars      = newBars;
        anchorOff = newAnchorOff;
    }
}

//==============================================================================
SwingSequencerProcessor::PlayheadSnapshot SwingSequencerProcessor::getPlayheadSnapshot() const
{
    return {
        atomicLoopT.load   (std::memory_order_relaxed),
        atomicBpm.load     (std::memory_order_relaxed),
        atomicPlaying.load (std::memory_order_relaxed)
    };
}

//==============================================================================
juce::AudioProcessorEditor* SwingSequencerProcessor::createEditor()
{
    return new SwingSequencerEditor (*this);
}

//==============================================================================
void SwingSequencerProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::Array<juce::var>   noteArr;
    juce::DynamicObject::Ptr groupObj = new juce::DynamicObject();
    int  savedBars      = 2;
    bool savedAnchorOff = true;

    {
        const juce::SpinLock::ScopedLockType sl (stateLock);

        savedBars      = bars;
        savedAnchorOff = anchorOff;

        for (const auto& n : notes)
        {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty ("t",     n.t);
            obj->setProperty ("dur",   n.dur);
            obj->setProperty ("pitch", n.pitch);
            obj->setProperty ("vel",   n.vel);
            obj->setProperty ("group", n.group >= 0 && n.group < 10
                ? juce::String::charToString ('A' + n.group) : "none");
            noteArr.add (obj.get());
        }

        const char* keys = "ABCDEFGHIJ";
        for (int i = 0; i < 10; ++i)
        {
            const auto& g = groups[(size_t)i];
            juce::DynamicObject::Ptr gp = new juce::DynamicObject();
            gp->setProperty ("sw",  g.sw);
            gp->setProperty ("anc", g.anc);
            gp->setProperty ("lc",  g.lc);
            gp->setProperty ("rc",  g.rc);
            gp->setProperty ("alt", g.alt == 1 ? "inout" : g.alt == 2 ? "outin" : "");
            groupObj->setProperty (juce::String::charToString (keys[i]), gp.get());
        }
    }

    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty ("notes",     noteArr);
    root->setProperty ("groups",    groupObj.get());
    root->setProperty ("bars",      savedBars);
    root->setProperty ("anchorOff", savedAnchorOff);

    const juce::String json = juce::JSON::toString (juce::var (root.get()), true);
    dest.replaceAll (json.toUTF8(), (size_t)json.getNumBytesAsUTF8());
}

void SwingSequencerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const juce::String json (static_cast<const char*>(data), (size_t)sizeInBytes);
    const juce::var    state = juce::JSON::parse (json);
    if (state.isObject())
    {
        applyStateFromJS (state);
        stateNeedsUISync.store (true, std::memory_order_relaxed);
    }
}

juce::var SwingSequencerProcessor::getStateAsVar() const
{
    juce::Array<juce::var>   noteArr;
    juce::DynamicObject::Ptr groupObj = new juce::DynamicObject();
    int  savedBars      = 2;
    bool savedAnchorOff = true;

    {
        const juce::SpinLock::ScopedLockType sl (stateLock);
        savedBars      = bars;
        savedAnchorOff = anchorOff;

        for (const auto& n : notes)
        {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            obj->setProperty ("t",     n.t);
            obj->setProperty ("dur",   n.dur);
            obj->setProperty ("pitch", n.pitch);
            obj->setProperty ("vel",   n.vel);
            obj->setProperty ("group", n.group >= 0 && n.group < 10
                ? juce::String::charToString ('A' + n.group) : "none");
            noteArr.add (obj.get());
        }

        const char* keys = "ABCDEFGHIJ";
        for (int i = 0; i < 10; ++i)
        {
            const auto& g = groups[(size_t)i];
            juce::DynamicObject::Ptr gp = new juce::DynamicObject();
            gp->setProperty ("sw",  g.sw);
            gp->setProperty ("anc", g.anc);
            gp->setProperty ("lc",  g.lc);
            gp->setProperty ("rc",  g.rc);
            gp->setProperty ("alt", g.alt == 1 ? "inout" : g.alt == 2 ? "outin" : "");
            groupObj->setProperty (juce::String::charToString (keys[i]), gp.get());
        }
    }

    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty ("notes",     noteArr);
    root->setProperty ("groups",    groupObj.get());
    root->setProperty ("bars",      savedBars);
    root->setProperty ("anchorOff", savedAnchorOff);
    return juce::var (root.get());
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SwingSequencerProcessor();
}
