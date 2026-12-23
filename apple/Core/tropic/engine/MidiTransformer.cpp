#include "MidiTransformer.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace solstice::synth
{
namespace
{
constexpr std::array<int, 7> major {{0, 2, 4, 5, 7, 9, 11}};
constexpr std::array<int, 7> minor {{0, 2, 3, 5, 7, 8, 10}};

// Scale steps above the held degree, in ChordShape order. A 9th or 11th adds one tone to the triad.
struct ShapeSteps
{
    std::size_t count;
    std::array<int, 3> steps;
};
constexpr std::array<ShapeSteps, 8> shapeSteps {{
    {0, {}}, {1, {{4}}}, {2, {{2, 4}}}, {2, {{3, 4}}},
    {3, {{2, 4, 5}}}, {3, {{2, 4, 6}}}, {3, {{2, 4, 8}}}, {3, {{2, 4, 10}}}
}};

int scalePitch (int index, const SmartChordConfig& config)
{
    const auto& intervals = config.scale == PerformanceScale::Major ? major : minor;
    return config.root + intervals[static_cast<std::size_t> (index % 7)] + 12 * (index / 7);
}

int wrap (int value)
{
    return (value % 12 + 12) % 12;
}

std::uint32_t randomNext (std::uint32_t& state)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

std::uint8_t streamIndex (std::uint8_t stream)
{
    return static_cast<std::uint8_t> (std::min<std::size_t> (stream, 31));
}

int tunedPitch (const int pitch, const int tuningCents) noexcept
{
    return 100 * pitch + tuningCents;
}
}

TuningSettings makeTuningSettings (
    const TuningMode mode, const int tonic, const std::uint64_t modeRevision) noexcept
{
    return makeTuningSettings (
        mode, MaqamProfile::RastUpperRast, tonic, modeRevision);
}

TuningSettings makeTuningSettings (
    const TuningMode mode, const MaqamProfile profile, const int tonic,
    const std::uint64_t modeRevision) noexcept
{
    TuningSettings settings;
    settings.mode = mode;
    settings.profile = profile;
    settings.tonic = tonic;
    settings.modeRevision = modeRevision;
    if (mode != TuningMode::Maqam || tonic < 0 || tonic >= 12)
        return settings;
    if (profile == MaqamProfile::RastUpperRast)
    {
        settings.cents[static_cast<std::size_t> ((tonic + 4) % 12)] = -50;
        settings.cents[static_cast<std::size_t> ((tonic + 11) % 12)] = -50;
    }
    else if (profile == MaqamProfile::BayatiNahawand)
        settings.cents[static_cast<std::size_t> ((tonic + 2) % 12)] = -50;
    return settings;
}

bool validTuningSettings (const TuningSettings& settings) noexcept
{
    if (settings.mode != TuningMode::Standard
        && settings.mode != TuningMode::QuarterToneKeys
        && settings.mode != TuningMode::Maqam)
        return false;
    if ((settings.profile != MaqamProfile::RastUpperRast
         && settings.profile != MaqamProfile::BayatiNahawand)
        || settings.tonic < 0 || settings.tonic >= 12)
        return false;
    return settings.cents == makeTuningSettings (
        settings.mode, settings.profile, settings.tonic,
        settings.modeRevision).cents;
}

bool sameTuningSettings (
    const TuningSettings& a, const TuningSettings& b) noexcept
{
    return a.mode == b.mode && a.profile == b.profile
        && a.tonic == b.tonic && a.modeRevision == b.modeRevision
        && a.cents == b.cents;
}

bool validPerformanceConfig (const PerformanceConfig& config) noexcept
{
    const auto& chords = config.chords;
    if (chords.root < 0 || chords.root > 11 || (chords.scale != PerformanceScale::Major
        && chords.scale != PerformanceScale::Minor) || chords.strum < -100 || chords.strum > 100
        || chords.subdivision < 0 || chords.subdivision >= static_cast<int> (performanceDivisions.size())
        || config.patternId < 0 || config.patternId > 255
        || config.swing < 0 || config.swing > 100 || config.freeBeatMs < 50 || config.freeBeatMs > 2000
        || (config.arpStart != ArpStart::KeyPress && config.arpStart != ArpStart::DawGrid))
        return false;
    for (const auto shape : chords.shapes)
        if (shape < ChordShape::Off || shape > ChordShape::Eleventh)
            return false;
    for (const auto& layer : config.layers)
    {
        if (layer.hits < 0 || layer.hits > 24 || layer.offset < 0 || layer.offset > 23
            || layer.octaves < 1 || layer.octaves > 4 || layer.gate < 1 || layer.gate > 100
            || layer.feel < ArpFeel::Straight || layer.feel > ArpFeel::Triplet
            || layer.order < ArpOrder::AsPlayed || layer.order > ArpOrder::Random)
            return false;
        if (layer.fineSubdivision >= 0)
        {
            if (layer.fineSubdivision >= static_cast<int> (performanceDivisions.size()))
                return false;
        }
        else if (layer.fineSubdivision != -1 || (layer.rate != 1 && layer.rate != 2 && layer.rate != 4
            && layer.rate != 8 && layer.rate != 16 && layer.rate != 32 && layer.rate != 64 && layer.rate != 128))
            return false;
    }
    for (std::size_t row = 0; row < config.pads.size(); ++row)
        if (! validPerformancePad (config.pads[row], row))
            return false;
    return true;
}

BeatDivision performanceDivision (const ArpLayer& layer) noexcept
{
    if (layer.fineSubdivision >= 0 && layer.fineSubdivision < static_cast<int> (performanceDivisions.size()))
        return performanceDivisions[static_cast<std::size_t> (layer.fineSubdivision)];
    if (layer.rate != 1 && layer.rate != 2 && layer.rate != 4 && layer.rate != 8 && layer.rate != 16
        && layer.rate != 32 && layer.rate != 64 && layer.rate != 128)
        return {1, 2};
    const int numerator = layer.feel == ArpFeel::Dotted ? 3 : layer.feel == ArpFeel::Triplet ? 2 : 1;
    const int denominator = layer.feel == ArpFeel::Dotted ? 2 : layer.feel == ArpFeel::Triplet ? 3 : 1;
    const int n = 4 * numerator, d = layer.rate * denominator;
    const int gcd = std::gcd (n, d);
    return {n / gcd, d / gcd};
}

bool samePerformanceConfig (const PerformanceConfig& a, const PerformanceConfig& b) noexcept
{
    const auto& x = a.chords;
    const auto& y = b.chords;
    if (x.enabled != y.enabled || x.root != y.root || x.scale != y.scale || x.shapes != y.shapes
        || x.bass != y.bass || x.invert != y.invert || x.strum != y.strum
        || x.subdivision != y.subdivision || a.arpeggiator != b.arpeggiator || a.patternId != b.patternId || a.swing != b.swing
        || a.hold != b.hold || a.sync != b.sync || a.freeBeatMs != b.freeBeatMs || a.arpStart != b.arpStart
        || a.audioEffects != b.audioEffects)
        return false;
    for (std::size_t i = 0; i < a.pads.size(); ++i)
    {
        const auto& l = a.pads[i];
        const auto& r = b.pads[i];
        if (l.effect != r.effect || l.x != r.x || l.y != r.y || l.hold != r.hold || l.contact != r.contact)
            return false;
    }
    for (std::size_t i = 0; i < a.layers.size(); ++i)
    {
        const auto& l = a.layers[i];
        const auto& r = b.layers[i];
        if (l.hits != r.hits || l.offset != r.offset || l.rate != r.rate || l.feel != r.feel
            || l.fineSubdivision != r.fineSubdivision || l.octaves != r.octaves
            || l.order != r.order || l.gate != r.gate)
            return false;
    }
    return true;
}

bool MidiTransformer::gesture (const MidiEvent& event) noexcept
{
    return (event.type == MidiEvent::Type::PitchBend && event.value >= 0 && event.value <= 16383)
        || (event.type == MidiEvent::Type::ControlChange && event.controller == 74
            && event.value >= 0 && event.value <= 127)
        || (event.type == MidiEvent::Type::ChannelPressure && event.value >= 0 && event.value <= 127);
}

void MidiTransformer::rememberGesture (const MidiEvent& event) noexcept
{
    auto& state = gestures[event.local ? 1 : 0][static_cast<std::size_t> (event.channel - 1)];
    const auto set = [&] (Gesture& target)
    {
        if (event.type == MidiEvent::Type::PitchBend) { target.bend = event.value; target.hasBend = true; }
        if (event.type == MidiEvent::Type::ControlChange) { target.slide = event.value; target.hasSlide = true; }
        if (event.type == MidiEvent::Type::ChannelPressure) { target.pressure = event.value; target.hasPressure = true; }
    };
    set (state);
    for (auto& key : keys)
        if (key.active && key.held && key.channel == event.channel && key.local == event.local)
            set (key.gesture);
}

void MidiTransformer::reset() noexcept
{
    keys = {};
    tones = {};
    clocks = {};
    gestures = {};
    nextKey = 0;
    nextStrike = 0;
    limit = false;
}

void MidiTransformer::adoptFrom (const MidiTransformer& previous) noexcept
{
    if (rate == previous.rate)
    {
        *this = previous;
    }
}

void MidiTransformer::beginBlock (double sampleRate, double newTempo, const PerformanceConfig& value,
                                  std::uint64_t frameNumber) noexcept
{
    beginBlockImpl (sampleRate, newTempo, value, {}, frameNumber, {+[] (void*, const MidiEvent&) {}, nullptr});
}

bool MidiTransformer::gridStart() const noexcept
{
    return config.arpStart == ArpStart::DawGrid && config.sync && transport.playing && std::isfinite (transport.ppq);
}

void MidiTransformer::alignToGrid (Clock& clock) noexcept
{
    if (! gridStart())
        return;
    const auto division = performanceDivision (clock.settings);
    const auto interval = static_cast<long double> (division.numerator) / division.denominator;
    const auto perBeat = static_cast<long double> (rate) * 60.0L / tempo;
    const auto beat = static_cast<long double> (transport.ppq)
        + static_cast<long double> (now - blockStart) / perBeat;
    clock.grid = true;
    clock.gridBeat = std::ceil (beat / interval - 1.0e-9L) * interval;
    placeOnGrid (clock);
}

void MidiTransformer::placeOnGrid (Clock& clock) noexcept
{
    // The host PPQ carries rounding, so a key on a line keeps that line.
    const auto perBeat = static_cast<long double> (rate) * 60.0L / tempo;
    const auto offset = std::ceil ((clock.gridBeat - static_cast<long double> (transport.ppq)) * perBeat - 1.0e-6L);
    const auto planned = static_cast<std::int64_t> (blockStart) + static_cast<std::int64_t> (std::max (0.0L, offset));
    clock.start = std::max (planned, static_cast<std::int64_t> (now));
    clock.anchor = clock.start;
}

void MidiTransformer::beginBlockImpl (double sampleRate, double newTempo, const PerformanceConfig& value,
                                      const PerformanceTransport& hostTransport, std::uint64_t frameNumber,
                                      Emit emit) noexcept
{
    transport = hostTransport;
    const bool initialized = nextKey != 0 || now != 0 || blockStart != 0 || frameNumber != 0
        || active() || std::any_of (keys.begin(), keys.end(), [] (const Key& key) { return key.active; });
    if (sampleRate > 0.0 && sampleRate <= 384000.0 && std::isfinite (sampleRate))
        rate = sampleRate;
    const double targetTempo = std::isfinite (newTempo) && newTempo > 0.0 ? newTempo : 120.0;
    const auto old = config;
    if (validPerformanceConfig (value))
        config = value;
    const bool change = ! samePerformanceConfig (old, config);
    const bool chordChange = old.chords.enabled != config.chords.enabled || (config.chords.enabled
        && (old.chords.root != config.chords.root || old.chords.scale != config.chords.scale
            || old.chords.shapes != config.chords.shapes || old.chords.bass != config.chords.bass
            || old.chords.invert != config.chords.invert));
    now = frameNumber;
    blockStart = frameNumber;
    const bool switchTool = old.arpeggiator != config.arpeggiator || chordChange;
    if (change && switchTool)
    {
        if (! old.chords.enabled && ! old.arpeggiator)
            for (const auto& key : keys)
                if (key.active)
                {
                    MidiEvent off;
                    off.type = MidiEvent::Type::NoteOff;
                    off.note = key.note;
                    off.velocity = 0;
                    off.channel = key.channel;
                    off.local = key.local;
                    off.stream = key.stream;
                    off.tuningCents = key.outputTuningCents (key.note);
                    emit (off);
                }
        for (auto& tone : tones)
            if (tone.active)
                release (tone, 0, emit);
        for (auto& stream : clocks)
            for (auto& clock : stream)
                releaseClock (clock, 0, emit);
        tones = {};
        clocks = {};
        for (auto& key : keys)
            if (key.active)
            {
                key.frame = now;
                if (old.arpeggiator && ! config.arpeggiator && ! key.held)
                    key = {};
            }
        if (initialized)
            rebuild (emit);
    }
    if (change && ! config.arpeggiator && config.chords.enabled
        && (old.chords.subdivision != config.chords.subdivision || old.chords.strum != config.chords.strum))
        for (auto& tone : tones)
            if (tone.active && tone.pending)
                if (const auto* key = owner (tone))
                    schedule (tone, *key);
    if (change && old.hold && ! config.hold)
    {
        for (auto& key : keys)
            if (key.active && ! key.held)
                key = {};
        for (auto& stream : clocks)
            for (auto& clock : stream)
                if (clock.gate && ! retainClock (clock))
                    releaseClock (clock, 0, emit);
        for (std::size_t stream = 0; stream < clocks.size(); ++stream)
            stopEmpty (stream, emit);
    }
    if (change && config.arpeggiator)
    {
        bool added = false;
        for (auto& stream : clocks)
            for (std::size_t layer = 0; layer < stream.size(); ++layer)
                if (config.layers[layer].hits == 0)
                    releaseClock (stream[layer], 0, emit);
                else if (old.layers[layer].hits == 0)
                    added = true;
        if (added)
            rebuild (emit);
    }
    if ((config.sync && targetTempo != tempo) || old.sync != config.sync
        || (! config.sync && old.freeBeatMs != config.freeBeatMs))
    {
        for (auto& stream : clocks)
            for (auto& clock : stream)
                if (clock.running)
                {
                    const auto planned = clock.start;
                    const auto elapsed = std::max (0.0L, static_cast<long double> (static_cast<std::int64_t> (frameNumber) - clock.start));
                    const auto fraction = elapsed / clock.duration;
                    const auto oldTempo = tempo;
                    tempo = targetTempo;
                    clock.duration = duration (clock.settings, clock.step, clock.swing);
                    tempo = oldTempo;
                    if (static_cast<std::int64_t> (frameNumber) >= stepDeadline (clock) && clock.started)
                    {
                        clock.boundary = true;
                        clock.start = static_cast<std::int64_t> (frameNumber);
                    }
                    else
                        clock.start = static_cast<std::int64_t> (frameNumber) - static_cast<std::int64_t> (fraction * clock.duration);
                    clock.anchor = clock.start;
                    clock.anchorStep = clock.step;
                    const auto division = performanceDivision (clock.settings);
                    const auto beat = config.sync ? 60.0L / targetTempo : static_cast<long double> (config.freeBeatMs) / 1000.0L;
                    clock.base = static_cast<long double> (rate) * beat * division.numerator / division.denominator;
                    // A clock before its first strike keeps its planned start. The grid pass below moves it.
                    if (! clock.started)
                        clock.start = clock.anchor = planned;
                }
    }
    tempo = targetTempo;
    for (auto& stream : clocks)
        for (auto& clock : stream)
        {
            if (! clock.running || clock.started || ! clock.grid)
                continue;
            if (! gridStart())
            {
                clock.grid = false;
                clock.start = clock.anchor = static_cast<std::int64_t> (now);
                continue;
            }
            const auto division = performanceDivision (clock.settings);
            const auto interval = static_cast<long double> (division.numerator) / division.denominator;
            const auto ppq = static_cast<long double> (transport.ppq);
            const auto sample = tempo / (static_cast<long double> (rate) * 60.0L);
            // Place the start again from the current beat, also when the old start is this sample.
            // A jump of the DAW position takes the next line after the new position.
            if (ppq > clock.gridBeat + sample || clock.gridBeat - ppq > interval + 1.0e-9L)
                clock.gridBeat = std::ceil (ppq / interval - 1.0e-9L) * interval;
            placeOnGrid (clock);
        }
}

void MidiTransformer::inputImpl (const MidiEvent& event, Emit emit) noexcept
{
    if (event.type == MidiEvent::Type::Reset) { reset(); emit (event); return; }
    if (event.type == MidiEvent::Type::MidiOverflow)
    {
        clearOrigin (event.local, emit);
        limit = true;
        emit (event);
        return;
    }
    if (event.channel < 1 || event.channel > 16)
        return;
    now = blockStart + event.sampleOffset;
    if (event.type == MidiEvent::Type::NoteOn && event.velocity == 0)
    {
        auto off = event;
        off.type = MidiEvent::Type::NoteOff;
        if (active())
            inputImpl (off, emit);
        else
        {
            mirror (off);
            emit (event);
        }
        return;
    }
    if (event.type == MidiEvent::Type::NoteOn || event.type == MidiEvent::Type::NoteOff)
    {
        if (event.note < 0 || event.note > 127 || event.velocity < 0 || event.velocity > 127)
            return;
        if (active())
            keyEvent (event, emit);
        else
        {
            mirror (event);
            emit (event);
        }
        return;
    }
    if (event.type == MidiEvent::Type::AllNotesOff || event.type == MidiEvent::Type::AllSoundOff)
    {
        if (active())
            clearChannel (event, emit);
        else
        {
            for (auto& key : keys)
                if (key.active && key.channel == event.channel && key.local == event.local)
                    key = {};
            emit (event);
        }
        return;
    }
    if (gesture (event))
    {
        rememberGesture (event);
        emit (event);
    }
}

std::size_t MidiTransformer::keyIndex (const MidiEvent& event) const noexcept
{
    for (std::size_t i = 0; i < keys.size(); ++i)
        if (keys[i].active && keys[i].local == event.local && keys[i].stream == streamIndex (event.stream)
            && keys[i].channel == event.channel && keys[i].note == event.note)
            return i;
    return keys.size();
}

void MidiTransformer::mirror (const MidiEvent& event) noexcept
{
    auto index = keyIndex (event);
    if (event.type == MidiEvent::Type::NoteOff)
    {
        if (index < keys.size())
            keys[index] = {};
        return;
    }
    if (index == keys.size())
    {
        for (std::size_t i = 0; i < keys.size(); ++i)
            if (! keys[i].active) { index = i; break; }
        if (index == keys.size())
        {
            index = 0;
            for (std::size_t i = 1; i < keys.size(); ++i)
                if (keys[i].serial < keys[index].serial)
                    index = i;
        }
    }
    auto& key = keys[index];
    key = {};
    key.active = key.held = true;
    key.local = event.local;
    key.channel = event.channel;
    key.note = event.note;
    key.stream = streamIndex (event.stream);
    key.velocity = event.velocity;
    key.tuningCents = event.tuningCents;
    key.hasTuningTable = event.hasTuningTable;
    key.tuningCentsTable = event.tuningCentsTable;
    key.frame = now;
    key.serial = ++nextKey;
    key.gesture = gestures[event.local ? 1 : 0][static_cast<std::size_t> (event.channel - 1)];
}

bool MidiTransformer::hasKeys (std::size_t stream) const noexcept
{
    return std::any_of (keys.begin(), keys.end(), [stream] (const Key& key)
        { return key.active && key.stream == stream; });
}

bool MidiTransformer::retainClock (Clock& clock, std::size_t excluded) noexcept
{
    const Key* found = nullptr;
    for (std::size_t i = 0; i < keys.size(); ++i)
    {
        const auto& key = keys[i];
        if (i == excluded || ! key.active || key.channel != clock.channel || key.local != clock.local)
            continue;
        for (std::size_t pitch = 0; pitch < key.count; ++pitch)
            for (int octave = 0; octave < config.layers[clock.layer].octaves; ++octave)
                if (key.pitches[pitch] + 12 * octave == clock.pitch
                    && key.outputTuningCents (key.pitches[pitch] + 12 * octave)
                        == clock.tuningCents
                    && (found == nullptr || key.serial < found->serial))
                    found = &key;
    }
    if (found == nullptr)
        return false;
    clock.owner = found->serial;
    return true;
}

void MidiTransformer::pitches (Key& key) noexcept
{
    key.count = 0;
    const auto add = [&] (int pitch)
    {
        if (pitch >= 0 && pitch <= 127 && key.count < key.pitches.size())
            key.pitches[key.count++] = pitch;
    };
    if (! config.chords.enabled)
    {
        add (key.note);
        return;
    }
    const int degree = (key.note - config.chords.root) % 12;
    const auto& intervals = config.chords.scale == PerformanceScale::Major ? major : minor;
    int index = -1;
    for (std::size_t i = 0; i < intervals.size(); ++i)
        if (wrap (degree) == intervals[i]) { index = static_cast<int> (i); break; }
    if (index < 0 || config.chords.shapes[static_cast<std::size_t> (index)] == ChordShape::Off)
    {
        add (key.note);
        return;
    }
    const auto shape = config.chords.shapes[static_cast<std::size_t> (index)];
    const auto& steps = shapeSteps[static_cast<std::size_t> (shape)];
    if (config.chords.bass)
        add (key.note - 12);
    add (key.note);
    for (std::size_t step = 0; step < steps.count; ++step)
        add (key.note + scalePitch (index + steps.steps[step], config.chords) - scalePitch (index, config.chords));
    // Auto Invert keeps its Triad scope. The live evidence covers only root-position voicings of the other shapes.
    if (config.chords.invert && shape == ChordShape::Triad)
    {
        int best = 0, distance = 10000;
        const auto start = config.chords.bass && key.note >= 12 ? 1U : 0U;
        const auto base = key.pitches;
        const auto count = key.count;
        const Key* preceding = nullptr;
        for (std::size_t i = 0; i < keys.size(); ++i)
        {
            const auto& previous = keys[i];
            if (! previous.active || previous.stream != key.stream || previous.channel != key.channel
                || previous.local != key.local || previous.serial >= key.serial)
                continue;
            if (preceding == nullptr || previous.serial > preceding->serial)
                preceding = &previous;
        }
        if (preceding != nullptr)
        {
            auto previous = preceding->pitches;
            for (std::size_t i = 1; i < preceding->count; ++i)
                for (auto j = i; j > 0 && previous[j] < previous[j - 1]; --j)
                    std::swap (previous[j], previous[j - 1]);
            for (int inversion = 0; inversion < 3; ++inversion)
            {
                int sum = 0;
                std::array<int, 4> candidate {};
                std::size_t available = 0;
                for (std::size_t tone = start; tone < count; ++tone)
                {
                    const auto position = start + (tone - start + inversion) % (count - start);
                    int pitch = base[position];
                    if (position < tone)
                        pitch += 12;
                    if (pitch <= 127)
                        candidate[available++] = pitch;
                }
                for (std::size_t i = 1; i < available; ++i)
                    for (auto j = i; j > 0 && candidate[j] < candidate[j - 1]; --j)
                        std::swap (candidate[j], candidate[j - 1]);
                const auto matches = std::min (available, preceding->count - (preceding->count > 3 ? 1U : 0U));
                for (std::size_t tone = 0; tone < matches; ++tone)
                    sum += std::abs (candidate[tone] - previous[tone + (preceding->count > 3 ? 1U : 0U)]);
                if (sum < distance) { distance = sum; best = inversion; }
            }
        }
        if (best > 0)
        {
            for (std::size_t tone = start; tone < count; ++tone)
            {
                const auto position = start + (tone - start + best) % (count - start);
                key.pitches[tone] = base[position] + (position < tone ? 12 : 0);
            }
        }
    }
    std::size_t valid = 0;
    for (std::size_t i = 0; i < key.count; ++i)
        if (key.pitches[i] >= 0 && key.pitches[i] <= 127)
            key.pitches[valid++] = key.pitches[i];
    key.count = valid;
}

const MidiTransformer::Key* MidiTransformer::owner (const Tone& tone) const noexcept
{
    const Key* found = nullptr;
    for (std::size_t i = 0; i < keys.size(); ++i)
        if ((tone.owners & (1U << i)) != 0 && keys[i].active
            && (found == nullptr || keys[i].serial < found->serial))
            found = &keys[i];
    return found;
}

void MidiTransformer::schedule (Tone& tone, const Key& key) noexcept
{
    if (config.chords.strum == 0)
    {
        tone.deadline = key.frame;
        return;
    }
    std::array<int, 4> sorted {};
    std::size_t count = 0;
    for (std::size_t i = 0; i < key.count; ++i)
        if (key.pitches[i] >= 0 && key.pitches[i] <= 127)
            sorted[count++] = tunedPitch (
                key.pitches[i], key.outputTuningCents (key.pitches[i]));
    for (std::size_t i = 1; i < count; ++i)
        for (auto j = i; j > 0 && sorted[j] < sorted[j - 1]; --j)
            std::swap (sorted[j], sorted[j - 1]);
    std::size_t position = 0;
    for (std::size_t i = 0; i < count; ++i)
        if (sorted[i] == tunedPitch (tone.pitch, tone.tuningCents))
            position = config.chords.strum < 0 ? count - 1 - i : i;
    const auto division = performanceDivisions[static_cast<std::size_t> (config.chords.subdivision)];
    const auto beat = config.sync ? 60.0L / tempo : static_cast<long double> (config.freeBeatMs) / 1000.0L;
    const auto gap = static_cast<long double> (rate) * beat * division.numerator / division.denominator
        * std::abs (config.chords.strum) / 100.0L;
    tone.deadline = static_cast<std::uint64_t> (deadline (static_cast<std::int64_t> (key.frame), gap * position));
}

std::int64_t MidiTransformer::deadline (std::int64_t start, long double span) noexcept
{
    return start + static_cast<std::int64_t> (std::ceil (std::max (0.0L, span) - 1.0e-9L));
}

void MidiTransformer::emitGesture (const Key& key, std::uint64_t serial, int layer, Emit emit) noexcept
{
    const auto send = [&] (MidiEvent::Type type, int value, int controller = 0)
    {
        MidiEvent event;
        event.type = type;
        event.sampleOffset = now - blockStart;
        event.channel = key.channel;
        event.local = key.local;
        event.stream = key.stream;
        event.value = value;
        event.controller = controller;
        event.performanceSerial = serial;
        event.performanceLayer = static_cast<std::int8_t> (layer);
        emit (event);
    };
    if (key.gesture.hasBend) send (MidiEvent::Type::PitchBend, key.gesture.bend);
    if (key.gesture.hasSlide) send (MidiEvent::Type::ControlChange, key.gesture.slide, 74);
    if (key.gesture.hasPressure) send (MidiEvent::Type::ChannelPressure, key.gesture.pressure);
}

void MidiTransformer::strike (Tone& tone, const Key& key, int layer, Emit emit) noexcept
{
    tone.serial = (1ULL << 63) | ++nextStrike;
    MidiEvent event;
    event.type = MidiEvent::Type::NoteOn;
    event.sampleOffset = now - blockStart;
    event.note = tone.pitch;
    event.velocity = key.velocity;
    event.channel = key.channel;
    event.local = key.local;
    event.stream = key.stream;
    event.performanceSerial = tone.serial;
    event.performanceLayer = static_cast<std::int8_t> (layer);
    tone.tuningCents = key.outputTuningCents (tone.pitch);
    event.tuningCents = tone.tuningCents;
    emit (event);
    emitGesture (key, tone.serial, layer, emit);
}

void MidiTransformer::release (const Tone& tone, int velocity, Emit emit) noexcept
{
    if (! tone.active || tone.serial == 0)
        return;
    MidiEvent event;
    event.type = MidiEvent::Type::NoteOff;
    event.sampleOffset = now - blockStart;
    event.note = tone.pitch;
    event.velocity = velocity;
    event.channel = tone.channel;
    event.local = tone.local;
    event.stream = tone.stream;
    event.performanceSerial = tone.serial;
    event.tuningCents = tone.tuningCents;
    emit (event);
}

void MidiTransformer::releaseClock (Clock& clock, int velocity, Emit emit) noexcept
{
    if (! clock.gate)
        return;
    MidiEvent event;
    event.type = MidiEvent::Type::NoteOff;
    event.sampleOffset = now - blockStart;
    event.note = clock.pitch;
    event.velocity = velocity;
    event.channel = clock.channel;
    event.local = clock.local;
    event.stream = clock.stream;
    event.performanceSerial = clock.serial;
    event.performanceLayer = clock.layer;
    event.tuningCents = clock.tuningCents;
    emit (event);
    clock.gate = false;
}

void MidiTransformer::rebuild (Emit emit) noexcept
{
    for (auto& key : keys)
        if (key.active)
        {
            pitches (key);
            if (! active())
            {
                MidiEvent event;
                event.type = MidiEvent::Type::NoteOn;
                event.sampleOffset = now - blockStart;
                event.note = key.note;
                event.velocity = key.velocity;
                event.channel = key.channel;
                event.local = key.local;
                event.stream = key.stream;
                event.tuningCents = key.outputTuningCents (key.note);
                emit (event);
            }
            else if (! config.arpeggiator)
            {
                for (std::size_t i = 0; i < key.count; ++i)
                {
                    const auto pitch = key.pitches[i];
                    Tone* tone = nullptr;
                    for (auto& candidate : tones)
                        if (candidate.active && candidate.pitch == pitch && candidate.channel == key.channel
                            && candidate.local == key.local && candidate.stream == key.stream
                            && candidate.tuningCents == key.outputTuningCents (pitch))
                        { tone = &candidate; break; }
                    if (tone == nullptr)
                        for (auto& candidate : tones)
                            if (! candidate.active) { tone = &candidate; break; }
                    if (tone == nullptr) { limit = true; continue; }
                    if (! tone->active)
                    {
                        *tone = {};
                        tone->active = true;
                        tone->pending = true;
                        tone->pitch = pitch;
                        tone->channel = key.channel;
                        tone->local = key.local;
                        tone->stream = key.stream;
                        tone->tuningCents = key.outputTuningCents (pitch);
                    }
                    const auto index = static_cast<std::size_t> (&key - keys.data());
                    tone->owners |= static_cast<std::uint16_t> (1U << index);
                    if (const auto* first = owner (*tone))
                        schedule (*tone, *first);
                }
            }
            else if (key.held)
            {
                auto& stream = clocks[key.stream];
                for (std::size_t layer = 0; layer < stream.size(); ++layer)
                    if (! stream[layer].running)
                    {
                        auto& clock = stream[layer];
                        clock = {};
                        clock.running = true;
                        clock.start = static_cast<std::int64_t> (now);
                        clock.anchor = clock.start;
                        clock.layer = static_cast<std::int8_t> (layer);
                        clock.settings = config.layers[layer];
                        clock.swing = config.swing;
                        clock.duration = duration (clock.settings, 0, clock.swing);
                        const auto division = performanceDivision (clock.settings);
                        const auto beat = config.sync ? 60.0L / tempo : static_cast<long double> (config.freeBeatMs) / 1000.0L;
                        clock.base = static_cast<long double> (rate) * beat * division.numerator / division.denominator;
                        clock.random = 0x9E3779B9U ^ static_cast<std::uint32_t> ((key.stream + 1) * 97 + layer);
                        alignToGrid (clock);
                    }
            }
        }
    for (auto& tone : tones)
        if (tone.active && tone.pending && tone.deadline <= now)
            if (const auto* key = owner (tone))
            {
                tone.pending = false;
                strike (tone, *key, -1, emit);
            }
}

void MidiTransformer::keyEvent (const MidiEvent& event, Emit emit) noexcept
{
    auto index = keyIndex (event);
    if (event.type == MidiEvent::Type::NoteOff)
    {
        if (index == keys.size())
            return;
        auto& key = keys[index];
        if (config.arpeggiator && config.hold)
        {
            key.held = false;
            return;
        }
        for (auto& tone : tones)
            if (tone.active && (tone.owners & (1U << index)) != 0)
            {
                tone.owners &= static_cast<std::uint16_t> (~(1U << index));
                if (tone.owners == 0)
                {
                    release (tone, event.velocity, emit);
                    tone = {};
                }
                else if (tone.pending)
                    if (const auto* remaining = owner (tone))
                        schedule (tone, *remaining);
            }
        if (config.arpeggiator)
        {
            for (auto& clock : clocks[key.stream])
                if (clock.gate && clock.owner == key.serial)
                    if (! retainClock (clock, index))
                        releaseClock (clock, event.velocity, emit);
            key = {};
            stopEmpty (streamIndex (event.stream), emit);
        }
        else
            key = {};
        if (! hasKeys (streamIndex (event.stream)))
        {
            const bool channelHeld = std::any_of (keys.begin(), keys.end(), [&] (const Key& candidate)
                { return candidate.active && candidate.channel == event.channel && candidate.local == event.local; });
            if (! channelHeld)
                gestures[event.local ? 1 : 0][static_cast<std::size_t> (event.channel - 1)] = {};
        }
        return;
    }
    if (index < keys.size())
    {
        auto& key = keys[index];
        for (auto& tone : tones)
            if (tone.active && (tone.owners & (1U << index)) != 0)
            {
                tone.owners &= static_cast<std::uint16_t> (~(1U << index));
                if (tone.owners == 0) { release (tone, 0, emit); tone = {}; }
                else if (tone.pending)
                    if (const auto* remaining = owner (tone))
                        schedule (tone, *remaining);
            }
        if (config.arpeggiator)
            for (auto& clock : clocks[key.stream])
                if (clock.gate && clock.owner == key.serial && ! retainClock (clock, index))
                    releaseClock (clock, 0, emit);
        key = {};
    }
    else
    {
        for (std::size_t i = 0; i < keys.size(); ++i)
            if (! keys[i].active) { index = i; break; }
        if (index == keys.size()) { limit = true; return; }
    }
    auto& key = keys[index];
    key = {};
    key.active = key.held = true;
    key.local = event.local;
    key.channel = event.channel;
    key.note = event.note;
    key.stream = streamIndex (event.stream);
    key.velocity = event.velocity;
    key.tuningCents = event.tuningCents;
    key.hasTuningTable = event.hasTuningTable;
    key.tuningCentsTable = event.tuningCentsTable;
    key.frame = now;
    key.serial = ++nextKey;
    key.gesture = gestures[event.local ? 1 : 0][static_cast<std::size_t> (event.channel - 1)];
    pitches (key);
    if (! config.arpeggiator)
    {
        for (std::size_t i = 0; i < key.count; ++i)
        {
            Tone* tone = nullptr;
            for (auto& candidate : tones)
                if (candidate.active && candidate.pitch == key.pitches[i] && candidate.channel == key.channel
                    && candidate.local == key.local && candidate.stream == key.stream
                    && candidate.tuningCents == key.outputTuningCents (key.pitches[i]))
                { tone = &candidate; break; }
            if (tone == nullptr)
                for (auto& candidate : tones)
                    if (! candidate.active) { tone = &candidate; break; }
            if (tone == nullptr) { limit = true; continue; }
            if (! tone->active)
            {
                *tone = {};
                tone->active = true;
                tone->pending = true;
                tone->pitch = key.pitches[i];
                tone->channel = key.channel;
                tone->local = key.local;
                tone->stream = key.stream;
                tone->tuningCents = key.outputTuningCents (key.pitches[i]);
            }
            tone->owners |= static_cast<std::uint16_t> (1U << index);
            if (const auto* first = owner (*tone))
                schedule (*tone, *first);
            if (tone->pending && tone->deadline <= now)
            {
                tone->pending = false;
                strike (*tone, key, -1, emit);
            }
        }
        return;
    }
    auto& stream = clocks[key.stream];
    for (std::size_t layer = 0; layer < stream.size(); ++layer)
        if (! stream[layer].running)
        {
            auto& clock = stream[layer];
            clock = {};
            clock.running = true;
            clock.start = static_cast<std::int64_t> (now);
            clock.anchor = clock.start;
            clock.layer = static_cast<std::int8_t> (layer);
            clock.settings = config.layers[layer];
            clock.swing = config.swing;
            clock.duration = duration (clock.settings, 0, clock.swing);
            const auto division = performanceDivision (clock.settings);
            const auto beat = config.sync ? 60.0L / tempo : static_cast<long double> (config.freeBeatMs) / 1000.0L;
            clock.base = static_cast<long double> (rate) * beat * division.numerator / division.denominator;
            clock.random = 0x9E3779B9U ^ static_cast<std::uint32_t> ((key.stream + 1) * 97 + layer);
            alignToGrid (clock);
        }
}

void MidiTransformer::stopEmpty (std::size_t stream, Emit emit) noexcept
{
    if (hasKeys (stream))
        return;
    for (auto& clock : clocks[stream])
    {
        releaseClock (clock, 0, emit);
        clock = {};
    }
}

void MidiTransformer::clearChannel (const MidiEvent& event, Emit emit) noexcept
{
    const auto stream = streamIndex (event.stream);
    const auto all = config.arpeggiator ? false : true;
    for (std::size_t i = 0; i < keys.size(); ++i)
    {
        auto& key = keys[i];
        if (! key.active || key.channel != event.channel || key.local != event.local
            || (! all && key.stream != stream))
            continue;
        if (config.arpeggiator)
        {
            for (auto& clock : clocks[key.stream])
                if (clock.gate && clock.channel == event.channel && clock.local == event.local)
                {
                    if (event.type == MidiEvent::Type::AllSoundOff)
                    {
                        MidiEvent off;
                        off.type = MidiEvent::Type::AllSoundOff;
                        off.channel = event.channel;
                        off.local = event.local;
                        off.stream = event.stream;
                        off.performanceSerial = clock.serial;
                        off.tuningCents = clock.tuningCents;
                        off.sampleOffset = now - blockStart;
                        emit (off);
                        clock.gate = false;
                    }
                    else
                        releaseClock (clock, event.velocity, emit);
                }
        }
        else
        {
            for (auto& tone : tones)
                if (tone.active && (tone.owners & (1U << i)) != 0)
                {
                    tone.owners &= static_cast<std::uint16_t> (~(1U << i));
                    if (tone.owners == 0)
                    {
                        if (event.type == MidiEvent::Type::AllSoundOff && tone.serial != 0)
                        {
                            MidiEvent off;
                            off.type = MidiEvent::Type::AllSoundOff;
                            off.channel = event.channel;
                            off.local = event.local;
                            off.stream = event.stream;
                            off.performanceSerial = tone.serial;
                            off.tuningCents = tone.tuningCents;
                            off.sampleOffset = now - blockStart;
                            emit (off);
                        }
                        else
                            release (tone, event.velocity, emit);
                        tone = {};
                    }
                }
        }
        key = {};
    }
    for (std::size_t s = 0; s < clocks.size(); ++s)
        stopEmpty (s, emit);
    if (! std::any_of (keys.begin(), keys.end(), [&] (const Key& key)
        { return key.active && key.channel == event.channel && key.local == event.local; }))
        gestures[event.local ? 1 : 0][static_cast<std::size_t> (event.channel - 1)] = {};
}

void MidiTransformer::clearOrigin (bool local, Emit emit) noexcept
{
    for (auto& key : keys)
        if (key.active && key.local == local)
        {
            MidiEvent event;
            event.type = MidiEvent::Type::AllSoundOff;
            event.channel = key.channel;
            event.local = local;
            event.stream = key.stream;
            clearChannel (event, emit);
        }
    gestures[local ? 1 : 0] = {};
}

std::size_t MidiTransformer::choices (std::size_t stream, std::array<Choice, toneCapacity>& output) const noexcept
{
    std::size_t count = 0;
    for (const auto& key : keys)
    {
        if (! key.active || key.stream != stream)
            continue;
        for (std::size_t p = 0; p < key.count; ++p)
        {
            const int pitch = key.pitches[p];
            bool found = false;
            for (std::size_t i = 0; i < count; ++i)
                if (output[i].pitch == pitch
                    && output[i].tuningCents == key.outputTuningCents (pitch)
                    && output[i].key->channel == key.channel
                    && output[i].key->local == key.local)
                {
                    if (key.serial < output[i].key->serial)
                        output[i].key = &key;
                    found = true;
                    break;
                }
            if (! found && count < output.size())
                output[count++] = {
                    &key, pitch, key.outputTuningCents (pitch)};
        }
    }
    return count;
}

MidiTransformer::Choice MidiTransformer::choice (std::size_t stream, std::size_t layer, const ArpLayer& settings) noexcept
{
    std::array<Choice, toneCapacity> list {};
    const auto count = choices (stream, list);
    if (count == 0)
        return {};
    auto& clock = clocks[stream][layer];
    const auto compare = [settings] (const Choice& a, const Choice& b)
    {
        if (settings.order == ArpOrder::AsPlayed)
            return a.key->serial < b.key->serial;
        const auto aPitch = tunedPitch (a.pitch, a.tuningCents);
        const auto bPitch = tunedPitch (b.pitch, b.tuningCents);
        if (aPitch != bPitch)
            return settings.order == ArpOrder::Down || settings.order == ArpOrder::DownUp
                || settings.order == ArpOrder::DownDownUp ? aPitch > bPitch : aPitch < bPitch;
        return a.key->channel < b.key->channel;
    };
    for (std::size_t i = 1; i < count; ++i)
        for (auto j = i; j > 0 && compare (list[j], list[j - 1]); --j)
            std::swap (list[j], list[j - 1]);
    std::size_t available = 0;
    std::array<Choice, toneCapacity * 4> expanded {};
    for (int octave = 0; octave < settings.octaves; ++octave)
        for (std::size_t i = 0; i < count; ++i)
            if (list[i].pitch + 12 * octave <= 127)
                expanded[available++] = {
                    list[i].key, list[i].pitch + 12 * octave, list[i].tuningCents};
    if (available == 0)
        return {};
    if (settings.order == ArpOrder::Random)
        return expanded[static_cast<std::size_t> (randomNext (clock.random)) % available];
    auto cursor = clock.cursor;
    if (settings.order == ArpOrder::AsPlayed || settings.order == ArpOrder::Up || settings.order == ArpOrder::Down)
        return expanded[static_cast<std::size_t> (cursor % available)];
    const auto repeat = settings.order == ArpOrder::UpUpDown || settings.order == ArpOrder::DownDownUp;
    const auto length = available > 1 ? 2 * available - 2 : 1;
    const auto cycle = repeat ? length + available : length;
    const auto position = cursor % cycle;
    if (position < available)
        return expanded[static_cast<std::size_t> (position)];
    const auto backwards = position - available;
    if (repeat)
    {
        if (position < 2 * available)
            return expanded[static_cast<std::size_t> (backwards)];
        return expanded[static_cast<std::size_t> (available - 2 - (position - 2 * available))];
    }
    return expanded[static_cast<std::size_t> (available - 2 - backwards)];
}

long double MidiTransformer::duration (const ArpLayer& layer, std::uint64_t step, int swingPercent) const noexcept
{
    const auto division = performanceDivision (layer);
    const auto beat = config.sync ? 60.0L / tempo : static_cast<long double> (config.freeBeatMs) / 1000.0L;
    const auto base = static_cast<long double> (rate) * beat * division.numerator / division.denominator;
    const auto swing = static_cast<long double> (swingPercent) / 200.0L;
    return base * (step % 2 == 0 ? 1.0L + swing : 1.0L - swing);
}

std::int64_t MidiTransformer::stepDeadline (const Clock& clock) const noexcept
{
    const auto n = clock.step - clock.anchorStep + 1;
    const auto swing = static_cast<long double> (clock.swing) / 200.0L;
    const auto even = (clock.anchorStep % 2 == 0 ? n + 1 : n) / 2;
    const auto odd = n - even;
    const auto span = clock.base * (static_cast<long double> (n) + (static_cast<long double> (even) - odd) * swing);
    return deadline (clock.anchor, span);
}

void MidiTransformer::advance (std::size_t stream, std::size_t layer, Emit emit) noexcept
{
    auto& clock = clocks[stream][layer];
    if (! clock.running)
        return;
    const auto& selected = config.layers[layer];
    if (selected.hits == 0)
        releaseClock (clock, 0, emit);
    const auto gateDeadline = deadline (clock.start, clock.duration * clock.settings.gate / 100.0L);
    const auto end = stepDeadline (clock);
    if (clock.gate && static_cast<std::int64_t> (now) >= gateDeadline)
        releaseClock (clock, 0, emit);
    if (! clock.boundary && static_cast<std::int64_t> (now) < end)
        return;
    const bool boundary = clock.boundary;
    clock.start = boundary ? static_cast<std::int64_t> (now) : end;
    clock.boundary = false;
    ++clock.step;
    if (boundary)
    {
        clock.anchor = clock.start;
        clock.anchorStep = clock.step;
    }
    const bool changed = selected.rate != clock.settings.rate || selected.feel != clock.settings.feel
        || selected.fineSubdivision != clock.settings.fineSubdivision || selected.gate != clock.settings.gate
        || selected.order != clock.settings.order || selected.octaves != clock.settings.octaves
        || config.swing != clock.swing;
    if (changed)
    {
        clock.settings = selected;
        clock.swing = config.swing;
        clock.anchor = clock.start;
        clock.anchorStep = clock.step;
        const auto division = performanceDivision (clock.settings);
        const auto beat = config.sync ? 60.0L / tempo : static_cast<long double> (config.freeBeatMs) / 1000.0L;
        clock.base = static_cast<long double> (rate) * beat * division.numerator / division.denominator;
    }
    clock.duration = duration (clock.settings, clock.step, clock.swing);
    if (selected.hits == 0)
        return;
    const auto position = (clock.step + 24 - static_cast<std::uint64_t> (selected.offset)) % 24;
    if ((position * static_cast<std::uint64_t> (selected.hits)) % 24 >= static_cast<std::uint64_t> (selected.hits))
        return;
    const auto found = choice (stream, layer, clock.settings);
    if (found.key == nullptr)
        return;
    auto& key = *found.key;
    Tone tone;
    tone.active = true;
    tone.pitch = found.pitch;
    tone.channel = key.channel;
    tone.local = key.local;
    tone.stream = key.stream;
    tone.tuningCents = found.tuningCents;
    strike (tone, key, static_cast<int> (layer), emit);
    clock.gate = true;
    clock.pitch = found.pitch;
    clock.channel = key.channel;
    clock.local = key.local;
    clock.stream = key.stream;
    clock.tuningCents = found.tuningCents;
    clock.serial = tone.serial;
    clock.owner = key.serial;
    ++clock.cursor;
}

void MidiTransformer::frameImpl (std::uint64_t frameNumber, Emit emit) noexcept
{
    now = frameNumber;
    if (! active())
        return;
    for (auto& tone : tones)
        if (tone.active && tone.pending && frameNumber >= tone.deadline)
        {
            const auto* key = owner (tone);
            if (key != nullptr)
            {
                tone.pending = false;
                strike (tone, *key, -1, emit);
            }
        }
    if (! config.arpeggiator)
        return;
    for (auto& stream : clocks)
        for (auto& clock : stream)
            if (clock.running && clock.gate
                && static_cast<std::int64_t> (now) >= deadline (clock.start, clock.duration * clock.settings.gate / 100.0L))
                releaseClock (clock, 0, emit);
    for (std::size_t stream = 0; stream < clocks.size(); ++stream)
        for (std::size_t layer = 0; layer < clocks[stream].size(); ++layer)
        {
            auto& clock = clocks[stream][layer];
            if (clock.running && ! clock.started)
            {
                if (static_cast<std::int64_t> (now) < clock.start)
                    continue;
                clock.started = true;
                clock.grid = false;
                const auto& settings = config.layers[layer];
                const auto pos = (24 - static_cast<std::uint64_t> (settings.offset)) % 24;
                if (settings.hits > 0 && (pos * static_cast<std::uint64_t> (settings.hits)) % 24
                    < static_cast<std::uint64_t> (settings.hits))
                {
                    const auto found = choice (stream, layer, clock.settings);
                    if (found.key != nullptr)
                    {
                        Tone tone;
                        tone.active = true;
                        tone.pitch = found.pitch;
                        tone.channel = found.key->channel;
                        tone.local = found.key->local;
                        tone.stream = found.key->stream;
                        tone.tuningCents = found.tuningCents;
                        strike (tone, *found.key, static_cast<int> (layer), emit);
                        clock.gate = true;
                        clock.pitch = found.pitch;
                        clock.channel = found.key->channel;
                        clock.local = found.key->local;
                        clock.stream = found.key->stream;
                        clock.tuningCents = found.tuningCents;
                        clock.serial = tone.serial;
                        clock.owner = found.key->serial;
                        ++clock.cursor;
                    }
                }
                continue;
            }
            advance (stream, layer, emit);
        }
}

void MidiTransformer::activity (PerformanceActivity& out) const noexcept
{
    out = {};
    if (! active())
        return;
    for (std::size_t layer = 0; layer < out.steps.size(); ++layer)
    {
        const Clock* newest = nullptr;
        for (const auto& stream : clocks)
            if (stream[layer].running && stream[layer].started
                && (newest == nullptr || stream[layer].start > newest->start))
                newest = &stream[layer];
        if (newest != nullptr && config.layers[layer].hits > 0)
            out.steps[layer] = static_cast<int> (newest->step % 24);
    }
    const auto mark = [&out] (int pitch) {
        if (pitch >= 0 && pitch < 128)
            out.notes[static_cast<std::size_t> (pitch / 64)] |= std::uint64_t {1} << (pitch % 64);
    };
    // The Arpeggiator sounds its step on the clock. Smart Chords alone sounds its tones directly.
    for (const auto& stream : clocks)
        for (const auto& clock : stream)
            if (clock.running && clock.gate)
                mark (clock.pitch);
    if (! config.arpeggiator)
        for (const auto& tone : tones)
            if (tone.active && ! tone.pending)
                mark (tone.pitch);
}
} // namespace solstice::synth
