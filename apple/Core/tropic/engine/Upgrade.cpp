#include "Preset.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <initializer_list>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace solstice::preset
{

bool UpgradeResult::valid() const
{
    return document && diagnostics.empty();
}

namespace
{

bool isSupportedOlderVersion(std::string_view version)
{
    static constexpr std::array<std::string_view, 5> supported = {
        "2.0.6",
        "2.0.7",
        "2.0.8",
        "2.0.9",
        "2.0.10",
    };
    return std::find(supported.begin(), supported.end(), version) != supported.end();
}

std::string detectNewline(const std::string& bytes, std::size_t offset)
{
    const std::size_t cr = bytes.find("\r\n", offset);
    const std::size_t lf = bytes.find('\n', offset);
    if (cr != std::string::npos && (lf == std::string::npos || cr == lf - 1))
        return "\r\n";
    return "\n";
}

std::size_t rootInsertionOffset(const std::string& bytes)
{
    const std::size_t close = bytes.rfind("</EQUATOR_PRESET>");
    if (close == std::string::npos)
        return std::string::npos;
    std::size_t line = close;
    while (line > 0 && bytes[line - 1] != '\r' && bytes[line - 1] != '\n')
        --line;
    return line;
}

std::string detectBlockIndent(const PresetDocument& document)
{
    const std::string& bytes = *document.bytes();
    if (!document.blocks().empty())
    {
        const std::size_t start = document.blocks().front().span.start;
        std::size_t lineStart = start;
        while (lineStart > 0 && bytes[lineStart - 1] != '\r' && bytes[lineStart - 1] != '\n')
            --lineStart;
        const std::string indent = bytes.substr(lineStart, start - lineStart);
        if (indent.find_first_not_of(" \t") == std::string::npos)
            return indent;
    }
    return "  ";
}

std::size_t findTagEnd(const std::string& bytes, std::size_t start)
{
    bool quoted = false;
    for (std::size_t cursor = start + 1; cursor < bytes.size(); ++cursor)
    {
        const char character = bytes[cursor];
        if (character == '"')
            quoted = !quoted;
        else if (character == '>' && !quoted)
            return cursor + 1;
    }
    return std::string::npos;
}

std::size_t tagAttributeInsertOffset(const std::string& bytes, std::size_t tagEnd)
{
    std::size_t cursor = tagEnd - 1;
    while (cursor > 0 && (bytes[cursor - 1] == ' ' || bytes[cursor - 1] == '\t'
        || bytes[cursor - 1] == '\r' || bytes[cursor - 1] == '\n'))
        --cursor;
    if (cursor > 0 && bytes[cursor - 1] == '/')
        --cursor;
    return cursor;
}

std::size_t findRootTagStart(const std::string& bytes)
{
    std::size_t cursor = 0;
    while (cursor < bytes.size())
    {
        const std::size_t start = bytes.find("<EQUATOR_PRESET", cursor);
        if (start == std::string::npos)
            return std::string::npos;
        const std::size_t after = start + std::string_view("<EQUATOR_PRESET").size();
        if (after < bytes.size() && (bytes[after] == ' ' || bytes[after] == '\t'
            || bytes[after] == '\r' || bytes[after] == '\n' || bytes[after] == '>'
            || bytes[after] == '/'))
            return start;
        cursor = after;
    }
    return std::string::npos;
}

void appendEffectSlotFixes(const std::string& bytes, std::size_t chainStart, std::size_t chainEnd,
    std::vector<Edit>& edits)
{
    std::size_t cursor = chainStart;
    while (cursor < chainEnd)
    {
        const std::size_t start = bytes.find("<EFFECT_SLOT", cursor);
        if (start == std::string::npos || start >= chainEnd)
            break;
        const std::size_t tagEnd = findTagEnd(bytes, start);
        if (tagEnd == std::string::npos || tagEnd > chainEnd)
            break;

        const std::string_view tag(bytes.data() + start, tagEnd - start);
        const bool hasCategoryId = tag.find(" categoryId=\"") != std::string_view::npos;
        const bool hasModified = tag.find(" modified=\"") != std::string_view::npos;
        if (!hasCategoryId || !hasModified)
        {
            std::string addition;
            if (!hasCategoryId)
                addition += " categoryId=\"0\"";
            if (!hasModified)
                addition += " modified=\"0\"";
            const std::size_t insertAt = tagAttributeInsertOffset(bytes, tagEnd);
            edits.push_back({insertAt, insertAt, std::move(addition), "EFFECT_SLOT.attributes", ""});
        }
        cursor = tagEnd;
    }
}

std::string defaultMultiModInstanceBlock(std::string_view name, const std::string& indent,
    const std::string& lineEnd)
{
    std::string out;
    out += indent + "<" + std::string(name) + ">" + lineEnd;
    out += indent + "  <CURVE_STATE>" + lineEnd;
    out += indent + "    <NODE x=\"0.0\" y=\"0.0\" coef=\"0.0\"/>" + lineEnd;
    out += indent + "    <NODE x=\"0.5\" y=\"1.0\" coef=\"0.0\"/>" + lineEnd;
    out += indent + "    <NODE x=\"1.0\" y=\"0.0\"/>" + lineEnd;
    out += indent + "  </CURVE_STATE>" + lineEnd;
    out += indent + "</" + std::string(name) + ">" + lineEnd;
    return out;
}

std::string defaultMultiModBlock(const std::string& indent, const std::string& lineEnd)
{
    std::string out;
    out += indent + "<MULTI_MOD>" + lineEnd;
    out += indent + "  <MM_INSTANCE1 uuid=\"2c3242cb5f0c4330afde27ec6bf0a906\" modified=\"0\"/>" + lineEnd;
    out += indent + "  <MM_INSTANCE2 uuid=\"2c3242cb5f0c4330afde27ec6bf0a906\" modified=\"0\"/>" + lineEnd;
    out += indent + "</MULTI_MOD>" + lineEnd;
    return out;
}

bool hasBlock(const PresetDocument& document, std::string_view name)
{
    return std::any_of(document.blocks().begin(), document.blocks().end(),
        [name](const TopLevelBlock& block) { return block.name == name; });
}

bool hasParameter(const PresetDocument& document, std::string_view id)
{
    return std::any_of(document.parameters().begin(), document.parameters().end(),
        [id](const ParameterRecord& param) { return param.id == id; });
}

bool allowedMathDuplicate(std::string_view version, std::string_view id)
{
    constexpr std::string_view prefix = "Math ";
    if (id.size() <= prefix.size() + 1U
        || id.substr(0, prefix.size()) != prefix
        || id[prefix.size()] < '1' || id[prefix.size()] > '4'
        || id[prefix.size() + 1U] != ' ')
        return false;
    const std::string_view suffix = id.substr(prefix.size() + 2U);
    if (suffix == "Quantise Resolution")
        return version == "2.0.6" || version == "2.0.9";
    if (version != "2.0.9" || id[prefix.size()] != '1')
        return false;
    return suffix == "Mode" || suffix == "Lag Amount" || suffix == "Source 1 Amount";
}

bool allowedSamplerDuplicate(std::string_view version, std::string_view id)
{
    return version == "2.0.9"
        && (id == "Source 3 Sampler Start Offset"
            || id == "Source 4 Sampler Start Offset");
}

bool removableRecord(const std::string& bytes, const ParameterRecord& record)
{
    if (record.tagSpan.start < record.span.start || record.tagSpan.end > record.span.end)
        return false;
    for (std::size_t index = record.span.start; index < record.span.end; ++index)
    {
        if (index >= record.tagSpan.start && index < record.tagSpan.end)
            continue;
        const char value = bytes[index];
        if (value != ' ' && value != '\t' && value != '\r' && value != '\n')
            return false;
    }
    return true;
}

std::optional<ByteSpan> removableTagLine(
    const std::string& bytes, const ByteSpan& tag, std::string_view expected)
{
    if (tag.end <= tag.start || bytes.substr(tag.start, tag.end - tag.start) != expected)
        return std::nullopt;
    std::size_t start = tag.start;
    while (start > 0 && bytes[start - 1] != '\r' && bytes[start - 1] != '\n')
        --start;
    std::size_t end = tag.end;
    if (end < bytes.size() && bytes[end] == '\r')
        ++end;
    if (end < bytes.size() && bytes[end] == '\n')
        ++end;
    for (std::size_t index = start; index < end; ++index)
    {
        if (index >= tag.start && index < tag.end)
            continue;
        const char value = bytes[index];
        if (value != ' ' && value != '\t' && value != '\r' && value != '\n')
            return std::nullopt;
    }
    return ByteSpan {start, end};
}

std::optional<double> parameterNumber(
    const PresetDocument& document, std::string_view id)
{
    const auto found = std::find_if(document.parameters().begin(), document.parameters().end(),
        [id](const ParameterRecord& parameter) { return parameter.id == id; });
    return found == document.parameters().end()
        ? std::nullopt
        : parseStoredNumber(found->value.value);
}

std::optional<std::pair<std::size_t, std::string_view>> numberedRest(
    std::string_view id, std::string_view prefix, std::size_t minimum, std::size_t maximum)
{
    if (id.substr(0, prefix.size()) != prefix)
        return std::nullopt;
    const std::size_t space = id.find(' ', prefix.size());
    if (space == std::string_view::npos || space == prefix.size())
        return std::nullopt;
    const std::string_view number = id.substr(prefix.size(), space - prefix.size());
    std::size_t value = 0;
    if (number.size() > 2U || (number.size() == 2U && number.front() == '0'))
        return std::nullopt;
    for (const char character : number)
    {
        if (character < '0' || character > '9')
            return std::nullopt;
        value = value * 10U + static_cast<std::size_t>(character - '0');
    }
    if (value < minimum || value > maximum)
        return std::nullopt;
    return std::pair<std::size_t, std::string_view> {space, id.substr(space)};
}

template<std::size_t Count>
std::string_view mappedSuffix(
    std::string_view suffix,
    const std::array<std::pair<std::string_view, std::string_view>, Count>& aliases)
{
    const auto found = std::find_if(aliases.begin(), aliases.end(),
        [suffix](const auto& alias) { return alias.first == suffix; });
    return found == aliases.end() ? std::string_view {} : found->second;
}

std::string compatibilityId(std::string_view version, std::string_view id)
{
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 7> sourceSettings {{
        {" Oscillator Pulse Width", " Wavetable Pulse Width"},
        {" Oscillator Detune", " Wavetable Detune"},
        {" Oscillator Symmetry", " Wavetable Symmetry"},
        {" Oscillator Stereo Spread", " Wavetable Stereo Spread"},
        {" Oscillator Unison", " Wavetable Unison"},
        {" Oscillator Wavetable Position", " Wavetable Position"},
        {" Oscillator Wavetable Morph", " Wavetable Morph"},
    }};
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 2> chorusSettings {{
        {"Chorus Wet", "Chorus Dry / Wet"},
        {"Chorus Width", "Chorus Stereo Width"},
    }};
    // tropic: older names Studio Player renames too, which the tables here leave out (fixes.py, "older effect names")
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 19> olderEffectSettings {{
        {"Bitcrusher Blend", "Bitcrusher Dry / Wet"},
        {"Delay Left Feedback", "Simple Delay Left Feedback"},
        {"Delay Left Wet", "Simple Delay Left Wet"},
        {"Delay Right Feedback", "Simple Delay Right Feedback"},
        {"Delay Right Wet", "Simple Delay Right Wet"},
        {"Flanger Mix", "Flanger Dry / Wet"},
        {"Flanger Spread", "Flanger Stereo Width"},
        {"Phaser Mix", "Phaser Dry / Wet"},
        {"Granular Delay Density", "Grain Delay Density"},
        {"Granular Delay Detune", "Grain Delay Detune"},
        {"Granular Delay Dry", "Grain Delay Dry"},
        {"Granular Delay Feedback", "Grain Delay Feedback"},
        {"Granular Delay Pitch", "Grain Delay Pitch"},
        {"Granular Delay Rate", "Grain Delay Rate"},
        {"Granular Delay Spread", "Grain Delay Spread"},
        {"Granular Delay Tilt", "Grain Delay Tilt"},
        {"Granular Delay Time", "Grain Delay Time"},
        {"Granular Delay Wet", "Grain Delay Wet"},
        {"Granular Delay Width", "Grain Delay Width"},
    }};
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 12> delaySettings {{
        {"Delay2 Drive", "Model Delay Drive"},
        {"Delay2 Feedback", "Model Delay Feedback"},
        {"Delay2 HPF Frequency", "Model Delay HPF Frequency"},
        {"Delay2 Input Gain", "Model Delay Input Gain"},
        {"Delay2 LPF Frequency", "Model Delay LPF Frequency"},
        {"Delay2 Mix", "Model Delay Dry / Wet"},
        {"Delay2 Model", "Model Delay Model"},
        {"Delay2 Ping Pong Enabled", "Model Delay Ping Pong Enabled"},
        {"Delay2 Slew", "Model Delay Slew"},
        {"Delay2 Tone", "Model Delay Tone"},
        {"Delay2 Width", "Model Delay Width"},
        {"Delay2 XFeedback", "Model Delay Crossover"},
    }};
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 7> distortionSettings {{
        {"Distortion Bass", "Simple Distortion Bass"},
        {"Distortion Bite", "Simple Distortion Bite"},
        {"Distortion Blend", "Simple Distortion Dry / Wet"},
        {"Distortion Drive", "Simple Distortion Drive"},
        {"Distortion Fuzz", "Simple Distortion Fuzz"},
        {"Distortion Level", "Simple Distortion Level"},
        {"Distortion Tone", "Simple Distortion Tone"},
    }};
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 7> modelDistortionSettings {{
        {"Distortion 2 Drive", "Model Distortion Drive"},
        {"Distortion 2 High Cut", "Model Distortion High Cut"},
        {"Distortion 2 Input Gain", "Model Distortion Input Gain"},
        {"Distortion 2 Kind", "Model Distortion Kind"},
        {"Distortion 2 Low Cut", "Model Distortion Low Cut"},
        {"Distortion 2 Mix", "Model Distortion Dry / Wet"},
        {"Distortion 2 Output Gain", "Model Distortion Output Gain"},
    }};
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 4> roomReverbSettings {{
        {"Reverb Damping", "Room Reverb Damping"},
        {"Reverb Pre Delay", "Room Reverb Delay"},
        {"Reverb Size", "Room Reverb Size"},
        {"Reverb Wet", "Room Reverb Dry / Wet"},
    }};
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 10> bigReverbSettings {{
        {"Reverb2 Room Size", "Big Reverb Room Size"},
        {"Reverb2 Decay", "Big Reverb Decay"},
        {"Reverb2 Density", "Big Reverb Density"},
        {"Reverb2 Damping Gain", "Big Reverb Damping Gain"},
        {"Reverb2 Damping Frequency", "Big Reverb Damping Frequency"},
        {"Reverb2 Pre Delay", "Big Reverb Pre Delay"},
        {"Reverb2 Early Gain", "Big Reverb Early Gain"},
        {"Reverb2 Late Gain", "Big Reverb Late Gain"},
        {"Reverb2 Stereo Width", "Big Reverb Stereo Width"},
        {"Reverb2 Mix", "Big Reverb Dry / Wet"},
    }};
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 1> compressorSettings {{
        {"Compressor Mix", "Compressor Dry / Wet"},
    }};
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 6> mathSettings {{
        {"Mode", "Mode"},
        {"Quantise Resolution", "Quantise Resolution"},
        {"Source 1 Amount", "Source 1 Amount"},
        {"Source 2 Amount", "Source 2 Amount"},
        {"Scale Factor", "Scale Factor"},
        {"Lag Amount", "Lag Amount"},
    }};

    if (version == "2.0.6" || version == "2.0.7" || version == "2.0.8")
    {
        if (const auto source = numberedRest(id, "Source ", 1, 6))
        {
            for (const auto& [older, current] : sourceSettings)
                if (source->second == older)
                    return std::string(id.substr(0, source->first)) + std::string(current);
        }
        if (const auto effect = numberedRest(id, "Effect ", 1, 12))
        {
            const auto setting = effect->second.substr(1);
            const auto select = [&] (const auto& aliases)
            {
                const auto current = mappedSuffix(setting, aliases);
                return current.empty() ? std::string {}
                    : std::string(id.substr(0, effect->first)) + " " + std::string(current);
            };
            if (auto current = select(chorusSettings); !current.empty())
                return current;
            if (auto current = select(delaySettings); !current.empty())
                return current;
            if (auto current = select(modelDistortionSettings); !current.empty())
                return current;
            if (auto current = select(distortionSettings); !current.empty())
                return current;
            if (auto current = select(roomReverbSettings); !current.empty())
                return current;
            if (auto current = select(bigReverbSettings); !current.empty())
                return current;
            if (auto current = select(compressorSettings); !current.empty())
                return current;
            if (auto current = select(olderEffectSettings); !current.empty())   // tropic: as above
                return current;
        }
    }
    if (version == "2.0.6" || version == "2.0.7" || version == "2.0.8"
        || version == "2.0.9")
    {
        if (const auto math = numberedRest(id, "Modifier ", 1, 4))
        {
            const auto suffix = math->second.substr(1);
            if (mappedSuffix(suffix, mathSettings).empty())
                return {};
            constexpr std::string_view prefix = "Modifier ";
            return "Math " + std::string(id.substr(
                prefix.size(), math->first - prefix.size()))
                + std::string(math->second);
        }
    }
    return {};
}

std::vector<std::pair<std::string, std::string>> compatibilityDefaults(
    std::string_view version, std::size_t slot, double type)
{
    if (version != "2.0.6" && version != "2.0.7")
        return {};
    const std::string prefix = "Effect " + std::to_string(slot) + " ";
    const auto settings = [&prefix](
        std::initializer_list<std::pair<std::string_view, std::string_view>> entries)
    {
        std::vector<std::pair<std::string, std::string>> result;
        for (const auto& [name, value] : entries)
            result.emplace_back(prefix + std::string(name), value);
        return result;
    };
    if (type == 2.0)
        return settings({
            {"Simple Distortion Bite", "0.0"},
            {"Simple Distortion Drive", "0.5"},
            {"Simple Distortion Fuzz", "0.6"},
            {"Simple Distortion Level", "0.2"},
        });
    if (type == 4.0)
        return settings({{"Chorus Dry / Wet", "0.5"}});
    if (type == 6.0)
        return settings({
            {"Model Delay Slew", "0.0"},
            {"Model Delay Tone", "0.1"},
            {"Model Delay Width", "0.0"},
        });
    if (type == 8.0)
        return settings({
            {"Room Reverb Damping", "0.5"},
            {"Room Reverb Delay", "0.0"},
            {"Room Reverb Size", "0.5"},
            {"Room Reverb Dry / Wet", "0.5"},
        });
    if (type == 9.0)
        return settings({
            {"Big Reverb Decay", "0.5"},
            {"Big Reverb Density", "0.5"},
            {"Big Reverb Damping Gain", "0.5"},
            {"Big Reverb Damping Frequency", "0.5"},
            {"Big Reverb Pre Delay", "0.5"},
            {"Big Reverb Early Gain", "0.5"},
            {"Big Reverb Late Gain", "0.5"},
            {"Big Reverb Stereo Width", "0.5"},
            {"Big Reverb Dry / Wet", "0.5"},
        });
    if (type == 11.0)
        return settings({{"Compressor Dry / Wet", "0.5"}});
    if (type == 12.0)
        return settings({
            {"Model Distortion Drive", "0.1"},
            {"Model Distortion Input Gain", "1.0"},
            {"Model Distortion Kind", "0.0"},
            {"Model Distortion Dry / Wet", "0.5"},
            {"Model Distortion Output Gain", "0.7"},
        });
    return {};
}

UpgradeResult failure(std::string code, std::string message, std::size_t offset = 0)
{
    return {nullptr, {{std::move(code), std::move(message), offset}}};
}

} // namespace

bool canUpgradeTo2011(const PresetDocument& document)
{
    return upgradeTo2011(document).valid();
}

UpgradeResult upgradeTo2011(const PresetDocument& document)
{
    if (!document.bytes())
        return failure("missing-document", "Source document has no bytes.");

    const std::string& version = document.version().value;
    if (!isSupportedOlderVersion(version))
    {
        return failure("unsupported-version",
            "Preset version is not supported for upgrade to 2.0.11.",
            document.version().valueSpan.start);
    }

    if ((document.version().valueSpan.start == 0 && document.version().valueSpan.end == 0)
        || (document.uuid().valueSpan.start == 0 && document.uuid().valueSpan.end == 0)
        || (document.tags().valueSpan.start == 0 && document.tags().valueSpan.end == 0))
    {
        return failure("missing-root-attribute",
            "Root must include version, uuid, and tags attributes.");
    }

    const std::string& bytes = *document.bytes();
    std::vector<Edit> edits;
    std::map<std::string, std::vector<const ParameterRecord*>> records;
    for (const auto& parameter : document.parameters())
        records[parameter.id].push_back(&parameter);
    std::set<std::size_t> repairedDuplicates;
    std::set<std::size_t> repairedNumbers;
    std::set<std::string> checkedDuplicates;
    for (const auto& record : document.parameters())
    {
        if (!checkedDuplicates.insert(record.id).second)
            continue;
        const auto& matching = records.at(record.id);
        if (matching.size() < 2U)
            continue;
        const bool mathPair = allowedMathDuplicate(version, record.id);
        const bool samplerPair = allowedSamplerDuplicate(version, record.id);
        if (matching.size() != 2U || (!mathPair && !samplerPair))
            return failure("duplicate-param",
                "A repeated PARAM id is not allowed in this format.",
                matching[1]->idSpan.start);
        for (const auto* parameter : matching)
        {
            if (parameter->attributeCount != 2U)
                return failure("invalid-param",
                    "A repeated compatibility record must contain only id and value.",
                    parameter->tagSpan.start);
            if (!parseStoredNumber(parameter->value.value).has_value())
                return failure("invalid-number",
                    "A repeated compatibility record has an invalid stored number.",
                    parameter->value.valueSpan.start);
            repairedNumbers.insert(parameter->value.valueSpan.start);
        }
        if (samplerPair
            && parseStoredNumber(matching.front()->value.value)
                != parseStoredNumber(matching.back()->value.value))
            return failure("duplicate-param",
                "A repeated sampler offset pair has different values.",
                matching.back()->idSpan.start);
        if (!removableRecord(bytes, *matching.front()))
            return failure("unsupported-structure",
                "A repeated compatibility record cannot be removed without changing unknown bytes.",
                matching.front()->tagSpan.start);
        edits.push_back({
            matching.front()->span.start,
            matching.front()->span.end,
            "",
            "EQUATOR_PRESET.duplicate." + record.id,
            bytes.substr(matching.front()->span.start,
                matching.front()->span.end - matching.front()->span.start),
        });
        repairedDuplicates.insert(matching.back()->idSpan.start);
    }

    const auto emptyReplacement = [](std::string_view id)
        -> std::optional<std::pair<std::size_t, std::string_view>>
    {
        if (id == "Effect 1 Chorus Speed")
            return std::pair {std::size_t {1}, std::string_view {"0.300000011920929"}};
        if (id == "Effect 1 Chorus Stereo Width")
            return std::pair {std::size_t {1}, std::string_view {"0.5"}};
        if (id == "Effect 6 Enabled")
            return std::pair {std::size_t {6}, std::string_view {"0.0"}};
        if (id == "Effect 10 Grain Delay Feedback")
            return std::pair {std::size_t {10}, std::string_view {"0.1500000059604645"}};
        return std::nullopt;
    };
    if (version == "2.0.9")
    {
        for (const auto& parameter : document.parameters())
        {
            if (!parameter.value.value.empty())
                continue;
            const auto replacement = emptyReplacement(parameter.id);
            if (!replacement)
                return failure("invalid-number",
                    "An empty PARAM value has no compatibility default.",
                    parameter.value.valueSpan.start);
            if (parameter.attributeCount != 2U)
                return failure("invalid-param",
                    "An empty compatibility field must contain only id and value.",
                    parameter.tagSpan.start);
            const auto& [slot, token] = *replacement;
            const auto type = parameterNumber(
                document, "Effect " + std::to_string(slot) + " Type");
            const double requiredType = slot == 1 ? 4.0
                : slot == 6 ? 0.0
                : 7.0;
            if (!type || *type != requiredType)
                return failure("invalid-number",
                    "The empty PARAM value does not match its required effect type.",
                    parameter.value.valueSpan.start);
            edits.push_back({
                parameter.value.valueSpan.start,
                parameter.value.valueSpan.end,
                std::string(token),
                "EQUATOR_PRESET.default." + parameter.id,
                "",
            });
            repairedNumbers.insert(parameter.value.valueSpan.start);
        }
    }

    for (const Diagnostic& item : document.diagnostics())
    {
        if (item.code == "invalid-version"
            || item.code == "missing-root-attribute"
            || item.code == "invalid-effect-slot"
            || item.code == "missing-block")
            continue;
        if (item.code == "duplicate-param" && repairedDuplicates.count(item.offset))
            continue;
        if (item.code == "invalid-number" && repairedNumbers.count(item.offset))
            continue;
        return {nullptr, {item}};
    }

    const TopLevelBlock* effectChainBlock = nullptr;
    const TopLevelBlock* redundantEffectChain = nullptr;
    std::size_t effectChainCount = 0;
    for (const TopLevelBlock& block : document.blocks())
    {
        if (block.name == "EFFECT_CHAIN")
        {
            ++effectChainCount;
            if (bytes.substr(block.span.start, block.span.end - block.span.start)
                == "<EFFECT_CHAIN/>")
                redundantEffectChain = &block;
            else
                effectChainBlock = &block;
        }
    }
    std::optional<ByteSpan> redundantEffectLine;
    if (effectChainCount == 2 && effectChainBlock && redundantEffectChain
        && version == "2.0.9"
        && redundantEffectChain->span.start >= effectChainBlock->span.end)
        redundantEffectLine = removableTagLine(
            bytes, redundantEffectChain->span, "<EFFECT_CHAIN/>");
    if (effectChainBlock == nullptr
        || (effectChainCount != 1 && !redundantEffectLine))
    {
        return failure("unsupported-structure",
            "Preset must contain exactly one EFFECT_CHAIN block.");
    }

    const bool allowMissingMultiMod = version == "2.0.6";
    std::set<std::string_view> allowedMissingBlocks;
    if (allowMissingMultiMod)
        allowedMissingBlocks = {"MM_INSTANCE1", "MM_INSTANCE2", "MULTI_MOD"};

    for (const Diagnostic& item : document.diagnostics())
    {
        if (item.code != "missing-block")
            continue;
        bool allowed = false;
        for (std::string_view name : allowedMissingBlocks)
        {
            if (item.message.find(name) != std::string::npos)
            {
                allowed = true;
                break;
            }
        }
        if (!allowed)
            return {nullptr, {item}};
    }

    const std::size_t tailOffset = rootInsertionOffset(bytes);
    if (tailOffset == std::string::npos)
        return failure("unbalanced-root", "EQUATOR_PRESET closing tag is missing.");

    // 1. Upgrade root version attribute to 2.0.11.
    edits.push_back({
        document.version().valueSpan.start,
        document.version().valueSpan.end,
        "2.0.11",
        "EQUATOR_PRESET.version",
        version,
    });

    // 2. Insert description="" on root tag when missing.
    if (document.description().valueSpan.start == 0 && document.description().valueSpan.end == 0)
    {
        const std::size_t rootStart = findRootTagStart(bytes);
        if (rootStart == std::string::npos)
            return failure("missing-root", "EQUATOR_PRESET opening tag is missing.");
        const std::size_t rootEnd = findTagEnd(bytes, rootStart);
        if (rootEnd == std::string::npos)
            return failure("malformed-tag", "EQUATOR_PRESET opening tag is malformed.", rootStart);
        const std::size_t insertAt = tagAttributeInsertOffset(bytes, rootEnd);
        edits.push_back({insertAt, insertAt, " description=\"\"", "EQUATOR_PRESET.description", ""});
    }

    // 3. Complete missing categoryId and modified attributes on EFFECT_SLOT tags.
    appendEffectSlotFixes(bytes, effectChainBlock->span.start, effectChainBlock->span.end, edits);

    // 4. Insert missing 2.0.6 multi-mod blocks and missing Effects Bypass parameter.
    const std::string lineEnd = detectNewline(bytes, tailOffset);
    const std::string indent = detectBlockIndent(document);
    std::string tailInsertions;
    if (redundantEffectLine)
        edits.push_back({
            redundantEffectLine->start,
            redundantEffectLine->end,
            "",
            "EFFECT_CHAIN.redundant",
            bytes.substr(redundantEffectLine->start,
                redundantEffectLine->end - redundantEffectLine->start),
        });
    if (allowMissingMultiMod)
    {
        if (!hasBlock(document, "MM_INSTANCE1"))
            tailInsertions += defaultMultiModInstanceBlock("MM_INSTANCE1", indent, lineEnd);
        if (!hasBlock(document, "MM_INSTANCE2"))
            tailInsertions += defaultMultiModInstanceBlock("MM_INSTANCE2", indent, lineEnd);
        if (!hasBlock(document, "MULTI_MOD"))
            tailInsertions += defaultMultiModBlock(indent, lineEnd);
    }
    if (!hasParameter(document, "Effects Bypass"))
        tailInsertions += indent + "<PARAM id=\"Effects Bypass\" value=\"0.0\"/>" + lineEnd;

    // 5. Copy each legacy field to its 2.0.11 ID. Current IDs take priority, and all
    // source tags stay unchanged.
    std::set<std::string> copiedIds;
    for (const ParameterRecord& param : document.parameters())
    {
        std::string id = compatibilityId(version, param.id);
        if (id.empty() || hasParameter(document, id) || !copiedIds.insert(id).second)
            continue;
        const ByteSpan& value = param.value.valueSpan;
        auto token = bytes.substr(value.start, value.end - value.start);
        if (id.find(" Wavetable Unison") != std::string::npos)
        {
            // tropic: the older control counts one to five voices, and so does a saved preset's newer one (fixes.py,
            // "the older presets' unison"); Solstice made 4/9 of it here
            const auto unison = parseStoredNumber(param.value.value);
            if (!unison)
                return failure("invalid-number", "Oscillator Unison is not a number.", value.start);
            char converted[32];
            const auto result = std::to_chars(converted, converted + sizeof(converted),
                std::clamp(*unison, 0.0, 1.0), std::chars_format::fixed, 12);
            token.assign(converted, result.ptr);
        }
        tailInsertions += indent + "<PARAM id=\"" + id + "\" value=\""
            + token + "\"/>" + lineEnd;
    }
    // tropic: before 2.0.10 a grain's position counted double; Studio makes it, up to the end, and the wires to it into
    // today's as it opens the preset (fixes.py, "the older presets' grain position")
    if (version != "2.0.10")
    {
        const auto twice = [&](const ByteSpan& span, const std::string& stored, double most, std::string name)
        {
            const auto number = parseStoredNumber(stored);
            if (!number || *number == 0.0)
                return;
            char converted[64];
            const auto result = std::to_chars(converted, converted + sizeof(converted),
                std::clamp(2.0 * *number, -most, most), std::chars_format::fixed, 12);
            edits.push_back({span.start, span.end, std::string(converted, result.ptr), std::move(name), stored});
        };
        for (const ParameterRecord& param : document.parameters())
            if (const auto rest = numberedRest(param.id, "Source ", 1, 6);
                rest && rest->second == " Granular Position")
                twice(param.value.valueSpan, param.value.value, 1.0, "EQUATOR_PRESET.converted." + param.id);
        for (const auto& route : document.connections())
            if (const std::string_view to = route.destination;
                to.size() == 11U && to.substr(0, 7) == "Source " && to.substr(8) == ":16")
                twice(route.weight.valueSpan, route.weight.value, 2.0, "MODMATRIX.converted." + route.destination);
    }
    for (std::size_t slot = 1; slot <= 12; ++slot)
    {
        const auto type = parameterNumber(document, "Effect " + std::to_string(slot) + " Type");
        if (!type)
            continue;
        for (const auto& replacement : compatibilityDefaults(version, slot, *type))
        {
            if (hasParameter(document, replacement.first)
                || copiedIds.find(replacement.first) != copiedIds.end())
                continue;
            tailInsertions += indent + "<PARAM id=\"" + replacement.first + "\" value=\""
                + replacement.second + "\"/>" + lineEnd;
        }
    }

    if (!tailInsertions.empty())
        edits.push_back({tailOffset, tailOffset, std::move(tailInsertions), "EQUATOR_PRESET.defaults", ""});

    auto parsed = apply(document, {document.revision(), std::move(edits)});
    if (!parsed.valid())
        return {nullptr, std::move(parsed.diagnostics)};

    return {std::move(parsed.document), {}};
}

} // namespace solstice::preset
