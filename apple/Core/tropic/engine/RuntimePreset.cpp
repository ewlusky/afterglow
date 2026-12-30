#include "RuntimePreset.h"
#include "Biquad.h"
#include "MpeSlide.h"
#include "Preset.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <optional>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

namespace solstice::synth
{
namespace
{
constexpr std::array<std::string_view, 5> busNames {"Filter 1", "Filter 2", "FX 1", "FX 2", "Dry"};
constexpr std::size_t outputStart = 2;
constexpr std::size_t performanceControlCount = 5;
// tropic: a synced LFO or multi-mod runs one turn in a note length counted from the top of its knob: a thirty-second
// note, then each length 4/3, 3/2 and 2 times the one two before it (1/32, 1/24, 3/64, 1/16 ... 16 beats, as Equator 1's
// synced times and Solstice's own synced effects run). An LFO has 35 stops, a multi-mod 29; the stop is the nearest,
// a half going to the longer. The last stop (the knob at 0) stands still, on an LFO and a multi-mod alike. Returns
// beats, 0 for still.
inline double studioSyncBeats (const float frequency, const int steps, const bool halfToEven = false) noexcept
{
    const auto place = static_cast<double> (steps) * static_cast<double> (std::clamp (frequency, 0.0F, 1.0F));
    // (Equator 1's LFO, 28 steps of a full knob: a half goes to the even stop, read at 1/8, 3/8, 5/8 and 7/8)
    const auto stop = halfToEven ? steps - static_cast<int> (std::nearbyint (place))
                                 : static_cast<int> (std::floor (static_cast<double> (steps) - place + 0.5));
    if (stop == steps)
        return 0.0;
    constexpr double third[] {1.0, 4.0 / 3.0, 1.5};
    return std::exp2 (std::floor (stop / 3.0) - 5.0) * third[stop % 3];
}
constexpr double legacyModeOneKeytrackingMaximum =
    1.125;   // tropic: fixes.py, "odd key tracking curves" (was the highest of the author's own)

using Parameters = std::unordered_map<std::string, std::string>;

// A compile on one thread records the parameter IDs that it reads in each open log.
struct ParameterReadLog
{
    ParameterReadLog* outer = nullptr;
    std::uint64_t hash = 14695981039346656037ULL;
    std::vector<std::string>* names = nullptr;
};

thread_local ParameterReadLog* parameterReads = nullptr;

class ScopedParameterReads
{
public:
    explicit ScopedParameterReads (ParameterReadLog& log) noexcept
        : log_ (log)
    {
        log_.outer = parameterReads;
        parameterReads = &log_;
    }

    ~ScopedParameterReads()
    {
        parameterReads = log_.outer;
    }

    ScopedParameterReads (const ScopedParameterReads&) = delete;
    ScopedParameterReads& operator= (const ScopedParameterReads&) = delete;

private:
    ParameterReadLog& log_;
};

void hashText (std::uint64_t& hash, std::string_view text) noexcept
{
    for (const auto character : text)
    {
        hash ^= static_cast<unsigned char> (character);
        hash *= 1099511628211ULL;
    }
    hash ^= 0xFFU;
    hash *= 1099511628211ULL;
}

void recordRead (std::string_view name, const std::string_view* token)
{
    for (auto* log = parameterReads; log != nullptr; log = log->outer)
    {
        hashText (log->hash, name);
        hashText (log->hash, token != nullptr ? *token : std::string_view {"\x01"});
        if (log->names != nullptr)
            log->names->emplace_back (name);
    }
}

std::optional<std::size_t> macroSourceIndex (const std::string_view source)
{
    constexpr std::string_view prefix {"Macro:"};
    if (source.size() != prefix.size() + 1
        || source.substr (0, prefix.size()) != prefix)
        return std::nullopt;
    const auto index = static_cast<std::size_t> (
        source.back() - '0');
    return index < performanceControlCount
        ? std::optional<std::size_t> {index}
        : std::nullopt;
}

std::optional<double> parsedNumber (std::string_view token)
{
    double value = 0.0;   // tropic (portable): not std::from_chars (Preset.h says why)
    if (::solstice::preset::readDecimal (token, true, value) && std::isfinite (value))
        return value;
    return std::nullopt;
}

enum class CurveConversion
{
    None,
    AbsoluteToRelative,
    RelativeToAbsolute
};

template <typename StoredPoints>
ModulationCurveResult compileStoredCurve (
    const StoredPoints& stored, const float minimum, const float maximum,
    const CurveConversion conversion = CurveConversion::None,
    const bool storedNumbers = false) noexcept
{
    if (stored.size() > maxCurvePoints)
        return {{}, ModulationCurveError::TooManyPoints};
    std::array<ModulationCurveInput, maxCurvePoints> points {};
    std::optional<double> previousX;
    for (std::size_t point = 0; point < stored.size(); ++point)
    {
        const auto& node = stored[point];
        auto x = storedNumbers
            ? preset::parseStoredNumber (node.x.value)
            : parsedNumber (node.x.value);
        auto y = storedNumbers
            ? preset::parseStoredNumber (node.y.value)
            : parsedNumber (node.y.value);
        const auto coefficient = node.coef
            ? (storedNumbers
                ? preset::parseStoredNumber (node.coef->value)
                : preset::parseStoredNumber (node.coef->value))   // tropic: fixes.py, "very small numbers in curves"
            : std::optional<double> {0.0};
        if (! x || ! y || ! coefficient)
            return {{}, ModulationCurveError::InvalidCoordinate};
        if (conversion == CurveConversion::AbsoluteToRelative)
        {
            *x = 2.0 * *x - 1.0;
            *y = 2.0 * *y - 1.0;
        }
        else if (conversion == CurveConversion::RelativeToAbsolute)
        {
            *x = (*x + 1.0) * 0.5;
            *y = (*y + 1.0) * 0.5;
        }
        if (*x < minimum || *x > maximum || *y < minimum || *y > maximum)
            return {{}, ModulationCurveError::InvalidCoordinate};
        if (*coefficient < -1.0 || *coefficient > 1.0)
            return {{}, ModulationCurveError::UnsupportedCoefficient};
        if (previousX && *x < *previousX)
            return {{}, ModulationCurveError::UnorderedPoints};
        previousX = *x;
        points[point] = {
            static_cast<float> (*x),
            static_cast<float> (*y),
            static_cast<float> (*coefficient)
        };
    }
    return compileModulationCurve (points.data(), stored.size(), minimum, maximum);
}

double number (const Parameters& parameters, const std::string& name, double fallback = 0.0)
{
    const auto entry = parameters.find (name);
    const auto token = entry == parameters.end()
        ? std::string_view {} : std::string_view (entry->second);
    if (parameterReads != nullptr)
        recordRead (name, entry == parameters.end() ? nullptr : &token);
    if (entry == parameters.end())
        return fallback;
    return preset::parseStoredNumber (token).value_or (fallback);
}

void copyLegacy (
    const Parameters& legacy, Parameters& parameters,
    const std::string& target, const std::string& source,
    const std::string* fallback = nullptr)
{
    const auto found = legacy.find (source);
    if (found != legacy.end())
        parameters[target] = found->second;
    else if (fallback != nullptr)
        parameters[target] = *fallback;
}

// One measured Equator 1 FM path: the carrier slot (one-based), its FM amount number and the modulator slot.
struct LegacyFmPath
{
    std::size_t carrier;
    std::size_t amount;
    int modulator;
};

// Studio Player measurements give FM Depth A first and FM Depth B second.
// Another configuration has no measured paths.
std::optional<std::array<LegacyFmPath, 2>> legacyFmPaths (double configuration)
{
    if (configuration == 0.0)
        return std::array<LegacyFmPath, 2> {{{2, 1, 1}, {3, 1, 2}}};
    if (configuration == 1.0)
        return std::array<LegacyFmPath, 2> {{{1, 1, 2}, {3, 1, 1}}};
    if (configuration == 2.0)
        return std::array<LegacyFmPath, 2> {{{3, 1, 1}, {3, 2, 2}}};
    if (configuration == 3.0)
        return std::array<LegacyFmPath, 2> {{{2, 1, 1}, {3, 1, 1}}};
    return std::nullopt;
}

Parameters legacyParameters (const preset::PresetDocument& document)
{
    Parameters legacy;
    for (const auto& parameter : document.parameters())
        legacy.emplace (parameter.id, parameter.value.value);

    Parameters parameters;
    const auto copy = [&] (
        const std::string& target, const std::string& source,
        const char* fallback = nullptr)
    {
        const std::string fallbackText = fallback == nullptr ? "" : fallback;
        copyLegacy (legacy, parameters, target, source,
                    fallback == nullptr ? nullptr : &fallbackText);
    };
    copy ("Preset Level", "PresetLevel", "0.6615158319473267");
    copy ("Octave Shift", "Octave Shift", "0");
    copy ("Transpose", "Transpose", "0");
    copy ("Fine Tune", "Fine Tune", "0");
    copy ("Legacy FM Enabled", "FMEnabled", "0");
    copy ("Legacy FM Configuration", "FM Configuration", "0");
    copy ("Legacy FM Depth A", "FM Depth A", "0");
    copy ("Legacy FM Depth B", "FM Depth B", "0");
    copy ("Filter Routing Type", "Filter Block Configuration", "0");
    copy ("Slide Absolute To Relative Mode Enabled",
          "Slide Absolute To Relative Mode Enabled", "1");
    parameters["Effects Bypass"] = "0";
    parameters["Legacy Envelope Times"] = "1";
    // tropic: fixes.py, "Equator 1's ring": oscillator 1 times oscillator 2, with sends of its own
    copy ("Source 1 Ring Mod Amount", "RingModEnabled", "0");
    parameters["Source 1 Ring Mod Source"] = "1";
    copy ("Ring Mod to Filter 1 Mixer Gain", "RingModFilter 1", "0");
    copy ("Ring Mod to Filter 2 Mixer Gain", "RingModFilter 2", "0");
    copy ("Ring Mod to FX 1 Mixer Gain", "RingModFX", "0");
    copy ("Ring Mod to FX 2 Mixer Gain", "RingModReverb", "0");
    copy ("Ring Mod to Dry Mixer Gain", "RingModDry", "0");
    parameters["Effect Routing Type"] = "0";   // tropic: the first chain runs into the second (fixes.py, "Equator 1's three ways out")
    parameters["Effect Routing Feedback"] = "0";

    for (std::size_t macro = 0; macro < 5; ++macro)
    {
        const auto found = std::find_if (
            document.legacyMacroValues().begin(),
            document.legacyMacroValues().end(),
            [macro] (const preset::LegacyMacroValue& value)
            { return value.index == macro; });
        parameters["Macro " + std::to_string (macro + 1)] =
            found == document.legacyMacroValues().end()
                ? "0" : found->value.value;
    }

    constexpr std::array<std::string_view, 3> buses {"FX 1", "FX 2", "Dry"};
    static constexpr std::array<std::string_view, 6> legacyPrefixes {
        "OSC 1", "OSC 2", "OSC 3", "Sampler 1", "Sampler 2", "Noise"};
    for (std::size_t source = 0; source < legacyPrefixes.size(); ++source)
    {
        const auto target = "Source " + std::to_string (source + 1) + " ";
        const auto prefix = std::string (legacyPrefixes[source]);
        parameters[target + "Type"] = source < 3 ? "0" : source < 5 ? "1" : "2";
        copy (target + "Enabled", prefix + "Enabled", "0");
        copy (target + "Level", prefix + "Level",
              source == 0 ? "0.659695" : "0.661516");
        copy (target + "Pan", prefix + "Pan", "0");
        if (source < 5)
        {
            copy (target + "Coarse", prefix + "Coarse", "0");
            copy (target + "Fine", prefix + "Fine", "0");
        }
        copy (target + "to Filter 1 Mixer Gain", prefix + "Filter 1", "0");
        copy (target + "to Filter 2 Mixer Gain", prefix + "Filter 2", "0");
        copy (target + "to " + std::string (buses[0]) + " Mixer Gain",
              prefix + "FX", "0");
        copy (target + "to " + std::string (buses[1]) + " Mixer Gain",
              prefix + "Reverb", "0");
        copy (target + "to " + std::string (buses[2]) + " Mixer Gain",
              prefix + "Dry", "0");
        if (source < 3)
        {
            copy (target + "Wavetable Pulse Width",
                  prefix + "PulseWidth", "0.5");
            parameters[target + "Legacy Pulse Width"] = "1";
        }
        else if (source < 5)
            copy (target + "Sampler Start Offset", prefix + "Offset", "0");
        else
        {
            copy (target + "Noise Type", prefix + "Waveform", "1");
            copy (target + "Noise Width", prefix + "Width", "0.5");
        }
        parameters[target + "Pitch Keytracking Enabled"] = "1";
    }
    if (number (parameters, "Legacy FM Enabled") > 0.5)
        if (const auto paths = legacyFmPaths (
                number (parameters, "Legacy FM Configuration")))
            for (std::size_t depth = 0; depth < paths->size(); ++depth)
            {
                const auto& path = (*paths)[depth];
                const auto prefix = "Source " + std::to_string (path.carrier)
                    + " FM ";
                const auto amount = std::to_string (path.amount);
                parameters[prefix + "Modulator " + amount] =
                    std::to_string (path.modulator);
                copy (prefix + "Source Amount " + amount,
                      depth == 0 ? "FM Depth A" : "FM Depth B", "0");
            }

    for (std::size_t filter = 0; filter < 2; ++filter)
    {
        const auto numberText = std::to_string (filter + 1);
        const auto old = "Filter " + numberText;
        const auto current = "Filter " + numberText + " ";
        copy (current + "Type", old + "Type", "0");
        copy (current + "Enabled", old + "Enabled", "0");
        copy (current + "Cutoff", old + "CutOff", "0.591397849462366");
        copy (current + "Resonance", old + "Resonance", "0.1");
        copy (current + "Comb Delay", old + "CombDelay", "0.5");
        copy (current + "Comb Mix", old + "CombMix", "0");
        copy (current + "Comb Feedback", old + "CombFeedback", "0");
        copy ("Input " + numberText + " to FX 1 Mixer Gain",
              "Input " + numberText + " to FX", "0");
        copy ("Input " + numberText + " to FX 2 Mixer Gain",
              "Input " + numberText + " to Reverb", "0");
        copy ("Input " + numberText + " to Dry Mixer Gain",   // tropic: "to Output" is its name for the dry way
              "Input " + numberText + " to Output", "0");
        parameters["Input " + numberText + " to Output"] = "0";
    }
    copy ("Output to FX 1 Mixer Gain", "Output gain to FX", "1");
    copy ("Output to FX 2 Mixer Gain", "Output gain to Reverb", "1");
    copy ("Output to Dry Mixer Gain", "Output gain to Dry", "1");

    constexpr std::array<std::string_view, 3> sourceFilters {
        "Sampler Filter 1", "Sampler Filter 2", "Noise Filter"};
    for (std::size_t filter = 0; filter < sourceFilters.size(); ++filter)
    {
        const auto old = std::string (sourceFilters[filter]);
        const auto current = "Source " + std::to_string (filter + 4) + " Filter ";
        copy (current + "Type", old + "Type", "0");
        copy (current + "Enabled", old + "Enabled", "0");
        copy (current + "Cutoff", old + "CutOff", "0.591397849462366");
        copy (current + "Resonance", old + "Resonance", "0.1");
        copy (current + "Comb Delay", old + "CombDelay", "0.5");
        copy (current + "Comb Mix", old + "CombMix", "0");
        copy (current + "Comb Feedback", old + "CombFeedback", "0");
    }

    constexpr std::array<std::pair<std::string_view, std::string_view>, 12> envelopeFields {{
        {"Attack", "Attack"}, {"Decay", "Decay"}, {"Sustain", "Sustain"},
        {"Release", "Release"}, {"Level", "Level"},
        {"Attack Slope", "Attack Slope"}, {"Decay Slope", "Decay Slope"},
        {"Release Slope", "Release Slope"}, {"Repeat Type", "RepeatType"},
        {"Pluck Off Level", "PluckOffLevel"},
        {"Pluck Off Width", "PluckOffWidth"},
        {"BPM Sync Enabled", "BPM Sync Enabled"}}};
    for (std::size_t envelope = 0; envelope < 5; ++envelope)
    {
        const auto old = envelope == 0
            ? std::string {"Amp Envelope"}
            : "Envelope " + std::to_string (envelope + 1);
        const auto current = envelope == 0 ? old + " " : old + " ";
        for (const auto& [target, source] : envelopeFields)
            copy (current + std::string (target),
                  old + std::string (source));
        if (parameters.find (current + "Attack Slope") == parameters.end())
            parameters[current + "Attack Slope"] = "0";
        if (parameters.find (current + "Decay Slope") == parameters.end())
            parameters[current + "Decay Slope"] = "0";
        if (parameters.find (current + "Release Slope") == parameters.end())
            parameters[current + "Release Slope"] = "0";
        if (parameters.find (current + "Repeat Type") == parameters.end())
            parameters[current + "Repeat Type"] = "0";
        if (parameters.find (current + "BPM Sync Enabled") == parameters.end())
            parameters[current + "BPM Sync Enabled"] = "0";
    }

    for (std::size_t lfo = 1; lfo <= 2; ++lfo)
    {
        const auto old = "LFO " + std::to_string (lfo);
        const auto current = old + " ";
        copy (current + "Wave Shape", old + "WaveShape", "0");
        copy (current + "Trigger", old + "Trigger", "1");
        copy (current + "BPM Sync Enabled", old + "BPM Sync Enabled", "0");
        copy (current + "Polarity", old + "Polarity", "0");
        copy (current + "Frequency", old + "Frequency", "0.1");
        copy (current + "Fade", old + "Fade", "0");
        copy (current + "Level", old + "Level", "1");
    }

    for (std::size_t slot = 0; slot < 12; ++slot)
    {
        parameters["Effect " + std::to_string (slot + 1) + " Type"] = "0";
        parameters["Effect " + std::to_string (slot + 1) + " Enabled"] = "0";
    }
    const auto enable = [&] (
        std::size_t slot, int type, std::string_view switchId)
    {
        parameters["Effect " + std::to_string (slot) + " Type"] =
            std::to_string (type);
        copy ("Effect " + std::to_string (slot) + " Enabled",
              std::string (switchId), "0");
    };
    enable (1, 1, "BitcrusherEnabled");
    copy ("Effect 1 Bitcrusher Drive", "Bitcrusher Drive");
    copy ("Effect 1 Bitcrusher Crush", "Bitcrusher Crush");
    copy ("Effect 1 Bitcrusher Reduce", "Bitcrusher Reduce");
    copy ("Effect 1 Bitcrusher Tone", "Bitcrusher Tone");
    copy ("Effect 1 Bitcrusher Dry / Wet", "Bitcrusher Blend");
    copy ("Effect 1 Bitcrusher Level", "Bitcrusher Level");
    enable (2, 2, "DistortionEnabled");
    copy ("Effect 2 Simple Distortion Drive", "Distortion Drive");
    copy ("Effect 2 Simple Distortion Bass", "Distortion Bass");
    copy ("Effect 2 Simple Distortion Tone", "Distortion Tone");
    copy ("Effect 2 Simple Distortion Fuzz", "Distortion Fuzz");
    copy ("Effect 2 Simple Distortion Bite", "Distortion Bite");
    copy ("Effect 2 Simple Distortion Dry / Wet", "Distortion Blend");
    copy ("Effect 2 Simple Distortion Level", "Distortion Level");
    enable (3, 3, "EQEnabled");
    for (std::size_t band = 1; band <= 5; ++band)
    {
        const auto numberText = std::to_string (band);
        if (band <= 3)
        {
            const auto correct = "EQ Frequency " + numberText;
            const auto misspelled = "EQ Frequecny " + numberText;
            copy ("Effect 3 EQ Frequency " + numberText,
                  legacy.find (correct) != legacy.end() ? correct : misspelled);
        }
        else
            copy ("Effect 3 EQ Frequency " + numberText, "EQ Frequency " + numberText);
        copy ("Effect 3 EQ Gain " + numberText, "EQ Gain " + numberText);
        copy ("Effect 3 EQ Q " + numberText, "EQ Q " + numberText);
    }
    enable (4, 4, "ChorusEnabled");
    copy ("Effect 4 Chorus Speed", "Chorus Speed");
    copy ("Effect 4 Chorus Dry / Wet", "Chorus Amount");
    copy ("Effect 4 Chorus Stereo Width", "Chorus Width");
    copy ("Effect 4 Chorus Depth", "Chorus Depth");
    enable (5, 5, "DelayEnabled");
    copy ("Effect 5 Delay BPM Sync Enabled", "DelayBPMSyncEnabled", "0");
    copy ("Effect 5 LR Delay Link Enabled", "LRLinkEnabled", "1");
    copy ("Effect 5 Delay Left Length", "DelayLeft");
    copy ("Effect 5 Delay Right Length", "DelayRight");
    copy ("Effect 5 Simple Delay Left Feedback", "FeedbackLeft");
    copy ("Effect 5 Simple Delay Right Feedback", "FeedbackRight");
    copy ("Effect 5 Simple Delay Left Wet", "LevelLeft");
    copy ("Effect 5 Simple Delay Right Wet", "LevelRight");
    parameters["Effect 5 Legacy Stereo Channels"] = "1";
    enable (7, 8, "ReverbEnabled");   // tropic: after the delay, where the way to the reverb joins (fixes.py, "Equator 1's three ways out")
    copy ("Effect 7 Room Reverb Dry / Wet", "Reverb Wet");
    copy ("Effect 7 Room Reverb Delay", "Reverb Pre Delay");
    copy ("Effect 7 Room Reverb Damping", "Reverb Damping");
    copy ("Effect 7 Room Reverb Size", "Reverb Size");
    return parameters;
}

std::string legacyRouteDestination (std::string_view destination, double fmConfiguration)
{
    if (destination == "No Modulation:0")
        return std::string (destination);

    const auto split = destination.rfind (':');
    if (split == std::string_view::npos)
        return {};
    const auto name = destination.substr (0, split);
    const auto suffix = destination.substr (split);
    const auto index = suffix.size() == 2 && suffix[1] >= '0' && suffix[1] <= '4'
        ? std::optional<std::size_t> {static_cast<std::size_t> (suffix[1] - '0')}
        : std::nullopt;
    if (index)
    {
        static constexpr std::array<std::pair<std::string_view, std::size_t>, 5> oscillator {{
            {"Oscillator Level", 0}, {"Oscillator Coarse", 1},
            {"Oscillator Fine", 2}, {"Oscillator Pan", 3},
            {"Oscillator Pulse Width", 5}}};
        for (const auto& [oldName, parameter] : oscillator)
            if (name == oldName && *index < 3)
                return "Source " + std::to_string (*index + 1)
                    + ":" + std::to_string (parameter);
        static constexpr std::array<std::pair<std::string_view, std::size_t>, 4> sampler {{
            {"Sampler Level", 0}, {"Sampler Coarse", 1},
            {"Sampler Fine", 2}, {"Sampler Pan", 3}}};
        for (const auto& [oldName, parameter] : sampler)
            if (name == oldName && *index < 2)
                return "Source " + std::to_string (*index + 4)
                    + ":" + std::to_string (parameter);
    }
    if (name == "Noise Level")
        return "Source 6:0";
    if (name == "Noise Width")
        return "Source 6:13";

    const auto mixer = [&] (std::string_view oldPrefix, std::size_t count,
                            std::size_t offset) -> std::optional<std::string>
    {
        for (std::size_t slot = 0; slot < count; ++slot)
            if (name == std::string (oldPrefix) + " " + std::to_string (slot + 1)
                    + " Mixer Gain")
                return "Source " + std::to_string (offset + slot + 1)
                    + " Mixer Gain" + std::string (suffix);
        return std::nullopt;
    };
    if (const auto route = mixer ("Oscillator", 3, 0))
        return *route;
    if (const auto route = mixer ("Sampler", 2, 3))
        return *route;
    if (name == "Noise Mixer Gain")
        return "Source 6 Mixer Gain" + std::string (suffix);
    if (name == "Ring Modulator Mixer Gain")
        return std::string (destination);

    const auto filterRoute = [&] (std::size_t filter, std::string_view field)
        -> std::optional<std::string>
    {
        const auto target = field == "Cutoff" ? 0 : field == "Resonance" ? 1
            : field == "Comb Delay" ? 3 : field == "Comb Mix" ? 4
            : field == "Comb Feedback" ? 5 : 20;
        if (target == 20)
            return std::nullopt;
        return "Filter " + std::to_string (filter) + ":" + std::to_string (target);
    };
    for (std::size_t filter = 1; filter <= 2; ++filter)
        for (const char* field : {"Cutoff", "Resonance", "Comb Delay", "Comb Mix", "Comb Feedback"})
            if (name == "Filter " + std::to_string (filter) + " " + field)
                return *filterRoute (filter, field);
    for (std::size_t filter = 0; index && filter < 2; ++filter)
        for (const char* field : {"Cutoff", "Resonance", "Comb Delay", "Comb Mix", "Comb Feedback"})
            if (name == "Sampler Filter " + std::string (field) && *index == filter)
                return "Source " + std::to_string (filter + 4) + " Filter:"
                    + std::to_string (filterRoute (1, field)->back() - '0');
    for (const char* field : {"Cutoff", "Resonance", "Comb Delay", "Comb Mix", "Comb Feedback"})
        if (name == "Noise Filter " + std::string (field))
            return "Source 6 Filter:"
                + std::to_string (filterRoute (1, field)->back() - '0');

    const auto unchanged = [&] (std::string_view prefix)
    {
        return name.substr (0, prefix.size()) == prefix;
    };
    if (unchanged ("Amp Envelope") || unchanged ("Envelope ")
        || unchanged ("LFO "))
        return std::string (destination);
    if (name == "FM Depth A" || name == "FM Depth B")
    {
        // An unmeasured configuration keeps the configuration zero target. The compiler rejects its active routes.
        const auto paths = legacyFmPaths (fmConfiguration).value_or (*legacyFmPaths (0.0));
        const auto& path = paths[name == "FM Depth A" ? 0 : 1];
        return "Source " + std::to_string (path.carrier)
            + (path.amount == 1 ? ":10" : ":11");
    }

    static constexpr std::array<std::pair<std::string_view, std::size_t>, 6> bitcrusher {{
        {"Bitcrusher Drive", 0}, {"Bitcrusher Crush", 1}, {"Bitcrusher Reduce", 2},
        {"Bitcrusher Tone", 3}, {"Bitcrusher Blend", 4}, {"Bitcrusher Level", 5}}};
    for (const auto& [oldName, parameter] : bitcrusher)
        if (name == oldName)
            return "Effect 1:" + std::to_string (parameter);
    static constexpr std::array<std::pair<std::string_view, std::size_t>, 7> distortion {{
        {"Distortion Drive", 6}, {"Distortion Bass", 7}, {"Distortion Tone", 8},
        {"Distortion Fuzz", 9}, {"Distortion Bite", 10},
        {"Distortion Blend", 11}, {"Distortion Level", 12}}};
    for (const auto& [oldName, parameter] : distortion)
        if (name == oldName)
            return "Effect 2:" + std::to_string (parameter);
    static constexpr std::array<std::pair<std::string_view, std::size_t>, 4> chorus {{
        {"Chorus Speed", 14}, {"Chorus Width", 15}, {"Chorus Wet", 16},
        {"Chorus Depth", 17}}};
    for (const auto& [oldName, parameter] : chorus)
        if (name == oldName)
            return "Effect 4:" + std::to_string (parameter);
    static constexpr std::array<std::pair<std::string_view, std::size_t>, 6> delay {{
        {"Delay Time Left", 17}, {"Delay Feedback Left", 18}, {"Delay Level Left", 19},
        {"Delay Time Right", 20}, {"Delay Feedback Right", 21}, {"Delay Level Right", 22}}};
    for (const auto& [oldName, parameter] : delay)
        if (name == oldName)
            return "Effect 5:" + std::to_string (parameter);
    static constexpr std::array<std::pair<std::string_view, std::size_t>, 4> reverb {{
        {"Reverb Wet", 47}, {"Reverb Delay", 58}, {"Reverb Damp", 59},
        {"Reverb Size", 60}}};
    for (const auto& [oldName, parameter] : reverb)
        if (name == oldName)
            return "Effect 7:" + std::to_string (parameter);   // tropic: "Equator 1's three ways out"
    return {};
}

bool hasSolo (const RuntimePreset& preset) noexcept
{
    return std::any_of (preset.sources.begin(), preset.sources.end(), [] (const RuntimeSource& source)
    {
        return source.enabled && ! source.muted && source.solo;
    });
}

bool hasSend (const RuntimePreset& preset, std::size_t index, bool soloActive) noexcept
{
    const auto& source = preset.sources[index];
    if (! source.enabled || source.muted || (soloActive && ! source.solo))
        return false;
    bool levelCanSound = source.config.level > 0.0F;
    auto maximumAmpEnvelope = source.config.envelopeLevel;
    for (std::size_t route = 0; route < preset.modulationRouteCount; ++route)
    {
        const auto& modulation = preset.modulationRoutes[route];
        const auto sourceLevel = modulation.destination == RuntimeModulationDestination::SourceLevel
                              && modulation.target == index;
        if (! sourceLevel && modulation.destination != RuntimeModulationDestination::AmpEnvelopeLevel)
            continue;
        auto routeMaximum = 0.0F;
        for (std::size_t point = 0; point < modulation.curve.pointCount; ++point)
            routeMaximum = std::max (
                routeMaximum,
                modulation.weight * modulation.curve.points[point].y);
        if (sourceLevel)
        {
            levelCanSound |= routeMaximum > 0.0F
                || (modulation.source == RuntimeModulationSource::Randomise
                    || modulation.source == RuntimeModulationSource::MultiMod
                    || modulation.source == RuntimeModulationSource::FlipFlop)
                    && std::abs (modulation.weight) > 0.0F;
            continue;
        }
        maximumAmpEnvelope = std::max (
            maximumAmpEnvelope,
            std::clamp (
                source.config.envelopeLevel + routeMaximum, 0.0F, 1.0F));
        const auto& curve = preset.mpeCurves.strike[0];
        const auto addStrike = [&] (float strike)
        {
            const auto expression = std::clamp (
                evaluateModulationCurve (curve, strike), 0.0F, 1.0F);
            maximumAmpEnvelope = std::max (
                maximumAmpEnvelope,
                std::clamp (source.config.envelopeLevel
                    + evaluateModulationRoute (
                        modulation.curve,
                        modulation.weight,
                        expression),
                    0.0F, 1.0F));
        };
        addStrike (0.0F);
        addStrike (1.0F);
        for (std::size_t point = 0; point < curve.pointCount; ++point)
            addStrike (curve.points[point].x);
    }
    if (! levelCanSound)
        return false;
    const auto outputCanSound = [&preset, maximumAmpEnvelope] (std::size_t output)
    {
        if (preset.outputGains[output] > 0.0F)
            return true;
        for (std::size_t route = 0; route < preset.modulationRouteCount; ++route)
        {
            const auto& modulation = preset.modulationRoutes[route];
            if (modulation.destination != static_cast<RuntimeModulationDestination> (output))
                continue;
            if (modulation.source != RuntimeModulationSource::AmpEnvelope
                && std::abs (modulation.weight) > 0.0F)
                return true;
            if (modulation.source != RuntimeModulationSource::AmpEnvelope)
                continue;
            const auto maximumInput = maximumAmpEnvelope;
            if (evaluateModulationRoute (modulation.curve, modulation.weight, maximumInput) > 0.0F)
                return true;
            for (const auto& point : modulation.curve.points)
                if (point.x <= maximumInput
                    && evaluateModulationRoute (
                           modulation.curve, modulation.weight, std::max (0.0F, point.x)) > 0.0F)
                    return true;
        }
        return false;
    };
    const auto laneMuted = [&preset] (std::size_t lane)
    {
        const auto first = preset.effects.slots.begin() + lane * 6;
        return std::any_of (first, first + 6, [] (const EffectSlotConfig& slot)
        {
            return slot.enabled && slot.type == EffectType::UtilityGain && slot.utilityGain == 0.0F;
        });
    };
    const auto outputReachable = [&] (std::size_t input)
    {
        if (! outputCanSound (input))
            return false;
        if (input == 2 || preset.effects.bypass)
            return true;
        const bool mixed = preset.effects.routing == EffectRouting::Mixed
            || preset.effects.routing == EffectRouting::MixedFeedback;
        return ! laneMuted (input)
            && (input != 0 || ! mixed || ! laneMuted (1));
    };
    const auto sourceSendCanSound = [&preset, index] (std::size_t bus)
    {
        if (preset.sources[index].sends[bus] > 0.0F)
            return true;
        for (std::size_t route = 0; route < preset.modulationRouteCount; ++route)
        {
            const auto& modulation = preset.modulationRoutes[route];
            if (modulation.destination == RuntimeModulationDestination::SourceSend
                && modulation.target == index && modulation.parameter == bus
                && std::abs (modulation.weight) > 0.0F)
                return true;
        }
        return false;
    };
    const bool first = sourceSendCanSound (0);
    const bool second = sourceSendCanSound (1);
    std::array<bool, 2> filterOutputs {};
    switch (preset.filterRouting)
    {
        case FilterRouting::Serial: filterOutputs = {first, false}; break;
        case FilterRouting::Parallel: filterOutputs = {first, second}; break;
        case FilterRouting::Summed: filterOutputs = {first || second, false}; break;
        case FilterRouting::Mixed: filterOutputs = {first, first || second}; break;
    }
    for (std::size_t i = 0; i < filterOutputs.size(); ++i)
    {
        if (! filterOutputs[i])
            continue;
        for (std::size_t input = 0; input < preset.filterSends[i].size(); ++input)
        {
            bool sendCanSound = preset.filterSends[i][input] > 0.0F;
            if (! sendCanSound)
            {
                for (std::size_t route = 0;
                     route < preset.modulationRouteCount && ! sendCanSound;
                     ++route)
                {
                    const auto& modulation = preset.modulationRoutes[route];
                    if (modulation.destination
                            != (i == 0 ? RuntimeModulationDestination::Filter1Send
                                        : RuntimeModulationDestination::Filter2Send)
                        || modulation.target != i || modulation.parameter != input)
                        continue;
                    sendCanSound = std::abs (modulation.weight) > 0.0F
                        && (modulation.source == RuntimeModulationSource::Randomise
                            || modulation.source == RuntimeModulationSource::MultiMod
                            || modulation.source == RuntimeModulationSource::FlipFlop)
                        || std::any_of (
                        modulation.curve.points.begin(),
                        modulation.curve.points.begin()
                            + modulation.curve.pointCount,
                        [weight = modulation.weight] (const ModulationCurveInput& point)
                        {
                            return weight * point.y > 0.0F;
                        });
                }
            }
            if (sendCanSound && outputReachable (input))
                return true;
        }
    }
    for (std::size_t input = 0; input < preset.outputGains.size(); ++input)
        if (sourceSendCanSound (outputStart + input) && outputReachable (input))
            return true;
    return false;
}

bool routeCanRaiseZero (const RuntimePreset& preset, const std::size_t target,
                        const RuntimeModulationDestination destination) noexcept
{
    using Source = RuntimeModulationSource;
    for (std::size_t i = 0; i < preset.modulationRouteCount; ++i)
    {
        const auto& route = preset.modulationRoutes[i];
        if (route.target != target || route.destination != destination || route.weight == 0.0F)
            continue;

        const auto lane = route.sourceTarget;
        const auto* notes = preset.noteSources.get();
        // tropic: a Scale key tracking alone adds, so it can raise a control from nothing too (fixes.py, "key
        // tracking's four kinds")
        // Use the same polarity as SourceProcessor::noteSourceValue.
        const bool bipolar = route.source == Source::Glide
            || (route.source == Source::Slide && preset.mpeSlideRelative)
            || (notes && ((route.source == Source::Lfo && notes->lfos[lane].bipolar)
                || (route.source == Source::Randomise && notes->randomiseBipolar[lane])
                || (route.source == Source::MultiMod && notes->multiMods[lane].bipolar)
                || (route.source == Source::FlipFlop && notes->flipFlopBipolar)));
        for (std::size_t point = 0; point < route.curve.pointCount; ++point)
        {
            const auto y = route.curve.points[point].y;
            if (bipolar ? y != 0.0F : route.weight * y > 0.0F)   // tropic: its curve runs both ways from rest
                return true;
        }
    }
    return false;
}

std::array<bool, 6> activeSourceSlots (
    const RuntimePreset& preset, const bool soloActive) noexcept
{
    std::array<bool, 6> active {};
    for (std::size_t source = 0; source < active.size(); ++source)
        active[source] = hasSend (preset, source, soloActive);
    const auto ringBus = [&preset] ()
    {
        for (std::size_t route = 0; route < preset.modulationRouteCount; ++route)
        {
            const auto& modulation = preset.modulationRoutes[route];
            if (modulation.destination == RuntimeModulationDestination::RingModSend
                && modulation.weight != 0.0F)
                return true;
        }
        return std::any_of (preset.ringModSends.begin(), preset.ringModSends.end(),
                            [] (float gain) { return gain > 0.0F; });
    }();
    if (ringBus)
        for (std::size_t source = 0; source < active.size(); ++source)
        {
            const auto& config = preset.sources[source];
            const auto amount = std::any_of (preset.modulationRoutes.begin(),
                preset.modulationRoutes.begin() + preset.modulationRouteCount,
                [source] (const RuntimeModulationRoute& route)
                { return route.target == source
                    && route.destination == RuntimeModulationDestination::SourceRingModAmount
                    && route.weight != 0.0F; });
            if (config.enabled && ! config.muted && (! soloActive || config.solo)
                && config.config.ringModSource != source
                && (config.config.ringModAmount != 0.0F || amount))
                active[source] = true;
        }
    bool changed;
    do
    {
        changed = false;
        for (std::size_t target = 0; target < active.size(); ++target)
        {
            if (! active[target])
                continue;
            const auto add = [&] (const std::size_t input, const bool fm = false)
            {
                if (input < active.size() && ! active[input]
                    && preset.sources[input].enabled
                    && ! preset.sources[input].muted
                    && (preset.sources[input].config.level > 0.0F
                        || (fm && routeCanRaiseZero (
                            preset, input, RuntimeModulationDestination::SourceLevel))))
                {
                    active[input] = true;
                    changed = true;
                }
            };
            const auto& config = preset.sources[target].config;
            for (std::size_t modulation = 0;
                 modulation < config.fmModulators.size(); ++modulation)
            {
                const auto destination = modulation == 0
                    ? RuntimeModulationDestination::SourceFmAmount1
                    : RuntimeModulationDestination::SourceFmAmount2;
                if (config.fmModulators[modulation] != 0
                    && (config.fmAmounts[modulation] > 0.0F
                        || routeCanRaiseZero (preset, target, destination)))
                    add (static_cast<std::size_t> (config.fmModulators[modulation] - 1), true);
            }
            const auto ringAmountRouted = std::any_of (
                preset.modulationRoutes.begin(),
                preset.modulationRoutes.begin() + preset.modulationRouteCount,
                [target] (const RuntimeModulationRoute& route)
                {
                    return route.target == target
                        && route.destination
                            == RuntimeModulationDestination::SourceRingModAmount;
                });
            if (config.ringModAmount != 0.0F || ringAmountRouted)
                add (config.ringModSource);
        }
    } while (changed);
    return active;
}

bool compileSource (RuntimeSource& source, const Parameters& parameters, std::size_t index,
                    float presetSemitones, int keyShift)
{
    const auto prefix = "Source " + std::to_string (index + 1) + " ";
    const auto raw = [&] (std::string_view field, double fallback = 0.0)
    {
        return number (parameters, prefix + std::string (field), fallback);
    };
    const auto unit = [&] (std::string_view field, double fallback = 0.0)
    {
        return static_cast<float> (std::clamp (raw (field, fallback), 0.0, 1.0));
    };

    source.enabled = raw ("Enabled") > 0.5;
    source.muted = raw ("Mute") > 0.5;
    source.solo = raw ("Solo") > 0.5;
    auto& config = source.config;
    config.coarseValue = static_cast<float> (std::clamp (raw ("Coarse"), -1.0, 1.0));
    source.coarseSemitones = static_cast<float> (
        std::round (48.0 * config.coarseValue));
    const auto fine = std::clamp (raw ("Fine"), -1.0, 1.0);
    source.fineCents = static_cast<float> (99.0 * fine * fine * fine);
    config.fineValue = static_cast<float> (fine);
    config.pitchKeytracking = raw ("Pitch Keytracking Enabled", 1.0) > 0.5;
    // tropic: a source whose pitch follows the key hears Octave Shift and Transpose through the key itself; one whose
    // pitch ignores the key is still moved by them, as Studio's is (fixes.py, "Octave Shift and Transpose move the key")
    config.pitchSemitones = (config.pitchKeytracking ? presetSemitones : presetSemitones + static_cast<float> (keyShift))
        + source.coarseSemitones + 0.01F * source.fineCents;
    config.keyShift = keyShift;
    config.pan = static_cast<float> (std::clamp (raw ("Pan"), -1.0, 1.0));
    config.performance.normalizedLevel = unit ("Level", index == 0 ? 0.659695 : 0.661516);
    config.level = mixerGain (config.performance.normalizedLevel);
    for (std::size_t i = 0; i < source.sends.size(); ++i)
    {
        source.sendValues[i] = unit ("to " + std::string (busNames[i]) + " Mixer Gain");
        source.sends[i] = source.sendValues[i];
    }

    const auto type = raw ("Type");
    if (type == static_cast<int> (preset::SourceType::Wavetable))
    {
        config.source = SourceType::WavetableAsset;
        config.wavetablePosition = unit ("Wavetable Position", raw ("Oscillator Wavetable Position"));
        config.wavetablePulseWidth = unit ("Wavetable Pulse Width", 0.25);
        config.wavetablePulse = source.wavetableId == "pulse"
            || (raw ("Legacy Pulse Width") > 0.5
                && source.wavetableId == "0");
        config.wavetableMorph = raw ("Wavetable Morph", 1.0) > 0.5;
        config.wavetableSymmetry = static_cast<float> (std::clamp (raw ("Wavetable Symmetry"), -1.0, 1.0));
        config.normalizedUnison = unit ("Wavetable Unison");
        config.wavetableUnison = static_cast<int> (std::round (
            4.0F * config.normalizedUnison)) + 1;
        config.wavetableDetune = unit ("Wavetable Detune", 0.1);
        config.wavetableStereoSpread = unit ("Wavetable Stereo Spread");
        for (std::size_t modulation = 0;
             modulation < config.fmModulators.size(); ++modulation)
        {
            const auto number =
                std::to_string (modulation + 1);
            config.fmModulators[modulation] = std::clamp (
                static_cast<int> (std::round (
                    raw ("FM Modulator " + number))),
                0, 6);
            config.fmAmounts[modulation] =
                unit ("FM Source Amount " + number);
        }
        config.ringModSource = static_cast<std::size_t> (
            std::clamp (static_cast<int> (std::round (
                raw ("Ring Mod Source"))), 0, 5));
        config.ringModAmount = unit ("Ring Mod Amount");
    }
    else if (type == static_cast<int> (preset::SourceType::Sampler))
    {
        config.source = SourceType::Sampler;
        config.sampleStartOffset = unit ("Sampler Start Offset");
        config.normalizeSample = raw ("Sampler Normalisation Gain") > 0.5;
    }
    else if (type == static_cast<int> (preset::SourceType::Noise))
    {
        config.source = SourceType::Noise;
        const auto colour = raw ("Noise Type", 1.0);
        config.noiseType = colour == 0.0 ? NoiseType::White
                       : colour == 2.0 ? NoiseType::Crackle : NoiseType::Pink;
        config.noiseWidth = unit ("Noise Width", 0.5);
        config.noiseDensity = unit ("Noise Density", 1.0);
    }
    else if (type == static_cast<int> (preset::SourceType::Granular))
    {
        config.source = SourceType::Granular;
        config.grainUseIndex = raw ("Granular Note or Index") > 0.5;
        config.grainSamplerIndex = unit ("Granular Sampler Index", 0.5);
        config.grainPosition = unit ("Granular Position");
        config.grainScanRate = unit ("Granular Scan Rate", 0.5);
        config.performance.normalizedRate = unit ("Granular Rate", 15.0 / 99.0);
        config.performance.normalizedSize = unit ("Granular Grain Size", 7.9 / 15.9);
        config.grainRateHz = 1.0F + 99.0F * config.performance.normalizedRate;
        const auto spanInIntervals = 0.1F + 15.9F * config.performance.normalizedSize;
        config.grainSizeSeconds = spanInIntervals / config.grainRateHz;
        config.grainBpmSync = raw ("Granular BPM Sync Enabled") > 0.5;
        config.grainTilt = unit ("Granular Grain Tilt", 0.5);
        config.grainShape = unit ("Granular Grain Shape", 0.5);
        config.grainRandomDepth = unit ("Granular Pitch Random Depth");
        config.updateGrainPitch = unit ("Granular Update Grain Pitch") > 0.5F;
        config.grainStartRandomDepth = unit ("Granular Start Position Random Depth", 0.1);
        config.granularSamplerIndex = unit ("Granular Sampler Index");
        config.grainWidth = unit ("Granular Stereo Width", 1.0);
        config.grainReverseChance = 1.0F - unit ("Granular Grain Direction", 0.5);
        config.grainDirection = config.grainReverseChance == 0.0F ? GrainDirection::Forward
                              : config.grainReverseChance == 1.0F ? GrainDirection::Reverse
                              : GrainDirection::Random;
    }
    else
        return false;
    return true;
}

std::optional<RuntimeModulationDestination> outputDestination (
    std::string_view destination) noexcept
{
    if (destination == "Output Mixer Gain:0")
        return RuntimeModulationDestination::OutputFx1;
    if (destination == "Output Mixer Gain:1")
        return RuntimeModulationDestination::OutputFx2;
    if (destination == "Output Mixer Gain:2")
        return RuntimeModulationDestination::OutputDry;
    return std::nullopt;
}

std::optional<std::size_t> slotDestination (
    std::string_view destination, std::string_view suffix, std::string_view prefix = "Source ") noexcept
{
    if (destination.size() <= prefix.size() + suffix.size()
        || destination.substr (0, prefix.size()) != prefix
        || destination.substr (destination.size() - suffix.size()) != suffix)
        return std::nullopt;
    const auto numberText = destination.substr (
        prefix.size(), destination.size() - prefix.size() - suffix.size());
    if (numberText.size() > 2 || numberText.front() == '0')
        return std::nullopt;
    unsigned slot = 0;
    const auto end = numberText.data() + numberText.size();
    const auto parsed = std::from_chars (numberText.data(), end, slot);
    if (parsed.ec != std::errc {} || parsed.ptr != end || slot == 0
        || slot > (prefix == "Effect " ? 12U : 6U))
        return std::nullopt;
    return slot - 1;
}

std::optional<std::pair<std::size_t, std::size_t>> effectSlotRoute (std::string_view destination) noexcept
{
    const auto colon = destination.rfind (':');
    if (colon == std::string_view::npos)
        return std::nullopt;
    const auto slot = slotDestination (destination, destination.substr (colon), "Effect ");
    const auto text = destination.substr (colon + 1);
    if (! slot || text.empty() || text.size() > 3 || text.front() == '0' && text.size() > 1)
        return std::nullopt;
    unsigned index = 0;
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars (text.data(), end, index);
    if (parsed.ec != std::errc {} || parsed.ptr != end || index > 121)
        return std::nullopt;
    if (index == 49 || index == 50 || index == 51 || index == 57
        || index == 85 || index == 103 || index == 109 || index == 118)
        return std::nullopt;
    if (static_cast<std::size_t> (effectSlotDestination (index)) >= runtimeDestinationCount)
        return std::nullopt;
    return std::pair {*slot, static_cast<std::size_t> (index)};
}

bool effectSlotMatches (const EffectSlotConfig& slot, std::size_t index) noexcept
{
    if (index >= 44 && index <= 47) return slot.type == EffectType::RoomReverb;
    if (index == 48 || (index >= 52 && index <= 56)) return slot.type == EffectType::BigReverb;
    if ((index >= 58 && index <= 67) || index == 121) return slot.type == EffectType::Filter;
    if (index >= 75 && index <= 80) return slot.type == EffectType::ModelDistortion;
    if (index >= 81 && index <= 95) return slot.type == EffectType::Equalizer;
    if (index >= 96 && index <= 101) return slot.type == EffectType::Flanger;
    if (index >= 104 && index <= 108) return slot.type == EffectType::Phaser;
    if (index >= 110 && index <= 117) return slot.type == EffectType::NoiseGate;
    if (index == 119 || index == 120) return slot.type == EffectType::UtilityGain;
    return false;
}

float effectSlotBase (const EffectSlotConfig& slot, std::size_t index) noexcept
{
    const auto& room = slot.roomReverb;
    const auto& big = slot.bigReverb;
    const auto& model = slot.modelDistortion;
    const auto& flanger = slot.flanger;
    const auto& phaser = slot.phaser;
    const auto& gate = slot.noiseGate;
    if (index >= 44 && index <= 47)
        return std::array {room.delay, room.size, room.damping, room.dryWet}[index - 44];
    if (index == 48) return big.roomSize;
    if (index >= 52 && index <= 56)
        return std::array {big.dampingFrequency, big.preDelay, big.earlyGain, big.lateGain,
                           big.stereoWidth}[index - 52];
    if (index >= 75 && index <= 80)
        return std::array {model.drive, model.lowCut, model.highCut, model.inputGain,
                           model.outputGain, model.dryWet}[index - 75];
    if (index >= 81 && index <= 95)
    {
        const auto& band = slot.equalizer.bands[(index - 81) / 3];
        return std::array {band.frequency, band.gain, band.q}[(index - 81) % 3];
    }
    if (index >= 96 && index <= 101)
        return std::array {flanger.rate, flanger.depth, flanger.position, flanger.feedback,
                           flanger.stereoWidth, flanger.phase}[index - 96];
    if (index >= 104 && index <= 108)
        return std::array {phaser.pitch, phaser.resonance, phaser.depth, phaser.rate,
                           phaser.phaseOffset}[index - 104];
    if (index >= 110 && index <= 117)
        return std::array {gate.attack, gate.hold, gate.release, gate.threshold, gate.hysteresis,
                           gate.dryWet, gate.lowPass, gate.highPass}[index - 110];
    if (index == 119) return slot.utilityPanAngle / 1.5707963267948966F * 2.0F - 1.0F;
    if (index == 120) return slot.utilitySide * 0.5F;
    if (index == 121) return slot.filter.dryWet;
    const auto& filter = slot.filter.filter;
    const auto tone = [] (double hz) { return static_cast<float> (
        std::pow (std::log (std::max (10.0, hz) / 10.0) / std::log (1185.93), 1.0 / 1.620145)); };
    switch (index)
    {
    case 58: return static_cast<float> (std::log (filter.cutoffHz / 20.0) / std::log (750.0));
    case 59: return static_cast<float> (filter.resonance);
    case 60: return static_cast<float> (filter.drive);
    case 61: return static_cast<float> ((filter.combDelaySeconds - 0.0002) / 0.0198);
    case 62: return static_cast<float> (filter.combMix);
    case 63: return static_cast<float> (filter.combFeedback);
    case 64: return static_cast<float> (filter.waveshaperBias);
    case 65: return static_cast<float> (filter.normalizedWaveshaperLevel.value_or (filter.waveshaperLevel));
    case 66: return tone (filter.toneHighpassHz);
    case 67: return tone (filter.toneLowpassHz);
    default: return 0.0F;
    }
}

struct IndexedSource
{
    RuntimeModulationSource kind;
    std::size_t target;
};

std::optional<IndexedSource> indexedSource (std::string_view source) noexcept
{
    const auto indexed = [] (std::string_view text, std::string_view prefix,
                            std::size_t maximum)
        -> std::optional<std::size_t>
    {
        constexpr std::string_view suffix {":0"};
        if (text.size() <= prefix.size() + suffix.size()
            || text.substr (0, prefix.size()) != prefix
            || text.substr (text.size() - suffix.size()) != suffix)
            return std::nullopt;
        unsigned instance = 0;
        const auto number = text.substr (
            prefix.size(), text.size() - prefix.size() - suffix.size());
        if (number.empty() || number.front() == '0')
            return std::nullopt;
        const auto end = number.data() + number.size();
        const auto parsed = std::from_chars (number.data(), end, instance);
        if (parsed.ec != std::errc {} || parsed.ptr != end
            || instance == 0 || instance > maximum)
            return std::nullopt;
        return static_cast<std::size_t> (instance - 1);
    };
    if (const auto key = indexed (source, "Keytracking ", 4))
        return IndexedSource {RuntimeModulationSource::Keytracking, *key};
    if (const auto random = indexed (source, "Note On Randomise ", 4))
        return IndexedSource {RuntimeModulationSource::Randomise, *random};
    if (const auto multi = indexed (source, "Multi-mod ", 2))
        return IndexedSource {RuntimeModulationSource::MultiMod, *multi};
    if (const auto flip = indexed (source, "Note On Flip Flop ", 1))
        return IndexedSource {RuntimeModulationSource::FlipFlop, *flip};
    return std::nullopt;
}

std::optional<IndexedSource> indexedAmpSource (std::string_view source) noexcept
{
    if (const auto macro = macroSourceIndex (source))
        return IndexedSource {
            static_cast<RuntimeModulationSource> (
                static_cast<int> (RuntimeModulationSource::Macro1) + *macro),
            0};
    if (source == "Glidetracking:0")
        return IndexedSource {RuntimeModulationSource::Glide, 4};
    const auto indexed = [] (std::string_view text, std::string_view prefix,
                            std::size_t maximum)
        -> std::optional<std::size_t>
    {
        constexpr std::string_view suffix {":0"};
        if (text.size() <= prefix.size() + suffix.size()
            || text.substr (0, prefix.size()) != prefix
            || text.substr (text.size() - suffix.size()) != suffix)
            return std::nullopt;
        unsigned instance = 0;
        const auto number = text.substr (
            prefix.size(), text.size() - prefix.size() - suffix.size());
        const auto end = number.data() + number.size();
        if (number.empty() || number.front() == '0')
            return std::nullopt;
        const auto parsed = std::from_chars (number.data(), end, instance);
        if (parsed.ec != std::errc {} || parsed.ptr != end
            || instance == 0 || instance > maximum)
            return std::nullopt;
        return static_cast<std::size_t> (instance - 1);
    };
    if (const auto strike = indexed (source, "Strike ", 4))
        return IndexedSource {RuntimeModulationSource::Strike, *strike};
    if (const auto glide = indexed (source, "Glide ", 4))
        return IndexedSource {RuntimeModulationSource::Glide, *glide};
    if (const auto slide = indexed (source, "Slide ", 4))
        return IndexedSource {RuntimeModulationSource::Slide, *slide};
    if (const auto press = indexed (source, "Press ", 4))
        return IndexedSource {RuntimeModulationSource::Press, *press};
    if (const auto lift = indexed (source, "Lift ", 4))
        return IndexedSource {RuntimeModulationSource::Lift, *lift};
    if (const auto envelope = indexed (source, "Envelope ", 5))
    {
        if (*envelope >= 1)
            return IndexedSource {RuntimeModulationSource::Envelope, *envelope - 1};
        return std::nullopt;
    }
    if (const auto lfo = indexed (source, "LFO ", 5))
        return IndexedSource {RuntimeModulationSource::Lfo, *lfo};
    if (const auto math = indexed (source, "Math ", 4))
        return IndexedSource {RuntimeModulationSource::Math, *math};
    return indexedSource (source);
}

std::optional<RuntimeModulationDestination> ampDestination (
    const std::string_view destination) noexcept
{
    if (destination == "Amp Envelope:0")
        return RuntimeModulationDestination::AmpAttack;
    if (destination == "Amp Envelope:1")
        return RuntimeModulationDestination::AmpEnvelopeDecay;
    if (destination == "Amp Envelope:2")
        return RuntimeModulationDestination::AmpEnvelopeSustain;
    if (destination == "Amp Envelope:3")
        return RuntimeModulationDestination::AmpEnvelopeRelease;
    if (destination == "Amp Envelope:4")
        return RuntimeModulationDestination::AmpEnvelopeLevel;
    if (destination == "Amp Envelope:5")
        return RuntimeModulationDestination::AmpEnvelopePluckLevel;
    if (destination == "Amp Envelope:6")
        return RuntimeModulationDestination::AmpEnvelopePluckWidth;
    return std::nullopt;
}

std::optional<std::pair<std::size_t, std::size_t>> mixerDestination (
    std::string_view destination, std::string_view prefix,
    std::size_t slotMaximum, std::size_t parameterMaximum) noexcept
{
    if (destination.substr (0, std::min (prefix.size(), destination.size())) != prefix)
        return std::nullopt;
    const auto middle = destination.find (" Mixer Gain:", prefix.size());
    if (middle == std::string_view::npos)
        return std::nullopt;
    unsigned slot = 0;
    unsigned parameter = 0;
    const auto slotText = destination.substr (
        prefix.size(), middle - prefix.size());
    const auto parameterText = destination.substr (
        middle + std::string_view (" Mixer Gain:").size());
    if (slotText.empty() || slotText.front() == '0'
        || parameterText.size() != 1
        || parameterText.front() < '0' || parameterText.front() > '9')
        return std::nullopt;
    const auto slotEnd = slotText.data() + slotText.size();
    const auto parameterEnd = parameterText.data() + parameterText.size();
    const auto parsedSlot = std::from_chars (slotText.data(), slotEnd, slot);
    const auto parsedParameter = std::from_chars (
        parameterText.data(), parameterEnd, parameter);
    if (parsedSlot.ec != std::errc {} || parsedSlot.ptr != slotEnd
        || parsedParameter.ec != std::errc {}
        || parsedParameter.ptr != parameterEnd
        || slot == 0 || slot > slotMaximum
        || parameter >= parameterMaximum)
        return std::nullopt;
    return std::pair {static_cast<std::size_t> (slot - 1),
                      static_cast<std::size_t> (parameter)};
}

std::optional<std::size_t> sourceFilterDestination (
    std::string_view destination, const std::size_t parameter) noexcept
{
    constexpr std::string_view prefix {"Source "};
    const auto suffixLength = std::string_view {" Filter:0"}.size();
    if (destination.size() <= prefix.size() + suffixLength
        || destination.substr (0, prefix.size()) != prefix
        || destination.substr (
            destination.size() - suffixLength, suffixLength - 1)
                != " Filter:"
        || destination.back() - '0' != static_cast<int> (parameter))
        return std::nullopt;
    unsigned slot = 0;
    const auto number = destination.substr (
        prefix.size(), destination.size() - prefix.size() - suffixLength);
    const auto end = number.data() + number.size();
    const auto parsed = std::from_chars (number.data(), end, slot);
    if (parsed.ec != std::errc {} || parsed.ptr != end
        || slot == 0 || slot > 6)
        return std::nullopt;
    return static_cast<std::size_t> (slot - 1);
}

bool validRouteDestinationInstance (const std::string_view destination)
{
    const auto colon = destination.rfind (':');
    if (colon == std::string_view::npos)
        return false;
    const auto module = destination.substr (0, colon);
    const auto valid = [&module] (
        std::string_view prefix, std::string_view suffix,
        unsigned first, unsigned last)
    {
        if (module.size() <= prefix.size() + suffix.size()
            || module.substr (0, prefix.size()) != prefix
            || module.substr (module.size() - suffix.size()) != suffix)
            return false;
        const auto text = module.substr (
            prefix.size(), module.size() - prefix.size() - suffix.size());
        unsigned instance = 0;
        const auto end = text.data() + text.size();
        const auto parsed = std::from_chars (text.data(), end, instance);
        return parsed.ec == std::errc {} && parsed.ptr == end
            && instance >= first && instance <= last;
    };
    if (module.substr (0, 7) == "Source ")
        return valid ("Source ", " Mixer Gain", 1, 6)
            || valid ("Source ", " Filter", 1, 6)
            || valid ("Source ", "", 1, 6);
    if (module.substr (0, 7) == "Filter ")
        return valid ("Filter ", " Mixer Gain", 1, 2)
            || valid ("Filter ", "", 1, 2);
    if (module.substr (0, 7) == "Effect ")
        return valid ("Effect ", "", 1, 12);
    if (module.substr (0, 9) == "Envelope ")
        return valid ("Envelope ", "", 2, 5);
    if (module.substr (0, 4) == "LFO ")
        return valid ("LFO ", "", 1, 5);
    if (module.substr (0, 10) == "Multi-mod ")
        return valid ("Multi-mod ", "", 1, 2);
    if (module.substr (0, 5) == "Math ")
        return valid ("Math ", "", 1, 4);
    return true;
}

// An empty result means the upgraded preset can keep the destination at its base setting.
std::string rejectedRouteField (
    const preset::ModMatrixConnection& connection, const Parameters& parameters)
{
    const std::string_view source = connection.source;
    const auto instance = [source] (std::string_view prefix, char first, char last)
    {
        return source.size() == prefix.size() + 3 && source.substr (0, prefix.size()) == prefix
            && source[prefix.size()] >= first && source[prefix.size()] <= last
            && source.substr (prefix.size() + 1) == ":0";
    };
    const bool known = macroSourceIndex (source) || source == "Amp Envelope:0"
        || source == "Glidetracking:0" || source == "Note On Flip Flop 1:0"
        || instance ("Envelope ", '2', '5') || instance ("LFO ", '1', '5')
        || instance ("Math ", '1', '4') || instance ("Strike ", '1', '4')
        || instance ("Slide ", '1', '4') || instance ("Press ", '1', '4')
        || instance ("Glide ", '1', '4') || instance ("Lift ", '1', '4')
        || instance ("Keytracking ", '1', '4') || instance ("Note On Randomise ", '1', '4')
        || instance ("Multi-mod ", '1', '2');
    const auto destination = preset::routeDestinationField (connection.destination);
    const bool validDestination = destination
        && validRouteDestinationInstance (connection.destination);
    // An inherited slot with one empty endpoint has no effect. The other endpoint must be known.
    const bool emptySource = source == "No Modulation:0";
    const bool emptyDestination = connection.destination == "No Modulation:0";
    if ((connection.inherited || emptyDestination) && emptySource != emptyDestination)
        return emptySource ? (validDestination ? std::string {} : "dest")
                           : (known ? std::string {} : "source");
    if (! validDestination)
        return "dest";
    // A setting of an inactive effect or source type is not in the document.
    // Check the slot type, not the setting name.
    const auto module = connection.destination.substr (0, connection.destination.find (':'));
    const auto slot = slotDestination (connection.destination, connection.destination.substr (module.size()))
                   || slotDestination (connection.destination, connection.destination.substr (module.size()), "Effect ");
    const auto field = slot ? module + " Type" : destination->field;
    const auto& defaults = preset::baseline().parameters;
    if (! parameters.count (field)
        && std::none_of (defaults.begin(), defaults.end(),
            [&] (const auto& item) { return item.id == field; }))
        return field;
    if (known && module.compare (0, 7, "Effect ") == 0)
    {
        const auto type = number (parameters, field);
        if (type >= static_cast<int> (preset::EffectType::Empty)
            && type <= static_cast<int> (preset::EffectType::UtilityGain)
            && type == std::floor (type))
        {
            const auto settings = preset::effectSettings (
                static_cast<preset::EffectType> (static_cast<int> (type)));
            const auto name = destination->field.substr (module.size() + 1);
            if (std::none_of (settings.begin(), settings.end(),
                              [&] (const auto& setting) { return setting.name == name; }))
                return {};
        }
    }
    if (known && connection.inherited)
        return {};
    return known ? "pair" : "source";
}

void compileMpeCurves (
    const preset::PresetDocument& document, RuntimePreset& runtime,
    RuntimePresetResult& result)
{
    struct Family
    {
        std::string_view prefix;
        std::array<ModulationCurve, 4>* curves;
        float minimum;
        float maximum;
    };
    const std::array<Family, 5> families {{
        {"STRIKE", &runtime.mpeCurves.strike, 0.0F, 1.0F},
        {"GLIDE", &runtime.mpeCurves.glide, -1.0F, 1.0F},
        {"SLIDE", &runtime.mpeCurves.slide,
            runtime.mpeSlideRelative ? -1.0F : 0.0F,
            1.0F},
        {"PRESS", &runtime.mpeCurves.press, 0.0F, 1.0F},
        {"LIFT", &runtime.mpeCurves.lift, 0.0F, 1.0F},
    }};
    const bool legacyStoredNumbers =
        preset::isEquator1Version (document.version().value);

    for (const auto& expression : document.expressionCurves())
    {
        const auto family = std::find_if (
            families.begin(), families.end(), [&expression] (const Family& candidate)
            {
                return expression.name.size() == candidate.prefix.size() + 1
                    && std::string_view (expression.name).substr (
                        0, candidate.prefix.size()) == candidate.prefix;
            });
        if (family == families.end()
            || expression.name.back() < '0' || expression.name.back() > '3')
        {
            result.diagnostics.push_back ({
                RuntimePresetError::UnsupportedCurveShape, 0, {}, 0, 0, expression.name});
            continue;
        }

        const auto instance =
            static_cast<std::size_t> (expression.name.back() - '0');
        if (expression.points.empty())
        {
            const std::array<ModulationCurveInput, 2> identity {{
                {family->minimum, family->minimum, 0.0F},
                {family->maximum, family->maximum, 0.0F}
            }};
            const auto curve = compileModulationCurve (
                identity.data(), identity.size(),
                family->minimum, family->maximum);
            if (! curve.valid())
            {
                result.diagnostics.push_back ({
                    RuntimePresetError::UnsupportedCurveShape, 0, {}, 0, 0, expression.name, curve.error});
                continue;
            }
            (*family->curves)[instance] = curve.curve;
            continue;
        }
        bool parsed = true;
        auto conversion = CurveConversion::None;
        if (family->prefix == "SLIDE")
        {
            const auto first = legacyStoredNumbers
                ? preset::parseStoredNumber (expression.points.front().x.value)
                : parsedNumber (expression.points.front().x.value);
            if (! first)
                parsed = false;
            else if (runtime.mpeSlideRelative && *first == 0.0)
                conversion = CurveConversion::AbsoluteToRelative;
            else if (! runtime.mpeSlideRelative && *first == -1.0)
                conversion = CurveConversion::RelativeToAbsolute;
            else if (*first != (runtime.mpeSlideRelative ? -1.0 : 0.0))
                parsed = false;
        }
        const auto curve = parsed
            ? compileStoredCurve (
                expression.points, family->minimum, family->maximum,
                conversion, legacyStoredNumbers)
            : ModulationCurveResult { {}, ModulationCurveError::InvalidCoordinate};
        if (! curve.valid())
        {
            result.diagnostics.push_back ({
                RuntimePresetError::UnsupportedCurveShape, 0, {}, 0, 0, expression.name, curve.error});
            continue;
        }
        (*family->curves)[instance] = curve.curve;
        (*family->curves)[instance].expression = true;
    }
}

bool legacyKeytrackingAboveUnity (const preset::KeytrackingCurve& curve)
{
    return parsedNumber (curve.mode.value)
            == std::optional<double> {1.0}
        && std::any_of (
            curve.points.begin(), curve.points.end(),
            [] (const preset::KeytrackingPoint& point)
    {
        const auto amount = parsedNumber (point.amount.value);
        return amount
            && static_cast<float> (*amount) > 1.0F;
    });
}

bool compileKeytrackingLane (
    const preset::PresetDocument& document, const std::size_t instance,
    RuntimeKeytracking& runtime, const bool extendAboveUnity)
{
    const auto curve = std::find_if (
        document.keytrackingCurves().begin(), document.keytrackingCurves().end(),
        [instance] (const preset::KeytrackingCurve& candidate)
        {
            return candidate.curve == instance + 1;
        });
    if (curve == document.keytrackingCurves().end()
        || std::count_if (
            document.keytrackingCurves().begin(), document.keytrackingCurves().end(),
            [instance] (const preset::KeytrackingCurve& candidate)
            {
                return candidate.curve == instance + 1;
            }) != 1)
        return false;
    const auto mode = parsedNumber (curve->mode.value);
    if (! mode || *mode != std::floor (*mode) || *mode < 0.0 || *mode > 3.0)   // tropic: Limit MIN too
        return false;
    std::array<ModulationCurveInput, maxCurvePoints> points {};
    if (curve->points.empty()
        && preset::isEquator1Version (document.version().value))   // tropic: every kind, not only the first two (fixes.py, "Equator 1's blank key tracking curves")
    {
        points = {{
            {0.0F, 0.0F, 0.0F},
            {1.0F, 1.0F, 0.0F},
        }};
        const auto compiled = compileModulationCurve (points.data(), 2);
        runtime = {*mode == 1.0 ? KeytrackingMode::Scale : *mode == 2.0 ? KeytrackingMode::LimitMax
                       : *mode == 3.0 ? KeytrackingMode::LimitMin : KeytrackingMode::Add, compiled.curve};
        return compiled.valid();
    }
    const bool legacyModeOne =
        preset::isEquator1Version (document.version().value)
        && *mode == 1.0;
    const bool aboveUnity =
        legacyModeOne && legacyKeytrackingAboveUnity (*curve);
    if (aboveUnity && ! extendAboveUnity)
        return false;
    if (curve->points.size() < 2 || curve->points.size() > maxRouteCurvePoints)
        return false;
    const bool descending = [&]
    {
        const auto first = parsedNumber (curve->points.front().pitch.value);
        const auto last = parsedNumber (curve->points.back().pitch.value);
        return first && last && *first > *last;
    }();
    for (std::size_t index = 0; index < curve->points.size(); ++index)
    {
        const auto& point = curve->points[
            descending ? curve->points.size() - index - 1U : index];
        const auto x = parsedNumber (point.pitch.value);
        const auto y = parsedNumber (point.amount.value);
        if (! x || ! y
            || (aboveUnity && *y > legacyModeOneKeytrackingMaximum))
            return false;
        points[index] = {
            static_cast<float> (*x),
            // tropic: (Equator 1 has them a hair below 0, and above 1 where 1 is no limit already)
            std::clamp (static_cast<float> (*y), 0.0F, aboveUnity ? 2.0F : 1.0F), 0.0F};
    }
    const auto compiled = compileModulationCurve (
        points.data(), curve->points.size(), 0.0F,
        aboveUnity
            ? static_cast<float> (legacyModeOneKeytrackingMaximum) : 1.0F);
    if (! compiled.valid())
        return false;
    runtime = {
        // tropic: Studio's four kinds, as its manual names them: Add, Scale, Limit MAX, Limit MIN (fixes.py, "key
        // tracking's four kinds")
        *mode == 1.0 ? KeytrackingMode::Scale : *mode == 2.0 ? KeytrackingMode::LimitMax
            : *mode == 3.0 ? KeytrackingMode::LimitMin : KeytrackingMode::Add,
        compiled.curve};
    return true;
}

std::optional<float> requiredNumber (
    const Parameters& parameters, const std::string& id)
{
    const auto entry = parameters.find (id);
    const auto token = entry == parameters.end()
        ? std::string_view {} : std::string_view (entry->second);
    if (parameterReads != nullptr)
        recordRead (id, entry == parameters.end() ? nullptr : &token);
    if (entry == parameters.end())
        return std::nullopt;
    const auto value = preset::parseStoredNumber (token);
    return value ? std::optional<float> {static_cast<float> (*value)}
                 : std::nullopt;
}

bool compileMultiModLane (
    const preset::PresetDocument& document, const Parameters& parameters,
    const std::size_t instance, RuntimeMultiMod& runtime)
{
    const auto source = std::find_if (
        document.multiModCurves().begin(), document.multiModCurves().end(),
        [instance] (const preset::MultiModCurve& candidate)
        {
            return candidate.instance == instance + 1;
        });
    if (source == document.multiModCurves().end()
        || std::count_if (
            document.multiModCurves().begin(), document.multiModCurves().end(),
            [instance] (const preset::MultiModCurve& candidate)
            {
                return candidate.instance == instance + 1;
            }) != 1
        || source->points.size() < 2
        || source->points.size() > maxMultiModCurvePoints)
        return false;
    std::array<ModulationCurveInput, maxMultiModCurvePoints> points {};
    for (std::size_t point = 0; point < source->points.size(); ++point)
    {
        // tropic: fixes.py, "very small numbers in curves": 5.96e-8 is a number too
        const auto x = preset::parseStoredNumber (source->points[point].x.value);
        const auto y = preset::parseStoredNumber (source->points[point].y.value);
        const auto coefficient = source->points[point].coef
            ? preset::parseStoredNumber (source->points[point].coef->value)
            : std::optional<double> {0.0};
        if (! x || ! y || ! coefficient)
            return false;
        points[point] = {
            static_cast<float> (*x), static_cast<float> (*y),
            static_cast<float> (*coefficient)};
    }
    const auto curve = compileMultiModCurve (
        points.data(), source->points.size());
    if (! curve.valid())
        return false;

    const auto prefix = "Multi-mod " + std::to_string (instance + 1) + " ";
    const auto raw = [&parameters, &prefix] (const char* field)
    {
        return requiredNumber (parameters, prefix + field);
    };
    const auto mode = raw ("Mode");
    const auto trigger = raw ("Trigger Enabled");
    const auto release = raw ("Release Enabled");
    const auto sync = raw ("BPM Sync Enabled");
    const auto polarity = raw ("Polarity");
    const auto level = raw ("Level");
    const auto frequency = raw ("Frequency");
    const auto loopStart = raw ("Loop Start Position");
    const auto loopEnd = raw ("Loop End Position");
    const auto sustain = raw ("Sustain Position");
    const auto toggle = [] (const std::optional<float>& value)
    {
        return value && (*value == 0.0F || *value == 1.0F);
    };
    if (! mode || *mode != std::floor (*mode) || *mode < 0.0F || *mode > 2.0F
        || ! toggle (trigger) || ! toggle (release) || ! toggle (sync)
        || ! toggle (polarity)
        || ! level || *level < 0.0F || *level > 1.0F
        || ! frequency || *frequency < 0.0F || *frequency > 1.0F
        || ! loopStart || ! loopEnd
        || *loopStart < 0.0F || *loopEnd > 1.0F || *loopStart >= *loopEnd
        || ! sustain || *sustain < 0.0F || *sustain > 1.0F)
        return false;
    // tropic: Studio keeps a multi-mod's loop ends and hold point on drawn nodes: a position p is node round(p (n - 1)) of
    // the n nodes, a half going to the even node (JUCE's roundToInt); real presets store every one of them as k / (n - 1)
    const auto lastNode = static_cast<double> (source->points.size() - 1);
    const auto onNode = [&points, lastNode] (const float position)
    {
        const auto index = std::clamp (std::nearbyint (static_cast<double> (position) * lastNode), 0.0, lastNode);
        return points[static_cast<std::size_t> (index)].x;
    };
    auto heldStart = onNode (*loopStart);
    auto heldEnd = onNode (*loopEnd);
    if (heldStart >= heldEnd)
    {
        heldStart = *loopStart;
        heldEnd = *loopEnd;
    }
    const auto heldSustain = onNode (*sustain);
    // tropic: Studio starts a one-shot multi-mod with each key whether its Trigger is on or not (a loop with Trigger off
    // runs on from note to note, as here)
    runtime = {
        static_cast<MultiModMode> (static_cast<int> (*mode)),
        curve.curve, *trigger > 0.5F || static_cast<int> (*mode) == 0, *release > 0.5F, *sync > 0.5F,
        *polarity > 0.5F, *level, *frequency, heldStart, heldEnd, heldSustain};
    return true;
}

bool compileLfoLane (
    const Parameters& parameters, const std::size_t instance, RuntimeLfo& runtime)
{
    const auto prefix = "LFO " + std::to_string (instance + 1) + " ";
    const auto raw = [&parameters, &prefix] (const char* field)
    {
        return requiredNumber (parameters, prefix + field);
    };
    const auto sync = raw ("BPM Sync Enabled");
    const auto trigger = raw ("Trigger");
    const auto frequency = raw ("Frequency");
    const auto fade = raw ("Fade");
    const auto level = raw ("Level");
    const auto polarity = raw ("Polarity");
    const auto shape = raw ("Wave Shape");
    const auto unit = [] (const std::optional<float>& value)
    {
        return value && *value >= 0.0F && *value <= 1.0F;
    };
    const auto toggle = [] (const std::optional<float>& value)
    {
        return value && (*value == 0.0F || *value == 1.0F);
    };
    if (! toggle (sync) || ! toggle (trigger)
        || ! unit (frequency) || ! unit (fade) || ! unit (level)
        || ! toggle (polarity) || ! shape || *shape != std::floor (*shape)
        || *shape < 0.0F || *shape > 6.0F)
        return false;
    runtime = {
        static_cast<RuntimeLfo::Shape> (static_cast<int> (*shape)),
        *trigger > 0.5F, *sync > 0.5F, *polarity > 0.5F, *frequency, *level,
        0.0001F + 4.9999F * *fade};
    if (parameters.find ("Legacy Envelope Times") != parameters.end())   // tropic: as above
    {
        runtime.syncSteps = 28;
        if (runtime.sync)   // tropic: its knob goes to its stop before a route adds to it (fixes.py, "Equator 1's moved envelopes")
            runtime.frequency = static_cast<float> (std::nearbyint (28.0 * static_cast<double> (runtime.frequency)) / 28.0);
    }
    return true;
}

// tropic: Studio reads an LFO's sine, saw and triangle from 128 points with straight lines between them. A saw's last point is
// already at the top and a triangle's 64 up are followed by 64 down, so both climb a little faster than the phase, a triangle
// rests a moment at each end and a saw falls back across the last step (fixes.py, "an LFO's shapes are tables")
float lfoWave (const RuntimeLfo::Shape shape, const double phase, const bool exact) noexcept
{
    if (! exact)
    {
        const auto place = 128.0 * std::clamp (phase, 0.0, 1.0);
        const auto point = static_cast<int> (place);
        const auto at = [shape] (int index)
        {
            index &= 127;
            if (shape == RuntimeLfo::Shape::Square)   // tropic: up a step after the half, down a step before the end (fixes.py, "a square LFO's edges")
                return index > 64 ? 1.0 : 0.0;
            if (shape == RuntimeLfo::Shape::Sine)
                return 0.5 + 0.5 * std::sin (3.141592653589793 / 64.0 * index);
            return shape == RuntimeLfo::Shape::Triangle ? (index < 64 ? index : 127 - index) / 63.0 : index / 127.0;
        };
        const auto value = at (point) + (at (point + 1) - at (point)) * (place - point);
        return static_cast<float> (shape == RuntimeLfo::Shape::SawFall ? 1.0 - value : value);
    }
    switch (shape)
    {
    case RuntimeLfo::Shape::Square: return phase < 0.5 ? 0.0F : 1.0F;
    case RuntimeLfo::Shape::SawRise: return static_cast<float> (phase);
    case RuntimeLfo::Shape::SawFall: return static_cast<float> (1.0 - phase);
    case RuntimeLfo::Shape::Sine:
        return static_cast<float> (0.5 + 0.5 * std::sin (2.0 * 3.141592653589793 * phase));
    case RuntimeLfo::Shape::Triangle:
        return static_cast<float> (1.0 - std::abs (2.0 * phase - 1.0));
    default: return 0.0F;
    }
}

// tropic: the Random shape, from the value it left to the one it goes to, across each half cycle (fixes.py,
// "random LFO shapes")
float lfoRandomLine (const float from, const float to, const double phase) noexcept
{
    const auto along = 2.0 * phase - std::floor (2.0 * phase);
    return static_cast<float> (from + (to - from) * along);
}

bool compileMathLane (
    const Parameters& parameters, const std::size_t instance, RuntimeMath& runtime)
{
    const auto prefix = "Math " + std::to_string (instance + 1) + " ";
    const auto raw = [&parameters, &prefix] (const char* field)
    {
        return requiredNumber (parameters, prefix + field);
    };
    const auto mode = raw ("Mode");
    const auto first = raw ("Source 1 Amount");
    const auto second = raw ("Source 2 Amount");
    const auto scale = raw ("Scale Factor");
    const auto lag = raw ("Lag Amount");
    const auto quantise = raw ("Quantise Resolution");
    const auto unit = [] (const std::optional<float>& value)
    {
        return value && *value >= 0.0F && *value <= 1.0F;
    };
    if (! mode || *mode != std::floor (*mode) || *mode < 0.0F || *mode > 6.0F
        || ! unit (first) || ! unit (second) || ! unit (scale)
        || ! unit (lag) || ! unit (quantise))
        return false;
    runtime = {
        static_cast<RuntimeMath::Mode> (static_cast<int> (*mode)),
        *first, *second, *scale, *lag, *quantise};
    return true;
}

std::optional<EnvelopeSettings> compileEnvelope (
    const Parameters& parameters, const std::string& prefix,
    const bool ampEnvelope, std::string& rejected)
{
    // tropic: fixes.py, "Equator 1's envelopes": its longest stage is 5 s, not 32 (legacyParameters says which it is)
    const auto older = parameters.find ("Legacy Envelope Times");
    const double longest = older != parameters.end() && older->second == "1" ? 5.0 : 32.0;
    static_cast<void> (ampEnvelope);
    const auto value = [&] (const char* field, const double fallback = 0.0)
    {
        const auto name = prefix + field;
        const auto entry = parameters.find (name);
        const auto token = entry == parameters.end()
            ? std::string_view {} : std::string_view (entry->second);
        if (parameterReads != nullptr)
            recordRead (name, entry == parameters.end() ? nullptr : &token);
        return entry == parameters.end()
            ? std::optional<double> {fallback}
            : preset::parseStoredNumber (token);
    };
    const auto repeatValue = value ("Repeat Type");
    const auto syncValue = value ("BPM Sync Enabled");
    if (! repeatValue || *repeatValue < 0.0 || *repeatValue > 3.0
        || *repeatValue != std::floor (*repeatValue))
    {
        rejected = prefix + "Repeat Type";
        return std::nullopt;
    }
    if (! syncValue || (*syncValue != 0.0 && *syncValue != 1.0))
    {
        rejected = prefix + "BPM Sync Enabled";
        return std::nullopt;
    }
    const auto attackSlope = value ("Attack Slope");
    const auto decaySlope = value ("Decay Slope");
    const auto releaseSlope = value ("Release Slope");
    if (! attackSlope || std::abs (*attackSlope) > 1.0)
        rejected = prefix + "Attack Slope";
    else if (! decaySlope || std::abs (*decaySlope) > 1.0)
        rejected = prefix + "Decay Slope";
    else if (! releaseSlope || std::abs (*releaseSlope) > 1.0)
        rejected = prefix + "Release Slope";
    if (! attackSlope || ! decaySlope || ! releaseSlope
        || std::abs (*attackSlope) > 1.0 || std::abs (*decaySlope) > 1.0
        || std::abs (*releaseSlope) > 1.0)
        return std::nullopt;
    const auto unitValue = [&] (const char* field, const double fallback = 0.0)
    {
        const auto raw = value (field, fallback);
        return raw && *raw >= 0.0 && *raw <= 1.0
            ? std::optional<double> {*raw} : std::nullopt;
    };
    const auto attack = unitValue ("Attack");
    const auto decay = unitValue ("Decay");
    const auto sustain = unitValue ("Sustain", 1.0);
    const auto release = unitValue ("Release");
    const auto level = unitValue ("Level", 1.0);
    const auto pluckLevel = unitValue ("Pluck Off Level", 1.0);
    const auto pluckWidth = unitValue ("Pluck Off Width", 0.1);
    rejected = prefix + (! attack ? "Attack" : ! decay ? "Decay"
        : ! sustain ? "Sustain" : ! release ? "Release"
        : ! level ? "Level" : ! pluckLevel ? "Pluck Off Level" : "Pluck Off Width");
    if (! attack || ! decay || ! sustain || ! release || ! level
        || ! pluckLevel || ! pluckWidth)
        return std::nullopt;
    const auto seconds = [] (double raw, double offset, double maximum)
    {
        return static_cast<float> (offset + (maximum - offset) * raw * raw);
    };
    EnvelopeSettings result {
        static_cast<float> (*level),
        seconds (*attack, 0.0001, longest),
        seconds (*decay, 0.0001, longest),
        static_cast<float> (*sustain),
        seconds (*release, 0.005, longest),
        EnvelopeCurve (*decaySlope),
        EnvelopeCurve (*releaseSlope),
        static_cast<float> (*attack),
        EnvelopeCurve (-*attackSlope),
        static_cast<EnvelopeRepeat> (static_cast<int> (*repeatValue)),
        static_cast<float> (*pluckLevel),
        seconds (*pluckWidth, 0.0001, 2.0),
        *syncValue == 1.0,
        static_cast<float> (*decay),
        static_cast<float> (*release),
        static_cast<float> (*pluckWidth),
    };
    result.longestSeconds = static_cast<float> (longest);
    if (result.sync)
    {
        result.attackSeconds = static_cast<float> (
            syncedEnvelopeSeconds (*attack, 120.0));
        result.decaySeconds = static_cast<float> (
            syncedEnvelopeSeconds (*decay, 120.0));
    }
    rejected.clear();
    return result;
}

FilterConfig compileFilter (const Parameters& parameters, const std::string& prefix,
                            bool additiveComb = false,
                            double defaultType = 0.0, double defaultCutoff = 55.0 / 93.0,
                            double defaultResonance = 0.1)
{
    const auto raw = [&] (const char* field, double fallback = 0.0)
    {
        return number (parameters, prefix + field, fallback);
    };
    const auto unit = [&] (const char* field, double fallback = 0.0)
    {
        return std::clamp (raw (field, fallback), 0.0, 1.0);
    };

    FilterConfig filter;
    const auto type = raw ("Type", defaultType);
    if (type >= static_cast<int> (FilterType::LP12) && type <= static_cast<int> (FilterType::Wavefolder)
        && type == std::floor (type))
    {
        filter.type = static_cast<FilterType> (static_cast<int> (type));
        filter.enabled = raw ("Enabled") > 0.5;
    }
    filter.cutoffHz = 20.0 * std::pow (750.0, unit ("Cutoff", defaultCutoff));
    filter.resonance = unit ("Resonance", defaultResonance);
    filter.keytracking = std::clamp (raw ("Keytracking"), -1.0, 1.0);
    filter.drive = unit ("Drive");
    filter.additiveComb = additiveComb;
    const auto delay = unit ("Comb Delay", 0.5);
    filter.combDelaySeconds = additiveComb
        ? 0.0002 + 0.0198 * delay : 0.0005 * std::pow (100.0, delay);
    filter.combMix = std::clamp (raw ("Comb Mix"), -1.0, 1.0);
    filter.combFeedback = std::clamp (raw ("Comb Feedback"), -1.0, 1.0);
    filter.waveshaperBias = unit ("Waveshaper Bias");
    filter.normalizedWaveshaperLevel = unit ("Waveshaper Level", 1.0);
    filter.waveshaperLevel = mixerGain (static_cast<float> (*filter.normalizedWaveshaperLevel));
    filter.toneEnabled = raw ("Tone Enabled") > 0.5;
    filter.tonePost = raw ("Tone Post Mode Enabled") > 0.5;
    filter.toneHighpassHz = 10.0 * std::pow (1500.0, unit ("Tone HPF"));
    filter.toneLowpassHz = 10.0 * std::pow (1500.0, unit ("Tone LPF", 1.0));
    return filter;
}

float utilityGain (double raw)
{
    if (raw <= 0.0)
        return 0.0F;
    const double decibels = -100.0 + 136.0 * std::pow (std::clamp (raw, 0.0, 1.0),
                                                        1.0 / 2.254249334335327);
    return static_cast<float> (std::pow (10.0, decibels / 20.0));
}

void compileEffects (RuntimeEffectChain& effects, const Parameters& parameters,
                     RuntimePresetResult& result)
{
    for (std::size_t row = 0; row < effects.performance.size(); ++row)
        effects.performance[row] = performancePadSlot (performancePadEffects[row]);
    effects.bypass = number (parameters, "Effects Bypass") > 0.5;
    effects.feedback = static_cast<float> (std::clamp (
        number (parameters, "Effect Routing Feedback"), 0.0, 1.0));
    if (effects.bypass)
        return;
    const auto routing = number (parameters, "Effect Routing Type");
    if (routing == 0.0)
        effects.routing = EffectRouting::Mixed;
    else if (routing == 1.0)
        effects.routing = EffectRouting::Parallel;
    else if (routing == 2.0)
        effects.routing = EffectRouting::MixedFeedback;
    else if (routing == 3.0)
        effects.routing = EffectRouting::ParallelFeedback;
    else
        result.diagnostics.push_back ({RuntimePresetError::UnsupportedEffectRouting, 0, {}});
    for (std::size_t i = 0; i < effects.slots.size(); ++i)
    {
        auto& slot = effects.slots[i];
        const auto prefix = "Effect " + std::to_string (i + 1) + " ";
        const auto type = number (parameters, prefix + "Type");
        slot.enabled = number (parameters, prefix + "Enabled") > 0.5;
        if (type >= static_cast<int> (EffectType::Empty)
            && type <= static_cast<int> (EffectType::UtilityGain) && type == std::floor (type))
            slot.type = static_cast<EffectType> (static_cast<int> (type));
        else
            slot.type = EffectType::Unknown;

        if (slot.type == EffectType::Empty || ! slot.enabled)
            continue;
        const auto raw = [&] (const std::string& field, double fallback = 0.0)
        {
            return number (parameters, prefix + field, fallback);
        };
        const auto unit = [&] (const std::string& field, double fallback)
        {
            return static_cast<float> (std::clamp (raw (field, fallback), 0.0, 1.0));
        };
        std::string rejected;
        const auto setting = [&] (const char* field, double fallback)
        {
            return std::clamp (raw (field, fallback), 0.0, 1.0);
        };
        const auto toggle = [&] (const char* field, bool fallback)
        {
            const auto value = raw (field, fallback ? 1.0 : 0.0);
            if (rejected.empty() && value != 0.0 && value != 1.0)
                rejected = field;
            return value == 1.0;
        };
        if (slot.type == EffectType::SimpleDelay || slot.type == EffectType::ModelDelay
            || slot.type == EffectType::GrainDelay)
            slot.delay.sync = toggle ("Delay BPM Sync Enabled", false);
        if (slot.type == EffectType::SimpleDelay)
        {
            const auto right = setting ("Delay Right Length", 0.25);
            const auto left = raw ("Legacy Stereo Channels") > 0.5
                ? setting ("Delay Left Length", right) : right;
            slot.delay.length = {left, right};
            slot.delay.legacy = raw ("Legacy Stereo Channels") > 0.5;   // tropic: as above
            slot.delay.link = toggle ("LR Delay Link Enabled", true);
        }
        else if (slot.type == EffectType::ModelDelay)
        {
            const auto right = setting ("Delay Right Length", 0.25);
            slot.delay.length = {right, right};
            slot.delay.link = toggle ("LR Delay Link Enabled", true);
        }
        switch (slot.type)
        {
            case EffectType::Bitcrusher:
                slot.bitcrusher = {
                    unit ("Bitcrusher Drive", 0.0), unit ("Bitcrusher Crush", 0.0),
                    unit ("Bitcrusher Reduce", 0.0), unit ("Bitcrusher Tone", 1.0),
                    unit ("Bitcrusher Dry / Wet", 1.0), unit ("Bitcrusher Level", 1.0)};
                break;
            case EffectType::SimpleDistortion:
                slot.simpleDistortion = {
                    unit ("Simple Distortion Drive", 0.2),
                    unit ("Simple Distortion Bass", 0.5),
                    unit ("Simple Distortion Tone", 1.0),
                    unit ("Simple Distortion Fuzz", 0.75),
                    unit ("Simple Distortion Bite", 0.2),
                    unit ("Simple Distortion Dry / Wet", 1.0),
                    unit ("Simple Distortion Level", 0.4)};
                break;
            case EffectType::Equalizer:
                for (std::size_t band = 0; band < slot.equalizer.bands.size(); ++band)
                {
                    const auto numberText = std::to_string (band + 1);
                    const double frequencyDefault = (static_cast<double> (band) + 1.0) / 6.0;
                    const auto typeValue = raw ("EQ Type " + numberText, 0.0);
                    if (rejected.empty() && (typeValue < 0.0 || typeValue > 2.0 || typeValue != std::floor (typeValue)))
                        rejected = "EQ Type " + numberText;
                    auto& compiled = slot.equalizer.bands[band];
                    compiled.frequency = unit ("EQ Frequency " + numberText, frequencyDefault);
                    compiled.gain = static_cast<float> (std::clamp (
                        raw ("EQ Gain " + numberText), -1.0, 1.0));
                    compiled.q = unit ("EQ Q " + numberText, 0.2);
                    compiled.type = typeValue == 1.0 ? EqualizerBandType::LowShelf
                        : typeValue == 2.0 ? EqualizerBandType::HighShelf
                                           : EqualizerBandType::Peak;
                }
                break;
            case EffectType::Compressor:
            {
                auto& c = slot.compressor;
                c.inGain = unit ("Compressor In Gain", c.inGain);
                c.threshold = unit ("Compressor Threshold", c.threshold);
                c.ratio = unit ("Compressor Ratio", c.ratio);
                c.attack = unit ("Compressor Attack", c.attack);
                c.release = unit ("Compressor Release", c.release);
                c.outGain = unit ("Compressor Out Gain", c.outGain);
                c.dryWet = unit ("Compressor Dry / Wet", unit ("Compressor Mix", c.dryWet));
                break;
            }
            case EffectType::Phaser:
            {
                const auto stages = raw ("Phaser Stages", slot.phaser.stages);
                if (rejected.empty()
                    && (stages < 0.0 || stages > 3.0 || stages != std::floor (stages)))
                    rejected = "Phaser Stages";
                auto& p = slot.phaser;
                p.pitch = unit ("Phaser Pitch", p.pitch);
                p.resonance = unit ("Phaser Resonance", p.resonance);
                p.depth = unit ("Phaser Depth", p.depth);
                p.rate = unit ("Phaser Rate", p.rate);
                p.phaseOffset = unit ("Phaser Phase Offset", p.phaseOffset);
                p.dryWet = unit ("Phaser Dry / Wet", p.dryWet);
                p.sync = toggle ("Phaser Sync", p.sync);
                p.feedback = toggle ("Phaser Feedback", p.feedback);
                p.stages = static_cast<int> (std::clamp (stages, 0.0, 3.0));
                break;
            }
            case EffectType::NoiseGate:
                slot.noiseGate = {
                    unit ("Noise Gate Attack", slot.noiseGate.attack),
                    unit ("Noise Gate Hold", slot.noiseGate.hold),
                    unit ("Noise Gate Release", slot.noiseGate.release),
                    unit ("Noise Gate Threshold", slot.noiseGate.threshold),
                    unit ("Noise Gate Hysteresis", slot.noiseGate.hysteresis),
                    unit ("Noise Gate Dry / Wet", slot.noiseGate.dryWet),
                    unit ("Noise Gate Low Pass", slot.noiseGate.lowPass),
                    unit ("Noise Gate High Pass", slot.noiseGate.highPass)};
                break;
            case EffectType::ModelDistortion:
            {
                const auto kind = raw ("Model Distortion Kind", slot.modelDistortion.kind);
                if (rejected.empty() && (kind < 0.0 || kind > 24.0 || kind != std::floor (kind)))
                    rejected = "Model Distortion Kind";
                auto& model = slot.modelDistortion;
                model.drive = unit ("Model Distortion Drive", model.drive);
                model.kind = static_cast<int> (std::clamp (kind, 0.0, 24.0));
                model.lowCut = unit ("Model Distortion Low Cut", model.lowCut);
                model.highCut = unit ("Model Distortion High Cut", model.highCut);
                model.inputGain = unit ("Model Distortion Input Gain", model.inputGain);
                model.outputGain = unit ("Model Distortion Output Gain", model.outputGain);
                model.dryWet = unit ("Model Distortion Dry / Wet", model.dryWet);
                break;
            }
            case EffectType::Chorus:
                slot.chorus = {
                    unit ("Chorus Depth", slot.chorus.depth),
                    unit ("Chorus Speed", slot.chorus.speed),
                    unit ("Chorus Stereo Width", slot.chorus.stereoWidth),
                    unit ("Chorus Dry / Wet", slot.chorus.dryWet)};
                slot.chorus.settled = parameters.find ("Legacy Envelope Times") != parameters.end();   // tropic: Equator 1's
                break;
            case EffectType::RoomReverb:
                slot.roomReverb = {
                    unit ("Room Reverb Delay", 0.15),
                    unit ("Room Reverb Size", 0.1),
                    unit ("Room Reverb Damping", 0.7),
                    unit ("Room Reverb Dry / Wet", 0.25)};
                break;
            case EffectType::BigReverb:
                slot.bigReverb = {
                    unit ("Big Reverb Room Size", 0.5),
                    unit ("Big Reverb Decay", 0.7),
                    unit ("Big Reverb Density", 0.14),
                    unit ("Big Reverb Damping Gain", 0.8),
                    unit ("Big Reverb Damping Frequency", 0.78),
                    unit ("Big Reverb Pre Delay", 0.33),
                    unit ("Big Reverb Early Gain", 0.75),
                    unit ("Big Reverb Late Gain", 0.75),
                    unit ("Big Reverb Stereo Width", 0.6),
                    unit ("Big Reverb Dry / Wet", 0.4)};
                break;
            case EffectType::Filter:
            {
                const auto typeValue = raw ("Filter Type", 7.0);
                if (typeValue < 0.0 || typeValue > 14.0 || typeValue != std::floor (typeValue))
                    rejected = "Filter Type";
                slot.filter.filter = compileFilter (
                    parameters, prefix + "Filter ", false, 7.0, 1.0, 0.0);
                slot.filter.filter.enabled = true;
                slot.filter.filter.combDelaySeconds = 0.0002 + 0.0198 * unit ("Filter Comb Delay", 0.5);
                const auto toneFrequency = [] (double value)
                {
                    return 10.0 * std::pow (1185.93, std::pow (value, 1.620145));
                };
                slot.filter.filter.toneHighpassHz = toneFrequency (unit ("Filter Tone HPF", 0.0));
                slot.filter.filter.toneLowpassHz = toneFrequency (unit ("Filter Tone LPF", 1.0));
                slot.filter.dryWet = unit ("Filter Dry / Wet", 1.0);
                break;
            }
            case EffectType::SimpleDelay:
            {
                const auto feedback = setting ("Simple Delay Right Feedback", 0.1);
                const auto wet = setting ("Simple Delay Right Wet", 0.6);
                const auto legacyStereo = raw ("Legacy Stereo Channels") > 0.5;
                slot.simpleDelay = {
                    {legacyStereo
                         ? setting ("Simple Delay Left Feedback", feedback)
                         : feedback, feedback},
                    {legacyStereo
                         ? setting ("Simple Delay Left Wet", wet)
                         : wet, wet}};
                break;
            }
            case EffectType::ModelDelay:
            {
                const auto model = raw ("Model Delay Model");
                const auto validModel = model == 0.0 || model == 1.0 || model == 2.0;
                if (! validModel && rejected.empty())
                    rejected = "Model Delay Model";
                slot.modelDelay = {
                    validModel ? static_cast<int> (model) : 0,
                    toggle ("Model Delay Ping Pong Enabled", false),
                    setting ("Model Delay LPF Frequency", 1.0),
                    setting ("Model Delay HPF Frequency", 0.0),
                    setting ("Model Delay Input Gain", 0.0),
                    setting ("Model Delay Drive", 0.0),
                    setting ("Model Delay Slew", 0.5),
                    setting ("Model Delay Feedback", 0.1),
                    setting ("Model Delay Crossover", 0.0),
                    setting ("Model Delay Tone", 1.0),
                    setting ("Model Delay Width", 1.0),
                    setting ("Model Delay Dry / Wet", 0.5)};
                break;
            }
            case EffectType::GrainDelay:
                slot.grainDelay = {
                    setting ("Grain Delay Time", 0.1157894730567932),
                    setting ("Grain Delay Rate", 0.2),
                    setting ("Grain Delay Density", 0.6),
                    setting ("Grain Delay Tilt", 0.5),
                    setting ("Grain Delay Spread", 0.5),
                    setting ("Grain Delay Detune", 0.0),
                    setting ("Grain Delay Pitch", 1.0),
                    setting ("Grain Delay Width", 0.4),
                    setting ("Grain Delay Dry", 1.0),
                    setting ("Grain Delay Wet", 0.4),
                    setting ("Grain Delay Feedback", 0.15)};
                break;
            case EffectType::Flanger:
            {
                auto& f = slot.flanger;
                f.rate = unit ("Flanger Rate", f.rate);
                f.depth = unit ("Flanger Depth", f.depth);
                f.position = unit ("Flanger Position", f.position);
                f.feedback = unit ("Flanger Feedback", f.feedback);
                f.stereoWidth = unit ("Flanger Stereo Width", f.stereoWidth);
                f.phase = unit ("Flanger Phase", f.phase);
                f.mode = toggle ("Flanger Mode", f.mode);
                f.dryWet = unit ("Flanger Dry / Wet", f.dryWet);
                break;
            }
            case EffectType::UtilityGain:
            {
                constexpr float halfPi = 1.5707963267948966F;
                slot.utilityGainNormalized = unit (
                    "Utility Gain", 0.5);
                slot.utilityGain = utilityGain (
                    slot.utilityGainNormalized);
                const auto pan = static_cast<float> (std::clamp (
                    raw ("Utility Pan", 0.0), -1.0, 1.0));
                slot.utilityPanAngle = 0.5F * (pan + 1.0F) * halfPi;
                slot.utilitySide = 2.0F * unit ("Utility Width", 0.5);
                const auto output = raw ("Utility Output Config");
                const auto phaseLeft = raw ("Utility Phase Shift L");
                const auto phaseRight = raw ("Utility Phase Shift R");
                if (output != 0.0 && output != 1.0 && output != 2.0 && output != 3.0)
                    rejected = "Utility Output Config";
                else if (phaseLeft != 0.0 && phaseLeft != 1.0)
                    rejected = "Utility Phase Shift L";
                else if (phaseRight != 0.0 && phaseRight != 1.0)
                    rejected = "Utility Phase Shift R";
                slot.utilityOutput = {{{1.0F, 0.0F}, {0.0F, 1.0F}}};
                if (output == 1.0)
                    slot.utilityOutput = {{{1.0F, 0.0F}, {1.0F, 0.0F}}};
                else if (output == 2.0)
                    slot.utilityOutput = {{{0.0F, 1.0F}, {0.0F, 1.0F}}};
                else if (output == 3.0)
                    slot.utilityOutput = {{{0.0F, 1.0F}, {1.0F, 0.0F}}};
                slot.utilityPhaseLeft = phaseLeft == 1.0;
                slot.utilityPhaseRight = phaseRight == 1.0;
                break;
            }
            default:
                result.diagnostics.push_back ({
                    RuntimePresetError::UnsupportedEffectType, 0, {}, i + 1});
                continue;
        }
        if (! rejected.empty())
            result.diagnostics.push_back ({
                RuntimePresetError::UnsupportedEffectSetting, 0, {}, i + 1, 0, prefix + rejected});
    }
    const auto storage = planSimpleDelayStorage (effects, maximumEffectSampleRate);
    if (! storage.valid)
        result.diagnostics.push_back ({
            RuntimePresetError::EffectStorageLimitExceeded, 0, {}, storage.exceededSlot});
}

float addSample (float current, float input, float gain) noexcept
{
    const float sum = current + gain * input;
    if (! std::isfinite (sum))
        return current;
    return std::abs (sum) < std::numeric_limits<float>::min() ? 0.0F : sum;
}

} // namespace

std::string RuntimePresetResult::errorMessage (const preset::PresetDocument& document) const
{
    if (diagnostics.empty())
        return "The Solstice preset cannot compile.";

    const auto& first = diagnostics.front();
    if (first.error == RuntimePresetError::UnsupportedRoute
        && first.route == 0)
        return "The modulation graph contains an unsupported cycle.";
    if (first.error == RuntimePresetError::InvalidDocument)
    {
        if (! first.field.empty())
            return "The Solstice engine cannot import preset format "
                + document.version().value + ": " + first.field;
        return "The Solstice engine cannot play preset format " + document.version().value + ".";
    }
    if (first.route != 0 && first.route <= document.connections().size())
    {
        const auto& connection = document.connections()[first.route - 1];
        const auto route = "Modulation route " + std::to_string (first.route)
            + " (" + connection.source + " to " + connection.destination + ")";
        switch (first.error)
        {
            case RuntimePresetError::UnsupportedRoute:
                return route + " is unsupported.";
            case RuntimePresetError::DuplicateRoute:
                return route + " duplicates an earlier route.";
            case RuntimePresetError::RouteLimitExceeded:
                return route + " exceeds the limit of " + std::to_string (maxRuntimeRoutes) + " routes.";
            case RuntimePresetError::UnsupportedCurveShape:
                return route + " has an unsupported curve or amount.";
            case RuntimePresetError::UnsupportedModulationRule:
                return route + " has an unsupported source shape or setting.";
            default:
                break;
        }
    }

    const auto parameter = [&document] (const std::string& id) -> std::optional<double>
    {
        for (const auto& item : document.parameters())
            if (item.id == id)
                return preset::parseStoredNumber (item.value.value);
        return std::nullopt;
    };
    const auto source = "Source " + std::to_string (first.source);
    const auto effect = [&] (std::size_t slot)
    {
        static constexpr std::array<std::string_view, 17> names {
            "Empty", "Bitcrusher", "Simple Distortion", "Equalizer", "Chorus",
            "Simple Delay", "Model Delay", "Grain Delay", "Room Reverb", "Big Reverb",
            "Filter", "Compressor", "Model Distortion", "Flanger", "Phaser",
            "Noise Gate", "Utility Gain"};
        auto text = "Effect " + std::to_string (slot);
        const auto type = parameter (text + " Type");
        if (type && *type >= 0.0 && *type < static_cast<double> (names.size()) && *type == std::floor (*type))
            text += " (" + std::string (names[static_cast<std::size_t> (*type)]) + ")";
        return text;
    };
    switch (first.error)
    {
        case RuntimePresetError::MissingAsset:
            return source + " needs the asset " + first.assetId + ", which is unavailable.";
        case RuntimePresetError::UnsupportedSourceType:
            return source + " has an unsupported source type.";
        case RuntimePresetError::UnsupportedEffectType:
            return effect (first.effectSlot) + " is unsupported.";
        case RuntimePresetError::UnsupportedEffectSetting:
            return effect (first.effectSlot) + " has an unsupported setting.";
        case RuntimePresetError::EffectStorageLimitExceeded:
            return effect (first.effectSlot) + " exceeds the delay storage limit of "
                + std::to_string (maximumSimpleDelayRackFrames) + " frames.";
        case RuntimePresetError::UnsupportedEffectRouting:
            return "The effect routing type is unsupported.";
        case RuntimePresetError::UnsupportedFilterRouting:
            return "The filter routing type is unsupported.";
        case RuntimePresetError::UnsupportedEnvelopeRule:
            return first.field.empty()
                ? "The Amp Envelope rule is unsupported."
                : "The Amp Envelope field " + first.field + " has an unsupported value.";
        case RuntimePresetError::UnsupportedEnvelope2Rule:
            return "The Envelope 2 repeat, sync, or slope rule is unsupported.";
        case RuntimePresetError::UnsupportedModulationRule:
            return "A note modulation source has an unsupported shape or setting.";
        case RuntimePresetError::UnsupportedCurveShape:
            for (const char* slope : {"Attack", "Decay", "Release"})
                if (parameter (std::string ("Amp Envelope ") + slope + " Slope").value_or (0.0) != 0.0)
                    return "The Amp Envelope curve shape is unsupported.";
            return "An MPE expression curve has an unsupported shape.";
        default:
            break;
    }
    if (first.route != 0)
        return "Modulation route " + std::to_string (first.route) + " is unsupported.";
    return "The Solstice preset cannot compile.";
}

std::optional<std::pair<RuntimeModulationModuleKind, std::size_t>>
sourceModule (const RuntimeModulationSource source, const std::size_t target) noexcept
{
    switch (source)
    {
    case RuntimeModulationSource::Envelope2:
        return {{RuntimeModulationModuleKind::Envelope, 0}};
    case RuntimeModulationSource::Envelope:
        return {{RuntimeModulationModuleKind::Envelope, target}};
    case RuntimeModulationSource::Lfo1:
        return {{RuntimeModulationModuleKind::Lfo, 0}};
    case RuntimeModulationSource::Lfo:
        return {{RuntimeModulationModuleKind::Lfo, target}};
    case RuntimeModulationSource::Math:
        return {{RuntimeModulationModuleKind::Math, target}};
    case RuntimeModulationSource::MultiMod:
        return {{RuntimeModulationModuleKind::MultiMod, target}};
    default:
        return std::nullopt;
    }
}

std::optional<std::pair<RuntimeModulationModuleKind, std::size_t>>
destinationModule (
    const RuntimeModulationDestination destination, const std::size_t target) noexcept
{
    switch (destination)
    {
    case RuntimeModulationDestination::EnvelopeAttack:
    case RuntimeModulationDestination::EnvelopeRelease:
    case RuntimeModulationDestination::EnvelopePluckLevel:
    case RuntimeModulationDestination::EnvelopePluckWidth:
    case RuntimeModulationDestination::EnvelopeSustain:
    case RuntimeModulationDestination::EnvelopeDecay:
    case RuntimeModulationDestination::EnvelopeLevel:
        return {{RuntimeModulationModuleKind::Envelope, target}};
    case RuntimeModulationDestination::LfoLevel:
    case RuntimeModulationDestination::LfoFrequency:
    case RuntimeModulationDestination::LfoFade:
        return {{RuntimeModulationModuleKind::Lfo, target}};
    case RuntimeModulationDestination::MathSource1:
    case RuntimeModulationDestination::MathSource2:
    case RuntimeModulationDestination::MathScale:
    case RuntimeModulationDestination::MathQuantise:
    case RuntimeModulationDestination::MathLag:
        return {{RuntimeModulationModuleKind::Math, target}};
    case RuntimeModulationDestination::MultiModLevel:
    case RuntimeModulationDestination::MultiModFrequency:
        return {{RuntimeModulationModuleKind::MultiMod, target}};
    default:
        return std::nullopt;
    }
}

std::size_t modulationModuleIndex (
    const RuntimeModulationModuleKind kind, const std::size_t target) noexcept
{
    switch (kind)
    {
    case RuntimeModulationModuleKind::Envelope: return target;
    case RuntimeModulationModuleKind::Lfo: return 4 + target;
    case RuntimeModulationModuleKind::Math: return 9 + target;
    case RuntimeModulationModuleKind::MultiMod: return 13 + target;
    }
    return 0;
}

bool compileModulationOrder (
    RuntimePreset& runtime, const std::array<bool, 4>& envelopeCompiled,
    const std::array<bool, 5>& lfoCompiled,
    const std::array<bool, 4>& mathCompiled,
    const std::array<bool, 2>& multiModCompiled) noexcept
{
    std::array<bool, 15> present {};
    std::array<std::array<bool, 15>, 15> edges {};
    std::array<std::array<bool, 15>, 15> reachable {};
    const auto mark = [&] (
        const RuntimeModulationModuleKind kind, const std::size_t target)
    {
        if (target < (kind == RuntimeModulationModuleKind::Envelope ? 4
                    : kind == RuntimeModulationModuleKind::Lfo ? 5
                    : kind == RuntimeModulationModuleKind::Math ? 4 : 2))
            present[modulationModuleIndex (kind, target)] = true;
    };
    for (std::size_t i = 0; i < envelopeCompiled.size(); ++i)
        if (envelopeCompiled[i])
            mark (RuntimeModulationModuleKind::Envelope, i);
    for (std::size_t i = 0; i < lfoCompiled.size(); ++i)
        if (lfoCompiled[i])
            mark (RuntimeModulationModuleKind::Lfo, i);
    for (std::size_t i = 0; i < mathCompiled.size(); ++i)
        if (mathCompiled[i])
            mark (RuntimeModulationModuleKind::Math, i);
    for (std::size_t i = 0; i < multiModCompiled.size(); ++i)
        if (multiModCompiled[i])
            mark (RuntimeModulationModuleKind::MultiMod, i);
    for (std::size_t route = 0; route < runtime.modulationRouteCount; ++route)
    {
        const auto& value = runtime.modulationRoutes[route];
        if (value.weight == 0.0F)
            continue;
        const auto from = sourceModule (value.source, value.sourceTarget);
        const auto to = destinationModule (value.destination, value.target);
        if (from && to)
        {
            const auto first = modulationModuleIndex (from->first, from->second);
            const auto second = modulationModuleIndex (to->first, to->second);
            if (first != second)
            {
                present[first] = present[second] = true;
                edges[first][second] = true;
                reachable[first][second] = true;
            }
        }
    }
    for (std::size_t through = 0; through < present.size(); ++through)
        for (std::size_t from = 0; from < present.size(); ++from)
            for (std::size_t to = 0; to < present.size(); ++to)
                reachable[from][to] = reachable[from][to]
                    || reachable[from][through] && reachable[through][to];
    std::size_t liveRoutes = 0;
    for (std::size_t route = 0; route < runtime.modulationRouteCount; ++route)
    {
        const auto& value = runtime.modulationRoutes[route];
        if (value.weight != 0.0F)
        {
            const auto from = sourceModule (value.source, value.sourceTarget);
            const auto to = destinationModule (value.destination, value.target);
            if (from && to)
            {
                const auto first = modulationModuleIndex (
                    from->first, from->second);
                const auto second = modulationModuleIndex (
                    to->first, to->second);
                if (first != second && reachable[second][first])
                {
                    if (! value.inherited)
                        return false;
                    // Older cycles retain the base settings instead of adding a runtime dependency.
                    continue;
                }
            }
        }
        if (liveRoutes != route)
            runtime.modulationRoutes[liveRoutes] = value;
        ++liveRoutes;
    }
    runtime.modulationRouteCount = liveRoutes;
    edges = {};
    for (std::size_t route = 0; route < runtime.modulationRouteCount; ++route)
    {
        const auto& value = runtime.modulationRoutes[route];
        if (value.weight == 0.0F)
            continue;
        const auto from = sourceModule (value.source, value.sourceTarget);
        const auto to = destinationModule (value.destination, value.target);
        if (from && to)
        {
            const auto first = modulationModuleIndex (from->first, from->second);
            const auto second = modulationModuleIndex (to->first, to->second);
            if (first != second)
                edges[first][second] = true;
        }
    }
    std::array<bool, 15> used {};
    runtime.modulationOrderCount = 0;
    for (std::size_t count = 0; count < present.size(); ++count)
    {
        std::optional<std::size_t> next;
        for (std::size_t candidate = 0; candidate < present.size(); ++candidate)
        {
            if (! present[candidate] || used[candidate])
                continue;
            bool blocked = false;
            for (std::size_t input = 0; input < present.size(); ++input)
                if (present[input] && ! used[input] && edges[input][candidate])
                    blocked = true;
            if (! blocked)
            {
                next = candidate;
                break;
            }
        }
        if (! next)
            break;
        used[*next] = true;
        const auto index = *next;
        const auto kind = index < 4 ? RuntimeModulationModuleKind::Envelope
            : index < 9 ? RuntimeModulationModuleKind::Lfo
            : index < 13 ? RuntimeModulationModuleKind::Math
                         : RuntimeModulationModuleKind::MultiMod;
        const auto target = index < 4 ? index : index < 9 ? index - 4
            : index < 13 ? index - 9 : index - 13;
        runtime.modulationOrder[runtime.modulationOrderCount++] = {kind, target};
    }
    for (std::size_t index = 0; index < present.size(); ++index)
        if (present[index] && ! used[index])
            return false;
    return true;
}

static RuntimePresetResult compileParameters (const preset::PresetDocument& document,
                                       const Parameters& parameters, const AssetResolver* assets)
{
    const bool legacy = preset::isEquator1Version (document.version().value);
    RuntimePreset runtime;
    std::uint64_t presetIdentity = 14695981039346656037ULL;
    hashText (presetIdentity, document.uuid().value);
    runtime.presetIdentity = presetIdentity;
    runtime.noteSources = std::make_shared<RuntimeModulationSources>();
    for (std::size_t macro = 0; macro < runtime.macroDefaults.size(); ++macro)
        runtime.macroDefaults[macro] = static_cast<float> (std::round (100.0 * // tropic: Studio keeps whole percent
            std::clamp (number (
                parameters, "Macro " + std::to_string (macro + 1)), 0.0, 1.0)) / 100.0);
    runtime.presetGain = mixerGain (static_cast<float> (
        number (parameters, "Preset Level", 0.6615158319473267))) * std::pow (10.0F, 0.3F);
    for (const auto& slot : document.wavetableSlots())
        if (slot.source < runtime.sources.size())
            runtime.sources[slot.source].wavetableId = slot.id.value;
    for (const auto& instrument : document.samplerInstruments())
        if (instrument.source < runtime.sources.size())
            runtime.sources[instrument.source].instrumentId = instrument.uuid.value;
    if (legacy)
        for (std::size_t oscillator = 0; oscillator < 3; ++oscillator)
        {
            const auto id = "OSC " + std::to_string (oscillator + 1) + "Waveform";
            const auto found = std::find_if (
                document.parameters().begin(), document.parameters().end(),
                [&id] (const preset::ParameterRecord& parameter)
                { return parameter.id == id; });
            if (found != document.parameters().end())
                runtime.sources[oscillator].wavetableId = found->value.value;
        }

    for (std::size_t i = 0; i < runtime.filterSends.size(); ++i)
    {
        runtime.filters[i] = compileFilter (
            parameters, "Filter " + std::to_string (i + 1) + " ", true);   // tropic: every filter's comb adds, Equator 1's too
        for (std::size_t output = 0; output < runtime.filterSends[i].size(); ++output)
        {
            runtime.filterSendValues[i][output] = static_cast<float> (std::clamp (
                number (parameters, "Input " + std::to_string (i + 1) + " to "
                    + std::string (busNames[outputStart + output]) + " Mixer Gain"),
                0.0, 1.0));
            runtime.filterSends[i][output] = mixerGain (
                runtime.filterSendValues[i][output]);
        }
        runtime.filterInputGains[i] = mixerGain (static_cast<float> (
            std::clamp (number (
                parameters, "Input " + std::to_string (i + 1)
                    + " to Output"), 0.0, 1.0)));
    }

    const auto tuning = [&] (const char* field, double limit)
    {
        return std::round (std::clamp (number (parameters, field, 0.0), -limit, limit));
    };
    // tropic: Octave Shift and Transpose move the key played itself, before anything reads it: key tracking, the key
    // tables, the filters' key tracking and the sample zones all follow the key that sounds. Only Fine Tune is left on
    // the pitch alone (fixes.py, "Octave Shift and Transpose move the key").
    runtime.keyShift = static_cast<int> (12.0 * tuning ("Octave Shift", 3.0) + tuning ("Transpose", 11.0));
    const auto presetSemitones = static_cast<float> (0.01 * tuning ("Fine Tune", 99.0));   // a source adds keyShift where its pitch ignores the key
    RuntimePresetResult result;
    for (std::size_t i = 0; i < runtime.sources.size(); ++i)
    {
        if (! compileSource (runtime.sources[i], parameters, i, presetSemitones, runtime.keyShift))
            result.diagnostics.push_back ({RuntimePresetError::UnsupportedSourceType, i + 1, {}});
        runtime.sources[i].config.filter = compileFilter (
            parameters, "Source " + std::to_string (i + 1) + " Filter ", true);   // tropic: its comb adds too
        // tropic: wires to a source's level that all have no weight play it at full, whatever its knob says; one from the
        // volume envelope alone does not, nor any in a preset whose Modulation Legacy Mode is off (fixes.py, "a level wired to nothing is full")
        bool idle = false, wired = false;
        for (const auto& connection : document.connections())
            if (! legacy && connection.destination == "Source " + std::to_string (i + 1) + ":0")
            {
                const auto weight = preset::parseStoredNumber (connection.weight.value);
                wired = wired || ! weight || *weight != 0.0;
                idle = idle || connection.source != "Amp Envelope:0";
            }
        if (idle && ! wired && number (parameters, "Modulation Legacy Mode", 1.0) > 0.5)
        {
            runtime.sources[i].config.performance.normalizedLevel = 1.0F;
            runtime.sources[i].config.level = mixerGain (1.0F);
        }
    }
    runtime.oneOutput = legacy;
    if (legacy
        && number (parameters, "Legacy FM Enabled") > 0.5
        && ! legacyFmPaths (number (parameters, "Legacy FM Configuration"))
        && (number (parameters, "Legacy FM Depth A") != 0.0
            || number (parameters, "Legacy FM Depth B") != 0.0))
        result.diagnostics.push_back ({
            RuntimePresetError::UnsupportedModulationRule, 0, {}, 0, 0,
            "FM Configuration"});
    for (std::size_t bus = 0; bus < runtime.ringModSends.size(); ++bus)
    {
        runtime.ringModSendValues[bus] = static_cast<float> (std::clamp (number (
            parameters, "Ring Mod to " + std::string (busNames[bus]) + " Mixer Gain"), 0.0, 1.0));
        runtime.ringModSends[bus] = mixerGain (runtime.ringModSendValues[bus]);
    }
    const auto filterRouting = number (parameters, "Filter Routing Type");
    if (filterRouting == 0.0)
        runtime.filterRouting = FilterRouting::Serial;
    else if (filterRouting == 2.0)
        runtime.filterRouting = FilterRouting::Summed;
    else if (filterRouting == 3.0)
        runtime.filterRouting = FilterRouting::Mixed;
    else if (filterRouting != 1.0)
        result.diagnostics.push_back ({RuntimePresetError::UnsupportedFilterRouting, 0, {}});
    {
        ParameterReadLog effectReads;
        const ScopedParameterReads scope {effectReads};
        compileEffects (runtime.effects, parameters, result);
        runtime.effectsIdentity = effectReads.hash;
    }
    runtime.mpeSlideRelative =
        number (parameters, "Slide Absolute To Relative Mode Enabled", 1.0) > 0.5;
    // tropic: (fixes.py, "mono and the voice cap")
    runtime.voiceMode = static_cast<int> (std::lround (std::clamp (number (parameters, "Voice Mode", 0.0), 0.0, 2.0)));
    runtime.voiceCount = static_cast<int> (std::lround (std::clamp (number (parameters, "Voice Count", 16.0), 1.0, 16.0)));
    runtime.portamento = static_cast<float> (std::clamp (number (parameters, "Portamento Duration", 0.0), 0.0, 1.0));
    compileMpeCurves (document, runtime, result);

    std::string ampField;
    const auto ampEnvelope = compileEnvelope (
        parameters, "Amp Envelope ", true, ampField);
    if (! ampEnvelope)
    {
        const bool unsupportedShape =
            std::abs (number (parameters, "Amp Envelope Attack Slope")) > 1.0
            || std::abs (number (parameters, "Amp Envelope Decay Slope")) > 1.0
            || std::abs (number (parameters, "Amp Envelope Release Slope")) > 1.0;
        result.diagnostics.push_back ({
            unsupportedShape ? RuntimePresetError::UnsupportedCurveShape
                             : RuntimePresetError::UnsupportedEnvelopeRule,
            0, {}, 0, 0, ampField});
    }
    else
    {
        runtime.ampEnvelope = *ampEnvelope;
        for (auto& source : runtime.sources)
        {
            source.config.envelopeLevel = runtime.ampEnvelope.level;
            source.config.attackSeconds = runtime.ampEnvelope.attackSeconds;
            source.config.decaySeconds = runtime.ampEnvelope.decaySeconds;
            source.config.sustainLevel = runtime.ampEnvelope.sustainLevel;
            source.config.releaseSeconds = runtime.ampEnvelope.releaseSeconds;
            source.config.attackCurve = runtime.ampEnvelope.attackCurve;
            source.config.decayCurve = runtime.ampEnvelope.decayCurve;
            source.config.releaseCurve = runtime.ampEnvelope.releaseCurve;
            source.config.envelopeRepeat = runtime.ampEnvelope.repeat;
            source.config.pluckLevel = runtime.ampEnvelope.pluckLevel;
            source.config.pluckWidthSeconds = runtime.ampEnvelope.pluckWidthSeconds;
            source.config.envelopeSync = runtime.ampEnvelope.sync;
            source.config.normalizedAttack = runtime.ampEnvelope.normalizedAttack;
            source.config.longestEnvelopeSeconds = runtime.ampEnvelope.longestSeconds;
            source.config.legacyLevel = legacy;
            source.config.squareWave = source.wavetableId == (legacy ? "2" : "square");
            if (legacy && runtime.ampEnvelope.repeat == EnvelopeRepeat::AdAdr)
                source.config.sustainLevel = 0.0F;   // tropic: fixes.py, "Equator 1's envelope loop"
            if (legacy)   // tropic: whole semitones with a route on it too (fixes.py, "Equator 1's coarse tuning")
                source.config.coarseValue = std::round (48.0F * source.config.coarseValue) / 48.0F;
            source.config.normalizedDecay = runtime.ampEnvelope.normalizedDecay;
            if (legacy && runtime.ampEnvelope.sync)   // tropic: fixes.py, "Equator 1's moved envelopes"
            {
                source.config.normalizedAttack = envelopeStep (source.config.normalizedAttack);
                source.config.normalizedDecay = envelopeStep (source.config.normalizedDecay);
            }
            source.config.normalizedRelease = runtime.ampEnvelope.normalizedRelease;
            source.config.normalizedPluckWidth = runtime.ampEnvelope.normalizedPluckWidth;
        }
    }
    runtime.outputValues = {{
        static_cast<float> (std::clamp (number (parameters, "Output to FX 1 Mixer Gain"), 0.0, 1.0)),
        static_cast<float> (std::clamp (number (parameters, "Output to FX 2 Mixer Gain"), 0.0, 1.0)),
        static_cast<float> (std::clamp (number (parameters, "Output to Dry Mixer Gain"), 0.0, 1.0))}};
    runtime.outputGains = runtime.outputValues;

    if (document.connections().size() > runtime.modulationRoutes.size())
    {
        result.diagnostics.push_back ({
            RuntimePresetError::RouteLimitExceeded, 0, {}, 0, runtime.modulationRoutes.size() + 1});
    }
    std::string envelopeField;
    const auto envelope2 = compileEnvelope (
        parameters, "Envelope 2 ", false, envelopeField);
    if (envelope2)
        runtime.envelope2 = *envelope2;
    const auto triggeredTriangle = [&]
    {
        return number (parameters, "LFO 1 Wave Shape", 3.0) == 4.0
            && number (parameters, "LFO 1 Polarity") == 1.0
            && number (parameters, "LFO 1 Trigger", 1.0) == 1.0
            && number (parameters, "LFO 1 BPM Sync Enabled") == 0.0
            && number (parameters, "LFO 1 Fade") == 0.0;
    };
    const auto legacyLfoCoarse = triggeredTriangle()
        && std::any_of (
            document.connections().begin(), document.connections().end(),
            [&runtime] (const preset::ModMatrixConnection& connection)
            {
                if (connection.source != "LFO 1:0")
                    return false;
                const auto target = slotDestination (
                    connection.destination, ":1");
                return target
                    && runtime.sources[*target].config.source
                        == SourceType::Granular
                    && ! runtime.sources[*target].config.updateGrainPitch;
            });
    std::set<std::pair<std::string, std::string>> routes;
    std::array<bool, 4> keytrackingCompiled {};
    std::array<bool, 2> multiModCompiled {};
    std::array<bool, 4> envelopeCompiled {};
    std::array<bool, 5> lfoCompiled {};
    std::array<bool, 4> mathCompiled {};
    for (std::size_t route = 0;
         route < document.connections().size() && route < runtime.modulationRoutes.size();
         ++route)
    {
        const auto& original = document.connections()[route];
        auto connection = original;
        if (legacy)
        {
            if (connection.source == "No Modulation:0"
                || connection.destination == "No Modulation:0")
                continue;
            connection.destination = legacyRouteDestination (
                connection.destination,
                number (parameters, "Legacy FM Configuration"));
            // tropic: Equator 1 keeps the first of two rows that wire the same pair
            if (routes.count ({connection.source, connection.destination}) != 0)
                continue;
            if (connection.destination.empty())
            {
                result.diagnostics.push_back ({
                    RuntimePresetError::UnsupportedRoute, 0, {}, 0, route + 1, "dest"});
                continue;
            }
        }
        RuntimeModulationSource source {};
        RuntimeModulationDestination destination {};
        std::size_t sourceTarget = 0;
        std::size_t target = 0;
        std::size_t parameter = 0;
        bool baseSetting = false;
        const auto native = indexedSource (connection.source);
        const auto output = outputDestination (connection.destination);
        const auto volume = slotDestination (connection.destination, ":0");
        const auto targetSource = slotDestination (connection.destination, ":1");
        const auto wavetable = slotDestination (connection.destination, ":4");
        const auto pulseWidth = slotDestination (connection.destination, ":5");
        const auto symmetry = slotDestination (connection.destination, ":6");
        const auto unison = slotDestination (connection.destination, ":7");
        const auto detune = slotDestination (connection.destination, ":8");
        const auto spread = slotDestination (connection.destination, ":9");
        const auto rate = slotDestination (connection.destination, ":15");
        const auto size = slotDestination (connection.destination, ":17");
        const auto tilt = slotDestination (connection.destination, ":18");
        const auto random = slotDestination (connection.destination, ":20");
        const auto scan = slotDestination (connection.destination, ":24");
        const auto chorusDepth = slotDestination (connection.destination, ":13", "Effect ");
        const auto chorusSpeed = slotDestination (connection.destination, ":14", "Effect ");
        const auto chorusWidth = slotDestination (connection.destination, ":15", "Effect ");
        const auto chorusMix = slotDestination (connection.destination, ":16", "Effect ");
        const auto reverbMix = slotDestination (connection.destination, ":57", "Effect ");
        const auto reverbDamping = slotDestination (connection.destination, ":51", "Effect ");
        const auto reverbDecay = slotDestination (
            connection.destination, ":49", "Effect ");
        const auto reverbDensity = slotDestination (
            connection.destination, ":50", "Effect ");
        const auto grainDelayTime = slotDestination (
            connection.destination, ":33", "Effect ");
        const auto grainDelayDry = slotDestination (
            connection.destination, ":41", "Effect ");
        const auto grainDelayWet = slotDestination (
            connection.destination, ":42", "Effect ");
        const auto grainDelayRate = slotDestination (
            connection.destination, ":34", "Effect ");
        const auto grainDelayDensity = slotDestination (
            connection.destination, ":35", "Effect ");
        const auto grainDelayTilt = slotDestination (
            connection.destination, ":36", "Effect ");
        const auto grainDelaySpread = slotDestination (
            connection.destination, ":37", "Effect ");
        const auto grainDelayDetune = slotDestination (
            connection.destination, ":38", "Effect ");
        const auto grainDelayPitch = slotDestination (
            connection.destination, ":39", "Effect ");
        const auto grainDelayWidth = slotDestination (
            connection.destination, ":40", "Effect ");
        const auto grainDelayFeedback = slotDestination (
            connection.destination, ":43", "Effect ");
        const auto utilityGainRoute = slotDestination (
            connection.destination, ":118", "Effect ");
        const auto bitcrusherReduce = slotDestination (
            connection.destination, ":2", "Effect ");
        const auto bitcrusherDrive = slotDestination (
            connection.destination, ":0", "Effect ");
        const auto bitcrusherCrush = slotDestination (
            connection.destination, ":1", "Effect ");
        const auto bitcrusherTone = slotDestination (
            connection.destination, ":3", "Effect ");
        const auto bitcrusherMix = slotDestination (
            connection.destination, ":4", "Effect ");
        const auto bitcrusherLevel = slotDestination (
            connection.destination, ":5", "Effect ");
        const auto simpleDistortionDrive = slotDestination (
            connection.destination, ":6", "Effect ");
        const auto simpleDistortionBass = slotDestination (
            connection.destination, ":7", "Effect ");
        const auto simpleDistortionTone = slotDestination (
            connection.destination, ":8", "Effect ");
        const auto simpleDistortionFuzz = slotDestination (
            connection.destination, ":9", "Effect ");
        const auto simpleDistortionBite = slotDestination (
            connection.destination, ":10", "Effect ");
        const auto simpleDistortionMix = slotDestination (
            connection.destination, ":11", "Effect ");
        const auto simpleDistortionLevel = slotDestination (
            connection.destination, ":12", "Effect ");
        const auto modelDelayInput = slotDestination (
            connection.destination, ":25", "Effect ");
        const auto modelDelayLowPass = slotDestination (
            connection.destination, ":23", "Effect ");
        const auto modelDelayHighPass = slotDestination (
            connection.destination, ":24", "Effect ");
        const auto modelDelaySlew = slotDestination (
            connection.destination, ":26", "Effect ");
        const auto modelDelayDrive = slotDestination (
            connection.destination, ":32", "Effect ");
        const auto modelDelayFeedback = slotDestination (
            connection.destination, ":27", "Effect ");
        const auto modelDelayCrossover = slotDestination (
            connection.destination, ":28", "Effect ");
        const auto modelDelayTone = slotDestination (
            connection.destination, ":29", "Effect ");
        const auto modelDelayWidth = slotDestination (
            connection.destination, ":30", "Effect ");
        const auto modelDelayMix = slotDestination (
            connection.destination, ":31", "Effect ");
        const auto equalizerGain2 = slotDestination (
            connection.destination, ":85", "Effect ");
        const auto compressorAttack = slotDestination (
            connection.destination, ":68", "Effect ");
        const auto compressorRelease = slotDestination (
            connection.destination, ":69", "Effect ");
        const auto compressorThreshold = slotDestination (
            connection.destination, ":70", "Effect ");
        const auto compressorRatio = slotDestination (
            connection.destination, ":71", "Effect ");
        const auto compressorIn = slotDestination (
            connection.destination, ":72", "Effect ");
        const auto compressorOut = slotDestination (
            connection.destination, ":73", "Effect ");
        const auto compressorMix = slotDestination (
            connection.destination, ":74", "Effect ");
        const auto simpleDelayTime = slotDestination (
            connection.destination, ":17", "Effect ");
        const auto simpleDelayWet = slotDestination (
            connection.destination, ":19", "Effect ");
        const auto simpleDelayFeedbackLeft = slotDestination (
            connection.destination, ":18", "Effect ");
        const auto simpleDelayTimeRight = slotDestination (
            connection.destination, ":20", "Effect ");
        const auto simpleDelayFeedbackRight = slotDestination (
            connection.destination, ":21", "Effect ");
        const auto simpleDelayWetRight = slotDestination (
            connection.destination, ":22", "Effect ");
        const auto phaserMix = slotDestination (
            connection.destination, ":109", "Effect ");
        const auto flangerMix = slotDestination (
            connection.destination, ":103", "Effect ");
        const auto sourceFine = slotDestination (connection.destination, ":2");
        const auto sourcePan = slotDestination (connection.destination, ":3");
        const auto wavetableDetune = slotDestination (connection.destination, ":8");
        const auto sourceFmAmount1 = slotDestination (connection.destination, ":10");
        const auto sourceFmAmount2 = slotDestination (connection.destination, ":11");
        const auto sourceRingModAmount = slotDestination (connection.destination, ":12");
        const auto noiseWidth = slotDestination (connection.destination, ":13");
        const auto noiseDensity = slotDestination (connection.destination, ":14");
        const auto granularPosition = slotDestination (connection.destination, ":16");
        const auto granularShape = slotDestination (connection.destination, ":19");
        const auto granularStartRandom = slotDestination (connection.destination, ":21");
        const auto granularStereoWidth = slotDestination (connection.destination, ":22");
        const auto granularSamplerIndex = slotDestination (connection.destination, ":23");
        const auto granularDirection = slotDestination (connection.destination, ":25");
        const auto sampleStart = slotDestination (connection.destination, ":26");
        const auto sourceSend = mixerDestination (
            connection.destination, "Source ", 6, 5);
        const auto filterSend = mixerDestination (
            connection.destination, "Filter ", 2, 3);
        const auto ringSend = [&] () -> std::optional<std::size_t>
        {
            constexpr std::string_view prefix {"Ring Modulator Mixer Gain:"};
            if (connection.destination.size() != prefix.size() + 1
                || connection.destination.compare (0, prefix.size(), prefix) != 0
                || connection.destination.back() < '0' || connection.destination.back() > '4')
                return std::nullopt;
            return static_cast<std::size_t> (connection.destination.back() - '0');
        }();
        const auto effectSlot = effectSlotRoute (connection.destination);
        std::optional<std::pair<std::size_t, std::size_t>> sharedFilter;
        constexpr std::array<std::string_view, 10> filterIndexes {
            ":0", ":1", ":2", ":3", ":4", ":5", ":6", ":7", ":8", ":9"};
        for (std::size_t index = 0; index < filterIndexes.size(); ++index)
            if (const auto slot = slotDestination (
                    connection.destination, filterIndexes[index], "Filter "))
            {
                sharedFilter = std::pair {*slot, index};
                break;
            }
        const auto sourceFilter = sourceFilterDestination (
            connection.destination, 0);
        const auto sourceFilterResonance = sourceFilterDestination (
            connection.destination, 1);
        const auto sourceFilterDrive = sourceFilterDestination (
            connection.destination, 2);
        const auto sourceFilterCombDelay = sourceFilterDestination (
            connection.destination, 3);
        const auto sourceFilterCombMix = sourceFilterDestination (
            connection.destination, 4);
        const auto sourceFilterCombFeedback = sourceFilterDestination (
            connection.destination, 5);
        const auto sourceFilterWaveshaperBias = sourceFilterDestination (
            connection.destination, 6);
        const auto sourceFilterWaveshaperLevel = sourceFilterDestination (
            connection.destination, 7);
        const auto sourceFilterToneHpf = sourceFilterDestination (
            connection.destination, 8);
        const auto sourceFilterToneLpf = sourceFilterDestination (
            connection.destination, 9);
        const auto multiFrequency = slotDestination (
            connection.destination, ":0", "Multi-mod ");
        const auto multiLevel = slotDestination (
            connection.destination, ":1", "Multi-mod ");
        const auto lfoFrequency = slotDestination (
            connection.destination, ":0", "LFO ");
        const auto lfoLevel = slotDestination (
            connection.destination, ":1", "LFO ");
        const auto lfoFade = slotDestination (
            connection.destination, ":2", "LFO ");
        const auto mathSource1 = slotDestination (
            connection.destination, ":0", "Math ");
        const auto mathSource2 = slotDestination (
            connection.destination, ":1", "Math ");
        const auto mathScale = slotDestination (
            connection.destination, ":2", "Math ");
        const auto mathQuantise = slotDestination (
            connection.destination, ":3", "Math ");
        const auto mathLag = slotDestination (
            connection.destination, ":4", "Math ");
        const auto envelopeAttack = slotDestination (
            connection.destination, ":0", "Envelope ");
        const auto envelopeRelease = slotDestination (
            connection.destination, ":3", "Envelope ");
        const auto envelopePluckLevel = slotDestination (
            connection.destination, ":5", "Envelope ");
        const auto envelopePluckWidth = slotDestination (
            connection.destination, ":6", "Envelope ");
        const auto envelopeSustain = slotDestination (
            connection.destination, ":2", "Envelope ");
        const auto envelopeDecay = slotDestination (
            connection.destination, ":1", "Envelope ");
        const auto envelopeLevel = slotDestination (
            connection.destination, ":4", "Envelope ");
        const auto ampInput = indexedAmpSource (connection.source);
        const bool ampEnvelopeSource = connection.source == "Amp Envelope:0";
        const auto routeInput = ampEnvelopeSource
            ? std::optional<IndexedSource> {{RuntimeModulationSource::AmpEnvelope, 0}}
            : ampInput ? ampInput : native;
        const auto ampOutput = ampDestination (connection.destination);
        if (routeInput && connection.destination == "FX Routing Gain:0")
        {
            source = routeInput->kind;
            sourceTarget = routeInput->target;
            destination = RuntimeModulationDestination::EffectRoutingFeedback;
        }
        else if (routeInput && ampOutput && ! ampEnvelopeSource)
        {
            source = routeInput->kind;
            sourceTarget = routeInput->target;
            destination = *ampOutput;
        }
        else if (routeInput && (envelopeAttack || envelopeRelease || envelopePluckLevel
                                || envelopePluckWidth || envelopeSustain || envelopeDecay || envelopeLevel))
        {
            const auto selected = envelopeAttack.value_or (envelopeRelease.value_or (
                envelopePluckLevel.value_or (envelopePluckWidth.value_or (
                    envelopeSustain.value_or (envelopeDecay.value_or (envelopeLevel.value_or (0)))))));
            if (selected < 1 || selected >= 5)
            {
                result.diagnostics.push_back ({
                    RuntimePresetError::UnsupportedRoute, 0, {}, 0, route + 1, "dest"});
                continue;
            }
            source = routeInput->kind;
            sourceTarget = routeInput->target;
            destination = envelopeAttack ? RuntimeModulationDestination::EnvelopeAttack
                : envelopeRelease ? RuntimeModulationDestination::EnvelopeRelease
                : envelopePluckLevel ? RuntimeModulationDestination::EnvelopePluckLevel
                : envelopePluckWidth ? RuntimeModulationDestination::EnvelopePluckWidth
                : envelopeSustain ? RuntimeModulationDestination::EnvelopeSustain
                : envelopeDecay ? RuntimeModulationDestination::EnvelopeDecay
                                : RuntimeModulationDestination::EnvelopeLevel;
            target = selected - 1;
        }
        else if (routeInput && (lfoFrequency || lfoLevel || lfoFade)
                 && lfoFrequency.value_or (lfoLevel.value_or (lfoFade.value_or (5))) < 5
                 && ! (connection.source == "Slide 1:0"
                       && connection.destination == "LFO 1:1"
                       && legacyLfoCoarse))
        {
            source = routeInput->kind;
            sourceTarget = routeInput->target;
            destination = lfoFrequency
                ? RuntimeModulationDestination::LfoFrequency
                : lfoLevel ? RuntimeModulationDestination::LfoLevel
                           : RuntimeModulationDestination::LfoFade;
            target = lfoFrequency.value_or (lfoLevel.value_or (lfoFade.value_or (0)));
        }
        else if (routeInput && (mathSource1 || mathSource2 || mathScale || mathQuantise || mathLag)
                 && mathSource1.value_or (mathSource2.value_or (
                     mathScale.value_or (mathQuantise.value_or (mathLag.value_or (4))))) < 4)
        {
            source = routeInput->kind;
            sourceTarget = routeInput->target;
            destination = mathSource1
                ? RuntimeModulationDestination::MathSource1
                : mathSource2 ? RuntimeModulationDestination::MathSource2
                : mathScale ? RuntimeModulationDestination::MathScale
                : mathQuantise ? RuntimeModulationDestination::MathQuantise
                               : RuntimeModulationDestination::MathLag;
            target = mathSource1.value_or (mathSource2.value_or (
                mathScale.value_or (mathQuantise.value_or (mathLag.value_or (0)))));
        }
        else if (routeInput && ringSend)
        {
            source = routeInput->kind;
            sourceTarget = routeInput->target;
            destination = RuntimeModulationDestination::RingModSend;
            parameter = *ringSend;
        }
        else if (routeInput && effectSlot)
        {
            source = routeInput->kind;
            sourceTarget = routeInput->target;
            target = effectSlot->first;
            parameter = effectSlot->second;
            destination = effectSlotDestination (parameter);
            const auto& slot = runtime.effects.slots[target];
            baseSetting = ! slot.enabled || ! effectSlotMatches (slot, parameter);
        }
        else if (connection.source == "Amp Envelope:0" && output)
        {
            source = RuntimeModulationSource::AmpEnvelope;
            destination = *output;
        }
        else if (connection.source == "Amp Envelope:0" && volume)
        {
            source = RuntimeModulationSource::AmpEnvelope;
            destination = RuntimeModulationDestination::SourceLevel;
            target = *volume;
        }
        else if (connection.source == "Amp Envelope:0" && scan)
        {
            source = RuntimeModulationSource::AmpEnvelope;
            destination = RuntimeModulationDestination::GranularScanRate;
            target = *scan;
            baseSetting = runtime.sources[target].config.source != SourceType::Granular;
        }
        else if (connection.source == "Strike 1:0"
                 && connection.destination == "Amp Envelope:4")
        {
            source = RuntimeModulationSource::Strike;
            destination = RuntimeModulationDestination::AmpEnvelopeLevel;
        }
        else if ((connection.source == "Envelope 2:0" || connection.source == "Strike 1:0")
                 && (connection.destination == "Filter 1:0" || wavetable || tilt))
        {
            source = connection.source == "Envelope 2:0"
                ? RuntimeModulationSource::Envelope : RuntimeModulationSource::Strike;
            destination = wavetable ? RuntimeModulationDestination::WavetablePosition
                        : tilt ? RuntimeModulationDestination::GranularTilt
                               : RuntimeModulationDestination::Filter1Cutoff;
            target = wavetable.value_or (tilt.value_or (0));
            const auto type = runtime.sources[target].config.source;
            baseSetting = (wavetable && type != SourceType::WavetableAsset)
                       || (tilt && type != SourceType::Granular);
        }
        else if (connection.source == "Slide 1:0" && connection.destination == "Filter 1:0")
        {
            source = RuntimeModulationSource::Slide;
            destination = RuntimeModulationDestination::Filter1Cutoff;
        }
        else if (connection.source == "Slide 1:0" && connection.destination == "LFO 1:1"
                 && legacyLfoCoarse)
        {
            source = RuntimeModulationSource::Slide;
            destination = RuntimeModulationDestination::Lfo1Level;
        }
        else if (connection.source == "LFO 1:0" && targetSource && legacyLfoCoarse
                 && runtime.sources[*targetSource].config.source == SourceType::Granular
                 && ! runtime.sources[*targetSource].config.updateGrainPitch)
        {
            runtime.lfo1Level = static_cast<float> (std::clamp (number (parameters, "LFO 1 Level", 1.0), 0.0, 1.0));
            runtime.lfo1Hz = static_cast<float> (40.0 * std::clamp (number (parameters, "LFO 1 Frequency", 0.1), 0.0, 1.0));
            source = RuntimeModulationSource::Lfo1;
            destination = RuntimeModulationDestination::SourceCoarse;
            target = *targetSource;
        }
        else if (connection.source == "Press 1:0" && random)
        {
            source = RuntimeModulationSource::Press;
            destination = RuntimeModulationDestination::GranularPitchRandom;
            target = *random;
            baseSetting = runtime.sources[target].config.source != SourceType::Granular;
        }
        else if (routeInput && (
                     chorusDepth || chorusSpeed || chorusWidth || chorusMix
                     || reverbMix || reverbDamping || reverbDecay || reverbDensity || grainDelayTime
                     || grainDelayDry || grainDelayWet || utilityGainRoute
                     || grainDelayRate || grainDelayDensity
                     || grainDelayTilt || grainDelaySpread
                     || grainDelayDetune || grainDelayPitch
                     || grainDelayWidth || grainDelayFeedback
                     || bitcrusherReduce || bitcrusherDrive
                     || bitcrusherCrush || bitcrusherTone
                     || bitcrusherMix || bitcrusherLevel
                     || modelDelayInput
                     || simpleDistortionDrive
                     || simpleDistortionBass || simpleDistortionTone
                     || simpleDistortionFuzz || simpleDistortionBite
                     || simpleDistortionMix || simpleDistortionLevel
                     || modelDelayFeedback || modelDelayMix
                     || modelDelayLowPass || modelDelayHighPass
                     || modelDelaySlew || modelDelayDrive
                     || modelDelayCrossover
                     || modelDelayTone || modelDelayWidth
                     || compressorAttack || compressorRelease || compressorThreshold
                     || compressorRatio || compressorIn || compressorOut || compressorMix
                     || equalizerGain2 || simpleDelayTime || simpleDelayWet
                     || simpleDelayFeedbackLeft || simpleDelayTimeRight
                     || simpleDelayFeedbackRight || simpleDelayWetRight
                     || phaserMix || flangerMix))
        {
            source = routeInput->kind;
            sourceTarget = routeInput->target;
            destination = chorusDepth
                ? RuntimeModulationDestination::ChorusDepth
                : chorusSpeed
                ? RuntimeModulationDestination::ChorusSpeed
                : chorusWidth
                    ? RuntimeModulationDestination::ChorusStereoWidth
                : chorusMix
                    ? RuntimeModulationDestination::ChorusMix
                : reverbMix
                    ? RuntimeModulationDestination::BigReverbMix
                    : reverbDamping
                        ? RuntimeModulationDestination::BigReverbDampingGain
                        : reverbDecay
                    ? RuntimeModulationDestination::BigReverbDecay
                    : reverbDensity
                        ? RuntimeModulationDestination::BigReverbDensity
                    : grainDelayTime
                        ? RuntimeModulationDestination::GrainDelayTime
                        : grainDelayDry
                            ? RuntimeModulationDestination::GrainDelayDry
                            : grainDelayWet
                                ? RuntimeModulationDestination::GrainDelayWet
                                : grainDelayRate
                                    ? RuntimeModulationDestination::GrainDelayRate
                                    : grainDelayDensity
                                        ? RuntimeModulationDestination::GrainDelayDensity
                                        : grainDelayTilt
                                            ? RuntimeModulationDestination::GrainDelayTilt
                                            : grainDelaySpread
                                                ? RuntimeModulationDestination::GrainDelaySpread
                                                : grainDelayDetune
                                                    ? RuntimeModulationDestination::GrainDelayDetune
                                                    : grainDelayPitch
                                                        ? RuntimeModulationDestination::GrainDelayPitch
                                                        : grainDelayWidth
                                                            ? RuntimeModulationDestination::GrainDelayWidth
                                                            : grainDelayFeedback
                                                                ? RuntimeModulationDestination::GrainDelayFeedback
                                : utilityGainRoute
                                    ? RuntimeModulationDestination::UtilityGain
                                    : bitcrusherReduce
                                        ? RuntimeModulationDestination::BitcrusherReduce
                                        : bitcrusherDrive
                                            ? RuntimeModulationDestination::BitcrusherDrive
                                            : bitcrusherCrush
                                                ? RuntimeModulationDestination::BitcrusherCrush
                                                : bitcrusherTone
                                                    ? RuntimeModulationDestination::BitcrusherTone
                                                    : bitcrusherMix
                                                        ? RuntimeModulationDestination::BitcrusherMix
                                                        : bitcrusherLevel
                                                            ? RuntimeModulationDestination::BitcrusherLevel
                                        : simpleDistortionDrive
                                            ? RuntimeModulationDestination::SimpleDistortionDrive
                                            : simpleDistortionBass
                                                ? RuntimeModulationDestination::SimpleDistortionBass
                                                : simpleDistortionTone
                                                    ? RuntimeModulationDestination::SimpleDistortionTone
                                                    : simpleDistortionFuzz
                                                        ? RuntimeModulationDestination::SimpleDistortionFuzz
                                                        : simpleDistortionBite
                                                            ? RuntimeModulationDestination::SimpleDistortionBite
                                                            : simpleDistortionMix
                                                                ? RuntimeModulationDestination::SimpleDistortionMix
                                                                : simpleDistortionLevel
                                                                    ? RuntimeModulationDestination::SimpleDistortionLevel
                                        : modelDelayInput
                                            ? RuntimeModulationDestination::ModelDelayInputGain
                                            : modelDelayFeedback
                                                ? RuntimeModulationDestination::ModelDelayFeedback
                                                : modelDelayMix
                                                    ? RuntimeModulationDestination::ModelDelayMix
                                                        : compressorAttack
                                                            ? RuntimeModulationDestination::CompressorAttack
                                                            : compressorRelease
                                                                ? RuntimeModulationDestination::CompressorRelease
                                                                : compressorThreshold
                                                                    ? RuntimeModulationDestination::CompressorThreshold
                                                                    : compressorRatio
                                                                        ? RuntimeModulationDestination::CompressorRatio
                                                                        : compressorIn
                                                                            ? RuntimeModulationDestination::CompressorInGain
                                                                            : compressorOut
                                                                                ? RuntimeModulationDestination::CompressorOutGain
                                                                                : compressorMix
                                                                                    ? RuntimeModulationDestination::CompressorMix
                                                    : equalizerGain2
                                                        ? RuntimeModulationDestination::EqualizerGain2
                                                        : simpleDelayTime
                                                            ? RuntimeModulationDestination::SimpleDelayTimeLeft
                                                            : simpleDelayWet
                                                                ? RuntimeModulationDestination::SimpleDelayWetLeft
                                                                : simpleDelayFeedbackLeft
                                                                    ? RuntimeModulationDestination::SimpleDelayFeedbackLeft
                                                                    : simpleDelayTimeRight
                                                                        ? RuntimeModulationDestination::SimpleDelayTimeRight
                                                                        : simpleDelayFeedbackRight
                                                                            ? RuntimeModulationDestination::SimpleDelayFeedbackRight
                                                                            : simpleDelayWetRight
                                                                                ? RuntimeModulationDestination::SimpleDelayWetRight
                                                                                : phaserMix
                                                                                    ? RuntimeModulationDestination::PhaserMix
                                                                                    : flangerMix
                                                                                        ? RuntimeModulationDestination::FlangerMix
                                                                                    : modelDelayLowPass
                                                                                        ? RuntimeModulationDestination::ModelDelayLowPass
                                                                                        : modelDelayHighPass
                                                                                            ? RuntimeModulationDestination::ModelDelayHighPass
                                                                                            : modelDelaySlew
                                                                                                ? RuntimeModulationDestination::ModelDelaySlew
                                                                                                : modelDelayDrive
                                                                                                    ? RuntimeModulationDestination::ModelDelayDrive
                                                                                                : modelDelayCrossover
                                                                                                    ? RuntimeModulationDestination::ModelDelayCrossover
                                                                                                    : modelDelayTone
                                                                                                        ? RuntimeModulationDestination::ModelDelayTone
                                                                                                        : RuntimeModulationDestination::ModelDelayWidth;
            const std::array effectTargets {
                chorusDepth, chorusSpeed, chorusWidth, chorusMix,
                reverbMix, reverbDamping, reverbDecay, reverbDensity,
                grainDelayTime, grainDelayDry, grainDelayWet,
                grainDelayRate, grainDelayDensity, grainDelayTilt,
                grainDelaySpread, grainDelayDetune, grainDelayPitch,
                grainDelayWidth, grainDelayFeedback,
                utilityGainRoute, bitcrusherReduce, bitcrusherDrive,
                bitcrusherCrush, bitcrusherTone, bitcrusherMix,
                bitcrusherLevel, modelDelayInput,
                simpleDistortionDrive, simpleDistortionBass,
                simpleDistortionTone, simpleDistortionFuzz,
                simpleDistortionBite, simpleDistortionMix,
                simpleDistortionLevel,
                compressorAttack, compressorRelease, compressorThreshold,
                compressorRatio, compressorIn, compressorOut, compressorMix,
                modelDelayFeedback, modelDelayMix, equalizerGain2,
                simpleDelayTime, simpleDelayWet, simpleDelayFeedbackLeft,
                simpleDelayTimeRight, simpleDelayFeedbackRight,
                simpleDelayWetRight, phaserMix, flangerMix,
                modelDelayLowPass,
                modelDelayHighPass, modelDelayDrive,
                modelDelaySlew,
                modelDelayCrossover, modelDelayTone, modelDelayWidth};
            const auto selectedTarget = std::find_if (
                effectTargets.begin(), effectTargets.end(),
                [] (const auto& candidate) { return candidate.has_value(); });
            target = selectedTarget != effectTargets.end()
                ? **selectedTarget : 0;
            const auto& slot = runtime.effects.slots[target];
            baseSetting = ! slot.enabled
                || slot.type != (
                    reverbMix || reverbDamping || reverbDecay || reverbDensity
                        ? EffectType::BigReverb
                    : chorusDepth || chorusSpeed || chorusWidth || chorusMix
                        ? EffectType::Chorus
                    : grainDelayTime || grainDelayDry || grainDelayWet
                        || grainDelayRate || grainDelayDensity
                        || grainDelayTilt || grainDelaySpread
                        || grainDelayDetune || grainDelayPitch
                        || grainDelayWidth || grainDelayFeedback
                        ? EffectType::GrainDelay
                        : utilityGainRoute ? EffectType::UtilityGain
                        : bitcrusherReduce || bitcrusherDrive
                            || bitcrusherCrush || bitcrusherTone
                            || bitcrusherMix || bitcrusherLevel
                            ? EffectType::Bitcrusher
                        : simpleDistortionDrive || simpleDistortionBass
                            || simpleDistortionTone || simpleDistortionFuzz
                            || simpleDistortionBite || simpleDistortionMix
                            || simpleDistortionLevel
                            ? EffectType::SimpleDistortion
                        : modelDelayInput || modelDelayFeedback || modelDelayMix
                            || modelDelayLowPass || modelDelayHighPass
                            || modelDelaySlew || modelDelayDrive
                            || modelDelayCrossover
                            || modelDelayTone || modelDelayWidth
                            ? EffectType::ModelDelay
                            : compressorAttack || compressorRelease || compressorThreshold
                                || compressorRatio || compressorIn
                                || compressorOut || compressorMix
                                ? EffectType::Compressor
                            : equalizerGain2 ? EffectType::Equalizer
                            : phaserMix ? EffectType::Phaser
                            : flangerMix ? EffectType::Flanger
                                            : EffectType::SimpleDelay);
        }
        else if (connection.source == "Slide 1:0" && reverbMix)
        {
            source = ampInput->kind;
            destination = RuntimeModulationDestination::BigReverbMix;
            target = *reverbMix;
            const auto& slot = runtime.effects.slots[target];
            baseSetting = ! slot.enabled || slot.type != EffectType::BigReverb;
        }
        else if (connection.source == "Glidetracking:0" && targetSource)
        {
            source = RuntimeModulationSource::Glide;
            sourceTarget = 4;       // tropic: as RuntimePreset's own source table says, so the voice's pitch path is the only one
            destination = RuntimeModulationDestination::SourceCoarse;
            target = *targetSource;
        }
        else if ((ampInput || ampEnvelopeSource) && (pulseWidth || symmetry || unison || detune || spread))
        {
            source = ampInput ? ampInput->kind : RuntimeModulationSource::AmpEnvelope;
            sourceTarget = ampInput ? ampInput->target : 0;
            target = pulseWidth.value_or (
                symmetry.value_or (unison.value_or (detune.value_or (spread.value_or (0)))));
            destination = pulseWidth ? RuntimeModulationDestination::WavetablePulseWidth
                        : symmetry ? RuntimeModulationDestination::WavetableSymmetry
                        : unison ? RuntimeModulationDestination::WavetableUnison
                        : detune ? RuntimeModulationDestination::WavetableDetune
                                 : RuntimeModulationDestination::WavetableStereoSpread;
            baseSetting = runtime.sources[target].config.source != SourceType::WavetableAsset;
        }
        else if (! (ampEnvelopeSource && (
                      ampOutput || connection.destination == "Amp Envelope:4"))
                 && (native || ampInput || ampEnvelopeSource)
                 && (output || volume || targetSource
                     || sourceFine || sourcePan || rate || size || tilt || random
                     || scan || granularPosition || granularShape
                     || granularStartRandom || granularStereoWidth
                     || granularSamplerIndex || granularDirection
                     || sampleStart
                     || sourceRingModAmount
                     || noiseWidth || noiseDensity
                     || wavetableDetune
                     || sourceFmAmount1 || sourceFmAmount2
                     || wavetable
                     || connection.destination == "Amp Envelope:4"
                     || (sharedFilter && sharedFilter->first < 2)
                     || sourceFilter || sourceFilterResonance || sourceFilterDrive
                     || sourceFilterCombDelay || sourceFilterCombMix
                     || sourceFilterCombFeedback || sourceFilterWaveshaperBias
                     || sourceFilterWaveshaperLevel
                     || sourceFilterToneHpf || sourceFilterToneLpf
                     || sourceSend || filterSend))
        {
            const auto input = ampEnvelopeSource
                ? IndexedSource {RuntimeModulationSource::AmpEnvelope, 0}
                : native ? *native : *ampInput;
            source = input.kind;
            sourceTarget = input.target;
            if (output)
                destination = *output;
            else if (connection.destination == "Amp Envelope:4")
                destination = RuntimeModulationDestination::AmpEnvelopeLevel;
            else if (sharedFilter)
            {
                destination = sharedFilterDestination (sharedFilter->first, sharedFilter->second);
                target = sharedFilter->first;
            }
            else if (sourceFilter)
            {
                destination = RuntimeModulationDestination::SourceFilterCutoff;
                target = *sourceFilter;
            }
            else if (sourceFilterResonance)
            {
                destination = RuntimeModulationDestination::SourceFilterResonance;
                target = *sourceFilterResonance;
            }
            else if (sourceFilterDrive)
            {
                destination = RuntimeModulationDestination::SourceFilterDrive;
                target = *sourceFilterDrive;
            }
            else if (sourceFilterCombDelay)
            {
                destination = RuntimeModulationDestination::SourceFilterCombDelay;
                target = *sourceFilterCombDelay;
            }
            else if (sourceFilterCombMix)
            {
                destination = RuntimeModulationDestination::SourceFilterCombMix;
                target = *sourceFilterCombMix;
            }
            else if (sourceFilterCombFeedback)
            {
                destination = RuntimeModulationDestination::SourceFilterCombFeedback;
                target = *sourceFilterCombFeedback;
            }
            else if (sourceFilterWaveshaperBias)
            {
                destination =
                    RuntimeModulationDestination::SourceFilterWaveshaperBias;
                target = *sourceFilterWaveshaperBias;
            }
            else if (sourceFilterWaveshaperLevel)
            {
                destination =
                    RuntimeModulationDestination::SourceFilterWaveshaperLevel;
                target = *sourceFilterWaveshaperLevel;
            }
            else if (sourceFilterToneHpf)
            {
                destination =
                    RuntimeModulationDestination::SourceFilterToneHpf;
                target = *sourceFilterToneHpf;
            }
            else if (sourceFilterToneLpf)
            {
                destination =
                    RuntimeModulationDestination::SourceFilterToneLpf;
                target = *sourceFilterToneLpf;
            }
            else if (volume)
            {
                destination = RuntimeModulationDestination::SourceLevel;
                target = *volume;
            }
            else if (targetSource)
            {
                destination = RuntimeModulationDestination::SourceCoarse;
                target = *targetSource;
            }
            else if (sourceFine || sourcePan)
            {
                destination = sourceFine ? RuntimeModulationDestination::SourceFine
                                         : RuntimeModulationDestination::SourcePan;
                target = sourceFine.value_or (sourcePan.value_or (0));
            }
            else if (sourceRingModAmount)
            {
                destination = RuntimeModulationDestination::SourceRingModAmount;
                target = *sourceRingModAmount;
            }
            else if (noiseWidth || noiseDensity)
            {
                destination = noiseWidth ? RuntimeModulationDestination::SourceNoiseWidth
                                         : RuntimeModulationDestination::SourceNoiseDensity;
                target = noiseWidth.value_or (noiseDensity.value_or (0));
                baseSetting = runtime.sources[target].config.source != SourceType::Noise;
            }
            else if (wavetableDetune)
            {
                destination = RuntimeModulationDestination::WavetableDetune;
                target = *wavetableDetune;
                baseSetting = runtime.sources[target].config.source
                    != SourceType::WavetableAsset;
            }
            else if (rate || size || random || scan || granularPosition || tilt
                     || granularShape || granularStartRandom
                     || granularStereoWidth || granularSamplerIndex
                     || granularDirection)
            {
                destination = rate ? RuntimeModulationDestination::GranularRate
                    : size ? RuntimeModulationDestination::GranularSize
                    : random ? RuntimeModulationDestination::GranularPitchRandom
                    : scan ? RuntimeModulationDestination::GranularScanRate
                    : granularPosition ? RuntimeModulationDestination::GranularPosition
                    : granularShape ? RuntimeModulationDestination::GranularShape
                    : granularStartRandom
                        ? RuntimeModulationDestination::GranularStartRandom
                    : granularStereoWidth
                        ? RuntimeModulationDestination::GranularStereoWidth
                    : granularSamplerIndex
                        ? RuntimeModulationDestination::GranularSamplerIndex
                    : granularDirection
                        ? RuntimeModulationDestination::GranularDirection
                        : RuntimeModulationDestination::GranularTilt;
                target = rate.value_or (
                    size.value_or (
                        random.value_or (
                            scan.value_or (
                                granularPosition.value_or (
                                    granularShape.value_or (
                                        granularStartRandom.value_or (
                                            granularStereoWidth.value_or (
                                                granularSamplerIndex.value_or (
                                                    granularDirection.value_or (
                                                        tilt.value_or (0)))))))))));
                baseSetting = runtime.sources[target].config.source
                    != SourceType::Granular;
            }
            else if (sampleStart)
            {
                destination =
                    RuntimeModulationDestination::SourceSampleStartOffset;
                target = *sampleStart;
                baseSetting = runtime.sources[target].config.source
                    != SourceType::Sampler;
            }
            else if (sourceFmAmount1 || sourceFmAmount2)
            {
                destination = sourceFmAmount1
                    ? RuntimeModulationDestination::SourceFmAmount1
                    : RuntimeModulationDestination::SourceFmAmount2;
                target = sourceFmAmount1.value_or (sourceFmAmount2.value_or (0));
                const auto amount = sourceFmAmount1 ? 0 : 1;
                baseSetting = runtime.sources[target].config.source
                        != SourceType::WavetableAsset
                    || (legacy
                        && runtime.sources[target].config.fmModulators[amount] == 0);
                if (legacy
                    && number (parameters, "Legacy FM Enabled") > 0.5
                    && ! legacyFmPaths (number (parameters, "Legacy FM Configuration")))
                {
                    result.diagnostics.push_back ({
                        RuntimePresetError::UnsupportedRoute, 0, {}, 0, route + 1,
                        "FM Configuration"});
                    continue;
                }
            }
            else if (sourceSend)
            {
                destination = RuntimeModulationDestination::SourceSend;
                target = sourceSend->first;
                parameter = sourceSend->second;
            }
            else if (filterSend)
            {
                destination = filterSend->first == 0 ? RuntimeModulationDestination::Filter1Send
                                                     : RuntimeModulationDestination::Filter2Send;
                target = filterSend->first;
                parameter = filterSend->second;
            }
            else
            {
                destination = RuntimeModulationDestination::WavetablePosition;
                target = *wavetable;
                baseSetting =
                    runtime.sources[target].config.source != SourceType::WavetableAsset;
            }
        }
        else if ((multiFrequency || multiLevel)
                 && routeInput)
        {
            source = routeInput->kind;
            sourceTarget = routeInput->target;
            destination = multiFrequency ? RuntimeModulationDestination::MultiModFrequency
                                         : RuntimeModulationDestination::MultiModLevel;
            target = multiFrequency.value_or (multiLevel.value_or (0));
            if (target >= runtime.noteSources->multiMods.size())
            {
                result.diagnostics.push_back ({
                    RuntimePresetError::UnsupportedRoute, 0, {}, 0, route + 1});
                continue;
            }
        }
        else
        {
            const auto rejected = rejectedRouteField (connection, parameters);
            if (! rejected.empty())
            {
                result.diagnostics.push_back ({
                    RuntimePresetError::UnsupportedRoute, 0, {}, 0, route + 1, rejected});
                continue;
            }
            baseSetting = true;
        }

        const auto weight = preset::parseStoredNumber (connection.weight.value);
        // A route with zero weight and no curve points has no effect. It still counts as a pair.
        if (connection.nodes.empty() && weight && *weight == 0.0)
        {
            if (! routes.emplace (connection.source, connection.destination).second)
                result.diagnostics.push_back ({
                    RuntimePresetError::DuplicateRoute, 0, {}, 0, route + 1});
            continue;
        }
        const preset::KeytrackingCurve* keytrackingCurve = nullptr;
        if (legacy && source == RuntimeModulationSource::Keytracking)
        {
            const auto found = std::find_if (
                document.keytrackingCurves().begin(),
                document.keytrackingCurves().end(),
                [sourceTarget] (const preset::KeytrackingCurve& curve)
            {
                return curve.curve == sourceTarget + 1;
            });
            if (found != document.keytrackingCurves().end())
                keytrackingCurve = &*found;
        }
        const bool aboveUnityKeytracking =
            keytrackingCurve != nullptr
            && legacyKeytrackingAboveUnity (*keytrackingCurve);
        const auto mapping = connection.mapping
            ? preset::parseStoredNumber (connection.mapping->value)
            : std::optional<double> {0.0};
        const bool extendedKeytrackingRoute =
            aboveUnityKeytracking           // tropic: to any destination (fixes.py, "key tracking above 1 goes anywhere")
            && connection.nodes.empty()
            && mapping && *mapping == 0.0;
        if (aboveUnityKeytracking && ! extendedKeytrackingRoute)
        {
            result.diagnostics.push_back ({
                RuntimePresetError::UnsupportedRoute, 0, {}, 0, route + 1});
            continue;
        }
        auto curve = compileStoredCurve (connection.nodes, 0.0F, 1.0F);
        if (legacy && connection.nodes.empty())
        {
            if (! mapping || *mapping < -1.0 || *mapping > 1.0)
            {
                curve = {{}, ModulationCurveError::UnsupportedCoefficient};
            }
            else
            {
                const float maximum = extendedKeytrackingRoute
                    ? static_cast<float> (
                        legacyModeOneKeytrackingMaximum)
                    : 1.0F;
                const std::array<ModulationCurveInput, 2> points {{
                    {0.0F, 0.0F, static_cast<float> (*mapping)},
                    {maximum, maximum, 0.0F}}};
                curve = compileModulationCurve (
                    points.data(), points.size(), 0.0F, maximum);
            }
        }
        if (! weight || ! curve.valid()
            || *weight < -std::numeric_limits<float>::max()
            || *weight > std::numeric_limits<float>::max()
            || ! std::isfinite (static_cast<float> (*weight)))
        {
            result.diagnostics.push_back ({
                RuntimePresetError::UnsupportedCurveShape, 0, {}, 0, route + 1,
                curve.error == ModulationCurveError::None ? "weight" : "curve", curve.error});
            continue;
        }
        if (! routes.emplace (connection.source, connection.destination).second)
            result.diagnostics.push_back ({
                RuntimePresetError::DuplicateRoute, 0, {}, 0, route + 1});
        // tropic: a wire from a modulator to itself plays, see modulationFrames (fixes.py, "a modulator that drives itself")
        // Keep the stored setting when an older file routes a control outside the live graph.
        if (baseSetting)
            continue;
        if (source == RuntimeModulationSource::Envelope2 && ! envelope2)
        {
            if (! connection.inherited)
                result.diagnostics.push_back ({RuntimePresetError::UnsupportedEnvelope2Rule, 0, {}, 0, 0, envelopeField});
            continue;
        }
        if (destination == RuntimeModulationDestination::LfoLevel
            || destination == RuntimeModulationDestination::LfoFrequency
            || destination == RuntimeModulationDestination::LfoFade)
        {
            if (target >= lfoCompiled.size()
                || (! lfoCompiled[target]
                    && ! compileLfoLane (
                        parameters, target, runtime.noteSources->lfos[target])))
            {
                result.diagnostics.push_back ({
                    RuntimePresetError::UnsupportedModulationRule, 0, {}, 0, route + 1});
                continue;
            }
            lfoCompiled[target] = true;
            runtime.noteSources->lfoCompiled[target] = true;
        }
        if (destination == RuntimeModulationDestination::MathSource1
            || destination == RuntimeModulationDestination::MathSource2
            || destination == RuntimeModulationDestination::MathScale
            || destination == RuntimeModulationDestination::MathQuantise
            || destination == RuntimeModulationDestination::MathLag)
        {
            if (target >= mathCompiled.size()
                || (! mathCompiled[target]
                    && ! compileMathLane (
                        parameters, target, runtime.noteSources->maths[target])))
            {
                result.diagnostics.push_back ({
                    RuntimePresetError::UnsupportedModulationRule, 0, {}, 0, route + 1});
                continue;
            }
            mathCompiled[target] = true;
            runtime.noteSources->mathCompiled[target] = true;
        }
        if (destination == RuntimeModulationDestination::EnvelopeAttack
            || destination == RuntimeModulationDestination::EnvelopeRelease
            || destination == RuntimeModulationDestination::EnvelopePluckLevel
            || destination == RuntimeModulationDestination::EnvelopePluckWidth
            || destination == RuntimeModulationDestination::EnvelopeSustain
            || destination == RuntimeModulationDestination::EnvelopeDecay
            || destination == RuntimeModulationDestination::EnvelopeLevel)
        {
            if (target >= envelopeCompiled.size()
                || (! envelopeCompiled[target]
                    && ! [&]
                    {
                        std::string rejected;
                        const auto envelope = compileEnvelope (
                            parameters,
                            "Envelope " + std::to_string (target + 2) + " ",
                            false, rejected);
                        if (! envelope)
                            return false;
                        runtime.noteSources->envelopes[target] = *envelope;
                        return true;
                    }()))
            {
                if (! connection.inherited)
                    result.diagnostics.push_back ({
                        RuntimePresetError::UnsupportedModulationRule, 0, {}, 0, route + 1});
                continue;
            }
            envelopeCompiled[target] = true;
            runtime.noteSources->envelopeCompiled[target] = true;
        }
        if (source == RuntimeModulationSource::Keytracking)
        {
            if (! keytrackingCompiled[sourceTarget])
                keytrackingCompiled[sourceTarget] = compileKeytrackingLane (
                    document, sourceTarget,
                    runtime.noteSources->keytracking[sourceTarget],
                    extendedKeytrackingRoute);
            if (! keytrackingCompiled[sourceTarget])
            {
                result.diagnostics.push_back ({
                    RuntimePresetError::UnsupportedModulationRule, 0, {}, 0, route + 1});
                continue;
            }
        }
        else if (source == RuntimeModulationSource::Randomise)
        {
            const auto polarity = requiredNumber (
                parameters, "Randomise " + std::to_string (sourceTarget + 1));
            if (! polarity || (*polarity != 0.0F && *polarity != 1.0F))
            {
                result.diagnostics.push_back ({
                    RuntimePresetError::UnsupportedModulationRule, 0, {}, 0, route + 1});
                continue;
            }
            runtime.noteSources->randomiseBipolar[sourceTarget] =
                *polarity == 1.0F;   // tropic: 1 goes both ways, 0 only up (fixes.py, "random per note")
        }
        else if (source == RuntimeModulationSource::FlipFlop)
        {
            const auto polarity = requiredNumber (parameters, "Flip Flop 1");
            if (! polarity || (*polarity != 0.0F && *polarity != 1.0F))
            {
                result.diagnostics.push_back ({
                    RuntimePresetError::UnsupportedModulationRule, 0, {}, 0, route + 1});
                continue;
            }
            runtime.noteSources->flipFlopBipolar = *polarity == 1.0F;   // tropic: 1 goes both ways, 0 only up (fixes.py, "random per note")
        }
        else if (source == RuntimeModulationSource::Envelope)
        {
            if (! envelopeCompiled[sourceTarget])
            {
                std::string rejected;
                const auto envelope = compileEnvelope (
                    parameters, "Envelope " + std::to_string (sourceTarget + 2) + " ",
                    false, rejected);
                if (envelope)
                {
                    runtime.noteSources->envelopes[sourceTarget] = *envelope;
                    envelopeCompiled[sourceTarget] = true;
                    runtime.noteSources->envelopeCompiled[sourceTarget] = true;
                }
            }
            if (! envelopeCompiled[sourceTarget])
            {
                result.diagnostics.push_back ({
                    RuntimePresetError::UnsupportedModulationRule, 0, {}, 0, route + 1});
                continue;
            }
        }
        else if (source == RuntimeModulationSource::Lfo)
        {
            if (! lfoCompiled[sourceTarget]
                && compileLfoLane (
                    parameters, sourceTarget,
                    runtime.noteSources->lfos[sourceTarget]))
            {
                lfoCompiled[sourceTarget] = true;
                runtime.noteSources->lfoCompiled[sourceTarget] = true;
            }
            if (! lfoCompiled[sourceTarget])
            {
                result.diagnostics.push_back ({
                    RuntimePresetError::UnsupportedModulationRule, 0, {}, 0, route + 1});
                continue;
            }
        }
        else if (source == RuntimeModulationSource::Math)
        {
            if (! mathCompiled[sourceTarget]
                && compileMathLane (
                    parameters, sourceTarget,
                    runtime.noteSources->maths[sourceTarget]))
            {
                mathCompiled[sourceTarget] = true;
                runtime.noteSources->mathCompiled[sourceTarget] = true;
            }
            if (! mathCompiled[sourceTarget])
            {
                result.diagnostics.push_back ({
                    RuntimePresetError::UnsupportedModulationRule, 0, {}, 0, route + 1});
                continue;
            }
        }
        // tropic: fixes.py, "how long an Equator 1 voice lives": till every envelope on its level has let go
        if (legacy && destination == RuntimeModulationDestination::SourceLevel && target < runtime.sources.size()
            && static_cast<float> (*weight) != 0.0F && runtime.noteSources
            && (source == RuntimeModulationSource::Envelope2 || source == RuntimeModulationSource::Envelope))
        {
            const std::size_t lane = source == RuntimeModulationSource::Envelope2 ? 0 : sourceTarget;
            auto& tail = runtime.sources[target].config.legacyTailSeconds;
            if (lane < runtime.noteSources->envelopes.size())
            {
                tail = std::max (tail, runtime.noteSources->envelopes[lane].releaseSeconds);
                runtime.sources[target].config.legacyTailLanes[lane] = true;
            }
        }
        const auto multiTarget =
            source == RuntimeModulationSource::MultiMod
                ? std::optional<std::size_t> {sourceTarget}
                : destination == RuntimeModulationDestination::MultiModFrequency
                    || destination == RuntimeModulationDestination::MultiModLevel
                        ? std::optional<std::size_t> {target}
                        : std::nullopt;
        if (multiTarget)
        {
            if (! multiModCompiled[*multiTarget])
                multiModCompiled[*multiTarget] = compileMultiModLane (
                    document, parameters, *multiTarget,
                    runtime.noteSources->multiMods[*multiTarget]);
            if (! multiModCompiled[*multiTarget])
            {
                result.diagnostics.push_back ({
                    RuntimePresetError::UnsupportedModulationRule, 0, {}, 0, route + 1});
                continue;
            }
            // tropic: a wire from one Multi-mod to another needs both, and a free-running one takes its speed from a macro, itself
            // or another free-running one, not from one of a note's (fixes.py, "a modulator that drives itself")
            const bool toMultiMod = destination == RuntimeModulationDestination::MultiModFrequency
                || destination == RuntimeModulationDestination::MultiModLevel;
            const auto driven = toMultiMod ? target : *multiTarget;
            if (driven != *multiTarget && ! multiModCompiled[driven])
                multiModCompiled[driven] = compileMultiModLane (
                    document, parameters, driven, runtime.noteSources->multiMods[driven]);
            if (! multiModCompiled[driven])
            {
                result.diagnostics.push_back ({
                    RuntimePresetError::UnsupportedModulationRule, 0, {}, 0, route + 1});
                continue;
            }
            if (destination == RuntimeModulationDestination::MultiModFrequency
                && ! runtime.noteSources->multiMods[driven].trigger
                && static_cast<float> (*weight) != 0.0F
                && ! (source >= RuntimeModulationSource::Macro1
                      && source <= RuntimeModulationSource::Macro5)
                && ! (source == RuntimeModulationSource::MultiMod
                      && ! runtime.noteSources->multiMods[sourceTarget].trigger))   // tropic: as above
            {
                if (! connection.inherited)
                    result.diagnostics.push_back ({
                        RuntimePresetError::UnsupportedRoute, 0, {}, 0, route + 1});
                continue;
            }
        }
        const bool sharedClock =
            destination == RuntimeModulationDestination::LfoFrequency
                && target < lfoCompiled.size() && ! runtime.noteSources->lfos[target].trigger
            || destination == RuntimeModulationDestination::MultiModFrequency
                && target < runtime.noteSources->multiMods.size()
                && ! runtime.noteSources->multiMods[target].trigger;
        runtime.modulationRoutes[runtime.modulationRouteCount++] = {
            source, destination, target, static_cast<float> (*weight),
            curve.curve, sourceTarget, parameter, connection.inherited,
            compileMacroRoute (source, destination, sharedClock)};
    }
    if (! compileModulationOrder (
            runtime, envelopeCompiled, lfoCompiled, mathCompiled, multiModCompiled))
        result.diagnostics.push_back ({RuntimePresetError::UnsupportedRoute});
    if (! result.diagnostics.empty() || assets == nullptr)
        return result;

    const bool soloActive = hasSolo (runtime);
    const auto activeSources = activeSourceSlots (runtime, soloActive);
    for (std::size_t i = 0; i < runtime.sources.size(); ++i)
    {
        auto& source = runtime.sources[i];
        if (! activeSources[i])
            continue;

        auto& config = source.config;
        const bool wavetable = config.source == SourceType::WavetableAsset;
        const auto& assetId = wavetable ? source.wavetableId : source.instrumentId;
        if (! assetId.empty())
        {
            if (wavetable)
                config.wavetable = assets->resolveWavetable (assetId);
            else if (config.source == SourceType::Sampler || config.source == SourceType::Granular)
            {
                const auto sample = assets->resolveSample (assetId);
                config.sampleAudio = sample.audio;
                config.sampleRegions = sample.regions;
                config.sampleRegionCount = sample.regionCount;
            }
        }
        if (! config.hasUsableAsset())
            result.diagnostics.push_back ({RuntimePresetError::MissingAsset, i + 1, assetId});
    }
    if (result.diagnostics.empty())
        result.preset = std::move (runtime);
    return result;
}

RuntimePresetResult compileRuntimePreset (const preset::PresetDocument& document, const AssetResolver& assets)
{
    if (preset::isEquator1Version (document.version().value))
    {
        if (! preset::playable (document))
            return {std::nullopt, {{RuntimePresetError::InvalidDocument, 0, {}}}};
        for (const auto& diagnostic : document.diagnostics())
            if (diagnostic.code != "invalid-version")
                return {std::nullopt, {{
                    RuntimePresetError::InvalidDocument, 0, {}, 0, 0,
                    diagnostic.message}}};
        const bool legacySound = std::any_of (
            document.parameters().begin(), document.parameters().end(),
            [] (const preset::ParameterRecord& parameter)
            {
                return parameter.id.compare (0, 4, "OSC ") == 0
                    || parameter.id.compare (0, 8, "Sampler ") == 0
                    || parameter.id.compare (0, 5, "Noise") == 0;
            });
        if (! legacySound)
            return {std::nullopt, {{RuntimePresetError::InvalidDocument, 0, {}}}};
        return compileParameters (
            document, legacyParameters (document), &assets);
    }
    if (! document.valid())
    {
        // Most factory presets use an older format. The compiler reads the same 2.0.11 copy that Save As writes.
        if (! preset::playable (document))
            return {std::nullopt, {{RuntimePresetError::InvalidDocument, 0, {}}}};
        const auto upgraded = preset::upgradeTo2011 (document);
        if (! upgraded.valid())
        {
            if (upgraded.diagnostics.front().code == "unsupported-version")
                return {std::nullopt, {{
                    RuntimePresetError::InvalidDocument, 0, {}}}};
            return {std::nullopt, {{
                RuntimePresetError::InvalidDocument, 0, {}, 0, 0,
                upgraded.diagnostics.front().message,
                ModulationCurveError::None}}};
        }
        return compileRuntimePreset (*upgraded.document, assets);
    }

    Parameters parameters;
    for (const auto& parameter : document.parameters())
        parameters.emplace (parameter.id, parameter.value.value);
    return compileParameters (document, parameters, &assets);
}

bool runtimeFilterEnabled (const preset::PresetDocument& document, std::size_t filter)
{
    if (filter >= 2)
        return false;
    const auto prefix = "Filter " + std::to_string (filter + 1) + " ";
    if (preset::isEquator1Version (document.version().value))
        return preset::playable (document)
            && compileFilter (legacyParameters (document), prefix).enabled;
    if (! document.valid())
    {
        if (! preset::playable (document))
            return false;
        const auto upgraded = preset::upgradeTo2011 (document);
        return upgraded.valid() && runtimeFilterEnabled (*upgraded.document, filter);
    }
    Parameters parameters;
    for (const auto& parameter : document.parameters())
        parameters.emplace (parameter.id, parameter.value.value);
    return compileFilter (parameters, prefix, filter == 0).enabled;
}

std::vector<std::string> runtimePresetParameterIds (const preset::PresetDocument& document)
{
    if (preset::isEquator1Version (document.version().value))
        return {};
    if (! document.valid())
        return {};

    static constexpr std::array<std::string_view, 21> choices {
        "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10",
        "11", "12", "13", "14", "15", "16", "17", "18", "19", "20"};
    const auto endsWith = [] (std::string_view text, std::string_view suffix)
    {
        return text.size() >= suffix.size() && text.substr (text.size() - suffix.size()) == suffix;
    };
    Parameters parameters;
    for (const auto& parameter : document.parameters())
        parameters.emplace (parameter.id, parameter.value.value);
    // The map owns translated and current parameter text for compile-time probes.
    std::set<std::string> found;
    const auto compile = [&]
    {
        std::vector<std::string> names;
        ParameterReadLog log;
        log.names = &names;
        const ScopedParameterReads scope {log};
        static_cast<void> (compileParameters (document, parameters, nullptr));
        // The compiler reads a modulator lane only when a route uses it. A new route makes the lane audible, so its fields stay editable.
        for (std::size_t lane = 0; lane < 5; ++lane)
        {
            RuntimeLfo lfo;
            static_cast<void> (compileLfoLane (parameters, lane, lfo));
        }
        for (std::size_t lane = 0; lane < 4; ++lane)
        {
            RuntimeMath math;
            static_cast<void> (compileMathLane (parameters, lane, math));
        }
        for (std::size_t lane = 0; lane < 2; ++lane)
        {
            RuntimeMultiMod multiMod;
            static_cast<void> (compileMultiModLane (document, parameters, lane, multiMod));
        }
        found.insert (names.begin(), names.end());
    };
    // Sets one value for a compile, then restores the document value.
    const auto withValue = [&] (std::string_view name, std::string_view value, const auto& action)
    {
        const auto key = std::string (name);
        const auto entry = parameters.find (key);
        const auto previous = entry == parameters.end() ? std::optional<std::string> {}
                                                         : std::optional<std::string> {entry->second};
        parameters[key] = std::string (value);
        action();
        if (previous)
            parameters[key] = *previous;
        else
            parameters.erase (key);
    };

    // Each type and switch selects other settings, so try every type with all switches off, then on.
    compile();
    std::size_t known = 0;
    while (found.size() != known)
    {
        known = found.size();
        for (const auto state : {choices[0], choices[1]})
        {
            std::vector<std::string_view> switches;
            std::vector<std::string_view> types;
            for (const auto& name : found)
            {
                if (endsWith (name, " Enabled"))
                    switches.push_back (name);
                else if (endsWith (name, " Type"))
                    types.push_back (name);
            }
            std::vector<std::optional<std::string>> saved;
            for (const auto name : switches)
            {
                const auto key = std::string (name);
                const auto entry = parameters.find (key);
                saved.push_back (entry == parameters.end() ? std::optional<std::string> {}
                                                           : std::optional<std::string> {entry->second});
                parameters[key] = std::string (state);
            }
            withValue ("Effects Bypass", choices[0], [&]
            {
                compile();
                for (const auto type : types)
                    for (const auto choice : choices)
                        withValue (type, choice, compile);
            });
            for (std::size_t i = 0; i < switches.size(); ++i)
            {
                const auto key = std::string (switches[i]);
                if (saved[i])
                    parameters[key] = *saved[i];
                else
                    parameters.erase (key);
            }
        }
    }
    return {found.begin(), found.end()};
}

bool PresetProcessor::sourceActive (const std::size_t source) const noexcept
{
    return source < configuredSources.size() && configuredSources[source];
}

bool effectDestination (RuntimeModulationDestination destination) noexcept
{
    if (destination >= RuntimeModulationDestination::RoomReverbDelay
        && destination <= RuntimeModulationDestination::UtilityWidth)
        return true;
    switch (destination)
    {
    case RuntimeModulationDestination::ChorusDepth:
    case RuntimeModulationDestination::ChorusSpeed:
    case RuntimeModulationDestination::ChorusStereoWidth:
    case RuntimeModulationDestination::ChorusMix:
    case RuntimeModulationDestination::BigReverbMix:
    case RuntimeModulationDestination::BigReverbDampingGain:
    case RuntimeModulationDestination::BigReverbDecay:
    case RuntimeModulationDestination::BigReverbDensity:
    case RuntimeModulationDestination::CompressorAttack:
    case RuntimeModulationDestination::CompressorRelease:
    case RuntimeModulationDestination::CompressorThreshold:
    case RuntimeModulationDestination::CompressorRatio:
    case RuntimeModulationDestination::CompressorInGain:
    case RuntimeModulationDestination::CompressorOutGain:
    case RuntimeModulationDestination::CompressorMix:
    case RuntimeModulationDestination::GrainDelayTime:
    case RuntimeModulationDestination::GrainDelayDry:
    case RuntimeModulationDestination::GrainDelayWet:
    case RuntimeModulationDestination::GrainDelayRate:
    case RuntimeModulationDestination::GrainDelayDensity:
    case RuntimeModulationDestination::GrainDelayTilt:
    case RuntimeModulationDestination::GrainDelaySpread:
    case RuntimeModulationDestination::GrainDelayDetune:
    case RuntimeModulationDestination::GrainDelayPitch:
    case RuntimeModulationDestination::GrainDelayWidth:
    case RuntimeModulationDestination::GrainDelayFeedback:
    case RuntimeModulationDestination::UtilityGain:
    case RuntimeModulationDestination::BitcrusherReduce:
    case RuntimeModulationDestination::BitcrusherDrive:
    case RuntimeModulationDestination::BitcrusherCrush:
    case RuntimeModulationDestination::BitcrusherTone:
    case RuntimeModulationDestination::BitcrusherMix:
    case RuntimeModulationDestination::BitcrusherLevel:
    case RuntimeModulationDestination::SimpleDistortionDrive:
    case RuntimeModulationDestination::SimpleDistortionBass:
    case RuntimeModulationDestination::SimpleDistortionTone:
    case RuntimeModulationDestination::SimpleDistortionFuzz:
    case RuntimeModulationDestination::SimpleDistortionBite:
    case RuntimeModulationDestination::SimpleDistortionMix:
    case RuntimeModulationDestination::SimpleDistortionLevel:
    case RuntimeModulationDestination::ModelDelayInputGain:
    case RuntimeModulationDestination::ModelDelayLowPass:
    case RuntimeModulationDestination::ModelDelayHighPass:
    case RuntimeModulationDestination::ModelDelaySlew:
    case RuntimeModulationDestination::ModelDelayDrive:
    case RuntimeModulationDestination::ModelDelayFeedback:
    case RuntimeModulationDestination::ModelDelayCrossover:
    case RuntimeModulationDestination::ModelDelayTone:
    case RuntimeModulationDestination::ModelDelayWidth:
    case RuntimeModulationDestination::ModelDelayMix:
    case RuntimeModulationDestination::EqualizerGain2:
    case RuntimeModulationDestination::SimpleDelayTimeLeft:
    case RuntimeModulationDestination::SimpleDelayWetLeft:
    case RuntimeModulationDestination::SimpleDelayFeedbackLeft:
    case RuntimeModulationDestination::SimpleDelayTimeRight:
    case RuntimeModulationDestination::SimpleDelayFeedbackRight:
    case RuntimeModulationDestination::SimpleDelayWetRight:
    case RuntimeModulationDestination::PhaserMix:
    case RuntimeModulationDestination::FlangerMix:
        return true;
    default:
        return false;
    }
}

void PresetProcessor::releaseModulationChannel (
    const int channel, const bool allSoundOff) noexcept
{
    for (auto& voice : noteModulation)
    {
        if (! voice.active || voice.channel != channel)
            continue;
        if (allSoundOff)
        {
            voice = {};
            continue;
        }
        voice.release = true;
        for (std::size_t lane = 0; lane < multiMods.size(); ++lane)
        {
            auto& playhead = voice.multiMod[lane];
            const auto& config = multiMods[lane];
            playhead.release = true;
            if (config.mode == MultiModMode::Loop && config.release)
                playhead.position = config.loopEnd;
        }
    }
    channelSlide[static_cast<std::size_t> (channel - 1)] =
        detail::defaultMpeSlide;
}

static constexpr double multiModReach = 20.0;   // tropic: samples until a source has glided to what it reads: its control interval
static constexpr double grainStepSeconds = 100.0 / 44100.0;   // tropic: (fixes.py, "grains read a Multi-mod a step ahead")

// tropic: a portamento's time, Studio's at Portamento Duration 0.3 and 0.5 (0.270 and 1.64 s): a line through two
// points until more are read (fixes.py, "mono and the voice cap")
static constexpr double studioPortamentoScale = 18.97, studioPortamentoPower = 3.532;

MidiEvent PresetProcessor::annotateModulationEvent (const MidiEvent& event) noexcept
{
    auto annotated = event;
    if (event.type == MidiEvent::Type::MidiOverflow)
    {
        for (auto& voice : noteModulation)
            if (voice.active && voice.local == event.local)
                voice = {};
        return annotated;
    }

    if (event.type == MidiEvent::Type::Reset)
    {
        noteModulation = {};
        channelSlide.fill (detail::defaultMpeSlide);
        channelGlide = {};
        channelPress = {};
        freeMultiMod = {};
        freeLfos = {};   // tropic: (fixes.py, "random LFOs move together")
        freeLfoDraws = 0;
        freeLfoTicks = 0.0;
        voiceRandom = freshVoiceRandom();   // tropic: (fixes.py, "random per note")
        for (auto& stream : streams)
            stream.nextFlipFlop = true;   // tropic: as in RuntimePreset.h
        nextModulationSerial = 0;
        lastTempoBpm = 120.0;
        return annotated;
    }
    if (event.channel < 1 || event.channel > 16)
        return annotated;
    if (event.type == MidiEvent::Type::PitchBend)
    {
        if (event.value < 0 || event.value > 16383)
            return annotated;
        const auto glide = static_cast<float> (event.value - 8192) / 8192.0F;
        if (event.performanceSerial == 0)
            channelGlide[static_cast<std::size_t> (event.channel - 1)] = glide;
        for (auto& voice : noteModulation)
            if (voice.active && ! voice.release && voice.channel == event.channel
                && (event.performanceSerial == 0 ? true : voice.serial == event.performanceSerial))
                voice.touch[0].start (voice.glide, glide, rate, oneOutput);   // tropic: glides there (fixes.py, "touch glide")
        return annotated;
    }
    if (event.type == MidiEvent::Type::ControlChange)
    {
        if (event.controller != 74 || event.value < 0 || event.value > 127)
            return annotated;
        if (event.performanceSerial == 0)
            channelSlide[static_cast<std::size_t> (event.channel - 1)] = event.value;
        for (auto& voice : noteModulation)
            if (voice.active && ! voice.release && voice.channel == event.channel
                && (event.performanceSerial == 0 ? true : voice.serial == event.performanceSerial))
            {
                if (voice.slideOriginPending)
                    voice.slideOrigin = event.value;
                voice.touch[1].start (voice.slide, detail::mpeSlidePosition (   // tropic: glides there (fixes.py, "touch glide")
                    mpeSlideRelative, voice.slideOrigin, event.value), rate, oneOutput);
            }
        return annotated;
    }
    if (event.type == MidiEvent::Type::ChannelPressure)
    {
        if (event.value < 0 || event.value > 127)
            return annotated;
        const auto press = detail::mpePlace (event.value);   // tropic: 64 is the middle (fixes.py, "touches read 64 as the middle")
        if (event.performanceSerial == 0)
            channelPress[static_cast<std::size_t> (event.channel - 1)] = press;
        for (auto& voice : noteModulation)
            if (voice.active && ! voice.release && voice.channel == event.channel
                && (event.performanceSerial == 0 ? true : voice.serial == event.performanceSerial))
                voice.touch[2].start (voice.press, press, rate, oneOutput);   // tropic: glides there (fixes.py, "touch glide")
        return annotated;
    }
    if (event.type == MidiEvent::Type::AllNotesOff)
    {
        if (event.performanceSerial != 0)
        {
            for (auto& voice : noteModulation)
                if (voice.active && voice.serial == event.performanceSerial)
                    voice.release = true;
            return annotated;
        }
        releaseModulationChannel (event.channel, false);
        return annotated;
    }
    if (event.type == MidiEvent::Type::AllSoundOff)
    {
        if (event.performanceSerial != 0)
        {
            for (auto& voice : noteModulation)
                if (voice.active && voice.serial == event.performanceSerial)
                    voice = {};
            return annotated;
        }
        releaseModulationChannel (event.channel, true);
        return annotated;
    }
    if (event.type != MidiEvent::Type::NoteOn && event.type != MidiEvent::Type::NoteOff)
        return annotated;
    if (event.note < 0 || event.note > 127
        || event.velocity < 0 || event.velocity > 127)
        return annotated;
    const bool noteOff = event.type == MidiEvent::Type::NoteOff || event.velocity == 0;
    if (noteOff)
    {
        for (auto& voice : noteModulation)
        {
            if (! voice.active || voice.release || voice.channel != event.channel
                || voice.note != event.note || voice.local != event.local
                || (event.performanceSerial != 0 && voice.serial != event.performanceSerial))
                continue;
            voice.release = true;
            // tropic: Studio reads a key-up's velocity as JUCE's MPE does, 0 to 64 to 127 onto 0, 8192, 16383 of 16383 (64 is
            // 0.50003, not 0.50394), as Solstice already reads the strike in SourceProcessor
            voice.lift = static_cast<float> (event.velocity == 127 ? 16383
                : 128 * event.velocity + 2 * std::max (0, event.velocity - 64)) / 16383.0F;
            for (std::size_t lane = 0; lane < multiMods.size(); ++lane)
            {
                auto& playhead = voice.multiMod[lane];
                playhead.release = true;
                const auto& config = multiMods[lane];
                if (config.mode == MultiModMode::Loop && config.release)
                    playhead.position = config.loopEnd;
            }
        }
        const auto held = std::any_of (
            noteModulation.begin(), noteModulation.end(),
            [event] (const NoteModulationState& voice)
            {
                return voice.active && ! voice.release
                    && voice.channel == event.channel;
            });
        if (! held)
        {
            channelPress[static_cast<std::size_t> (event.channel - 1)] = 0.0F;
            channelSlide[static_cast<std::size_t> (event.channel - 1)] =
                detail::defaultMpeSlide;
        }
        return annotated;
    }

    auto selected = noteModulation.end();
    for (auto voice = noteModulation.begin(); voice != noteModulation.end(); ++voice)
    {
        if (event.performanceSerial == 0 && voice->active && ! voice->release && voice->channel == event.channel
            && voice->note == event.note && voice->local == event.local)
        {
            selected = voice;
            break;
        }
    }
    if (selected == noteModulation.end())
    {
        selected = std::find_if (
            noteModulation.begin(), noteModulation.end(),
            [] (const NoteModulationState& voice) { return ! voice.active; });
    }
    if (selected == noteModulation.end())
    {
        selected = std::min_element (
            noteModulation.begin(), noteModulation.end(),
            [] (const NoteModulationState& first, const NoteModulationState& second)
            {
                return first.serial < second.serial;
            });
    }
    const auto streamIndex = static_cast<std::size_t> (
        std::min<int> (event.stream, static_cast<int> (streams.size() - 1)));
    auto& stream = streams[streamIndex];
    *selected = {};
    auto& played = modulationPlayed[static_cast<std::size_t> (selected - noteModulation.begin())];   // tropic: fixes.py, "Equator 1's note starts"
    const bool firstOfVoice = ! played;
    selected->firstNote = oneOutput && firstOfVoice ? 0 : -1;
    played = true;
    selected->active = true;
    selected->channel = event.channel;
    selected->note = event.note;
    selected->local = event.local;
    selected->stream = event.stream;
    selected->serial = event.performanceSerial != 0 ? event.performanceSerial : ++nextModulationSerial;
    nextModulationSerial = std::max (nextModulationSerial, selected->serial);
    selected->strike = detail::mpePlace (event.velocity);   // tropic: 64 is the middle, as above
    selected->glide =
        channelGlide[static_cast<std::size_t> (event.channel - 1)];
    selected->slideOrigin =
        channelSlide[static_cast<std::size_t> (event.channel - 1)];
    selected->slideOriginPending = true;
    selected->slide = detail::mpeSlidePosition (
        mpeSlideRelative, selected->slideOrigin, selected->slideOrigin);
    selected->press =
        channelPress[static_cast<std::size_t> (event.channel - 1)];
    // tropic: a voice's first note starts its list, and a later one goes on with it (fixes.py, "random LFOs draw from
    // Studio's list")
    auto& draws = lfoDraws[static_cast<std::size_t> (selected - noteModulation.begin())];
    if (firstOfVoice)
        draws = detail::nextLfoRandom (0);
    for (std::size_t lane = 0; lane < selected->lfos.size(); ++lane)
    {
        selected->lfos[lane].sample = 0.0F;   // tropic: Studio's random shapes start a voice's first note at 0 (fixes.py, "random LFO shapes")
        if (! firstOfVoice)   // tropic: and every later one anywhere (fixes.py, "random LFOs, note after note")
        {
            selected->lfos[lane].sample = detail::lfoRandomValue (draws);
            selected->lfos[lane].target = detail::lfoRandomValue (detail::nextLfoRandom (draws));
        }
    }
    // tropic: a voice draws the next four numbers of its own list, one for each lane; the list is the same for every voice
    // (fixes.py, "random per note")
    for (auto& value : selected->randomise)
        value = detail::nextVoiceRandom (voiceRandom[static_cast<std::size_t> (selected - noteModulation.begin())]);
    selected->flipFlop = stream.nextFlipFlop;
    stream.nextFlipFlop = ! stream.nextFlipFlop;
    annotated.presetVoice = static_cast<std::int8_t> (selected - noteModulation.begin());
    annotated.presetSerial = selected->serial;
    return annotated;
}

MidiEvent PresetProcessor::captureTuningCents (
    const MidiEvent& event) noexcept
{
    auto captured = event;
    captured.localQuarterToneRequest = false;
    captured.tuningCents = 0;
    captured.hasTuningTable = tuning.mode == TuningMode::Maqam;
    captured.tuningCentsTable = tuning.cents;
    if (event.type == MidiEvent::Type::Reset
        || (event.type == MidiEvent::Type::MidiOverflow && ! event.local))
    {
        channelQuarterTone = {};
        return captured;
    }
    if (event.channel < 1 || event.channel > 16)
        return captured;
    if (event.type == MidiEvent::Type::AllNotesOff
        && ! event.local)
    {
        channelQuarterTone[static_cast<std::size_t> (event.channel - 1)] = false;
    }
    else if (event.type == MidiEvent::Type::AllSoundOff && ! event.local)
        channelQuarterTone[static_cast<std::size_t> (event.channel - 1)] = false;
    else if (event.type == MidiEvent::Type::ControlChange
             && event.controller == 119 && ! event.local
             && tuning.mode == TuningMode::QuarterToneKeys)
    {
        if (event.value >= 0 && event.value <= 127)
            channelQuarterTone[static_cast<std::size_t> (event.channel - 1)] =
                event.value >= 64;
    }
    else if (event.type == MidiEvent::Type::NoteOn && event.velocity > 0)
    {
        if (event.note < 0 || event.note > 127)
            return captured;
        if (tuning.mode == TuningMode::QuarterToneKeys)
        {
            // A local target and the controller select one branch. A controller cannot tune a local target.
            captured.tuningCents = (event.local ? event.localQuarterToneRequest
                : channelQuarterTone[static_cast<std::size_t> (event.channel - 1)]) ? 50 : 0;
        }
        else if (tuning.mode == TuningMode::Maqam)
            captured.tuningCents = tuning.cents[static_cast<std::size_t> (event.note % 12)];
    }
    return captured;
}

float PresetProcessor::modulationSourceValue (
    const RuntimeModulationRoute& route, const NoteModulationState* voice,
    const VoiceModulationFrame& values,
    const PerformanceSnapshot& performance, bool& bipolar) const noexcept
{
    bipolar = false;
    switch (route.source)
    {
    case RuntimeModulationSource::AmpEnvelope:
        if (voice == nullptr || (route.destination != RuntimeModulationDestination::EffectRoutingFeedback
            && route.destination != RuntimeModulationDestination::RingModSend
            && ! effectDestination (route.destination)
            && route.destination != RuntimeModulationDestination::LfoFade
            && route.destination != RuntimeModulationDestination::MathScale
            && route.destination != RuntimeModulationDestination::MathQuantise
            && route.destination != RuntimeModulationDestination::MathLag))
            return 0.0F;
        for (std::size_t source = 0; source < sources.size(); ++source)
            if (sourceActive (source))
                return sources[source].presetAmpEnvelope (
                    static_cast<std::size_t> (voice - noteModulation.data()));
        return 0.0F;
    case RuntimeModulationSource::Macro1:
    case RuntimeModulationSource::Macro2:
    case RuntimeModulationSource::Macro3:
    case RuntimeModulationSource::Macro4:
    case RuntimeModulationSource::Macro5:
    {
        const auto control = route.source == RuntimeModulationSource::Macro1 ? performance.macro1   // tropic (speed): only the one
            : route.source == RuntimeModulationSource::Macro2 ? performance.macro2
            : route.source == RuntimeModulationSource::Macro3 ? performance.macro3
            : route.source == RuntimeModulationSource::Macro4 ? performance.x : performance.y;
        return detail::isFinite (control) ? std::clamp (control, 0.0F, 1.0F) : 0.0F;
    }
    case RuntimeModulationSource::Strike:
        return voice == nullptr || route.sourceTarget >= mpeCurves.strike.size()
            ? 0.0F : values.strike[route.sourceTarget];
    case RuntimeModulationSource::Glide:
        if (voice == nullptr)
            return 0.0F;
        bipolar = true;
        return route.sourceTarget < mpeCurves.glide.size()
            ? values.glide[route.sourceTarget]
            : voice->glide;
    case RuntimeModulationSource::Slide:
        bipolar = mpeSlideRelative;
        return voice == nullptr || route.sourceTarget >= mpeCurves.slide.size()
            ? 0.0F : values.slide[route.sourceTarget];
    case RuntimeModulationSource::Press:
        return voice == nullptr || route.sourceTarget >= mpeCurves.press.size()
            ? 0.0F : values.press[route.sourceTarget];
    case RuntimeModulationSource::Lift:
        return voice == nullptr || route.sourceTarget >= mpeCurves.lift.size()
            ? 0.0F : values.lift[route.sourceTarget];
    case RuntimeModulationSource::Keytracking:
        return voice == nullptr ? 0.0F
            : evaluateModulationCurve (
                keytracking[route.sourceTarget].curve,
                std::min ((static_cast<float> (voice->note) + 0.0225F) / 127.0F, 1.0F));   // tropic: as in SourceProcessor (fixes.py, "key tracking reads the key out of 127"), and a hair above it ("key tracking reads a hair above the key")
    case RuntimeModulationSource::Randomise:
        if (voice == nullptr)
            return 0.0F;
        bipolar = randomiseBipolar[route.sourceTarget];
        return bipolar ? 2.0F * voice->randomise[route.sourceTarget] - 1.0F
                       : voice->randomise[route.sourceTarget];
    case RuntimeModulationSource::FlipFlop:
        if (voice == nullptr)
            return 0.0F;
        bipolar = flipFlopBipolar;
        return flipFlopBipolar ? (voice->flipFlop ? 1.0F : -1.0F)
                               : (voice->flipFlop ? 1.0F : 0.0F);
    case RuntimeModulationSource::Envelope2:
        return values.envelopes[0];
    case RuntimeModulationSource::Envelope:
        return route.sourceTarget < values.envelopes.size()
            ? values.envelopes[route.sourceTarget] : 0.0F;
    case RuntimeModulationSource::Lfo1:
    case RuntimeModulationSource::Lfo:
    {
        const auto target = route.source == RuntimeModulationSource::Lfo1
            ? std::size_t {0} : route.sourceTarget;
        bipolar = target < lfos.size() && lfos[target].bipolar;
        if (voice == nullptr && (route.destination == RuntimeModulationDestination::EffectRoutingFeedback
            || effectDestination (route.destination))
            && target < lfos.size() && ! lfos[target].trigger)
        {
            const auto& config = lfos[target];
            const auto& playhead = freeLfos[target];
            const auto raw = config.shape == RuntimeLfo::Shape::Random
                ? lfoRandomLine (playhead.sample, playhead.target, playhead.phase)   // tropic: fixes.py, "random LFO shapes"
                : config.shape == RuntimeLfo::Shape::SampleHold
                ? playhead.sample : lfoWave (config.shape, playhead.phase, oneOutput);
            float fadeOffset = 0.0F;
            constexpr auto fadeDestination = RuntimeModulationDestination::LfoFade;
            for (auto position = routeGroups.begin (fadeDestination);
                 position < routeGroups.end (fadeDestination); ++position)
            {
                const auto& input = (*modulationRoutes)[routeGroups.route (position)];
                if (input.destination != fadeDestination || input.target != target)
                    continue;
                bool inputBipolar = false;
                const auto value = modulationSourceValue (input, nullptr, values, performance, inputBipolar);
                fadeOffset += inputBipolar ? evaluateBipolarModulationRoute (input.curve, input.weight, value)
                                           : evaluateModulationRoute (input.curve, input.weight, value);
            }
            const auto fadeControl = std::clamp (
                (config.fadeSeconds - 0.0001F) / 4.9999F + fadeOffset, 0.0F, 1.0F);
            const auto fade = std::clamp (
                static_cast<float> (playhead.age / (0.0001F + 4.9999F * fadeControl)), 0.0F, 1.0F);
            return config.level * fade * (bipolar ? 2.0F * raw - 1.0F : raw);
        }
        return target < values.lfos.size() ? values.lfos[target] : 0.0F;
    }
    case RuntimeModulationSource::Math:
        return route.sourceTarget < values.maths.size()
            ? values.maths[route.sourceTarget] : 0.0F;
    case RuntimeModulationSource::MultiMod:
        if (route.sourceTarget >= values.multiMod.size())
            return 0.0F;
        bipolar = multiModBipolar[route.sourceTarget];
        if (voice == nullptr && (route.destination == RuntimeModulationDestination::EffectRoutingFeedback
            || effectDestination (route.destination))
            && ! multiMods[route.sourceTarget].trigger)
        {
            const auto& config = multiMods[route.sourceTarget];
            const auto raw = evaluateMultiModCurve (
                config.curve, static_cast<float> (freeMultiMod[route.sourceTarget].position));
            return config.level * (bipolar ? 2.0F * raw - 1.0F : raw);
        }
        return values.multiMod[route.sourceTarget];
    default:
        return 0.0F;
    }
}

// tropic (speed): which modulators are read between the points of the grid: those wired to a cutoff that follows the volume
// envelope or Envelope 1, or to the ring's sends, and those that move them. Equator 1's keep to every sample
void PresetProcessor::findEverySample() noexcept
{
    using Destination = RuntimeModulationDestination;
    using Source = RuntimeModulationSource;
    everySample = {};
    cutoffsMove = false;
    modulationInterval = static_cast<std::size_t> (std::max (1.0, std::round (rate * 20.0 / 44100.0)));
    const auto routes = [this] (const auto& each)
    {
        for (std::size_t i = 0; i < modulationRouteCount; ++i)
            each ((*modulationRoutes)[i]);
    };
    std::array<bool, 2> cutoffs {};
    routes ([&] (const RuntimeModulationRoute& route)
    {
        cutoffsMove |= ! oneOutput && (route.destination == Destination::Filter1Cutoff || route.destination == Destination::Filter2Cutoff);   // tropic: (fixes.py, "a cutoff goes in straight lines of Hz")
        cutoffsMove |= ! oneOutput && (route.destination == Destination::Filter1Resonance || route.destination == Destination::Filter2Resonance);   // (fixes.py, "a resonance goes in straight lines")
        if (route.source == Source::AmpEnvelope || route.source == Source::Envelope2
            || (route.source == Source::Envelope && route.sourceTarget == 0))
        {
            cutoffs[0] |= oneOutput && route.destination == Destination::Filter1Cutoff;
            cutoffs[1] |= oneOutput && route.destination == Destination::Filter2Cutoff;
        }
        everySample.effects |= route.destination == Destination::EffectRoutingFeedback || effectDestination (route.destination);
    });
    using Kind = RuntimeModulationModuleKind;
    const auto mark = [this] (const Kind kind, const std::size_t lane) -> bool*
    {
        const auto in = [lane] (auto& marks) { return lane < marks.size() ? &marks[lane] : nullptr; };
        return kind == Kind::Envelope ? in (everySample.envelopes) : kind == Kind::Lfo ? in (everySample.lfos)
            : kind == Kind::Math ? in (everySample.maths) : in (everySample.multiMods);
    };
    // the modulator that a wire comes from and the one it goes to, if there is one
    const auto from = [&] (const RuntimeModulationRoute& route) -> bool*
    {
        switch (route.source)
        {
        case Source::Envelope2: return mark (Kind::Envelope, 0);
        case Source::Envelope: return mark (Kind::Envelope, route.sourceTarget);
        case Source::Lfo1: return mark (Kind::Lfo, 0);
        case Source::Lfo: return mark (Kind::Lfo, route.sourceTarget);
        case Source::Math: return mark (Kind::Math, route.sourceTarget);
        case Source::MultiMod: return mark (Kind::MultiMod, route.sourceTarget);
        case Source::Strike: case Source::Glide: case Source::Slide: case Source::Press: case Source::Lift:
            return &everySample.touches;
        default: return nullptr;
        }
    };
    const auto to = [&] (const RuntimeModulationRoute& route) -> bool*
    {
        switch (route.destination)
        {
        case Destination::EnvelopeAttack: case Destination::EnvelopeDecay: case Destination::EnvelopeSustain:
        case Destination::EnvelopeRelease: case Destination::EnvelopeLevel: case Destination::EnvelopePluckLevel:
        case Destination::EnvelopePluckWidth: return mark (Kind::Envelope, route.target);
        case Destination::LfoFade: case Destination::LfoLevel: case Destination::LfoFrequency: return mark (Kind::Lfo, route.target);
        case Destination::MathSource1: case Destination::MathSource2: case Destination::MathScale:
        case Destination::MathQuantise: case Destination::MathLag: return mark (Kind::Math, route.target);
        case Destination::MultiModFrequency: case Destination::MultiModLevel: return mark (Kind::MultiMod, route.target);
        default: return nullptr;
        }
    };
    for (std::size_t lane = 0; lane < maths.size(); ++lane)
        everySample.maths[lane] = maths[lane].mode == RuntimeMath::Mode::RateOfChange;   // it is the change in one sample
    const auto place = [&] (const bool* modulator)
    {
        std::size_t at = 0;
        while (at < modulationOrderCount && mark (modulationOrder[at].kind, modulationOrder[at].target) != modulator)
            ++at;
        return at;
    };
    for (bool more = true; more;)
    {
        more = false;
        routes ([&] (const RuntimeModulationRoute& route)
        {
            auto* const source = from (route);
            if (source == nullptr || *source)
                return;
            const auto* const moved = to (route);
            // one that moves itself, or one before it, hears what it gave a sample ago
            const bool back = moved != nullptr && source != &everySample.touches && place (moved) <= place (source);
            if ((moved != nullptr && *moved) || back
                || (route.destination == Destination::Filter1Cutoff && cutoffs[0])
                || (route.destination == Destination::Filter2Cutoff && cutoffs[1])
                || route.destination == Destination::RingModSend)
                *source = more = true;
        });
    }
}

void PresetProcessor::modulationFrames (
    const PerformanceSnapshot& performance, const bool effectControl,
    std::array<VoiceModulationFrame, mpeVoiceCount>& frames) noexcept
{
    const std::array<float, 5> performanceValues {{
        detail::isFinite (performance.macro1) ? std::clamp (performance.macro1, 0.0F, 1.0F) : 0.0F,
        detail::isFinite (performance.macro2) ? std::clamp (performance.macro2, 0.0F, 1.0F) : 0.0F,
        detail::isFinite (performance.macro3) ? std::clamp (performance.macro3, 0.0F, 1.0F) : 0.0F,
        detail::isFinite (performance.x) ? std::clamp (performance.x, 0.0F, 1.0F) : 0.0F,
        detail::isFinite (performance.y) ? std::clamp (performance.y, 0.0F, 1.0F) : 0.0F}};
    const auto moment = globalRouteCache->generation, change = globalRouteCache->change;
    bool hearsGrains = false;
    std::uint32_t grains = 0;   // a grain source reads on a grid of each note's own
    for (std::size_t source = 0; source < sources.size() && ! oneOutput; ++source)
        if (sourceActive (source))
        {
            grains |= sources[source].grainsDue();
            hearsGrains |= sources[source].playsGrains();
        }
    const bool onGrid = oneOutput || (moment - 1) % modulationInterval == 0 || (effectControl && everySample.effects);
    for (std::size_t voiceIndex = 0; voiceIndex < noteModulation.size(); ++voiceIndex)
    {
        auto& voice = noteModulation[voiceIndex];
        auto& frame = frames[voiceIndex];
        auto& held = heldModulation[voiceIndex];
        // tropic: a filter reads where its cutoff goes as a step of the note begins (fixes.py, "a cutoff goes in straight lines of Hz")
        const auto length = grainStepSeconds * rate;
        frame.stepBegins = ! oneOutput && voice.active && (voice.noteTicks <= 0.0
            || std::floor (voice.noteTicks / length + 1.0e-6) != std::floor ((voice.noteTicks - 1.0) / length + 1.0e-6));
        const auto stepBegins = frame.stepBegins;
        const bool whole = onGrid || (grains >> voiceIndex & 1U) != 0 || (stepBegins && cutoffsMove) || ! frame.active || ! voice.active || held.change != change;
        const auto since = whole && frame.active && held.at != 0 ? moment - held.at : 1;   // samples since the last
        if (whole)
        {
        held.change = change;
        held.at = moment;
        if (voice.active || frame.active)
            frame = {};
        frame.stepBegins = stepBegins;
        frame.lfosAhead = voice.lastLfos;
        frame.mathsAhead = voice.lastMaths;
        frame.multiModEnd = voice.lastMultiMods;
        frame.active = voice.active;
        frame.released = voice.release;   // tropic: fixes.py, "Equator 1's key-up"
        frame.note = voice.note;
        frame.performance = performanceValues;
        frame.slideBipolar = mpeSlideRelative;
        frame.randomise = voice.randomise;
        frame.flipFlop = voice.flipFlop;
        if (! voice.active)
            continue;
        }
        if (whole || everySample.touches)
        {
        auto& mpe = (*mpeCache)[voiceIndex];
        const std::array<float, 5> mpeInputs {
            voice.strike, voice.glide, voice.slide, voice.press, voice.lift};
        if (! mpe.valid || mpe.inputs != mpeInputs)
        {
            // tropic (speed): only the touches that moved; while a finger glides, slides or leans in, one or two of the
            // five change from sample to sample, and all twenty curves were worked out for it
            const auto moved = [&mpe, &mpeInputs] (const std::size_t input)
            {
                return ! mpe.valid || mpe.inputs[input] != mpeInputs[input];
            };
            // tropic (speed): the four curves of a touch are most often the same one, which is worked out once
            const auto work = [&] (const std::size_t input, const std::array<ModulationCurve, 4>& curves, const float value)
            {
                for (std::size_t lane = 0; lane < curves.size(); ++lane)
                    mpe.values[input][lane] = mpeTwins[input][lane] < lane ? mpe.values[input][mpeTwins[input][lane]]
                                                                         : evaluateModulationCurve (curves[lane], value);
            };
            // tropic: a touch goes in a straight line from what its curves gave to what they give where it goes; ours bent the
            // way there too, and worked the curves out at every step of it (fixes.py, "a touch's curve bends where it goes, not its way")
            const auto along = [&] (const std::size_t input, const std::array<ModulationCurve, 4>& curves, const float value, const float target)
            {
                const auto touch = input - 1;
                const auto left = voice.touch[touch].left;
                if (oneOutput || left == 0 || ! mpe.valid)
                {
                    mpe.left[touch] = 0;
                    work (input, curves, value);
                    return;
                }
                if (left > mpe.left[touch] || mpe.target[touch] != target)
                {
                    mpe.from[touch] = mpe.values[input];
                    mpe.target[touch] = target;
                    work (input, curves, target);
                    mpe.to[touch] = mpe.values[input];
                }
                mpe.left[touch] = left;
                const auto share = static_cast<float> (left / std::max (touchGlideSeconds * rate, static_cast<double> (left)));
                for (std::size_t lane = 0; lane < curves.size(); ++lane)
                    mpe.values[input][lane] = mpe.to[touch][lane] + (mpe.from[touch][lane] - mpe.to[touch][lane]) * share;
            };
            const auto bent = [] (const float glide) { return std::clamp (4.0F * glide, -1.0F, 1.0F); };
            if (moved (0))
                work (0, mpeCurves.strike, voice.strike);
            if (moved (1))
                along (1, mpeCurves.glide, bent (voice.glide), bent (voice.touch[0].to));   // tropic: an octave of bend is the whole of it (fixes.py, "the bend as a mover, an octave")
            if (moved (2))
                along (2, mpeCurves.slide, voice.slide, voice.touch[1].to);
            if (moved (3))
                along (3, mpeCurves.press, voice.press, voice.touch[2].to);
            if (moved (4))
                work (4, mpeCurves.lift, voice.lift);
            mpe.inputs = mpeInputs;
            mpe.valid = true;
        }
        frame.strike = mpe.values[0];
        frame.glide = mpe.values[1];
        frame.slide = mpe.values[2];
        frame.press = mpe.values[3];
        frame.lift = mpe.values[4];
        frame.glideTracking = voice.glide;
        if (stepBegins && cutoffsMove)   // tropic: and where they are as the step ends (fixes.py, "a cutoff goes in straight lines of Hz")
            for (std::size_t touch = 0; touch < voice.touch.size(); ++touch)
            {
                const auto& way = voice.touch[touch];
                const auto rest = static_cast<float> (std::max (0.0, way.left - length) / (touchGlideSeconds * rate));
                frame.touchesAhead[touch] = mpe.values[touch + 1];
                if (way.left != 0 && mpe.left[touch] != 0)
                    for (std::size_t lane = 0; lane < mpe.to[touch].size(); ++lane)
                        frame.touchesAhead[touch][lane] = mpe.to[touch][lane] + (mpe.from[touch][lane] - mpe.to[touch][lane]) * rest;
                if (touch == 0)
                    frame.glideAhead = way.left == 0 ? voice.glide
                        : way.left <= length ? way.to : voice.glide + way.step * static_cast<float> (length);
            }
        }
        // tropic: a wire from a modulator to itself reads what it gave last; the others are worked out before they are
        // read (fixes.py, "a modulator that drives itself")
        frame.envelopes = voice.lastEnvelopes;
        frame.lfos = voice.lastLfos;
        frame.maths = voice.lastMaths;
        frame.multiMod = voice.lastMultiMods;

        const auto wiredSum = [&] (
            const RuntimeModulationDestination destination,
            const std::size_t lane) __attribute__ ((noinline))   // tropic (speed): so that a control without a wire costs one test
        {
            float offset = 0.0F;
            // tropic: key tracking's kinds, as in SourceProcessor (fixes.py, "Equator 1's key tracking on a modulator")
            float keyAlone = 0.0F, keyScale = 1.0F, keyLeast = -1.0e30F, keyMost = 1.0e30F;
            bool keyShaping = false, others = false;
            for (auto position = routeGroups.begin (destination);
                 position < routeGroups.end (destination); ++position)
            {
                if (! routeGroups.meets (position, lane))   // tropic (speed): it goes elsewhere
                    continue;
                const auto& route = (*modulationRoutes)[routeGroups.route (position)];
                if (route.destination != destination || route.target != lane)
                    continue;
                bool bipolar = false;
                const auto value = modulationSourceValue (
                    route, &voice, frame, performance, bipolar);
                const auto part = bipolar
                    ? evaluateBipolarModulationRoute (
                        route.curve, route.weight, value)
                    : evaluateModulationRoute (
                        route.curve, route.weight, value);
                if (oneOutput && route.source == RuntimeModulationSource::Keytracking && route.weight != 0.0F
                    && keytracking[route.sourceTarget].mode != KeytrackingMode::Add)
                {
                    const auto mode = keytracking[route.sourceTarget].mode;
                    keyShaping = true;
                    keyAlone += part;
                    if (mode == KeytrackingMode::Scale)
                        keyScale *= part;
                    else if (mode == KeytrackingMode::LimitMax)
                        keyMost = std::min (keyMost, part);
                    else
                        keyLeast = std::max (keyLeast, part);
                    continue;
                }
                others = others || route.weight != 0.0F;
                offset += part;
            }
            if (keyShaping)
                return others ? std::min (std::max (offset, keyLeast), std::max (keyMost, keyLeast)) * keyScale : keyAlone;
            return offset;
        };
        const auto routeSum = [&] (const RuntimeModulationDestination destination, const std::size_t lane)
        {
            return routeGroups.reaches (destination, lane) ? wiredSum (destination, lane) : 0.0F;   // tropic (speed): most have no wire
        };
        // tropic: what Lift alone adds (fixes.py, "Equator 1's lift")
        const auto liftSum = [&] (const RuntimeModulationDestination destination, const std::size_t lane)
        {
            if (! routeGroups.reaches (destination, lane))
                return 0.0F;
            float offset = 0.0F;
            for (auto position = routeGroups.begin (destination); position < routeGroups.end (destination); ++position)
            {
                const auto& route = (*modulationRoutes)[routeGroups.route (position)];
                bool bipolar = false;
                if (route.destination == destination && route.target == lane
                    && route.source == RuntimeModulationSource::Lift)
                    offset += evaluateModulationRoute (route.curve, route.weight,
                        modulationSourceValue (route, &voice, frame, performance, bipolar));
            }
            return offset;
        };

        for (std::size_t module = 0; module < modulationOrderCount; ++module)
        {
            const auto& stage = modulationOrder[module];
            const auto lane = stage.target;
            if (stage.kind == RuntimeModulationModuleKind::Envelope)
            {
                if (lane >= envelopeCompiled.size() || ! envelopeCompiled[lane])
                    continue;
                auto& still = stillEnvelopes[lane];   // tropic (speed): worked out afresh only if a wire moves it or the tempo has
                auto& settings = still.moves ? held.envelopes[lane] : still.settings;
                const bool fresh = still.moves && (whole || everySample.envelopes[lane]);
                const auto loops = modulationEnvelopes[lane].repeat == EnvelopeRepeat::AdAdr;   // tropic: "Equator 1's envelope loop"
                if (fresh || still.tempo != performance.tempoBpm)
                {
                settings = modulationEnvelopes[lane];
                settings.keepsTime = oneOutput;   // tropic: fixes.py, "Equator 1's moved envelopes"
                if (oneOutput && settings.sync)
                {
                    settings.normalizedAttack = envelopeStep (settings.normalizedAttack);
                    settings.normalizedDecay = envelopeStep (settings.normalizedDecay);
                }
                settings.normalizedAttack = std::clamp (
                    settings.normalizedAttack + routeSum (
                        RuntimeModulationDestination::EnvelopeAttack, lane), 0.0F, 1.0F);
                settings.normalizedRelease = std::clamp (
                    settings.normalizedRelease + routeSum (
                        RuntimeModulationDestination::EnvelopeRelease, lane), 0.0F, 1.0F);
                settings.levelKnob = settings.level;
                settings.sustainKnob = settings.repeat == EnvelopeRepeat::AdAdr ? 0.0F : settings.sustainLevel;
                settings.sustainWire = settings.repeat == EnvelopeRepeat::AdAdr ? 0.0F : routeSum (RuntimeModulationDestination::EnvelopeSustain, lane);
                settings.sustainLevel = std::clamp (settings.sustainLevel + settings.sustainWire, 0.0F, 1.0F);
                if (settings.repeat == EnvelopeRepeat::AdAdr)
                    settings.sustainLevel = 0.0F;   // tropic: a loop falls all the way (fixes.py, "an envelope's loop falls to nothing")
                settings.levelWire = routeSum (RuntimeModulationDestination::EnvelopeLevel, lane);
                const auto wholeLevel = settings.level + settings.levelWire;
                settings.level = std::clamp (wholeLevel, 0.0F, 1.0F);
                settings.normalizedDecay = std::clamp (
                    settings.normalizedDecay + routeSum (
                        RuntimeModulationDestination::EnvelopeDecay, lane),
                    0.0F, 1.0F);
                settings.pluckLevel = std::clamp (
                    settings.pluckLevel + routeSum (
                        RuntimeModulationDestination::EnvelopePluckLevel, lane), 0.0F, 1.0F);
                settings.normalizedPluckWidth = std::clamp (
                    settings.normalizedPluckWidth + routeSum (
                        RuntimeModulationDestination::EnvelopePluckWidth, lane), 0.0F, 1.0F);
                settings.attackSeconds = 0.0001F
                    + (settings.longestSeconds - 0.0001F) * settings.normalizedAttack * settings.normalizedAttack;
                // tropic: Equator 1's are at the top at once, and there for a step (fixes.py, "Equator 1's note starts")
                if (oneOutput && ! loops && ! settings.sync && settings.attackSeconds < 0.00225F)
                {
                    settings.attackSeconds = 0.0F;
                    settings.holdSeconds = 100.0F / 44100.0F;
                }
                settings.releaseSeconds = 0.005F
                    + (settings.longestSeconds - 0.005F) * settings.normalizedRelease * settings.normalizedRelease;
                settings.pluckWidthSeconds = 0.0001F
                    + 1.9999F * settings.normalizedPluckWidth * settings.normalizedPluckWidth;
                if (settings.sync)
                {
                    settings.attackSeconds = static_cast<float> (
                        syncedEnvelopeSeconds (
                            settings.normalizedAttack, performance.tempoBpm));
                    settings.decaySeconds = static_cast<float> (
                        syncedEnvelopeSeconds (
                            settings.normalizedDecay, performance.tempoBpm));
                }
                else
                    settings.decaySeconds = 0.0001F
                        + (settings.longestSeconds - 0.0001F)
                            * settings.normalizedDecay * settings.normalizedDecay;
                still.wholeLevel = wholeLevel;
                still.sustainLevel = settings.sustainLevel;
                still.tempo = performance.tempoBpm;
                }
                if (oneOutput)   // tropic: a key-up holds the level where it is (fixes.py, "Equator 1's key-up")
                {
                    // tropic: and Lift, which comes with it, moves that level but no longer the sustain ("Equator 1's lift")
                    const auto lift = liftSum (RuntimeModulationDestination::EnvelopeLevel, lane);
                    if (! voice.release)
                    {
                        voice.heldLevels[lane] = still.wholeLevel - lift;
                        voice.heldSustains[lane] = still.sustainLevel;
                    }
                    // tropic: the first note a voice ever plays brings the Level knob in over four steps (fixes.py, "Equator 1's note starts")
                    const auto step = voice.firstNote < 0 ? 4 : static_cast<int> (std::min (3.0, voice.firstNote * 441.0 / rate + 1.0e-6)) + 1;
                    settings.level = std::clamp (voice.heldLevels[lane] + lift
                        - modulationEnvelopes[lane].level * 0.25F * static_cast<float> (4 - step), 0.0F, 1.0F);
                    settings.sustainLevel = voice.heldSustains[lane];
                }
                frame.envelopes[lane] = settings.level
                    * (loops && ! voice.release ? voice.envelopes[lane].loop (settings, rate)
                        : oneOutput ? voice.envelopes[lane].next (settings, rate, voice.release)
                        : voice.envelopes[lane].stepped (settings, rate, voice.release));
                frame.envelopesAhead[lane] = oneOutput ? frame.envelopes[lane] : settings.level * voice.envelopes[lane].stepEnd();
                continue;
            }
            if (stage.kind == RuntimeModulationModuleKind::Lfo)
            {
                if (lane >= lfoCompiled.size() || ! lfoCompiled[lane] || ! (whole || everySample.lfos[lane]))
                    continue;
                const auto& config = lfos[lane];
                const auto& playhead = config.trigger
                    ? voice.lfos[lane] : freeLfos[lane];
                const auto& drawn = voice.lfos[lane];   // tropic: a free one's values are each voice's own (fixes.py, "random LFOs draw from Studio's list")
                // tropic: Equator 2's is worked out where a step of 100 samples begins and is there where it ends, with a line
                // between; a note's first two steps give the same and the first comes from nothing. A free one is read a step
                // further on, and a Random one that a key starts a fifth of a step behind (fixes.py, "an LFO goes in steps")
                const auto length = grainStepSeconds * rate;
                const auto at = (voice.noteTicks + multiModReach) / length;
                const auto step = std::floor (at + 1.0e-6);
                auto& line = voice.lfoLines[lane];
                const bool steps = ! oneOutput, turns = steps && step != line.step;
                const auto early = turns && step > 1.0 ? step * length - voice.noteTicks : 0.0;
                const bool random = config.shape == RuntimeLfo::Shape::Random || config.shape == RuntimeLfo::Shape::SampleHold;
                const auto on = steps && turns ? (config.trigger ? 0.0 : length) : 0.0;
                const auto place = playhead.phase + (random ? 0.0 : early + on) * playhead.turn;
                const auto half = 0.5 * std::floor (2.0 * playhead.stepped);
                const auto along = random && steps ? std::clamp (playhead.phase + (config.trigger ? -multiModReach : on) * playhead.turn,
                                                                 half, half + 0.4999999) : playhead.phase;
                const auto raw = steps && (! turns || step == 1.0) ? line.shape
                        : config.shape == RuntimeLfo::Shape::Random
                        ? lfoRandomLine (drawn.sample, drawn.target, along)   // tropic: as below
                        : config.shape == RuntimeLfo::Shape::SampleHold
                        ? drawn.sample : lfoWave (config.shape, place - std::floor (place), oneOutput);
                const auto fadeBase = (config.fadeSeconds - 0.0001F) / 4.9999F;
                const auto fadeControl = std::clamp (
                    fadeBase + routeSum (RuntimeModulationDestination::LfoFade, lane),
                    0.0F, 1.0F);
                // tropic: with no Fade it is there from a note's very first sample, which a first grain reads
                const auto fade = fadeControl <= 0.0F ? 1.0F : std::clamp (   // (fixes.py, "an LFO without Fade is there at once")
                    static_cast<float> ((playhead.age + early / rate) / (0.0001F + 4.9999F * fadeControl)),
                    0.0F, 1.0F);
                const auto value = config.bipolar ? 2.0F * raw - 1.0F : raw;
                const auto level = std::clamp (
                    config.level + routeSum (
                        RuntimeModulationDestination::LfoLevel, lane),
                    0.0F, 1.0F);
                frame.lfoFrequencies[lane] = std::clamp (
                    config.frequency + routeSum (
                        RuntimeModulationDestination::LfoFrequency, lane),
                    0.0F, 1.0F);
                if (steps)
                {
                    if (turns)
                    {
                        line.from = step > line.step && line.step >= 0.0 ? line.to : 0.0F;
                        line.shape = raw;
                        line.fade = step == 1.0 ? line.fade : fade;
                        line.to = level * line.fade * value;
                        line.step = step;
                    }
                    frame.lfosAhead[lane] = frame.lfosNow[lane] = line.to;
                    if (hearsGrains)   // a grain source hears the LFO itself
                    {
                        const auto here = config.shape == RuntimeLfo::Shape::Random
                                ? lfoRandomLine (drawn.sample, drawn.target, std::max (static_cast<double> (playhead.stepped), playhead.phase - (config.trigger ? multiModReach * playhead.turn : 0.0)))
                                : config.shape == RuntimeLfo::Shape::SampleHold
                                ? drawn.sample : lfoWave (config.shape, playhead.phase, false);
                        const auto in = fadeControl <= 0.0F ? 1.0F : std::clamp (
                            static_cast<float> (playhead.age / (0.0001F + 4.9999F * fadeControl)), 0.0F, 1.0F);
                        frame.lfosNow[lane] = level * in * (config.bipolar ? 2.0F * here - 1.0F : here);
                    }
                    frame.lfos[lane] = line.from + (line.to - line.from) * static_cast<float> (std::clamp (at - step, 0.0, 1.0));
                    continue;
                }
                frame.lfos[lane] = level * fade * value;
                continue;
            }
            if (stage.kind == RuntimeModulationModuleKind::Math)
            {
                if (lane >= mathCompiled.size() || ! mathCompiled[lane] || ! (whole || everySample.maths[lane]))
                    continue;
                const auto& config = maths[lane];
                auto& state = voice.maths[lane];
                const auto first = std::clamp (
                    config.first + routeSum (
                        RuntimeModulationDestination::MathSource1, lane),
                    0.0F, 1.0F);
                const auto second = std::clamp (
                    config.second + routeSum (
                        RuntimeModulationDestination::MathSource2, lane),
                    0.0F, 1.0F);
                const auto scale = std::clamp (
                    config.scale + routeSum (RuntimeModulationDestination::MathScale, lane),
                    0.0F, 1.0F);
                const auto quantise = std::clamp (
                    config.quantise + routeSum (RuntimeModulationDestination::MathQuantise, lane),
                    0.0F, 1.0F);
                const auto lag = std::clamp (
                    config.lag + routeSum (RuntimeModulationDestination::MathLag, lane),
                    0.0F, 1.0F);
                float value = 0.0F;
                switch (config.mode)
                {
                case RuntimeMath::Mode::Add:
                    value = (first + second) * 2.0F * scale;     // tropic: Scale Factor reaches twice the input
                    break;
                case RuntimeMath::Mode::Multiply:
                    value = first * second * 2.0F * scale;      // tropic: as in Add, twice the Scale Factor
                    break;
                case RuntimeMath::Mode::Quantise:
                {
                    const auto steps = std::max (
                        2.0F, std::round (
                            253.0F * quantise + 2.0F));
                    value = std::round (first * (steps - 1.0F))
                        / (steps - 1.0F);
                    break;
                }
                case RuntimeMath::Mode::MaxThreshold:
                    value = first >= second ? 1.0F : 0.0F;
                    break;
                case RuntimeMath::Mode::MinThreshold:
                    value = first <= second ? 1.0F : 0.0F;
                    break;
                case RuntimeMath::Mode::Lag:
                {
                    // tropic: Studio Player's lag runs to twice the Scale Factor times the input with a time
                    // constant of twice the Lag Amount in seconds; only what comes out is clamped to 0..1
                    const auto amount = std::clamp (
                        1.0F - std::exp ((everySample.maths[lane] ? -1.0F : -static_cast<float> (since)) / std::max (
                            1.0F, 2.0F * lag * static_cast<float> (rate))),
                        0.0F, 1.0F);
                    state.previous += amount * (2.0F * scale * first - state.previous);
                    value = state.previous;
                    break;
                }
                case RuntimeMath::Mode::RateOfChange:
                    value = state.valid ? std::abs (first - state.previous)
                                        : 0.0F;
                    break;
                }
                state.previous = value;
                state.valid = true;
                frame.maths[lane] = std::clamp (value, 0.0F, 1.0F);
                frame.mathsAhead[lane] = frame.maths[lane];
                if (stepBegins && cutoffsMove && (config.mode == RuntimeMath::Mode::Add || config.mode == RuntimeMath::Mode::Multiply))
                {
                    // tropic: and with what its own wires end the step with (fixes.py, "a cutoff goes in straight lines of Hz")
                    const auto swapped = [&frame]
                    {
                        std::swap (frame.envelopes, frame.envelopesAhead);
                        std::swap (frame.lfos, frame.lfosAhead);
                        std::swap (frame.maths, frame.mathsAhead);
                        std::swap (frame.multiMod, frame.multiModEnd);
                    };
                    swapped();
                    const auto one = std::clamp (config.first + routeSum (RuntimeModulationDestination::MathSource1, lane), 0.0F, 1.0F);
                    const auto two = std::clamp (config.second + routeSum (RuntimeModulationDestination::MathSource2, lane), 0.0F, 1.0F);
                    const auto by = 2.0F * std::clamp (config.scale + routeSum (RuntimeModulationDestination::MathScale, lane), 0.0F, 1.0F);
                    swapped();
                    frame.mathsAhead[lane] = std::clamp ((config.mode == RuntimeMath::Mode::Add ? one + two : one * two) * by, 0.0F, 1.0F);
                }
                continue;
            }
            if (lane >= multiMods.size() || ! (whole || everySample.multiMods[lane]))
                continue;
            const auto& config = multiMods[lane];
            auto& playhead = config.trigger
                ? voice.multiMod[lane] : freeMultiMod[lane];
            if (playhead.step < 0.0)
            {
                settleMultiMod (lane, playhead, config.frequency);   // tropic: a note's first sample is on its line too
                frame.multiMod[lane] = playhead.to;   // for one wired to itself (fixes.py, "a Multi-mod's level stops at one after the fade")
            }
            // tropic: read where it is on its way from one step to the next (fixes.py, "a Multi-mod goes in steps")
            const auto along = (playhead.ticks + multiModReach) / (grainStepSeconds * rate) - playhead.step;
            // tropic: one that runs on from note to note comes in over three steps with each: from a quarter to a half, there
            // for a step, and up (fixes.py, "a note's Multi-mods fade in")
            const auto into = (voice.noteTicks + multiModReach) / (grainStepSeconds * rate);
            const auto coming = into >= 3.0 ? 1.0F : static_cast<float> (into < 1.0 ? 0.25 + 0.25 * into : into < 2.0 ? 0.5 : 0.5 * into - 0.5);
            const auto fade = config.trigger ? 1.0F : coming;
            const auto y = fade * (playhead.from + (playhead.to - playhead.from)
                * static_cast<float> (std::clamp (along, 0.0, 1.0)));
            // tropic: what a level is wired up to beyond one counts while the note's fade has it lower (fixes.py, "a Multi-mod's
            // level stops at one after the fade")
            const auto wired = std::max (0.0F, config.level + routeSum (RuntimeModulationDestination::MultiModLevel, lane));
            const auto level = std::min (wired, 1.0F / coming);
            const auto grainLevel = into < 2.0 ? 0.5F * std::min (wired, 2.0F) : std::min (wired, 1.0F);
            const auto value = y;   // tropic: two-sided already where it is worked out (fixes.py, "a Multi-mod goes in steps")
            frame.multiModFrequencies[lane] = std::clamp (
                config.frequency + routeSum (
                    RuntimeModulationDestination::MultiModFrequency, lane),
                0.0F, 1.0F);
            frame.multiMod[lane] = level * value;
            const auto came = config.trigger || into >= 2.0 ? 1.0F : 0.5F;   // tropic: (fixes.py, "a cutoff goes in straight lines of Hz")
            frame.multiModEnd[lane] = std::min (wired, 1.0F / came) * came * playhead.to;
            // tropic: a new grain reads a Multi-mod where it will be a step on, and half of that in a note's first two steps
            // (fixes.py, "grains read a Multi-mod a step ahead")
            frame.multiModAhead[lane] = frame.multiMod[lane];
            // tropic: its pitch reads where the step it is in goes (fixes.py, "a grain's pitch reads where a Multi-mod is going")
            frame.multiModNext[lane] = grainLevel * (config.trigger && into < 2.0 ? 2.0F : 1.0F) * playhead.to;
            if (grainsReadMultiMods)
            {
                auto later = playhead;
                stepMultiMod (lane, later, frame.multiModFrequencies[lane], grainStepSeconds * rate);
                const auto ahead = evaluateMultiModCurve (config.curve, static_cast<float> (later.position));
                frame.multiModAhead[lane] = grainLevel * (config.bipolar ? 2.0F * ahead - 1.0F : ahead);
            }
        }
        voice.lastEnvelopes = frame.envelopes;
        voice.lastLfos = frame.lfos;
        voice.lastMaths = frame.maths;
        voice.lastMultiMods = frame.multiMod;
        voice.noteTicks += 1.0;
        if (voice.firstNote >= 0 && ++voice.firstNote > rate)   // tropic: well past its four steps
            voice.firstNote = -1;
    }
}

// tropic: a Multi-mod is worked out once every hundred samples, for a step further on, and goes there in a straight line
// until the next. A step that comes past a jump in the shape stops just before it, and the jump is made in the next
// (fixes.py, "a Multi-mod goes in steps"). A note's first step goes from a quarter of where it starts to a half of where it is
// a step on, and the second stays there (fixes.py, "a note's Multi-mods fade in")
void PresetProcessor::settleMultiMod (
    const std::size_t lane, MultiModPlayhead& playhead, const float requestedFrequency) const noexcept
{
    const auto length = grainStepSeconds * rate;
    const auto step = std::floor ((playhead.ticks + multiModReach) / length + 1.0e-6);
    if (step == playhead.step)
        return;
    playhead.step = step;
    playhead.from = playhead.to;
    const auto& config = multiMods[lane];
    const auto valueAt = [&config] (const double position)
    {
        const auto value = evaluateMultiModCurve (config.curve, static_cast<float> (position));
        return config.bipolar ? 2.0F * value - 1.0F : value;
    };
    auto later = playhead;
    if (step <= 0.0)
    {
        stepMultiMod (lane, later, requestedFrequency, length);
        playhead.from = 0.25F * valueAt (playhead.position);
        playhead.to = 0.5F * valueAt (later.position);
        return;
    }
    stepMultiMod (lane, later, requestedFrequency, multiModReach + length);
    auto place = later.position;
    if (place < playhead.seen)
        place = config.loopEnd;
    for (std::size_t point = 1; point < config.curve.pointCount; ++point)
    {
        const auto jump = static_cast<double> (config.curve.points[point].x);
        if (config.curve.points[point].x == config.curve.points[point - 1].x
            && config.curve.points[point].x > config.curve.points[0].x && jump > playhead.seen && jump <= place)
        {
            place = jump;
            break;
        }
    }
    playhead.seen = later.position;
    if (step > 1.0)
        playhead.to = valueAt (place);
}

// tropic: moves a Multi-mod on by any number of samples (fixes.py, "grains read a Multi-mod a step ahead")
void PresetProcessor::stepMultiMod (
    const std::size_t lane, MultiModPlayhead& playhead, const float requestedFrequency, const double samples) const noexcept
{
    playhead.ticks += samples;
    if (playhead.complete)
        return;
    const auto& config = multiMods[lane];
    const auto frequency = std::clamp (requestedFrequency, 0.0F, 1.0F);
    playhead.begun = true;
    // tropic: every further point drawn on the left edge holds a note's shape there for a step (fixes.py, "a Multi-mod goes in steps")
    auto held = 0.0;
    for (std::size_t point = 1; point < config.curve.pointCount && config.curve.points[point].x == config.curve.points[0].x; ++point)
        held += grainStepSeconds * rate;
    if (playhead.ticks <= held)
        return;
    double advance = 40.0 * static_cast<double> (frequency) / rate;
    if (config.sync)
    {
        const auto syncBeats = studioSyncBeats (frequency, 28);   // tropic: as above
        advance = syncBeats > 0.0 ? lastTempoBpm / (60.0 * syncBeats * rate) : 0.0;
    }
    advance *= std::min (samples, playhead.ticks - held);
    if (advance == 0.0)
        return;
    if (config.mode == MultiModMode::Sustain
        && ! playhead.release)
    {
        playhead.position = std::min (
            playhead.position + advance,
            static_cast<double> (config.sustain));
        return;
    }
    playhead.position += advance;
    if (config.mode == MultiModMode::OneShot
        || (config.mode == MultiModMode::Sustain && playhead.release)
        || (config.mode == MultiModMode::Loop && playhead.release && config.release))
    {
        if (playhead.position >= 1.0)
        {
            playhead.position = 1.0;
            playhead.complete = true;
        }
        return;
    }
    if (config.mode == MultiModMode::Loop)
    {
        if (playhead.position >= config.loopEnd)
        {
            const auto length = static_cast<double> (config.loopEnd - config.loopStart);
            playhead.position = config.loopStart + std::fmod (
                playhead.position - config.loopEnd, length);
        }
    }
}

void PresetProcessor::advanceModulation (
    const PerformanceSnapshot& performance,
    const std::array<VoiceModulationFrame, mpeVoiceCount>& frames,
    const std::array<float, maxRuntimeRoutes>& globalMacroOffsets) noexcept
{
    if (detail::isFinite (performance.tempoBpm) && performance.tempoBpm > 0.0)
        lastTempoBpm = performance.tempoBpm;
    // tropic: a list moves on once a step of 100 samples of 44.1 kHz (fixes.py, "random LFOs draw from Studio's list")
    const auto newStep = [length = grainStepSeconds * rate] (const double ticks)
    {
        return std::floor (ticks / length) != std::floor ((ticks - 1.0) / length);
    };
    const auto advanceLfo = [this, newStep] (
        const std::size_t lane, LfoPlayhead& playhead,
        const float requestedFrequency, const std::uint32_t draws, const double ticks)
    {
        const auto& config = lfos[lane];
        const auto frequency = std::clamp (requestedFrequency, 0.0F, 1.0F);
        const auto half = std::floor (2.0 * playhead.phase);   // tropic: which half of its cycle the LFO was in
        playhead.age += 1.0 / rate;
        const auto syncBeats = config.sync ? studioSyncBeats (frequency, config.syncSteps, config.syncSteps == 28) : 0.0;   // tropic: as above
        const auto turn = config.sync
            ? (syncBeats > 0.0 ? lastTempoBpm / (60.0 * syncBeats * rate) : 0.0)
            : 40.0 * static_cast<double> (frequency) / rate;
        playhead.turn = turn;
        playhead.phase += turn;
        bool wrapped = playhead.phase >= 1.0;
        bool halfway = std::floor (2.0 * playhead.phase) != half;
        playhead.phase -= std::floor (playhead.phase);
        // tropic: a random shape turns at a step, as Studio's does, whose single-precision sum of the steps says which when a
        // turn falls on the edge of one (fixes.py, "random LFOs draw from Studio's list")
        if (config.shape == RuntimeLfo::Shape::Random || config.shape == RuntimeLfo::Shape::SampleHold)
        {
            const auto length = grainStepSeconds * rate;
            wrapped = halfway = false;
            if (newStep (ticks))
            {
                const auto before = std::floor (2.0F * playhead.stepped);
                playhead.stepped += static_cast<float> (turn * length);
                wrapped = playhead.stepped >= 1.0F;
                halfway = std::floor (2.0F * playhead.stepped) != before;
                playhead.stepped -= std::floor (playhead.stepped);
            }
            const auto from = static_cast<double> (playhead.stepped);
            playhead.phase = std::min (from + (ticks / length - std::floor (ticks / length)) * turn * length,
                                       0.5 * std::floor (2.0 * from) + 0.4999999);
        }
        // tropic: Studio's Random shape goes in a straight line to a new value every half cycle; its Sample and Hold
        // takes a new value every cycle (fixes.py, "random LFO shapes")
        if (config.shape == RuntimeLfo::Shape::Random || oneOutput ? halfway : wrapped)   // tropic: Equator 1's Sample and Hold every half cycle too (fixes.py, "Equator 1's random LFOs")
        {
            // tropic: the value belongs to the moment, not to the LFO: all of a voice's draw the same one, and so do voices
            // with the same past (fixes.py, "random LFOs move together")
            const auto draw = [&config] (LfoPlayhead& own, const float drawn)
            {
                own.sample = config.shape == RuntimeLfo::Shape::Random ? own.target : drawn;
                own.target = drawn;
            };
            draw (playhead, detail::lfoRandomValue (draws));
            if (&playhead == &freeLfos[lane])   // tropic: a free one turns for all voices at once, and each draws from its own list
                for (std::size_t voice = 0; voice < noteModulation.size(); ++voice)
                    if (noteModulation[voice].active)
                        draw (noteModulation[voice].lfos[lane], detail::lfoRandomValue (lfoDraws[voice]));
        }
    };
    // tropic: a list moves on as much ahead of a step as the step is read (fixes.py, "an LFO goes in steps")
    const auto reach = oneOutput ? 0.0 : multiModReach;
    if (newStep (++freeLfoTicks))
        freeLfoDraws = detail::nextLfoRandom (freeLfoDraws);
    for (std::size_t voice = 0; voice < lfoDraws.size(); ++voice)
        if (noteModulation[voice].active && newStep (noteModulation[voice].noteTicks + reach))
            lfoDraws[voice] = detail::nextLfoRandom (lfoDraws[voice]);
    for (std::size_t lane = 0; lane < lfos.size(); ++lane)
    {
        if (! lfoCompiled[lane])
            continue;
        if (! lfos[lane].trigger && ! routeGroups.reaches (RuntimeModulationDestination::LfoFrequency, lane))
        {
            advanceLfo (lane, freeLfos[lane], lfos[lane].frequency, freeLfoDraws, freeLfoTicks);   // tropic (speed): no wire to look for
            continue;
        }
        if (! lfos[lane].trigger)
        {
            auto frequency = lfos[lane].frequency;
            VoiceModulationFrame values;
            // tropic: its own value, for a wire to itself (fixes.py, "a modulator that drives itself")
            const auto& own = freeLfos[lane];
            const auto raw = lfos[lane].shape == RuntimeLfo::Shape::Random ? lfoRandomLine (own.sample, own.target, own.phase)
                : lfos[lane].shape == RuntimeLfo::Shape::SampleHold ? own.sample : lfoWave (lfos[lane].shape, own.phase, oneOutput);
            values.lfos[lane] = lfos[lane].level * (lfos[lane].bipolar ? 2.0F * raw - 1.0F : raw);
            constexpr auto destination = RuntimeModulationDestination::LfoFrequency;
            for (auto position = routeGroups.begin (destination);
                 position < routeGroups.end (destination); ++position)
            {
                const auto index = routeGroups.route (position);
                const auto& route = (*modulationRoutes)[index];
                if (route.destination
                        != destination
                    || route.target != lane)
                    continue;
                if (route.macro.active && route.macro.scope == MacroRouteScope::Global)
                {
                    frequency += globalMacroOffsets[index];
                    continue;
                }
                bool bipolar = false;
                const auto source = modulationSourceValue (
                    route, nullptr, values, performance, bipolar);
                frequency += bipolar
                    ? evaluateBipolarModulationRoute (
                        route.curve, route.weight, source)
                    : evaluateModulationRoute (
                        route.curve, route.weight, source);
            }
            advanceLfo (lane, freeLfos[lane], frequency, freeLfoDraws, freeLfoTicks);
            continue;
        }
        for (std::size_t voice = 0; voice < noteModulation.size(); ++voice)
            if (noteModulation[voice].active)
                advanceLfo (lane, noteModulation[voice].lfos[lane],
                            frames[voice].lfoFrequencies[lane], lfoDraws[voice], noteModulation[voice].noteTicks + reach);
    }
    const auto advanceLane = [this] (const std::size_t lane, MultiModPlayhead& playhead, const float requestedFrequency)
    {
        stepMultiMod (lane, playhead, requestedFrequency, 1.0);
        settleMultiMod (lane, playhead, requestedFrequency);
    };
    // tropic: what the free-running ones give now, for wires to themselves and to each other, as for the LFOs above
    // (fixes.py, "a modulator that drives itself")
    std::array<float, 2> freeMultiModValues {};
    for (std::size_t lane = 0; lane < multiMods.size(); ++lane)
        if (! multiMods[lane].trigger && routeGroups.begin (RuntimeModulationDestination::MultiModFrequency)
                != routeGroups.end (RuntimeModulationDestination::MultiModFrequency))
        {
            const auto own = evaluateMultiModCurve (
                multiMods[lane].curve, static_cast<float> (freeMultiMod[lane].position));
            freeMultiModValues[lane] = multiMods[lane].level * (multiMods[lane].bipolar ? 2.0F * own - 1.0F : own);
        }
    for (std::size_t lane = 0; lane < multiMods.size(); ++lane)
    {
        if (! multiMods[lane].trigger && ! routeGroups.reaches (RuntimeModulationDestination::MultiModFrequency, lane))
            advanceLane (lane, freeMultiMod[lane], multiMods[lane].frequency);
        else if (! multiMods[lane].trigger)
        {
            auto frequency = multiMods[lane].frequency;
            VoiceModulationFrame values;
            values.multiMod = freeMultiModValues;
            constexpr auto destination = RuntimeModulationDestination::MultiModFrequency;
            for (auto position = routeGroups.begin (destination);
                 position < routeGroups.end (destination); ++position)
            {
                const auto index = routeGroups.route (position);
                const auto& route = (*modulationRoutes)[index];
                if (route.destination
                        != destination
                    || route.target != lane)
                    continue;
                if (route.macro.active && route.macro.scope == MacroRouteScope::Global)
                {
                    frequency += globalMacroOffsets[index];
                    continue;
                }
                bool bipolar = false;
                const auto source = modulationSourceValue (
                    route, nullptr, values, performance, bipolar);
                frequency += bipolar
                    ? evaluateBipolarModulationRoute (
                        route.curve, route.weight, source)
                    : evaluateModulationRoute (
                        route.curve, route.weight, source);
            }
            advanceLane (lane, freeMultiMod[lane], frequency);
        }
        for (std::size_t voice = 0; voice < noteModulation.size(); ++voice)
            if (noteModulation[voice].active && multiMods[lane].trigger)
                advanceLane (
                    lane, noteModulation[voice].multiMod[lane],
                    frames[voice].multiModFrequencies[lane]);
    }
}

void PresetProcessor::adoptVoicesFrom (PresetProcessor& previous) noexcept
{
    if (&previous == this || previous.rate != rate)
        return;
    midiTransformer.adoptFrom (previous.midiTransformer);
    performanceFrame = previous.performanceFrame;
    channelQuarterTone = previous.channelQuarterTone;
    tuning = previous.tuning;
    std::array<const SourceProcessor*, 6> peers {};
    for (std::size_t i = 0; i < sources.size(); ++i)
        if (previous.sourceActive (i))
            peers[i] = &previous.sources[i];
    for (std::size_t i = 0; i < sources.size(); ++i)
        if (sourceActive (i))
            sources[i].adoptPresetVoices (peers[i], peers);

    filterVoiceSerials = previous.filterVoiceSerials;
    for (std::size_t voice = 0; voice < filters.size(); ++voice)
    {
        int note = -1;
        for (std::size_t i = 0; i < sources.size() && note < 0; ++i)
        {
            MpeVoiceSnapshot snapshot;
            if (sourceActive (i) && sources[i].voiceSnapshot (voice, snapshot) && snapshot.active)
                note = snapshot.note;
        }
        for (std::size_t filter = 0; filter < filters[voice].size(); ++filter)
        {
            auto& lane = filters[voice][filter];
            if (! lane)
                continue;
            if (note < 0)
                lane->reset();
            else if (const auto& before = previous.filters[voice][filter])
                lane->continueFrom (*before, note);
            else
                lane->startNote (note);
        }
    }
    if (presetIdentity == previous.presetIdentity
        && effectsIdentity == previous.effectsIdentity)
    {
        std::swap (effects, previous.effects);
        effects->setRoutingFeedback (routingFeedbackBase);
    }
    else
        effects->adoptStateFrom (*previous.effects, presetIdentity == previous.presetIdentity);
    lastSlide = previous.lastSlide;
    effectHolds = previous.effectHolds;
    feedbackHolds = previous.feedbackHolds;
    streams = previous.streams;
    channelSlide = previous.channelSlide;
    channelGlide = previous.channelGlide;
    channelPress = previous.channelPress;
    noteModulation = previous.noteModulation;
    modulationPlayed = previous.modulationPlayed;   // tropic: as above
    voiceRandom = previous.voiceRandom;   // tropic: (fixes.py, "random per note")
    lfoDraws = previous.lfoDraws;   // tropic: (fixes.py, "random LFOs draw from Studio's list")
    freeLfoDraws = previous.freeLfoDraws;
    freeLfoTicks = previous.freeLfoTicks;
    freeMultiMod = previous.freeMultiMod;
    freeLfos = previous.freeLfos;
    for (std::size_t lane = 0; lane < multiMods.size(); ++lane)
    {
        if (multiMods[lane].mode == previous.multiMods[lane].mode
            && multiMods[lane].trigger == previous.multiMods[lane].trigger)
            continue;
        freeMultiMod[lane] = {};
        for (auto& voice : noteModulation)
            voice.multiMod[lane] = {};
    }
    nextModulationSerial = previous.nextModulationSerial;
    lastTempoBpm = previous.lastTempoBpm;
}

namespace
{
// tropic: each delay with the furthest its routes can turn its time (fixes.py, "a delay has room for its routes")
RuntimeEffectChain withDelayReach (const RuntimePreset& preset, double sampleRate)
{
    auto chain = preset.effects;
    for (std::size_t i = 0; i < preset.modulationRouteCount; ++i)
    {
        const auto& route = preset.modulationRoutes[i];
        const auto grain = route.destination == RuntimeModulationDestination::GrainDelayTime;
        const auto right = route.destination == RuntimeModulationDestination::SimpleDelayTimeRight;
        if (route.target >= chain.slots.size()
            || ! (grain || right || route.destination == RuntimeModulationDestination::SimpleDelayTimeLeft))
            continue;
        auto& slot = chain.slots[route.target];
        if (slot.delayReach == 0.0)
            slot.delayReach = grain ? slot.grainDelay.time : std::max (slot.delay.length[0], slot.delay.length[1]);
        slot.delayReach = std::min (1.0, slot.delayReach + std::abs (static_cast<double> (route.weight)));
    }
    return planSimpleDelayStorage (chain, sampleRate).valid ? chain : preset.effects;
}
}

static bool sameCurve (const ModulationCurve& a, const ModulationCurve& b) noexcept
{
    return a.pointCount == b.pointCount && a.expression == b.expression && a.straight == b.straight
        && std::equal (a.points.begin(), a.points.end(), b.points.begin(),
                       [] (const ModulationCurveInput& p, const ModulationCurveInput& q)
                       { return p.x == q.x && p.y == q.y && p.coefficient == q.coefficient; });
}

PresetProcessor::PresetProcessor (const RuntimePreset& preset, double sampleRate)
    : presetIdentity (preset.presetIdentity),
      effectsIdentity (preset.effectsIdentity),
      effects (std::make_unique<EffectRack> (withDelayReach (preset, sampleRate), sampleRate)),   // tropic: as above
      filterSends (preset.filterSends),
      filterSendValues (preset.filterSendValues),
      filterInputGains (preset.filterInputGains),
      oneOutput (preset.oneOutput),
      ringModSends (preset.ringModSends),
      ringModSendValues (preset.ringModSendValues),
      filterRouting (preset.filterRouting),
      keyShift (preset.keyShift),
      routingFeedbackBase (preset.effects.feedback),
      routingFeedbackEnabled (! preset.effects.bypass
          && (preset.effects.routing == EffectRouting::MixedFeedback
              || preset.effects.routing == EffectRouting::ParallelFeedback)),
      presetGain (preset.presetGain),
      mpeCurves (preset.mpeCurves),
      mpeSlideRelative (preset.mpeSlideRelative),
      effectModulation (std::make_unique<EffectModulation[]> (effectSlotCount)),
      modulationRouteCount (preset.modulationRouteCount),
      modulationOrder (preset.modulationOrder),
      modulationOrderCount (preset.modulationOrderCount),
      globalRouteCache (std::make_unique<RuntimeRouteCache>()),
      mpeCache (std::make_unique<std::array<MpeCache, mpeVoiceCount>>()),
      heldFrames (std::make_unique<std::array<VoiceModulationFrame, mpeVoiceCount>>())
{
    if (! std::isfinite (sampleRate) || sampleRate < 1.0 || sampleRate > 384000.0)
        sampleRate = 48000.0;
    rate = sampleRate;
    midiTransformer.beginBlock (rate, 120.0, {}, 0);
    if (preset.noteSources)
    {
        keytracking = preset.noteSources->keytracking;
        multiMods = preset.noteSources->multiMods;
        modulationEnvelopes = preset.noteSources->envelopes;
        lfos = preset.noteSources->lfos;
        maths = preset.noteSources->maths;
        envelopeCompiled = preset.noteSources->envelopeCompiled;
        lfoCompiled = preset.noteSources->lfoCompiled;
        mathCompiled = preset.noteSources->mathCompiled;
        randomiseBipolar = preset.noteSources->randomiseBipolar;
        flipFlopBipolar = preset.noteSources->flipFlopBipolar;
    }
    mpeCurves = preset.mpeCurves;
    const std::array<const std::array<ModulationCurve, 4>*, 5> touchCurves {
        &mpeCurves.strike, &mpeCurves.glide, &mpeCurves.slide, &mpeCurves.press, &mpeCurves.lift};
    for (std::size_t input = 0; input < mpeTwins.size(); ++input)
        for (std::size_t lane = 0; lane < mpeTwins[input].size(); ++lane)
            for (mpeTwins[input][lane] = 0; mpeTwins[input][lane] < lane
                 && ! sameCurve ((*touchCurves[input])[mpeTwins[input][lane]], (*touchCurves[input])[lane]);)
                ++mpeTwins[input][lane];
    mpeSlideRelative = preset.mpeSlideRelative;
    voiceMode = preset.voiceMode;   // tropic: (fixes.py, "mono and the voice cap")
    voiceCount = preset.voiceCount;
    portamento = preset.portamento;
    for (std::size_t lane = 0; lane < multiMods.size(); ++lane)
        multiModBipolar[lane] = multiMods[lane].bipolar;
    modulationRoutes =
        std::make_unique<std::array<RuntimeModulationRoute, maxRuntimeRoutes>> (
            preset.modulationRoutes);
    routeGroups.build (modulationRoutes->data(), modulationRouteCount);
    for (std::size_t lane = 0; lane < stillEnvelopes.size(); ++lane)
    {
        stillEnvelopes[lane] = {};
        for (const auto destination : {RuntimeModulationDestination::EnvelopeAttack, RuntimeModulationDestination::EnvelopeRelease,
                 RuntimeModulationDestination::EnvelopeSustain, RuntimeModulationDestination::EnvelopeLevel,
                 RuntimeModulationDestination::EnvelopeDecay, RuntimeModulationDestination::EnvelopePluckLevel,
                 RuntimeModulationDestination::EnvelopePluckWidth})
            stillEnvelopes[lane].moves |= routeGroups.reaches (destination, lane);
    }
    findEverySample();
    grainsReadMultiMods = std::any_of (modulationRoutes->begin(), modulationRoutes->begin() + static_cast<std::ptrdiff_t> (modulationRouteCount),
        [] (const RuntimeModulationRoute& route)
        {
            return route.source == RuntimeModulationSource::MultiMod
                && (route.destination == RuntimeModulationDestination::GranularSize
                    || route.destination == RuntimeModulationDestination::GranularPosition
                    || route.destination == RuntimeModulationDestination::GranularPitchRandom
                    || route.destination == RuntimeModulationDestination::GranularStartRandom
                    || route.destination == RuntimeModulationDestination::GranularSamplerIndex
                    || route.destination == RuntimeModulationDestination::GranularRate
                    || route.destination == RuntimeModulationDestination::GranularDirection);
        });   // tropic: (fixes.py, "grains read a Multi-mod a step ahead")
    for (auto& lanes : filters)
        for (std::size_t filter = 0; filter < lanes.size(); ++filter)
            if (preset.filters[filter].enabled)
                lanes[filter] = std::make_unique<FilterProcessor> (preset.filters[filter], sampleRate);
    std::transform (preset.outputGains.begin(), preset.outputGains.end(),
                    outputModulation.bases.begin(), mixerGain);
    outputModulation.normalizedBases = preset.outputValues;
    outputModulation.envelope2 = preset.envelope2;
    for (std::size_t i = 0; i < effectSlotCount; ++i)
    {
        const auto& slot = preset.effects.slots[i];
        if (! slot.enabled)
            continue;
        auto& control = effectModulation[i];
        control.type = slot.type;
        control.baseSpeed = slot.chorus.speed;
        control.baseDepth = slot.chorus.depth;
        control.baseStereoWidth = slot.chorus.stereoWidth;
        control.baseMix = slot.type == EffectType::Chorus
            ? slot.chorus.dryWet : slot.bigReverb.dryWet;
        control.baseDecay = slot.bigReverb.decay;
        control.baseDensity = slot.bigReverb.density;
        control.baseDampingGain = slot.bigReverb.dampingGain;
        control.baseCompressor = {{
            slot.compressor.attack, slot.compressor.release,
            slot.compressor.threshold, slot.compressor.ratio,
            slot.compressor.inGain, slot.compressor.outGain,
            slot.compressor.dryWet}};
        control.baseGrainDelay = {{
            static_cast<float> (slot.grainDelay.time),
            static_cast<float> (slot.grainDelay.rate),
            static_cast<float> (slot.grainDelay.density),
            static_cast<float> (slot.grainDelay.tilt),
            static_cast<float> (slot.grainDelay.spread),
            static_cast<float> (slot.grainDelay.detune),
            static_cast<float> (slot.grainDelay.pitch),
            static_cast<float> (slot.grainDelay.width),
            static_cast<float> (slot.grainDelay.dry),
            static_cast<float> (slot.grainDelay.wet),
            static_cast<float> (slot.grainDelay.feedback)}};
        control.baseUtilityGain = slot.utilityGainNormalized;
        control.baseBitcrusher = {{
            slot.bitcrusher.drive, slot.bitcrusher.crush,
            slot.bitcrusher.reduce, slot.bitcrusher.tone,
            slot.bitcrusher.dryWet, slot.bitcrusher.level}};
        control.baseSimpleDistortion = {{
            static_cast<float> (slot.simpleDistortion.drive),
            static_cast<float> (slot.simpleDistortion.bass),
            static_cast<float> (slot.simpleDistortion.tone),
            static_cast<float> (slot.simpleDistortion.fuzz),
            static_cast<float> (slot.simpleDistortion.bite),
            static_cast<float> (slot.simpleDistortion.dryWet),
            static_cast<float> (slot.simpleDistortion.level)}};
        control.baseModelDelay = {{
            static_cast<float> (slot.modelDelay.lowPass),
            static_cast<float> (slot.modelDelay.highPass),
            static_cast<float> (slot.modelDelay.inputGain),
            static_cast<float> (slot.modelDelay.slew),
            static_cast<float> (slot.modelDelay.feedback),
            static_cast<float> (slot.modelDelay.crossover),
            static_cast<float> (slot.modelDelay.tone),
            static_cast<float> (slot.modelDelay.width),
            static_cast<float> (slot.modelDelay.wet),
            static_cast<float> (slot.modelDelay.drive)}};
        control.baseSimpleDelay = {{
            static_cast<float> (slot.delay.length[0]),
            static_cast<float> (slot.simpleDelay.feedback[0]),
            static_cast<float> (slot.simpleDelay.wet[0]),
            static_cast<float> (slot.delay.length[1]),
            static_cast<float> (slot.simpleDelay.feedback[1]),
            static_cast<float> (slot.simpleDelay.wet[1])}};
        control.baseEqualizerGain2 = slot.equalizer.bands[1].gain;
        control.basePhaserMix = slot.phaser.dryWet;
        control.baseFlangerMix = slot.flanger.dryWet;
    }
    for (std::size_t route = 0; route < preset.modulationRouteCount; ++route)
    {
        const auto& modulation = preset.modulationRoutes[route];
        if (effectDestination (modulation.destination)
            && modulation.target < effectSlotCount)
        {
            auto& effect = effectModulation[modulation.target];
            effect.routed = true;
            if (modulation.destination >= RuntimeModulationDestination::RoomReverbDelay
                && modulation.destination <= RuntimeModulationDestination::UtilityWidth)
            {
                const auto index = effectSlotIndex (modulation.destination);
                const auto found = std::find (effect.controls.begin(),
                    effect.controls.begin() + effect.controlCount, static_cast<std::uint8_t> (index));
                if (found == effect.controls.begin() + effect.controlCount)
                {
                    effect.controls[effect.controlCount++] = static_cast<std::uint8_t> (index);
                    effect.bases[index] = effectSlotBase (preset.effects.slots[modulation.target], index);
                }
            }
        }
        if (modulation.destination == RuntimeModulationDestination::RingModSend)
            ringModRouted = true;
        if (modulation.destination == RuntimeModulationDestination::EffectRoutingFeedback)
            routingFeedbackRouted = true;
        if (modulation.source == RuntimeModulationSource::Envelope2)
            outputModulation.usesEnvelope2 = true;
        if (modulation.destination == RuntimeModulationDestination::Filter1Cutoff)
            filterCutoffRouted[0] = true;
        else if (modulation.destination == RuntimeModulationDestination::Filter2Cutoff)
            filterCutoffRouted[1] = true;
        else if (modulation.destination == RuntimeModulationDestination::Filter1Resonance)
            filterResonanceRouted[0] = true;
        else if (modulation.destination == RuntimeModulationDestination::Filter2Resonance)
            filterResonanceRouted[1] = true;
        else if (modulation.destination == RuntimeModulationDestination::Filter1Drive)
            filterDriveRouted[0] = true;
        else if (modulation.destination == RuntimeModulationDestination::Filter2Drive)
            filterDriveRouted[1] = true;
        else if (modulation.destination == RuntimeModulationDestination::SourceFilterCutoff
                 && modulation.target < sourceFilterCutoffRouted.size())
            sourceFilterCutoffRouted[modulation.target] = true;
        else if (modulation.destination == RuntimeModulationDestination::SourceFilterResonance
                 && modulation.target < sourceFilterResonanceRouted.size())
            sourceFilterResonanceRouted[modulation.target] = true;
        else if (modulation.destination == RuntimeModulationDestination::SourceFilterDrive
                 && modulation.target < sourceFilterDriveRouted.size())
            sourceFilterDriveRouted[modulation.target] = true;
        else if (modulation.destination == RuntimeModulationDestination::SourceLevel
                 && modulation.target < sourceLevelRouted.size())
            sourceLevelRouted[modulation.target] = true;
        else if (modulation.destination == RuntimeModulationDestination::SourcePan
                 && modulation.target < sourcePanRouted.size())
            sourcePanRouted[modulation.target] = true;
        else if (modulation.destination == RuntimeModulationDestination::WavetablePosition
                 && modulation.target < sourceWavetablePositionRouted.size())
            sourceWavetablePositionRouted[modulation.target] = true;
        else if (modulation.destination == RuntimeModulationDestination::WavetableSymmetry
                 && modulation.target < sourceWavetableSymmetryRouted.size())
            sourceWavetableSymmetryRouted[modulation.target] = true;
        if (modulation.source == RuntimeModulationSource::AmpEnvelope
            && static_cast<std::size_t> (modulation.destination) < outputModulation.routed.size())
        {
            const auto destination = static_cast<std::size_t> (modulation.destination);
            outputModulation.routed[destination] = true;
            outputModulation.curves[destination] = modulation.curve;
            outputModulation.weights[destination] = modulation.weight;
        }
        else if (modulation.destination == RuntimeModulationDestination::Filter1Cutoff
                 && (modulation.source == RuntimeModulationSource::Envelope2
                     || ((modulation.source == RuntimeModulationSource::Slide
                          || modulation.source == RuntimeModulationSource::Strike)
                         && modulation.sourceTarget == 0)))
        {
            auto& cutoff = outputModulation.filter1Cutoff;
            auto& input = modulation.source == RuntimeModulationSource::Slide ? outputModulation.slideCutoff
                        : modulation.source == RuntimeModulationSource::Strike ? cutoff.strike : cutoff.envelope2;
            input = {modulation.curve, modulation.weight};
        }
        else if (modulation.destination
                 == RuntimeModulationDestination::GrainDelayTime)
            effectModulation[modulation.target].grainDelay[0] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::GrainDelayDry)
            effectModulation[modulation.target].grainDelay[8] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::GrainDelayWet)
            effectModulation[modulation.target].grainDelay[9] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::GrainDelayRate)
            effectModulation[modulation.target].grainDelay[1] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::GrainDelayDensity)
            effectModulation[modulation.target].grainDelay[2] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::GrainDelayTilt)
            effectModulation[modulation.target].grainDelay[3] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::GrainDelaySpread)
            effectModulation[modulation.target].grainDelay[4] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::GrainDelayDetune)
            effectModulation[modulation.target].grainDelay[5] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::GrainDelayPitch)
            effectModulation[modulation.target].grainDelay[6] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::GrainDelayWidth)
            effectModulation[modulation.target].grainDelay[7] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::GrainDelayFeedback)
            effectModulation[modulation.target].grainDelay[10] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::UtilityGain)
            effectModulation[modulation.target].utilityGain =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::BitcrusherReduce)
            effectModulation[modulation.target].bitcrusher[2] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::BitcrusherDrive)
            effectModulation[modulation.target].bitcrusher[0] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::BitcrusherCrush)
            effectModulation[modulation.target].bitcrusher[1] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::BitcrusherTone)
            effectModulation[modulation.target].bitcrusher[3] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::BitcrusherMix)
            effectModulation[modulation.target].bitcrusher[4] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::BitcrusherLevel)
            effectModulation[modulation.target].bitcrusher[5] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::SimpleDistortionDrive)
            effectModulation[modulation.target].simpleDistortion[0] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::SimpleDistortionBass)
            effectModulation[modulation.target].simpleDistortion[1] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::SimpleDistortionTone)
            effectModulation[modulation.target].simpleDistortion[2] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::SimpleDistortionFuzz)
            effectModulation[modulation.target].simpleDistortion[3] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::SimpleDistortionBite)
            effectModulation[modulation.target].simpleDistortion[4] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::SimpleDistortionMix)
            effectModulation[modulation.target].simpleDistortion[5] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::SimpleDistortionLevel)
            effectModulation[modulation.target].simpleDistortion[6] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::ModelDelayInputGain)
            effectModulation[modulation.target].modelDelay[2] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::ModelDelayFeedback)
            effectModulation[modulation.target].modelDelay[4] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::ModelDelayMix)
            effectModulation[modulation.target].modelDelay[8] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::ModelDelayLowPass)
            effectModulation[modulation.target].modelDelay[0] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::ModelDelayHighPass)
            effectModulation[modulation.target].modelDelay[1] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::ModelDelaySlew)
            effectModulation[modulation.target].modelDelay[3] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::ModelDelayDrive)
            effectModulation[modulation.target].modelDelay[9] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::ModelDelayCrossover)
            effectModulation[modulation.target].modelDelay[5] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::ModelDelayTone)
            effectModulation[modulation.target].modelDelay[6] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::ModelDelayWidth)
            effectModulation[modulation.target].modelDelay[7] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::EqualizerGain2)
            effectModulation[modulation.target].equalizerGain2 =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::SimpleDelayTimeLeft)
            effectModulation[modulation.target].simpleDelay[0] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::SimpleDelayWetLeft)
            effectModulation[modulation.target].simpleDelay[2] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::SimpleDelayFeedbackLeft)
            effectModulation[modulation.target].simpleDelay[1] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::SimpleDelayTimeRight)
            effectModulation[modulation.target].simpleDelay[3] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::SimpleDelayFeedbackRight)
            effectModulation[modulation.target].simpleDelay[4] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::SimpleDelayWetRight)
            effectModulation[modulation.target].simpleDelay[5] =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::PhaserMix)
            effectModulation[modulation.target].phaserMix =
                {modulation.curve, modulation.weight};
        else if (modulation.destination
                 == RuntimeModulationDestination::FlangerMix)
            effectModulation[modulation.target].flangerMix =
                {modulation.curve, modulation.weight};
    }
    const bool soloActive = hasSolo (preset);
    const auto active = activeSourceSlots (preset, soloActive);
    for (std::size_t i = 0; i < sources.size(); ++i)
    {
        const auto& source = preset.sources[i];
        if (active[i])
        {
            auto config = source.config;
            config.noiseSeedSalt = static_cast<std::uint32_t> (i) * 0x9E3779B9U;
            config.mpeSlideRelative = preset.mpeSlideRelative;
            config.mpePitchBendRange = preset.mpePitchBendRange;
            config.mpe.curves = preset.mpeCurves;
            config.mpe.lfoLevel = preset.lfo1Level;
            config.mpe.lfoHz = preset.lfo1Hz;
            config.keytracking = keytracking.data();
            config.multiModBipolar = multiModBipolar.data();
            config.randomiseBipolar = randomiseBipolar;
            config.flipFlopBipolar = flipFlopBipolar;
            config.sourceSendValues = source.sendValues;
            config.filterSendValues = preset.filterSendValues;
            config.noteModulationRoutes = modulationRoutes->data();
            config.noteModulationRouteCount = modulationRouteCount;
            config.noteModulationTarget = i;
            config.globalRouteCache = globalRouteCache.get();
            config.normalizedRelease = preset.ampEnvelope.normalizedRelease;
            for (std::size_t lane = 0; lane < lfos.size(); ++lane)
                config.lfoBipolar[lane] = lfos[lane].bipolar;
            for (std::size_t route = 0;
                 route < preset.modulationRouteCount;
                 ++route)
            {
                const auto& modulation = preset.modulationRoutes[route];
                if (modulation.source == RuntimeModulationSource::Strike
                    && modulation.destination
                        == RuntimeModulationDestination::AmpEnvelopeLevel)
                {
                    config.mpe.strikeAmpEnvelopeRouted = true;
                    if (modulation.sourceTarget == 0)
                    {
                        config.mpe.strikeAmpEnvelope = modulation.curve;
                        config.mpe.strikeAmpEnvelopeWeight = modulation.weight;
                    }
                }
                if (modulation.destination == RuntimeModulationDestination::AmpAttack)
                    config.ampAttackRouted = true;
                else if (modulation.destination == RuntimeModulationDestination::AmpEnvelopeRelease)
                    config.ampReleaseRouted = true;
                else if (modulation.destination == RuntimeModulationDestination::AmpEnvelopeSustain)
                    config.ampSustainRouted = true;
                else if (modulation.destination == RuntimeModulationDestination::AmpEnvelopeDecay)
                    config.ampDecayRouted = true;
                else if (modulation.destination == RuntimeModulationDestination::AmpEnvelopePluckWidth)
                    config.ampPluckWidthRouted = true;
                else if (modulation.target == i
                         && ((modulation.destination == RuntimeModulationDestination::WavetablePosition
                              && config.source == SourceType::WavetableAsset)
                             || (modulation.destination == RuntimeModulationDestination::GranularTilt
                                 && config.source == SourceType::Granular)))
                {
                    if (modulation.source == RuntimeModulationSource::Strike
                        || modulation.source == RuntimeModulationSource::Envelope2)
                    {
                        auto& input = modulation.source == RuntimeModulationSource::Strike
                            ? config.sourceControl.strike : config.sourceControl.envelope2;
                        input = {modulation.curve, modulation.weight};
                    }
                }
                else if (modulation.target == i
                         && modulation.destination == RuntimeModulationDestination::GranularScanRate
                         && modulation.source == RuntimeModulationSource::AmpEnvelope)
                    // tropic: any other wire on Scan is read with the rest; taken here too it counted twice
                    // (fixes.py, "grains: a wire on Scan counts once")
                    config.ampEnvelopeScan = {modulation.curve, modulation.weight};
                else if (modulation.destination == RuntimeModulationDestination::Lfo1Level)
                    config.mpe.slideLfoLevel = {modulation.curve, modulation.weight};
                else if (modulation.target == i && modulation.source == RuntimeModulationSource::Lfo1)
                    config.mpe.lfoPitch = {modulation.curve, modulation.weight};
                else if (modulation.target == i
                         && modulation.source == RuntimeModulationSource::Press
                         && modulation.destination == RuntimeModulationDestination::GranularPitchRandom)
                    config.mpe.pressPitchRandom = {modulation.curve, modulation.weight};
                else if (modulation.source == RuntimeModulationSource::Glide
                         && modulation.destination
                             == RuntimeModulationDestination::SourceCoarse
                         && modulation.target == i)
                {
                    config.mpe.glidePitch = modulation.curve;
                    config.mpe.glidePitchWeight = modulation.weight;
                    config.mpe.glidePitchRouted = true;
                }
            }
            sources[i].configure (config);
            sources[i].prepare (sampleRate);
            configuredSources[i] = true;
            sourceWavetableAvailable[i] = config.source == SourceType::WavetableAsset;
            sourceFilterCutoffEnabled[i] = config.filter.enabled;
            sourceSends[i] = source.sends;
            sourceSendValues[i] = source.sendValues;
            sourceFmModulators[i] = config.fmModulators;
            ringModSources[i] = config.ringModSource;
        }
    }
    std::array<bool, 6> ordered {};
    for (std::size_t pass = 0; pass < ordered.size(); ++pass)
        for (std::size_t source = 0; source < ordered.size(); ++source)
        {
            if (! configuredSources[source] || ordered[source])
                continue;
            bool ready = true;
            for (const auto modulator : sourceFmModulators[source])
                if (modulator != 0
                    && static_cast<std::size_t> (modulator - 1) != source
                    && configuredSources[static_cast<std::size_t> (modulator - 1)]
                    && ! ordered[static_cast<std::size_t> (modulator - 1)])
                    ready = false;
            if (ready)
            {
                ordered[source] = true;
                sourceRenderOrder[sourceRenderCount++] = source;
            }
        }
    for (std::size_t source = 0; source < ordered.size(); ++source)
        if (configuredSources[source] && ! ordered[source])
            sourceRenderOrder[sourceRenderCount++] = source;
    // tropic: a modulator whose place in the order is at or after a source it modulates is heard a sample late
    sourceFeedsBack = {};
    for (std::size_t i = 0; i < sourceRenderCount; ++i)
        for (const auto modulator : sourceFmModulators[sourceRenderOrder[i]])
            if (modulator != 0 && configuredSources[static_cast<std::size_t> (modulator - 1)])
                for (std::size_t later = i; later < sourceRenderCount; ++later)
                    if (sourceRenderOrder[later] == static_cast<std::size_t> (modulator - 1))
                        sourceFeedsBack[static_cast<std::size_t> (modulator - 1)] = true;
    reset();
}

void PresetProcessor::reset() noexcept
{
    midiTransformer.reset();
    performanceFrame = 0;
    *globalRouteCache = {};
    *mpeCache = {};
    *heldFrames = {};
    heldModulation = {};
    for (auto& source : sources)
        source.reset();
    filterVoiceSerials = {};
    lastSlide = 0.0F;
    lastSourceFrames = {};      // tropic: FM in a loop
    effectHolds = {};
    feedbackHolds = {};
    effects->reset();
    noteModulation = {};
    modulationPlayed = {};   // tropic: as above
    stagedDestination = {};
    liveSourceCutoffReads_ = 0;
    liveSourceResonanceReads_ = 0;
    liveSourceDriveReads_ = 0;
    liveSourceLevelReads_ = 0;
    liveSourcePanReads_ = 0;
    liveSourceWavetablePositionReads_ = 0;
    liveSourceWavetableSymmetryReads_ = 0;
    channelSlide.fill (detail::defaultMpeSlide);
    channelGlide = {};
    channelPress = {};
    channelQuarterTone = {};
    freeMultiMod = {};
    freeLfos = {};   // tropic: (fixes.py, "random LFOs move together")
    freeLfoDraws = 0;
    freeLfoTicks = 0.0;
    lfoDraws = {};
    voiceRandom = freshVoiceRandom();   // tropic: (fixes.py, "random per note")
    for (auto& stream : streams)
        stream.nextFlipFlop = true;   // tropic: as in RuntimePreset.h
    nextModulationSerial = 0;
    lastTempoBpm = 120.0;
}

void PresetProcessor::performanceActivity (PerformanceActivity& out) const noexcept
{
    midiTransformer.activity (out);
}

bool PresetProcessor::performanceLimitReached() const noexcept
{
    return midiTransformer.limitReached();
}

void PresetProcessor::processBlock (StereoBlock& output, const MidiEvent* events,
                                    std::size_t eventCount,
                                    std::size_t frameCount) noexcept
{
    processBlock (output, events, eventCount, frameCount, {});
}

void PresetProcessor::processBlock (
    StereoBlock& output, const MidiEvent* events,
    std::size_t eventCount, std::size_t frameCount,
    const PerformanceSnapshot& performance) noexcept
{
    frameCount = std::min (frameCount, StereoBlock::frames);
    if (performance.hasTuning)
    {
        const auto next = validTuningSettings (performance.tuning)
            ? performance.tuning : TuningSettings {};
        if (tuning.mode != next.mode
            || tuning.modeRevision != next.modeRevision)
            channelQuarterTone = {};
        tuning = next;
    }
    effects->setPerformance (performance.config);
    for (const auto& preview : performance.previews)
        if (preview.type != EffectType::Empty)
            (void) effects->setSlotPreview (preview);
    for (auto& bus : outputBuses)
        bus = {};
    output = {};
    std::size_t effectStart = 0;
    const auto processEffectsTo = [&] (std::size_t end)
    {
        if (effectStart == end)
            return;
        // tropic: how much of this stretch the effects stand still (fixes.py, "the effects can stand still")
        const auto still = std::min (end, std::max (effectStart, effectsStill)) - effectStart;
        effects->processBlock (outputBuses[0].left.data() + effectStart, outputBuses[0].right.data() + effectStart,
                               outputBuses[1].left.data() + effectStart, outputBuses[1].right.data() + effectStart,
                               end - effectStart, performance.tempoBpm, still);
        for (std::size_t frame = effectStart; frame < end; ++frame)
        {
            output.left[frame] = addSample (addSample (outputBuses[0].left[frame],
                outputBuses[1].left[frame], 1.0F), outputBuses[2].left[frame], 1.0F);
            output.right[frame] = addSample (addSample (outputBuses[0].right[frame],
                outputBuses[1].right[frame], 1.0F), outputBuses[2].right[frame], 1.0F);
        }
        if (effectStart + still < end)   // tropic: held still with the others
            effects->processPerformance (output.left.data() + effectStart + still,
                                         output.right.data() + effectStart + still,
                                         end - effectStart - still, performance.tempoBpm);
        effectStart = end;
    };
    bool controlEvent = false;
    const auto deliverMidi = [&] (const MidiEvent& event)   // tropic: processMidi below decides first (fixes.py, "mono and the voice cap")
    {
        controlEvent = true;
        if (! event.touch() && ++globalRouteCache->change == 0)
            ++globalRouteCache->change;
        const auto annotated = annotateModulationEvent (event);
        if (annotated.type == MidiEvent::Type::Reset)
        {
            processEffectsTo (std::min (event.sampleOffset, frameCount));
            filterVoiceSerials = {};
            lastSlide = 0.0F;
            effectHolds = {};
            feedbackHolds = {};
            for (auto& lanes : filters)
                for (auto& lane : lanes)
                    if (lane)
                        lane->reset();
            effects->reset();
        }
        const bool routedAttack = annotated.type == MidiEvent::Type::NoteOn
            && annotated.velocity > 0
            && std::all_of (outputModulation.bases.begin(), outputModulation.bases.end(),
                            [] (float gain) { return gain == 0.0F; })
            && std::any_of (outputModulation.routed.begin(), outputModulation.routed.end(),
                            [] (bool routed) { return routed; });
        const bool hasRoutes = std::any_of (outputModulation.routed.begin(), outputModulation.routed.end(),
                                            [] (bool routed) { return routed; });
        for (std::size_t i = 0; i < sources.size(); ++i)
            if (sourceActive (i))
                sources[i].processPresetEvent (annotated, hasRoutes, routedAttack);
    };
    // tropic: Studio's voice mode and voice cap (fixes.py, "mono and the voice cap"). Past the cap a new key cuts a
    // note let go before one still held, the oldest first (a cap of 1 sounds two, as 2 does); a mono sound cuts every other note, a retrigger one
    // starting afresh from silence; a legato one hands a held note's voice to the new key, its envelopes going on and its
    // pitch gliding there over the Portamento Duration, the same time for any distance. A mono sound remembers the keys
    // still held: letting go of the one that sounds goes back to the newest of the others, legato gliding there and
    // retrigger starting it afresh.
    const auto processMidi = [&] (const MidiEvent& event)
    {
        const auto cut = [&] (const std::size_t index)
        {
            auto off = event;
            off.type = MidiEvent::Type::AllSoundOff;
            off.channel = noteModulation[index].channel;
            off.performanceSerial = noteModulation[index].serial;
            deliverMidi (off);
        };
        const auto sounding = [&]   // a mono sound's note: the newest one not let go
        {
            std::size_t held = noteModulation.size();
            for (std::size_t index = 0; index < noteModulation.size(); ++index)
                if (noteModulation[index].active && ! noteModulation[index].release
                    && (held == noteModulation.size() || noteModulation[index].serial > noteModulation[held].serial))
                    held = index;
            return held;
        };
        // A legato voice handed to another key answers to that key's serial, as a note started afresh would (a
        // chord's or the arpeggiator's key-up carries it), takes that key's tuning, and what follows the key is worked
        // out again; its filters carry on, retuned to the key where they follow it.
        const auto move = [&] (const std::size_t held, const int channel, const int note, const bool local,
                               const std::uint64_t serial, const int tuningCents)
        {
            auto& voice = noteModulation[held];
            voice.note = note;
            voice.channel = channel;
            voice.local = local;
            voice.touch[0].start (voice.glide, channelGlide[static_cast<std::size_t> (channel - 1)], rate, oneOutput);
            const auto seconds = portamento > 0.0F
                ? studioPortamentoScale * std::pow (static_cast<double> (portamento), studioPortamentoPower) : 0.0;
            const auto from = voice.serial;
            voice.serial = serial != 0 ? serial : ++nextModulationSerial;
            nextModulationSerial = std::max (nextModulationSerial, voice.serial);
            for (std::size_t i = 0; i < sources.size(); ++i)
                if (sourceActive (i))
                    sources[i].legatoMove (held, from, voice.serial, channel, note, local, tuningCents, seconds);
            if (filterVoiceSerials[held] == from)
            {
                filterVoiceSerials[held] = voice.serial;
                for (auto& lane : filters[held])
                    if (lane)
                        lane->moveNote (note);
            }
            controlEvent = true;
            if (++globalRouteCache->change == 0)
                ++globalRouteCache->change;
        };
        // the keys a mono sound could go back to forget what an all-off, a reset or an overflow (whose key-ups may be
        // lost) takes away
        if (event.type == MidiEvent::Type::AllNotesOff || event.type == MidiEvent::Type::AllSoundOff
            || event.type == MidiEvent::Type::Reset || event.type == MidiEvent::Type::MidiOverflow)
        {
            std::size_t kept = 0;
            for (std::size_t k = 0; k < heldKeyCount; ++k)
                if (event.type == MidiEvent::Type::MidiOverflow ? heldKeys[k].local != event.local
                    : event.type != MidiEvent::Type::Reset
                      && (event.performanceSerial != 0 ? heldKeys[k].serial != event.performanceSerial
                                                       : heldKeys[k].channel != event.channel))
                    heldKeys[kept++] = heldKeys[k];
            heldKeyCount = kept;
        }
        const bool keyUp = event.type == MidiEvent::Type::NoteOff
            || (event.type == MidiEvent::Type::NoteOn && event.velocity <= 0);
        if (voiceMode != 0 && keyUp)
        {
            for (std::size_t k = heldKeyCount; k-- > 0;)
                if (heldKeys[k].channel == event.channel && heldKeys[k].note == event.note
                    && heldKeys[k].local == event.local
                    && (event.performanceSerial == 0 || heldKeys[k].serial == 0
                        || heldKeys[k].serial == event.performanceSerial))
                {
                    for (auto j = k; j + 1 < heldKeyCount; ++j)
                        heldKeys[j] = heldKeys[j + 1];
                    --heldKeyCount;
                    break;
                }
            const auto held = sounding();
            if (held < noteModulation.size() && heldKeyCount > 0
                && noteModulation[held].channel == event.channel && noteModulation[held].note == event.note
                && noteModulation[held].local == event.local
                && (event.performanceSerial == 0 || noteModulation[held].serial == event.performanceSerial))
            {
                const auto back = heldKeys[heldKeyCount - 1];
                if (voiceMode == 2)
                    move (held, back.channel, back.note, back.local, back.serial, back.tuningCents);
                else
                {
                    cut (held);
                    auto on = event;
                    on.type = MidiEvent::Type::NoteOn;
                    on.channel = back.channel;
                    on.note = back.note;
                    on.velocity = back.velocity;
                    on.local = back.local;
                    on.performanceSerial = back.serial;
                    on.tuningCents = back.tuningCents;
                    deliverMidi (on);
                }
                return;
            }
            deliverMidi (event);
            return;
        }
        if (event.type != MidiEvent::Type::NoteOn || event.velocity <= 0 || event.velocity > 127
            || event.channel < 1 || event.channel > 16 || event.note < 0 || event.note > 127)
        {
            deliverMidi (event);
            return;
        }
        if (voiceMode != 0)
        {
            for (std::size_t k = 0; k < heldKeyCount; ++k)
                if (heldKeys[k].channel == event.channel && heldKeys[k].note == event.note
                    && heldKeys[k].local == event.local)
                {
                    for (auto j = k; j + 1 < heldKeyCount; ++j)
                        heldKeys[j] = heldKeys[j + 1];
                    --heldKeyCount;
                    break;
                }
            if (heldKeyCount == heldKeys.size())
            {
                for (std::size_t j = 0; j + 1 < heldKeyCount; ++j)
                    heldKeys[j] = heldKeys[j + 1];
                --heldKeyCount;
            }
            heldKeys[heldKeyCount++] = {event.channel, event.note, event.velocity, event.tuningCents, event.local,
                                        event.performanceSerial};
            const auto held = sounding();
            if (voiceMode == 2 && held < noteModulation.size())
            {
                for (std::size_t index = 0; index < noteModulation.size(); ++index)
                    if (index != held && noteModulation[index].active)
                        cut (index);
                move (held, event.channel, event.note, event.local, event.performanceSerial, event.tuningCents);
                return;
            }
            for (std::size_t index = 0; index < noteModulation.size(); ++index)
                if (noteModulation[index].active)
                    cut (index);
            deliverMidi (event);
            return;
        }
        for (;;)
        {
            std::size_t count = 0, oldest = noteModulation.size();
            bool again = false;
            for (std::size_t index = 0; index < noteModulation.size(); ++index)
            {
                const auto& voice = noteModulation[index];
                if (! voice.active)
                    continue;
                again = again || (! voice.release && voice.channel == event.channel && voice.note == event.note
                                  && voice.local == event.local);
                ++count;
                // a note let go is cut before one still held, the oldest first
                if (oldest == noteModulation.size() || (voice.release && ! noteModulation[oldest].release)
                    || (voice.release == noteModulation[oldest].release && voice.serial < noteModulation[oldest].serial))
                    oldest = index;
            }
            if (again || count < static_cast<std::size_t> (std::max (voiceCount, 2)) || oldest == noteModulation.size())
                break;
            cut (oldest);
        }
        deliverMidi (event);
    };
    midiTransformer.beginBlock (rate, performance.tempoBpm, performance.config, performance.transport,
                                performanceFrame, processMidi);
    const std::array<float, 5> performanceValues {
        std::isfinite (performance.macro1)
            ? std::clamp (performance.macro1, 0.0F, 1.0F) : 0.0F,
        std::isfinite (performance.macro2)
            ? std::clamp (performance.macro2, 0.0F, 1.0F) : 0.0F,
        std::isfinite (performance.macro3)
            ? std::clamp (performance.macro3, 0.0F, 1.0F) : 0.0F,
        std::isfinite (performance.x)
            ? std::clamp (performance.x, 0.0F, 1.0F) : 0.0F,
        std::isfinite (performance.y)
            ? std::clamp (performance.y, 0.0F, 1.0F) : 0.0F};
    std::array<float, maxRuntimeRoutes> globalMacroOffsets {};
    for (std::size_t index = 0; index < modulationRouteCount; ++index)
    {
        const auto& route = (*modulationRoutes)[index];
        if (route.macro.active && route.macro.scope == MacroRouteScope::Global)
            globalMacroOffsets[index] = route.macro.offset (
                route.curve, route.weight, performanceValues[route.macro.index]);
    }
    const bool performanceChanged = globalRouteCache->performance != performanceValues;
    if (performanceChanged)
    {
        globalRouteCache->performance = performanceValues;
        if (++globalRouteCache->change == 0)
            ++globalRouteCache->change;
    }
    std::array<std::size_t, 6> activeSources {};
    std::size_t sourceCount = 0;
    for (std::size_t source = 0; source < sources.size(); ++source)
        if (sourceActive (source))
        {
            activeSources[sourceCount++] = source;
            sources[source].beginPresetBlock (
                performanceValues, performance.tempoBpm);
        }
    const bool hasRoutes = std::any_of (outputModulation.routed.begin(), outputModulation.routed.end(),
                                        [] (bool routed) { return routed; });
    struct VoiceMix
    {
        std::uint64_t serial = 0;
        int note = 60;
        std::array<std::array<float, 10>, 2> filterOffsets {};
        std::array<float, 2> cutoffOffsets {}, cutoffStarts {};
        std::array<float, 2> resonanceEnds {}, resonanceStarts {};   // tropic: (fixes.py, "a resonance goes in straight lines")
        bool stepBegins = false;   // tropic: (fixes.py, "a cutoff goes in straight lines of Hz")
        std::array<float, 5> left {}, right {};
        std::array<float, 3> gains {};
        std::array<std::array<float, 3>, 2> filterSendOffsets {};
    };
    const auto effectValue = [this, &performance, &globalMacroOffsets] (
        const RuntimeModulationDestination destination,
        const std::size_t target,
        float base,
        const std::array<VoiceModulationFrame, mpeVoiceCount>& values,
        bool* available = nullptr)
    {
        const auto previewBase = [&] (const float value) noexcept
        {
            switch (destination)
            {
                case RuntimeModulationDestination::ChorusSpeed:
                    return effects->slotPreviewBase (target, EffectSlotParameter::ChorusSpeed, value);
                case RuntimeModulationDestination::ChorusMix:
                    return effects->slotPreviewBase (target, EffectSlotParameter::ChorusMix, value);
                case RuntimeModulationDestination::BigReverbMix:
                    return effects->slotPreviewBase (target, EffectSlotParameter::BigReverbMix, value);
                case RuntimeModulationDestination::UtilityGain:
                    return effects->slotPreviewBase (target, EffectSlotParameter::UtilityGain, value);
                default:
                    return value;
            }
        };
        base = previewBase (base);
        const auto first = routeGroups.begin (destination);
        const auto last = routeGroups.end (destination);
        const auto limits = compileMacroRoute (
            RuntimeModulationSource::Macro1, destination);
        if (first == last)
        {
            if (available != nullptr)
                *available = false;
            return limits.limit (base);
        }
        const auto globalSource = [this, destination] (const RuntimeModulationRoute& route)
        {
            if (route.macro.active)
                return route.macro.scope == MacroRouteScope::Global;
            if (destination != RuntimeModulationDestination::EffectRoutingFeedback
                && ! effectDestination (destination))
                return false;
            return (route.source == RuntimeModulationSource::Lfo
                       && route.sourceTarget < lfos.size() && ! lfos[route.sourceTarget].trigger)
                || (route.source == RuntimeModulationSource::MultiMod
                    && route.sourceTarget < multiMods.size() && ! multiMods[route.sourceTarget].trigger);
        };
        bool roomSlideOnly = destination == RuntimeModulationDestination::RoomReverbMix;
        double global = 0.0;
        bool hasGlobalRoute = false;
        for (auto position = first; position < last; ++position)
        {
            const auto index = routeGroups.route (position);
            const auto& route = (*modulationRoutes)[index];
            if (route.destination != destination || route.target != target)
                continue;
            if (! globalSource (route))
            {
                if (route.weight != 0.0F
                    && (route.source != RuntimeModulationSource::Slide || route.sourceTarget != 0))
                    roomSlideOnly = false;
                continue;
            }
            hasGlobalRoute = true;
            if (route.macro.active)
            {
                global += globalMacroOffsets[index];
                continue;
            }
            bool bipolar = false;
            const auto source = modulationSourceValue (
                route, nullptr, values[0], performance, bipolar);
            global += bipolar ? evaluateBipolarModulationRoute (route.curve, route.weight, source)
                              : evaluateModulationRoute (route.curve, route.weight, source);
        }
        float selected = 0.0F;
        bool found = false, slideRoute = false;
        float slide = 0.0F, selectedSlide = -1.0F;
        std::uint64_t selectedSerial = 0;
        for (std::size_t voice = 0; voice < values.size(); ++voice)
        {
            if (! values[voice].active)
                continue;
            float candidate = 0.0F;
            bool voiceSlide = false;
            for (auto position = first; position < last; ++position)
            {
                const auto& route = (*modulationRoutes)[routeGroups.route (position)];
                if (route.destination != destination || route.target != target
                    || globalSource (route))
                    continue;
                bool bipolar = false;
                const auto source = modulationSourceValue (
                    route, &noteModulation[voice],
                    values[voice], performance, bipolar);
                if (route.source == RuntimeModulationSource::Slide && route.sourceTarget == 0
                    && destination == RuntimeModulationDestination::BigReverbMix)
                {
                    slideRoute = true;
                    voiceSlide = true;
                    slide = std::max (slide, std::max (source, 0.0F));
                }
                const auto input = route.source == RuntimeModulationSource::Slide
                    && route.sourceTarget == 0
                    && destination == RuntimeModulationDestination::BigReverbMix
                    ? std::max (source, 0.0F) : source;
                candidate += bipolar
                    ? evaluateBipolarModulationRoute (
                        route.curve, route.weight, input)
                    : evaluateModulationRoute (
                        route.curve, route.weight, input);
            }
            const auto serial = noteModulation[voice].serial;
            const auto newer = serial >= selectedSerial;
            const auto priority = slideRoute && voiceSlide ? values[voice].slide[0] : std::abs (candidate);
            const auto previous = slideRoute && voiceSlide ? selectedSlide : std::abs (selected);
            const auto prefer = roomSlideOnly ? newer : priority > previous || (priority == previous && newer);
            if (! found || prefer)
            {
                selected = candidate;
                selectedSerial = serial;
                if (voiceSlide) selectedSlide = values[voice].slide[0];
                found = true;
            }
        }
        if (slideRoute)
        {
            if (found) lastSlide = slide;
        }
        const auto key = static_cast<std::size_t> (destination);
        auto& hold = destination == RuntimeModulationDestination::EffectRoutingFeedback
            ? feedbackHolds[key] : effectHolds[target][key];
        bool hasNoteRoute = false, hasSlideRoute = false, hasOtherNoteRoute = false;
        for (auto position = first; position < last; ++position)
        {
            const auto& route = (*modulationRoutes)[routeGroups.route (position)];
            if (route.destination == destination && route.target == target && ! globalSource (route))
            {
                hasNoteRoute = true;
                if (route.source == RuntimeModulationSource::Slide && route.sourceTarget == 0
                    && destination == RuntimeModulationDestination::BigReverbMix)
                    hasSlideRoute = true;
                else
                    hasOtherNoteRoute = true;
            }
        }
        if (hasNoteRoute)
        {
            if (found) { hold = {selected, true}; }
            else if (hold.valid)
            {
                selected = hold.value;
                if (hasSlideRoute && ! hasOtherNoteRoute)
                {
                    selected = 0.0F;
                    for (auto position = first; position < last; ++position)
                    {
                        const auto& route = (*modulationRoutes)[routeGroups.route (position)];
                        if (route.destination == destination && route.target == target && ! globalSource (route))
                            selected += mpeSlideRelative
                                ? evaluateBipolarModulationRoute (route.curve, route.weight, lastSlide)
                                : evaluateModulationRoute (route.curve, route.weight, lastSlide);
                    }
                }
            }
        }
        if (available != nullptr)
            *available = hasGlobalRoute || (hasNoteRoute && (found || hold.valid));
        return limits.limit (static_cast<float> (
            static_cast<double> (base) + global + selected));
    };
    std::array<LiveEffectMixValue, 12> effectMixes {};
    const auto captureEffectMix = [&effectMixes] (
        const std::size_t slot, const EffectType type, const float value,
        const bool available, const bool right = false) noexcept
    {
        if (! available || slot >= effectMixes.size())
            return;
        auto& mix = effectMixes[slot];
        mix.type = static_cast<std::uint8_t> (type);
        (right ? mix.rightMix : mix.mix) = value;
    };
    std::array<float, 12> lastBigMix {}, lastBigDecay {}, lastBigDensity {};
    std::array<float, 12> lastBigDamping {};
    std::array<float, 12> lastChorusSpeed {}, lastChorusMix {}, lastChorusDepth {}, lastChorusWidth {};
    float lastRoutingFeedback = -1.0F;
    std::array<std::array<float, 7>, 12> lastCompressor {};
    std::array<std::array<float, 11>, 12> lastGrainDelay {};
    std::array<float, 12> lastUtility {};
    std::array<std::array<float, 6>, 12> lastBitcrusher {};
    std::array<std::array<float, 10>, 12> lastModelDelay {};
    std::array<std::array<float, 7>, 12> lastSimpleDistortion {};
    std::array<float, 12> lastEqualizer {};
    std::array<float, 12> lastPhaserMix {};
    std::array<float, 12> lastFlangerMix {};
    std::array<std::array<float, 6>, 12> lastSimpleDelay {};
    std::size_t eventIndex = 0;
    // tropic (speed): kept from sample to sample; clearing all of it every sample was a quarter of the whole engine's work
    auto& noteValues = *heldFrames;   // tropic (speed): kept from sample to sample, see modulationFrames
    std::array<VoiceMix, mpeVoiceCount> voices {};
    std::array<std::array<SourceVoiceFrame, mpeVoiceCount>, 6> sourceFrames {};
    static const std::array<SourceVoiceFrame, mpeVoiceCount> noFrames {};
    for (std::size_t frame = 0; frame < frameCount; ++frame)
    {
        if (++globalRouteCache->generation == 0)
            ++globalRouteCache->generation;
        controlEvent = false;
        while (events != nullptr && eventIndex < eventCount && events[eventIndex].sampleOffset <= frame)
        {
            auto shifted = events[eventIndex];   // tropic: fixes.py, "Octave Shift and Transpose move the key"
            if (keyShift != 0 && shifted.note >= 0 && shifted.note <= 127
                && (shifted.type == MidiEvent::Type::NoteOn || shifted.type == MidiEvent::Type::NoteOff))
                shifted.note = std::clamp (shifted.note + keyShift, 0, 127);   // past an end it stops there, as Studio's does
            midiTransformer.input (captureTuningCents (shifted), processMidi);
            ++eventIndex;
        }
        midiTransformer.frame (performanceFrame + frame, processMidi);
        for (auto& voice : noteModulation)
        {
            voice.slideOriginPending = false;
            voice.touch[0].next (voice.glide);   // tropic: the touches glide (fixes.py, "touch glide")
            voice.touch[1].next (voice.slide);
            voice.touch[2].next (voice.press);   // what they drive follows on the grid
        }
        const auto effectControl = controlEvent || frame == 0
            || (globalRouteCache->generation - 1) % 16 == 0;
        modulationFrames (performance, effectControl, noteValues);
        if (effectControl && routingFeedbackEnabled && routingFeedbackRouted)
        {
            const auto feedback = effectValue (
                RuntimeModulationDestination::EffectRoutingFeedback, 0, routingFeedbackBase, noteValues);
            if (feedback != lastRoutingFeedback)
            {
                processEffectsTo (frame);
                effects->setRoutingFeedback (feedback);
                lastRoutingFeedback = feedback;
            }
        }
        for (std::size_t slot = 0; effectControl && slot < effectSlotCount; ++slot)
        {
            auto& control = effectModulation[slot];
            if (! control.routed)
                continue;
            if (control.type == EffectType::Chorus)
            {
                const auto speed = effectValue (
                    RuntimeModulationDestination::ChorusSpeed,
                    slot, control.baseSpeed, noteValues);
                bool mixAvailable = false;
                const auto mix = effectValue (
                    RuntimeModulationDestination::ChorusMix,
                    slot, control.baseMix, noteValues, &mixAvailable);
                captureEffectMix (slot, control.type, mix, mixAvailable);
                const auto depth = effectValue (
                    RuntimeModulationDestination::ChorusDepth,
                    slot, control.baseDepth, noteValues);
                const auto width = effectValue (
                    RuntimeModulationDestination::ChorusStereoWidth,
                    slot, control.baseStereoWidth, noteValues);
                if (speed != lastChorusSpeed[slot] || mix != lastChorusMix[slot]
                    || depth != lastChorusDepth[slot] || width != lastChorusWidth[slot])
                {
                    processEffectsTo (frame);
                    effects->setChorus (slot, speed, mix, depth, width);
                    lastChorusSpeed[slot] = speed;
                    lastChorusMix[slot] = mix;
                    lastChorusDepth[slot] = depth;
                    lastChorusWidth[slot] = width;
                }
            }
            else if (control.type == EffectType::BigReverb)
            {
                bool mixAvailable = false;
                const auto mix = effectValue (
                    RuntimeModulationDestination::BigReverbMix,
                    slot, control.baseMix, noteValues, &mixAvailable);
                captureEffectMix (slot, control.type, mix, mixAvailable);
                const auto decay = effectValue (
                    RuntimeModulationDestination::BigReverbDecay,
                    slot, control.baseDecay, noteValues);
                const auto density = effectValue (
                    RuntimeModulationDestination::BigReverbDensity,
                    slot, control.baseDensity, noteValues);
                const auto damping = effectValue (
                    RuntimeModulationDestination::BigReverbDampingGain,
                    slot, control.baseDampingGain, noteValues);
                if (mix != lastBigMix[slot] || decay != lastBigDecay[slot]
                    || density != lastBigDensity[slot] || damping != lastBigDamping[slot])
                {
                    processEffectsTo (frame);
                    effects->setBigReverbMix (slot, mix);
                    effects->setBigReverbDecay (slot, decay);
                    effects->setBigReverbDensity (slot, density);
                    effects->setBigReverbDampingGain (slot, damping);
                    lastBigMix[slot] = mix;
                    lastBigDecay[slot] = decay;
                    lastBigDensity[slot] = density;
                    lastBigDamping[slot] = damping;
                }
            }
            else if (control.type == EffectType::Compressor)
            {
                static constexpr std::array destinations {
                    RuntimeModulationDestination::CompressorAttack,
                    RuntimeModulationDestination::CompressorRelease,
                    RuntimeModulationDestination::CompressorThreshold,
                    RuntimeModulationDestination::CompressorRatio,
                    RuntimeModulationDestination::CompressorInGain,
                    RuntimeModulationDestination::CompressorOutGain,
                    RuntimeModulationDestination::CompressorMix};
                auto values = control.baseCompressor;
                bool mixAvailable = false;
                for (std::size_t index = 0; index < values.size(); ++index)
                    values[index] = effectValue (
                        destinations[index], slot, values[index], noteValues,
                        index == 6 ? &mixAvailable : nullptr);
                captureEffectMix (slot, control.type, values[6], mixAvailable);
                if (values != lastCompressor[slot])
                {
                    processEffectsTo (frame);
                    effects->setCompressor (slot, values);
                    lastCompressor[slot] = values;
                }
            }
            else if (control.type == EffectType::GrainDelay)
            {
                static constexpr std::array<RuntimeModulationDestination, 11>
                    destinations {{
                        RuntimeModulationDestination::GrainDelayTime,
                        RuntimeModulationDestination::GrainDelayRate,
                        RuntimeModulationDestination::GrainDelayDensity,
                        RuntimeModulationDestination::GrainDelayTilt,
                        RuntimeModulationDestination::GrainDelaySpread,
                        RuntimeModulationDestination::GrainDelayDetune,
                        RuntimeModulationDestination::GrainDelayPitch,
                        RuntimeModulationDestination::GrainDelayWidth,
                        RuntimeModulationDestination::GrainDelayDry,
                        RuntimeModulationDestination::GrainDelayWet,
                        RuntimeModulationDestination::GrainDelayFeedback}};
                std::array<float, 11> values {};
                bool mixAvailable = false;
                for (std::size_t index = 0; index < values.size(); ++index)
                    values[index] = effectValue (
                        destinations[index], slot,
                        control.baseGrainDelay[index], noteValues,
                        index == 9 ? &mixAvailable : nullptr);
                captureEffectMix (slot, control.type, values[9], mixAvailable);
                if (values != lastGrainDelay[slot])
                {
                    processEffectsTo (frame);
                    effects->setGrainDelay (slot, values);
                    lastGrainDelay[slot] = values;
                }
            }
            else if (control.type == EffectType::UtilityGain)
            {
                const auto gain = effectValue (
                    RuntimeModulationDestination::UtilityGain,
                    slot, control.baseUtilityGain, noteValues);
                if (gain != lastUtility[slot])
                {
                    processEffectsTo (frame);
                    effects->setUtilityGain (slot, gain);
                    lastUtility[slot] = gain;
                }
            }
            else if (control.type == EffectType::Bitcrusher)
            {
                static constexpr std::array<RuntimeModulationDestination, 6>
                    destinations {{
                        RuntimeModulationDestination::BitcrusherDrive,
                        RuntimeModulationDestination::BitcrusherCrush,
                        RuntimeModulationDestination::BitcrusherReduce,
                        RuntimeModulationDestination::BitcrusherTone,
                        RuntimeModulationDestination::BitcrusherMix,
                        RuntimeModulationDestination::BitcrusherLevel}};
                std::array<float, 6> values {};
                bool mixAvailable = false;
                for (std::size_t index = 0; index < values.size(); ++index)
                    values[index] = effectValue (
                        destinations[index], slot,
                        control.baseBitcrusher[index], noteValues,
                        index == 4 ? &mixAvailable : nullptr);
                captureEffectMix (slot, control.type, values[4], mixAvailable);
                if (values != lastBitcrusher[slot])
                {
                    processEffectsTo (frame);
                    effects->setBitcrusher (slot, values);
                    lastBitcrusher[slot] = values;
                }
            }
            else if (control.type == EffectType::SimpleDistortion)
            {
                static constexpr std::array<RuntimeModulationDestination, 7>
                    destinations {{
                        RuntimeModulationDestination::SimpleDistortionDrive,
                        RuntimeModulationDestination::SimpleDistortionBass,
                        RuntimeModulationDestination::SimpleDistortionTone,
                        RuntimeModulationDestination::SimpleDistortionFuzz,
                        RuntimeModulationDestination::SimpleDistortionBite,
                        RuntimeModulationDestination::SimpleDistortionMix,
                        RuntimeModulationDestination::SimpleDistortionLevel}};
                std::array<float, 7> values {};
                bool mixAvailable = false;
                for (std::size_t index = 0; index < values.size(); ++index)
                    values[index] = effectValue (
                        destinations[index], slot,
                        control.baseSimpleDistortion[index], noteValues,
                        index == 5 ? &mixAvailable : nullptr);
                captureEffectMix (slot, control.type, values[5], mixAvailable);
                if (values != lastSimpleDistortion[slot])
                {
                    processEffectsTo (frame);
                    effects->setSimpleDistortion (slot, values);
                    lastSimpleDistortion[slot] = values;
                }
            }
            else if (control.type == EffectType::ModelDelay)
            {
                static constexpr std::array<RuntimeModulationDestination, 10>
                    destinations {{
                        RuntimeModulationDestination::ModelDelayLowPass,
                        RuntimeModulationDestination::ModelDelayHighPass,
                        RuntimeModulationDestination::ModelDelayInputGain,
                        RuntimeModulationDestination::ModelDelaySlew,
                        RuntimeModulationDestination::ModelDelayFeedback,
                        RuntimeModulationDestination::ModelDelayCrossover,
                        RuntimeModulationDestination::ModelDelayTone,
                        RuntimeModulationDestination::ModelDelayWidth,
                        RuntimeModulationDestination::ModelDelayMix,
                        RuntimeModulationDestination::ModelDelayDrive}};
                std::array<float, 10> values {};
                bool mixAvailable = false;
                for (std::size_t index = 0; index < values.size(); ++index)
                    values[index] = effectValue (
                        destinations[index], slot,
                        control.baseModelDelay[index], noteValues,
                        index == 8 ? &mixAvailable : nullptr);
                captureEffectMix (slot, control.type, values[8], mixAvailable);
                if (values != lastModelDelay[slot])
                {
                    processEffectsTo (frame);
                    effects->setModelDelay (slot, values);
                    lastModelDelay[slot] = values;
                }
            }
            else if (control.type == EffectType::Equalizer)
            {
                const auto gain = effectValue (
                    RuntimeModulationDestination::EqualizerGain2,
                    slot, control.baseEqualizerGain2, noteValues);
                if (gain != lastEqualizer[slot])
                {
                    processEffectsTo (frame);
                    effects->setEqualizerGain (slot, 1, gain);
                    lastEqualizer[slot] = gain;
                }
            }
            else if (control.type == EffectType::SimpleDelay)
            {
                static constexpr std::array<RuntimeModulationDestination, 6>
                    destinations {{
                        RuntimeModulationDestination::SimpleDelayTimeLeft,
                        RuntimeModulationDestination::SimpleDelayFeedbackLeft,
                        RuntimeModulationDestination::SimpleDelayWetLeft,
                        RuntimeModulationDestination::SimpleDelayTimeRight,
                        RuntimeModulationDestination::SimpleDelayFeedbackRight,
                        RuntimeModulationDestination::SimpleDelayWetRight}};
                std::array<float, 6> values {};
                std::array<bool, 2> mixAvailable {};
                for (std::size_t index = 0; index < values.size(); ++index)
                    values[index] = effectValue (
                        destinations[index], slot,
                        control.baseSimpleDelay[index], noteValues,
                        index == 2 ? &mixAvailable[0]
                        : index == 5 ? &mixAvailable[1] : nullptr);
                captureEffectMix (slot, control.type, values[2], mixAvailable[0]);
                captureEffectMix (slot, control.type, values[5], mixAvailable[1], true);
                if (values != lastSimpleDelay[slot])
                {
                    processEffectsTo (frame);
                    effects->setSimpleDelay (slot, values);
                    lastSimpleDelay[slot] = values;
                }
            }
            else if (control.type == EffectType::Phaser)
            {
                bool mixAvailable = false;
                const auto mix = effectValue (
                    RuntimeModulationDestination::PhaserMix,
                    slot, control.basePhaserMix, noteValues, &mixAvailable);
                captureEffectMix (slot, control.type, mix, mixAvailable);
                if (mix != lastPhaserMix[slot])
                {
                    processEffectsTo (frame);
                    effects->setPhaserMix (slot, mix);
                    lastPhaserMix[slot] = mix;
                }
            }
            else if (control.type == EffectType::Flanger)
            {
                bool mixAvailable = false;
                const auto mix = effectValue (
                    RuntimeModulationDestination::FlangerMix,
                    slot, control.baseFlangerMix, noteValues, &mixAvailable);
                captureEffectMix (slot, control.type, mix, mixAvailable);
                if (mix != lastFlangerMix[slot])
                {
                    processEffectsTo (frame);
                    effects->setFlangerMix (slot, mix);
                    lastFlangerMix[slot] = mix;
                }
            }
            for (std::size_t position = 0; position < control.controlCount; ++position)
            {
                const auto index = control.controls[position];
                const auto mix = index == 47 || index == 80
                    || index == 115 || index == 121;
                bool mixAvailable = false;
                const auto value = effectValue (
                    effectSlotDestination (index), slot, control.bases[index], noteValues,
                    mix ? &mixAvailable : nullptr);
                if (mix)
                    captureEffectMix (slot, control.type, value, mixAvailable);
                if (value != control.last[index])
                {
                    processEffectsTo (frame);
                    effects->setSlotControl (slot, index, value);
                    control.last[index] = value;
                }
            }
        }
        for (auto& mix : voices)
            if (mix.serial != 0)
            {
                mix.serial = 0;   // tropic (speed): the rest is set with the serial
                mix.left = mix.right = {};
            }
        // tropic (speed): a voice's shared filters and outputs go by the last source that sounds in it, so only that one
        // works them out
        std::array<std::uint32_t, 6> leads {};
        for (std::size_t i = sourceRenderCount, taken = 0; i-- > 0;)
        {
            const auto sounding = sources[sourceRenderOrder[i]].activeVoices();
            leads[i] = sounding & ~static_cast<std::uint32_t> (taken);
            taken |= sounding;
        }
        std::array<bool, 6> played {};       // tropic: FM in a loop
        for (std::size_t i = 0; i < sourceRenderCount; ++i)
        {
            const auto source = sourceRenderOrder[i];
            std::array<
                const std::array<SourceVoiceFrame, mpeVoiceCount>*, 2> fmSources {};
            for (std::size_t modulation = 0;
                 modulation < fmSources.size(); ++modulation)
            {
                const auto modulator = sourceFmModulators[source][modulation];
                if (modulator != 0
                    && configuredSources[static_cast<std::size_t> (modulator - 1)])
                {
                    // tropic: one not played yet this sample (a loop, or the source itself) as it was a sample ago
                    const auto from = static_cast<std::size_t> (modulator - 1);
                    fmSources[modulation] = played[from] ? &sourceFrames[from]
                        : sourceFeedsBack[from] ? &lastSourceFrames[from] : &noFrames;
                }
            }
            auto& frames = sourceFrames[source];
            sources[source].renderPresetFrame (
                outputModulation, hasRoutes, noteValues, fmSources, leads[i], frames);
            played[source] = true;
            if (sourceFeedsBack[source])            // tropic: FM in a loop (only what FM reads is kept)
                for (std::size_t voice = 0; voice < frames.size(); ++voice)
                {
                    auto& last = lastSourceFrames[source][voice];
                    last.serial = frames[voice].serial;
                    last.fmLeft = frames[voice].fmLeft;
                    last.fmRight = frames[voice].fmRight;
                }
            for (std::size_t voice = 0; voice < frames.size(); ++voice)
            {
                const auto& input = frames[voice];
                if (input.serial == 0)
                    continue;
                auto& mix = voices[voice];
                if ((leads[i] >> voice & 1U) != 0)
                {
                    mix.serial = input.serial;
                    mix.note = input.note;
                    mix.filterOffsets = input.filterOffsets;
                    mix.cutoffOffsets = input.cutoffOffsets;
                    mix.cutoffStarts = input.cutoffStarts;
                    mix.resonanceEnds = input.resonanceEnds;       // tropic: (fixes.py, "a resonance goes in straight lines")
                    mix.resonanceStarts = input.resonanceStarts;
                    mix.stepBegins = input.stepBegins;
                    mix.gains = input.outputGains;
                    mix.filterSendOffsets = input.filterSendOffsets;
                }
                for (std::size_t bus = 0; bus < mix.left.size(); ++bus)
                {
                    const auto gain = input.sourceSendOffsets[bus] == 0.0F
                        ? sourceSends[source][bus]
                        : std::clamp (sourceSendValues[source][bus]
                            + input.sourceSendOffsets[bus], 0.0F, 1.0F);
                    mix.left[bus] += input.left * gain;
                    mix.right[bus] += input.right * gain;
                }
            }
        }
        for (std::size_t target = 0; target < configuredSources.size(); ++target)
        {
            if (! configuredSources[target] || ringModSources[target] == target
                || ! configuredSources[ringModSources[target]])
                continue;
            for (std::size_t voice = 0; voice < voices.size(); ++voice)
            {
                const auto& carrier = sourceFrames[target][voice];
                const auto& modulator = sourceFrames[ringModSources[target]][voice];
                if (carrier.serial == 0 || modulator.serial != carrier.serial)
                    continue;
                const auto gain = 2.0F * carrier.ringModAmount;
                if (gain == 0.0F)
                    continue;
                // tropic: Studio rings the two sources before their pans and sets the product in the middle, whatever
                // either source's pan (fixes.py, "the ring's product panned once"). 0.7128 is Studio's level, read in the
                // middle and with either source panned (within 0.2 %); the pan table's middle would give 0.7071
                const auto left = gain * carrier.dry * modulator.dry * 0.7128F;
                const auto right = left;
                for (std::size_t bus = 0; bus < ringModSends.size(); ++bus)
                {
                    auto send = ringModSends[bus];
                    if (ringModRouted)
                    {
                        constexpr auto destination = RuntimeModulationDestination::RingModSend;
                        float offset = 0.0F;
                        bool routed = false;
                        for (auto position = routeGroups.begin (destination);
                             position < routeGroups.end (destination); ++position)
                        {
                            const auto& route = (*modulationRoutes)[routeGroups.route (position)];
                            if (route.destination != destination || route.parameter != bus)
                                continue;
                            routed = true;
                            bool bipolar = false;
                            const auto value = modulationSourceValue (
                                route, &noteModulation[voice], noteValues[voice], performance, bipolar);
                            offset += bipolar ? evaluateBipolarModulationRoute (route.curve, route.weight, value)
                                              : evaluateModulationRoute (route.curve, route.weight, value);
                        }
                        if (routed)
                            send = std::clamp (mixerGain (ringModSendValues[bus]) + offset, 0.0F, 1.0F);   // tropic: (fixes.py, "wires to a mixer add to its gain")
                    }
                    voices[voice].left[bus] += left * send;
                    voices[voice].right[bus] += right * send;
                }
            }
        }
        for (std::size_t voice = 0; voice < voices.size(); ++voice)
        {
            auto& mix = voices[voice];
            // tropic: Equator 1's filters ring on after the note (fixes.py, "Equator 1's filters ring on")
            const auto rings = mix.serial == 0 && oneOutput && filterRings[voice].left > 0;
            if (rings)
            {
                mix.serial = filterVoiceSerials[voice];
                mix.note = filterRings[voice].note;
                mix.gains = filterRings[voice].gains;
                mix.cutoffOffsets = filterRings[voice].cutoffOffsets;
                mix.filterOffsets = filterRings[voice].filterOffsets;
                mix.filterSendOffsets = filterRings[voice].filterSendOffsets;
            }
            if (mix.serial == 0)
                continue;
            const std::array<float, 2> filterInputsLeft {
                mix.left[0], mix.left[1]};
            const std::array<float, 2> filterInputsRight {
                mix.right[0], mix.right[1]};
            for (std::size_t filter = 0; filter < filters[voice].size(); ++filter)
            {
                if (filter == 1)
                {
                    if (filterRouting == FilterRouting::Serial)
                    {
                        mix.left[1] = mix.left[0];
                        mix.right[1] = mix.right[0];
                    }
                    else if (filterRouting == FilterRouting::Mixed)
                    {
                        mix.left[1] += mix.left[0];
                        mix.right[1] += mix.right[0];
                    }
                }
                if (auto& lane = filters[voice][filter])
                {
                    const bool begins = filterVoiceSerials[voice] != mix.serial;
                    if (begins)
                        lane->startNote (mix.note);
                    auto& offsets = mix.filterOffsets[filter];
                    offsets[0] = mix.cutoffOffsets[filter];
                    if (! oneOutput && (begins || mix.stepBegins))   // tropic: (fixes.py, "a cutoff goes in straight lines of Hz")
                        lane->leadCutoff (begins ? &mix.cutoffStarts[filter] : nullptr, offsets[0], grainStepSeconds * rate);
                    if (cutoffsMove)   // tropic: (fixes.py, "a resonance goes in straight lines")
                    {
                        auto& line = resonanceLines[voice][filter];
                        if (begins || mix.stepBegins)
                        {
                            if (begins || ! line.led)
                                line.at = begins ? mix.resonanceStarts[filter] : mix.resonanceEnds[filter];
                            line.led = true;
                            line.to = mix.resonanceEnds[filter];
                            const auto samples = grainStepSeconds * rate;
                            const auto ahead = samples / 50.0;   // two samples of 44.1 kHz (fixes.py, "a filter's lines run ahead of its sound")
                            line.left = line.at == line.to ? 0 : static_cast<int> (std::ceil (samples - ahead));
                            line.step = static_cast<float> ((line.to - line.at) / samples);
                            if (line.left > 0)
                                line.at += static_cast<float> (ahead) * line.step;
                        }
                        offsets[1] = line.at;
                        line.at = line.left > 1 ? line.at + line.step : line.to;
                        line.left -= line.left > 0 ? 1 : 0;
                    }
                    lane->modulate (offsets);
                    lane->processBlock (&mix.left[filter], &mix.right[filter], 1);
                }
            }
            if (filterRouting == FilterRouting::Serial)
            {
                mix.left[0] = mix.left[1];
                mix.right[0] = mix.right[1];
            }
            else if (filterRouting == FilterRouting::Summed)
            {
                mix.left[0] += mix.left[1];
                mix.right[0] += mix.right[1];
            }
            filterVoiceSerials[voice] = mix.serial;
            if (oneOutput)
            {
                auto& ring = filterRings[voice];
                if (! rings)
                {
                    ring.note = mix.note;
                    ring.gains = mix.gains;
                    ring.cutoffOffsets = mix.cutoffOffsets;
                    ring.filterOffsets = mix.filterOffsets;
                    ring.filterSendOffsets = mix.filterSendOffsets;
                }
                const auto loudest = std::max ({std::abs (mix.left[0]), std::abs (mix.right[0]),
                    std::abs (mix.left[1]), std::abs (mix.right[1])});
                ring.left = ! rings || loudest > 1.0e-4F
                    ? static_cast<int> (0.05 * rate) : ring.left - 1;
            }
            const auto outputs = filterRouting == FilterRouting::Serial || filterRouting == FilterRouting::Summed
                ? 1 : filterSends.size();
            for (std::size_t filter = 0;
                 filter < filterInputGains.size(); ++filter)
            {
                mix.left[outputStart + 2] +=
                    filterInputsLeft[filter] * filterInputGains[filter];
                mix.right[outputStart + 2] +=
                    filterInputsRight[filter] * filterInputGains[filter];
            }
            for (std::size_t bus = 0; bus < outputBuses.size(); ++bus)
            {
                for (std::size_t filter = 0; filter < outputs; ++filter)
                {
                    // tropic: a wire adds to the gain itself, past the knob's law (fixes.py, "wires to a mixer add to its gain")
                    const auto gain = std::clamp (filterSends[filter][bus] + mix.filterSendOffsets[filter][bus], 0.0F, 1.0F);
                    mix.left[outputStart + bus] += mix.left[filter] * gain;
                    mix.right[outputStart + bus] += mix.right[filter] * gain;
                }
                outputBuses[bus].left[frame] += mix.left[outputStart + bus] * mix.gains[bus];
                outputBuses[bus].right[frame] += mix.right[outputStart + bus] * mix.gains[bus];
            }
        }
        advanceModulation (performance, noteValues, globalMacroOffsets);
        if (frame + 1 == frameCount)
        {
            stagedDestination = {};
            stagedDestination.effectMixes = effectMixes;
            // The marker follows the newest voice that renders, so a released voice keeps it until it ends.
            std::size_t newest = voices.size();
            for (std::size_t voice = 0; voice < voices.size(); ++voice)
                if (voices[voice].serial != 0
                    && (newest == voices.size() || voices[voice].serial > voices[newest].serial))
                    newest = voice;
            if (newest < voices.size())
            {
                if (filterCutoffRouted[0] && filters[newest][0])
                    stagedDestination.filter1Cutoff = filters[newest][0]->cutoffPosition();
                if (filterCutoffRouted[1] && filters[newest][1])
                    stagedDestination.filter2Cutoff = filters[newest][1]->cutoffPosition();
                if (filterResonanceRouted[0] && filters[newest][0])
                    stagedDestination.filter1Resonance = filters[newest][0]->resonancePosition();
                if (filterResonanceRouted[1] && filters[newest][1])
                    stagedDestination.filter2Resonance = filters[newest][1]->resonancePosition();
                if (filterDriveRouted[0] && filters[newest][0])
                    stagedDestination.filter1Drive = filters[newest][0]->drivePosition();
                if (filterDriveRouted[1] && filters[newest][1])
                    stagedDestination.filter2Drive = filters[newest][1]->drivePosition();
                for (std::size_t source = 0; source < sources.size(); ++source)
                {
                    const auto& frame = sourceFrames[source][newest];
                    if (! sourceActive (source) || ! frame.sourceRendered
                        || frame.serial != voices[newest].serial)
                        continue;
                    if (sourceFilterCutoffRouted[source] && sourceFilterCutoffEnabled[source])
                    {
                        ++liveSourceCutoffReads_;
                        stagedDestination.sourceFilterCutoffs[source]
                            = sources[source].presetFilterCutoff (newest);
                    }
                    if (sourceFilterResonanceRouted[source] && sourceFilterCutoffEnabled[source])
                    {
                        ++liveSourceResonanceReads_;
                        stagedDestination.sourceFilterResonances[source]
                            = sources[source].presetFilterResonance (newest);
                    }
                    if (sourceFilterDriveRouted[source] && sourceFilterCutoffEnabled[source])
                    {
                        ++liveSourceDriveReads_;
                        stagedDestination.sourceFilterDrives[source]
                            = sources[source].presetFilterDrive (newest);
                    }
                    if (sourceLevelRouted[source])
                    {
                        ++liveSourceLevelReads_;
                        stagedDestination.sourceLevels[source]
                            = sources[source].presetLevelPosition (newest);
                    }
                    if (sourcePanRouted[source])
                    {
                        ++liveSourcePanReads_;
                        stagedDestination.sourcePans[source]
                            = sources[source].presetPanPosition (newest);
                    }
                    if (sourceWavetablePositionRouted[source]
                        && sourceWavetableAvailable[source])
                    {
                        ++liveSourceWavetablePositionReads_;
                        stagedDestination.sourceWavetablePositions[source]
                            = sources[source].presetWavetablePosition (newest);
                    }
                    if (sourceWavetableSymmetryRouted[source]
                        && sourceWavetableAvailable[source])
                    {
                        ++liveSourceWavetableSymmetryReads_;
                        stagedDestination.sourceWavetableSymmetries[source]
                            = sources[source].presetWavetableSymmetry (newest);
                    }
                }
                if (stagedDestination.filter1Cutoff || stagedDestination.filter2Cutoff
                    || stagedDestination.filter1Resonance || stagedDestination.filter2Resonance
                    || stagedDestination.filter1Drive || stagedDestination.filter2Drive
                    || std::any_of (
                        stagedDestination.sourceFilterCutoffs.begin(),
                        stagedDestination.sourceFilterCutoffs.end(),
                        [] (const std::optional<float>& value) { return value.has_value(); })
                    || std::any_of (
                        stagedDestination.sourceFilterResonances.begin(),
                        stagedDestination.sourceFilterResonances.end(),
                        [] (const std::optional<float>& value) { return value.has_value(); })
                    || std::any_of (
                        stagedDestination.sourceFilterDrives.begin(),
                        stagedDestination.sourceFilterDrives.end(),
                        [] (const std::optional<float>& value) { return value.has_value(); })
                    || std::any_of (
                        stagedDestination.sourceLevels.begin(),
                        stagedDestination.sourceLevels.end(),
                        [] (const std::optional<float>& value) { return value.has_value(); })
                    || std::any_of (
                        stagedDestination.sourcePans.begin(),
                        stagedDestination.sourcePans.end(),
                        [] (const std::optional<float>& value) { return value.has_value(); })
                    || std::any_of (
                        stagedDestination.sourceWavetablePositions.begin(),
                        stagedDestination.sourceWavetablePositions.end(),
                        [] (const std::optional<float>& value) { return value.has_value(); })
                    || std::any_of (
                        stagedDestination.sourceWavetableSymmetries.begin(),
                        stagedDestination.sourceWavetableSymmetries.end(),
                        [] (const std::optional<float>& value) { return value.has_value(); }))
                    stagedDestination.voiceSerial = voices[newest].serial;
            }
        }
        std::array<bool, mpeVoiceCount> rendered {};
        for (std::size_t voice = 0; voice < voices.size(); ++voice)
            if (voices[voice].serial != 0)
                rendered[voice] = true;
        for (std::size_t voice = 0; voice < noteModulation.size(); ++voice)
            if (noteModulation[voice].release && ! rendered[voice])
                noteModulation[voice] = {};
    }

    processEffectsTo (frameCount);

    const auto masterNormalized = std::isfinite (performance.master)
        ? std::clamp (performance.master, 0.0F, 1.0F)
        : 1.0F;
    const auto master = performance.masterEnabled
        ? 2.0F * mixerGain (masterNormalized) : 1.0F;
    const auto outputGain = presetGain * master;
    for (std::size_t frame = 0; frame < frameCount; ++frame)
    {
        output.left[frame] *= outputGain;
        output.right[frame] *= outputGain;
    }
    performanceFrame += frameCount;
}
} // namespace solstice::synth
