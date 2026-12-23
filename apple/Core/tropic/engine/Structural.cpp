#include "Preset.h"

#include <algorithm>
#include <tuple>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace solstice::preset
{
namespace
{

#include "StructuralDefaults.inc"
#include "RouteIndexes.inc"

bool provenEffectRoute(std::optional<EffectType> type, std::string_view index)
{
    if (!type || index.empty() || index.find_first_not_of("0123456789") != std::string_view::npos
        || (index.size() > 1 && index.front() == '0') || index.size() > 4)
        return false;
    const std::size_t value = static_cast<std::size_t>(std::stoul(std::string(index)));
    return std::any_of(std::begin(provenEffectRoutes), std::end(provenEffectRoutes),
        [&](const ProvenEffectRoute& route) {
            return route.type == static_cast<int>(*type) && route.index == value;
        });
}

bool provenRoute(std::string_view destination)
{
    return std::any_of(std::begin(provenRoutes), std::end(provenRoutes),
        [destination](const ProvenRoute& route) {
            return route.destination == destination;
        });
}

Diagnostic blocked(std::string message, std::size_t offset = 0)
{
    return {"blocked-plan", std::move(message), offset};
}

Diagnostic missing(std::string message, std::size_t offset = 0)
{
    return {"missing-field", std::move(message), offset};
}

bool validNumber(std::string_view token)
{
    if (token.empty())
        return false;
    std::size_t cursor = token.front() == '-' ? 1 : 0;
    if (cursor == token.size())
        return false;
    bool integer = false;
    while (cursor < token.size() && token[cursor] >= '0' && token[cursor] <= '9')
    {
        integer = true;
        ++cursor;
    }
    if (cursor < token.size() && token[cursor] == '.')
    {
        ++cursor;
        const std::size_t fraction = cursor;
        while (cursor < token.size() && token[cursor] >= '0' && token[cursor] <= '9')
            ++cursor;
        if (cursor == fraction)
            return false;
    }
    return integer && cursor == token.size();
}

std::optional<long double> number(std::string_view token)
{
    if (!validNumber(token))
        return std::nullopt;
    char* end = nullptr;
    std::string copy(token);
    const long double value = std::strtold(copy.c_str(), &end);
    if (end != copy.c_str() + copy.size() || !std::isfinite(value))
        return std::nullopt;
    return value;
}

std::optional<double> storedNumber(std::string_view token)
{
    return preset::parseStoredNumber(token);
}

bool validText(const std::string& text)
{
    return text.find_first_of("\"&<\r\n") == std::string::npos
        && text.find('\0') == std::string::npos;
}

bool validInstrumentUuid(const std::string& value)
{
    if (value.size() != 36)
        return false;
    for (std::size_t index = 0; index < value.size(); ++index)
    {
        if (index == 8 || index == 13 || index == 18 || index == 23)
        {
            if (value[index] != '-')
                return false;
        }
        else if (!((value[index] >= '0' && value[index] <= '9')
            || (value[index] >= 'a' && value[index] <= 'f')))
            return false;
    }
    return true;
}

Edit replacement(const PresetDocument& document, ByteSpan span, std::string value, std::string field)
{
    return {
        span.start,
        span.end,
        std::move(value),
        std::move(field),
        document.bytes()->substr(span.start, span.end - span.start),
    };
}

Edit attributeReplacement(const PresetDocument& document, const AttributeValue& value,
    std::string replacementValue, std::string field)
{
    return replacement(document, value.valueSpan, std::move(replacementValue), std::move(field));
}

PlanResult plan(const PresetDocument& document, std::vector<Edit> edits,
    std::vector<PlanResult::Warning> warnings = {})
{
    std::sort(edits.begin(), edits.end(), [](const Edit& left, const Edit& right) {
        if (left.start != right.start)
            return left.start < right.start;
        return left.end < right.end;
    });
    return {{document.revision(), std::move(edits)}, {}, std::move(warnings)};
}

const ParameterRecord* parameter(const PresetDocument& document, const std::string& id)
{
    const auto found = std::find_if(document.parameters().begin(), document.parameters().end(),
        [&id](const ParameterRecord& item) { return item.id == id; });
    return found == document.parameters().end() ? nullptr : &*found;
}

std::vector<const ParameterRecord*> parametersWithPrefix(
    const PresetDocument& document, const std::string& prefix)
{
    std::vector<const ParameterRecord*> result;
    for (const auto& item : document.parameters())
        if (item.id.compare(0, prefix.size(), prefix) == 0)
            result.push_back(&item);
    return result;
}

std::string raw(const PresetDocument& document, ByteSpan span)
{
    return document.bytes()->substr(span.start, span.end - span.start);
}

bool ownedLineRecord(std::string_view line, std::string_view tag)
{
    const std::size_t start = line.find(tag);
    const std::size_t end = line.rfind('>');
    if (start == std::string_view::npos || end == std::string_view::npos
        || line.substr(0, start).find_first_not_of(" \t\r\n") != std::string_view::npos
        || line.substr(end + 1).find_first_not_of(" \t\r\n") != std::string_view::npos)
        return false;
    return line.find('<', start + 1) == std::string_view::npos
        && line.find('\n') != std::string_view::npos
        && (tag != "<PARAM" || std::count(line.begin(), line.end(), '=') == 2)
        && (tag != "<NODE" || std::count(line.begin(), line.end(), '=') == 2);
}

std::string newline(const std::string& bytes, std::size_t offset)
{
    const std::size_t cr = bytes.find("\r\n", offset);
    const std::size_t lf = bytes.find('\n', offset);
    if (cr != std::string::npos && (lf == std::string::npos || cr == lf - 1))
        return "\r\n";
    return "\n";
}

std::size_t rootInsertion(const std::string& bytes)
{
    const std::size_t close = bytes.rfind("</EQUATOR_PRESET>");
    if (close == std::string::npos)
        return std::string::npos;
    std::size_t line = close;
    while (line > 0 && bytes[line - 1] != '\r' && bytes[line - 1] != '\n')
        --line;
    return line;
}

std::size_t lineStart(const std::string& bytes, std::size_t offset)
{
    std::size_t start = offset;
    while (start > 0 && bytes[start - 1] != '\r' && bytes[start - 1] != '\n')
        --start;
    return start;
}

std::optional<std::string> standaloneLineIndent(
    const std::string& bytes, std::size_t tagStart, std::string_view expected)
{
    const std::size_t start = lineStart(bytes, tagStart);
    std::size_t end = bytes.find('\n', tagStart);
    if (end == std::string::npos)
        end = bytes.size();
    std::size_t contentEnd = end;
    if (contentEnd > start && bytes[contentEnd - 1] == '\r')
        --contentEnd;
    const std::string_view line(bytes.data() + start, contentEnd - start);
    if (line.size() < expected.size() + tagStart - start
        || line.compare(tagStart - start, expected.size(), expected) != 0)
        return std::nullopt;
    const std::string_view prefix = line.substr(0, tagStart - start);
    const std::string_view suffix = line.substr(tagStart - start + expected.size());
    if (prefix.find_first_not_of(" \t") != std::string_view::npos
        || suffix.find_first_not_of(" \t") != std::string_view::npos)
        return std::nullopt;
    return std::string(prefix);
}

std::optional<std::string> parameterInsertionIndent(
    const std::string& bytes, std::size_t insertion)
{
    std::size_t end = insertion;
    while (end > 0 && (bytes[end - 1] == '\r' || bytes[end - 1] == '\n'
        || bytes[end - 1] == ' ' || bytes[end - 1] == '\t'))
        --end;
    if (end == 0)
        return std::nullopt;
    const std::size_t start = lineStart(bytes, end - 1);
    const std::string_view line(bytes.data() + start, end - start);
    const std::size_t tag = line.find('<');
    if (tag == std::string_view::npos
        || line.find('<', tag + 1) != std::string_view::npos
        || line.substr(0, tag).find_first_not_of(" \t") != std::string_view::npos)
        return std::nullopt;
    const std::string_view record = line.substr(tag);
    if (record.substr(0, 6) != "<PARAM"
        || record.size() < 4 || record.substr(record.size() - 2) != "/>"
        || std::count(record.begin(), record.end(), '=') != 2
        || record.find(" id=\"") == std::string_view::npos
        || record.find(" value=\"") == std::string_view::npos)
        return std::nullopt;
    return std::string(line.substr(0, tag));
}

std::string parameterLines(const PresetDocument& document, const std::string& prefix,
    const ParameterDefault* defaults, std::size_t count, const std::string& lineIndent)
{
    const std::string lineEnd = newline(*document.bytes(), rootInsertion(*document.bytes()));
    std::string output;
    for (std::size_t index = 0; index < count; ++index)
        output += lineIndent + "<PARAM id=\"" + prefix + defaults[index].name
            + "\" value=\"" + defaults[index].value + "\"/>" + lineEnd;
    return output;
}

std::pair<const ParameterDefault*, std::size_t> effectDefaults(EffectType type)
{
    switch (type)
    {
    case EffectType::Bitcrusher: return {effectDefaults1, std::size(effectDefaults1)};
    case EffectType::SimpleDist: return {effectDefaults2, std::size(effectDefaults2)};
    case EffectType::Eq: return {effectDefaults3, std::size(effectDefaults3)};
    case EffectType::Chorus: return {effectDefaults4, std::size(effectDefaults4)};
    case EffectType::SimpleDelay: return {effectDefaults5, std::size(effectDefaults5)};
    case EffectType::ModelDelay: return {effectDefaults6, std::size(effectDefaults6)};
    case EffectType::GrainDelay: return {effectDefaults7, std::size(effectDefaults7)};
    case EffectType::RoomReverb: return {effectDefaults8, std::size(effectDefaults8)};
    case EffectType::BigReverb: return {effectDefaults9, std::size(effectDefaults9)};
    case EffectType::Filter: return {effectDefaults10, std::size(effectDefaults10)};
    case EffectType::Compressor: return {effectDefaults11, std::size(effectDefaults11)};
    case EffectType::ModelDist: return {effectDefaults12, std::size(effectDefaults12)};
    case EffectType::Flanger: return {effectDefaults13, std::size(effectDefaults13)};
    case EffectType::Phaser: return {effectDefaults14, std::size(effectDefaults14)};
    case EffectType::NoiseGate: return {effectDefaults15, std::size(effectDefaults15)};
    case EffectType::UtilityGain: return {effectDefaults16, std::size(effectDefaults16)};
    case EffectType::Empty:
        return {nullptr, 0};
    }
    return {nullptr, 0};
}

std::string effectPrefix(std::size_t slot)
{
    return "Effect " + std::to_string(slot) + " ";
}

std::optional<EffectType> parsedEffectType(const PresetDocument& document, std::size_t slot)
{
    const auto* type = parameter(document, effectPrefix(slot) + "Type");
    if (!type)
        return std::nullopt;
    const auto value = storedNumber(type->value.value);
    if (!value || *value < 0 || *value > 16 || std::floor(*value) != *value)
        return std::nullopt;
    return static_cast<EffectType>(static_cast<int>(*value));
}

bool effectSetting(std::size_t slot, EffectType type,
    const ParameterRecord& record)
{
    const auto [defaults, count] = effectDefaults(type);
    const std::string prefix = effectPrefix(slot);
    for (std::size_t index = 0; index < count; ++index)
        if (record.id == prefix + defaults[index].name)
            return true;
    return false;
}

void appendAttributeEdit(std::vector<Edit>& edits, const PresetDocument& document,
    const AttributeValue& value, std::string replacement, std::string field)
{
    if (value.value != replacement)
        edits.push_back(attributeReplacement(document, value, std::move(replacement), std::move(field)));
}

void appendEffectChainModified(std::vector<Edit>& edits, const PresetDocument& document)
{
    if (document.effectChain()->modified)
    {
        appendAttributeEdit(edits, document, *document.effectChain()->modified, "1",
            "EFFECT_CHAIN.modified");
        return;
    }
    const std::string opening = raw(document, document.effectChain()->span);
    std::string replacementText = opening;
    replacementText.insert(replacementText.size() - 1, " modified=\"1\"");
    edits.push_back(replacement(document, document.effectChain()->span,
        std::move(replacementText), "EFFECT_CHAIN.modified"));
}

using DestinationRank = std::tuple<std::size_t, std::size_t, std::size_t>;

std::optional<DestinationRank> destinationRank(std::string_view destination)
{
    const auto colon = destination.find(':');
    if (colon == std::string_view::npos)
        return std::nullopt;
    const auto indexValue = number(destination.substr(colon + 1));
    if (!indexValue
        || *indexValue < 0 || std::floor(*indexValue) != *indexValue)
        return std::nullopt;
    const std::size_t index = static_cast<std::size_t>(*indexValue);
    const std::string_view group = destination.substr(0, colon);
    if (group == "Amp Envelope")
        return std::tuple<std::size_t, std::size_t, std::size_t>{0, 0, index};
    if (group == "Envelope 2")
        return std::tuple<std::size_t, std::size_t, std::size_t>{1, 0, index};
    if (group == "LFO 2")
        return std::tuple<std::size_t, std::size_t, std::size_t>{2, 0, index};
    if (group == "Math 1")
        return std::tuple<std::size_t, std::size_t, std::size_t>{3, 0, index};
    if (group == "Multi-mod 1")
        return std::tuple<std::size_t, std::size_t, std::size_t>{4, 0, index};
    if (group == "Source 1 Filter")
        return std::tuple<std::size_t, std::size_t, std::size_t>{8, 0, index};
    if (group == "Source 1 Mixer Gain")
        return std::tuple<std::size_t, std::size_t, std::size_t>{9, 0, index};
    if (group.compare(0, 7, "Source ") == 0)
    {
        const auto source = number(group.substr(7));
        if (source && *source >= 1 && *source <= 6 && std::floor(*source) == *source)
            return std::tuple<std::size_t, std::size_t, std::size_t>{
                5, static_cast<std::size_t>(*source), index};
        return std::nullopt;
    }
    if (group == "Filter 1")
        return std::tuple<std::size_t, std::size_t, std::size_t>{6, 0, index};
    if (group == "Filter 2")
        return std::tuple<std::size_t, std::size_t, std::size_t>{7, 0, index};
    if (group == "Ring Modulator Mixer Gain")
        return std::tuple<std::size_t, std::size_t, std::size_t>{10, 0, index};
    if (group == "Filter 1 Mixer Gain")
        return std::tuple<std::size_t, std::size_t, std::size_t>{11, 0, index};
    if (group.compare(0, 7, "Effect ") == 0)
    {
        const auto slot = number(group.substr(7));
        if (slot && *slot >= 1 && *slot <= 12 && std::floor(*slot) == *slot)
            return std::tuple<std::size_t, std::size_t, std::size_t>{
                12, static_cast<std::size_t>(*slot), index};
        return std::nullopt;
    }
    if (group == "Output Mixer Gain")
        return std::tuple<std::size_t, std::size_t, std::size_t>{13, 0, index};
    if (group == "FX Routing Gain")
        return std::tuple<std::size_t, std::size_t, std::size_t>{14, 0, index};
    return std::nullopt;
}

bool routePairExists(const PresetDocument& document, const std::string& source,
    const std::string& destination)
{
    return std::any_of(document.connections().begin(), document.connections().end(),
        [&](const ModMatrixConnection& connection) {
            return connection.source == source && connection.destination == destination;
        });
}

PlanResult::Warning missingDestinationWarning(
    const PresetDocument& document, std::function<bool(const ModMatrixConnection&)> missing)
{
    std::vector<std::string> routes;
    for (const auto& connection : document.connections())
        if (missing(connection))
            routes.push_back(connection.source + " -> " + connection.destination);
    return {
        "missing-destination",
        "The change leaves routes without an existing destination setting.",
        std::move(routes),
    };
}

bool knownConnection(const PresetDocument& document, const ModMatrixConnection& connection,
    bool anyNodeCount = false)
{
    const std::string text = raw(document, connection.span);
    const std::size_t openStart = text.find('<');
    const std::size_t openEnd = text.find('>');
    if (openStart == std::string::npos || openEnd == std::string::npos
        || text.substr(0, openStart).find_first_not_of(" \t\r\n") != std::string::npos
        || text.compare(openStart, std::string("<CONNECTION").size(), "<CONNECTION") != 0)
        return false;
    const std::string_view openTag(text.data(), openEnd + 1);
    if (std::count(openTag.begin(), openTag.end(), '=') != 3
        || openTag.find(" source=\"") == std::string_view::npos
        || openTag.find(" dest=\"") == std::string_view::npos
        || openTag.find(" weight=\"") == std::string_view::npos)
        return false;
    std::size_t cursor = openEnd + 1;
    std::size_t nodeCount = 0;
    std::size_t curveOpen = 0;
    std::size_t curveClose = 0;
    while (cursor < text.size())
    {
        const std::size_t start = text.find('<', cursor);
        if (start == std::string::npos)
            break;
        const std::size_t end = text.find('>', start);
        if (end == std::string::npos)
            return false;
        if (text.substr(cursor, start - cursor).find_first_not_of(" \t\r\n")
            != std::string::npos)
            return false;
        const std::string_view tag(text.data() + start, end - start + 1);
        std::size_t nameStart = 1;
        const bool closing = nameStart < tag.size() && tag[nameStart] == '/';
        if (closing)
            ++nameStart;
        std::size_t nameEnd = nameStart;
        while (nameEnd < tag.size() && tag[nameEnd] != ' ' && tag[nameEnd] != '/' && tag[nameEnd] != '>')
            ++nameEnd;
        const std::string_view name = tag.substr(nameStart, nameEnd - nameStart);
        const std::size_t attributes = static_cast<std::size_t>(
            std::count(tag.begin(), tag.end(), '='));
        if (name == "CURVE_STATE")
        {
            if (closing)
                ++curveClose;
            else
                ++curveOpen;
            if (attributes != 0)
                return false;
        }
        else if (name == "NODE" && !closing)
        {
            ++nodeCount;
            if ((attributes != 2 && attributes != 3)
                || tag.find(" x=\"") == std::string_view::npos
                || tag.find(" y=\"") == std::string_view::npos
                || (attributes == 3 && tag.find(" coef=\"") == std::string_view::npos))
                return false;
        }
        else if (name != "CONNECTION" || !closing)
            return false;
        cursor = end + 1;
    }
    return text.substr(cursor).find_first_not_of(" \t\r\n") == std::string::npos
        && ((curveOpen == 1 && curveClose == 1 && (nodeCount == 2 || (anyNodeCount && nodeCount > 2)))
            || (curveOpen == 1 && nodeCount == 0 && text.find("<CURVE_STATE/>") != std::string::npos));
}

std::string withDestination(const PresetDocument& document,
    const ModMatrixConnection& connection, const std::string& destination)
{
    std::string result = raw(document, connection.span);
    const std::size_t start = connection.destinationAttribute.valueSpan.start - connection.span.start;
    result.replace(start, connection.destination.size(), destination);
    return result;
}

std::size_t modMatrixClose(const PresetDocument& document)
{
    const auto block = std::find_if(document.blocks().begin(), document.blocks().end(),
        [](const TopLevelBlock& item) { return item.name == "MODMATRIX"; });
    if (block == document.blocks().end())
        return std::string::npos;
    const std::size_t close = document.bytes()->rfind("</MODMATRIX>", block->span.end);
    if (close == std::string::npos)
        return std::string::npos;
    std::size_t line = close;
    while (line > 0 && (*document.bytes())[line - 1] != '\r' && (*document.bytes())[line - 1] != '\n')
        --line;
    return line;
}

std::size_t routeInsertionPoint(const PresetDocument& document,
    DestinationRank rank,
    const std::set<const ModMatrixConnection*>& removed = {})
{
    std::size_t afterSame = std::string::npos;
    for (const auto& connection : document.connections())
    {
        if (removed.find(&connection) != removed.end())
            continue;
        const auto current = destinationRank(connection.destination);
        if (!current)
            return std::string::npos;
        if (*current > rank)
            return connection.span.start;
        if (*current == rank)
            afterSame = connection.span.end;
    }
    return afterSame != std::string::npos ? afterSame : modMatrixClose(document);
}

std::string nativeRoute(const PresetDocument& document, const std::string& source,
    const std::string& destination, const std::string& weight)
{
    const std::string lineEnd = newline(*document.bytes(), document.connections().empty()
        ? 0
        : document.connections().front().span.start);
    std::string outer = "    ";
    std::string inner = "      ";
    std::string nodeIndent = "        ";
    if (!document.connections().empty())
    {
        const std::string sample = raw(document, document.connections().front().span);
        const std::size_t open = sample.find("<CONNECTION");
        outer = sample.substr(0, open);
        std::istringstream lines(sample);
        std::string line;
        while (std::getline(lines, line))
        {
            if (line.find("<CURVE_STATE") != std::string::npos)
                inner = line.substr(0, line.find('<'));
            if (line.find("<NODE") != std::string::npos)
                nodeIndent = line.substr(0, line.find('<'));
        }
    }
    return outer + "<CONNECTION source=\"" + source + "\" dest=\"" + destination
        + "\" weight=\"" + weight + "\">" + lineEnd
        + inner + "<CURVE_STATE>" + lineEnd
        + nodeIndent + "<NODE x=\"0.0\" y=\"0.0\" coef=\"0.0\"/>" + lineEnd
        + nodeIndent + "<NODE x=\"1.0\" y=\"1.0\" coef=\"0.0\"/>" + lineEnd
        + inner + "</CURVE_STATE>" + lineEnd
        + outer + "</CONNECTION>" + lineEnd;
}

std::optional<Diagnostic> appendRouteMoves(std::vector<Edit>& edits, const PresetDocument& document,
    const std::map<std::size_t, std::size_t>& slotMap)
{
    std::set<const ModMatrixConnection*> moved;
    std::vector<std::pair<DestinationRank,
        std::pair<std::size_t, std::string>>> insertions;
    for (const auto& connection : document.connections())
    {
        const auto colon = connection.destination.find(':');
        if (connection.destination.compare(0, 7, "Effect ") != 0
            || colon == std::string::npos)
            continue;
        const auto slotValue = number(std::string_view(connection.destination).substr(7, colon - 7));
        if (!slotValue || std::floor(*slotValue) != *slotValue)
            continue;
        const auto mapped = slotMap.find(static_cast<std::size_t>(*slotValue));
        if (mapped == slotMap.end())
            continue;
        const auto type = parsedEffectType(document, static_cast<std::size_t>(*slotValue));
        const std::string index = connection.destination.substr(colon + 1);
        if (!provenEffectRoute(type, index))
            return blocked("A moved effect has a route with an unproven setting index.");
        const std::string destination = "Effect " + std::to_string(mapped->second)
            + connection.destination.substr(colon);
        moved.insert(&connection);
        insertions.push_back({
            *destinationRank(destination),
            {connection.span.start, withDestination(document, connection, destination)},
        });
        edits.push_back(replacement(document, connection.span, "",
            "MODMATRIX.effect." + std::to_string(static_cast<std::size_t>(*slotValue)) + ".move"));
    }
    std::sort(insertions.begin(), insertions.end(), [](const auto& left, const auto& right) {
        if (left.first != right.first)
            return left.first < right.first;
        return left.second.first < right.second.first;
    });
    std::map<std::size_t, std::vector<std::string>> groups;
    for (const auto& insertion : insertions)
    {
        const std::size_t offset = routeInsertionPoint(document, insertion.first, moved);
        if (offset == std::string::npos)
            return blocked("The route order contains an unproven destination.");
        groups[offset].push_back(insertion.second.second);
    }
    for (auto& [offset, records] : groups)
    {
        std::string text;
        for (const auto& record : records)
            text += record;
        edits.push_back(replacement(document, {offset, offset}, std::move(text), "MODMATRIX.effect-route.move"));
    }
    return std::nullopt;
}

} // namespace

std::vector<EffectSetting> effectSettings(EffectType type)
{
    // The ranges come from test-data/equator2-2.0.11/evidence/vst3-effect-readback. Other settings are 0 to 1.
    struct Range
    {
        std::string_view name;
        double minimum;
        double maximum;
        double step;
    };
    static constexpr Range ranges[] = {
        {"EQ Gain 1", -1.0, 1.0, 0.0}, {"EQ Gain 2", -1.0, 1.0, 0.0}, {"EQ Gain 3", -1.0, 1.0, 0.0},
        {"EQ Gain 4", -1.0, 1.0, 0.0}, {"EQ Gain 5", -1.0, 1.0, 0.0}, {"Filter Comb Mix", -1.0, 1.0, 0.0},
        {"Filter Comb Feedback", -1.0, 1.0, 0.0}, {"Utility Pan", -1.0, 1.0, 0.0},
        {"Delay BPM Sync Enabled", 0.0, 1.0, 1.0}, {"LR Delay Link Enabled", 0.0, 1.0, 1.0},
        {"Model Delay Ping Pong Enabled", 0.0, 1.0, 1.0}, {"Filter Tone Enabled", 0.0, 1.0, 1.0},
        {"Filter Tone Post Mode Enabled", 0.0, 1.0, 1.0}, {"Flanger Mode", 0.0, 1.0, 1.0},
        {"Phaser Sync", 0.0, 1.0, 1.0}, {"Phaser Feedback", 0.0, 1.0, 1.0},
        {"Utility Phase Shift L", 0.0, 1.0, 1.0}, {"Utility Phase Shift R", 0.0, 1.0, 1.0},
        {"Model Delay Model", 0.0, 2.0, 1.0}, {"Phaser Stages", 0.0, 3.0, 1.0},
        {"Utility Output Config", 0.0, 3.0, 1.0}, {"Filter Type", 0.0, 14.0, 1.0},
        {"Model Distortion Kind", 0.0, 24.0, 1.0},
    };
    const auto [defaults, count] = effectDefaults(type);
    std::vector<EffectSetting> result;
    for (std::size_t index = 0; index < count; ++index)
    {
        EffectSetting setting { defaults[index].name, defaults[index].value };
        for (const auto& range : ranges)
            if (range.name == setting.name)
            {
                setting.minimum = range.minimum;
                setting.maximum = range.maximum;
                setting.step = range.step;
            }
        result.push_back(std::move(setting));
    }
    return result;
}

PlanResult planEffectType(const PresetDocument& document, std::size_t slot, EffectType type)
{
    if (slot < 1 || slot > 12 || document.effectSlots().size() != 12 || !document.effectChain())
        return {{}, {blocked("Effect slot or EFFECT_CHAIN data is not in the supported grammar.")}};
    const auto current = parsedEffectType(document, slot);
    const auto* typeParam = parameter(document, effectPrefix(slot) + "Type");
    const auto* enabled = parameter(document, effectPrefix(slot) + "Enabled");
    if (!current || !typeParam || !enabled)
        return {{}, {missing("The effect type or power record is missing.")}};
    if (*current == type)
        return plan(document, {});

    std::vector<Edit> edits;
    appendAttributeEdit(edits, document, typeParam->value,
        std::to_string(static_cast<int>(type)) + ".0", "Effect." + std::to_string(slot) + ".type");
    appendAttributeEdit(edits, document, enabled->value,
        type == EffectType::Empty ? "0.0" : "1.0", "Effect." + std::to_string(slot) + ".enabled");

    const auto slotRecord = std::find_if(document.effectSlots().begin(), document.effectSlots().end(),
        [slot](const EffectSlot& item) { return item.index == slot - 1; });
    if (slotRecord == document.effectSlots().end())
        return {{}, {missing("The effect slot tag is missing.")}};
    appendAttributeEdit(edits, document, slotRecord->categoryId,
        std::to_string(static_cast<int>(type)), "Effect." + std::to_string(slot) + ".category");
    appendAttributeEdit(edits, document, slotRecord->modified, "1",
        "Effect." + std::to_string(slot) + ".modified");
    appendEffectChainModified(edits, document);

    const std::string prefix = effectPrefix(slot);
    for (const auto& record : document.parameters())
    {
        if (record.id == prefix + "Type" || record.id == prefix + "Enabled")
            continue;
        if (effectSetting(slot, *current, record))
        {
            if (!ownedLineRecord(raw(document, record.span), "<PARAM"))
                return {{}, {blocked("An old effect setting shares its line with unknown bytes.")}};
            edits.push_back(replacement(document, record.span, "",
                "PARAM." + record.id + ".remove"));
        }
    }
    const std::string routePrefix = "Effect " + std::to_string(slot) + ":";
    PlanResult::Warning routeWarning = missingDestinationWarning(document,
        [&routePrefix](const ModMatrixConnection& connection) {
            return connection.destination.compare(0, routePrefix.size(), routePrefix) == 0;
        });

    if (type != EffectType::Empty)
    {
        const auto [defaults, count] = effectDefaults(type);
        const std::size_t insertion = rootInsertion(*document.bytes());
        if (insertion == std::string::npos)
            return {{}, {blocked("The root close tag is missing.")}};
        const std::size_t close = document.bytes()->rfind("</EQUATOR_PRESET>");
        if (!standaloneLineIndent(
            *document.bytes(), close, "</EQUATOR_PRESET>"))
            return {{}, {blocked("The root close tag shares its line with unknown bytes.")}};
        const auto indent = parameterInsertionIndent(
            *document.bytes(), insertion);
        if (!indent)
            return {{}, {blocked("The parameter insertion has unknown indentation.")}};
        edits.push_back(replacement(document, {insertion, insertion},
            parameterLines(document, prefix, defaults, count, *indent),
            "PARAM.effect.defaults"));
    }
    std::vector<PlanResult::Warning> warnings;
    if (!routeWarning.fields.empty())
        warnings.push_back(std::move(routeWarning));
    return plan(document, std::move(edits), std::move(warnings));
}

PlanResult planEffectMove(const PresetDocument& document, std::size_t fromSlot, std::size_t toSlot)
{
    if (fromSlot < 1 || fromSlot > 12 || toSlot < 1 || toSlot > 12
        || document.effectSlots().size() != 12)
        return {{}, {blocked("Effect slot numbers must be from 1 to 12.")}};
    if (fromSlot == toSlot)
        return plan(document, {});
    const auto fromType = parsedEffectType(document, fromSlot);
    const auto toType = parsedEffectType(document, toSlot);
    const auto* fromEnabled = parameter(document, effectPrefix(fromSlot) + "Enabled");
    const auto* toEnabled = parameter(document, effectPrefix(toSlot) + "Enabled");
    if (!fromType || !toType || !fromEnabled || !toEnabled || *fromType == EffectType::Empty)
        return {{}, {missing("The move requires two valid slots and a loaded source effect.")}};
    const auto fromSlotRecord = std::find_if(document.effectSlots().begin(), document.effectSlots().end(),
        [fromSlot](const EffectSlot& item) { return item.index == fromSlot - 1; });
    const auto toSlotRecord = std::find_if(document.effectSlots().begin(), document.effectSlots().end(),
        [toSlot](const EffectSlot& item) { return item.index == toSlot - 1; });
    if (fromSlotRecord == document.effectSlots().end() || toSlotRecord == document.effectSlots().end())
        return {{}, {missing("The effect slot tag is missing.")}};

    std::vector<Edit> edits;
    const auto* fromTypeRecord = parameter(document, effectPrefix(fromSlot) + "Type");
    const auto* toTypeRecord = parameter(document, effectPrefix(toSlot) + "Type");
    if (!fromTypeRecord || !toTypeRecord)
        return {{}, {missing("The effect type record is missing.")}};
    appendAttributeEdit(edits, document, fromTypeRecord->value, toTypeRecord->value.value,
        "Effect." + std::to_string(fromSlot) + ".type");
    appendAttributeEdit(edits, document, toTypeRecord->value, fromTypeRecord->value.value,
        "Effect." + std::to_string(toSlot) + ".type");
    appendAttributeEdit(edits, document, fromEnabled->value, toEnabled->value.value,
        "Effect." + std::to_string(fromSlot) + ".enabled");
    appendAttributeEdit(edits, document, toEnabled->value, fromEnabled->value.value,
        "Effect." + std::to_string(toSlot) + ".enabled");
    appendAttributeEdit(edits, document, fromSlotRecord->categoryId, toSlotRecord->categoryId.value,
        "Effect." + std::to_string(fromSlot) + ".category");
    appendAttributeEdit(edits, document, toSlotRecord->categoryId, fromSlotRecord->categoryId.value,
        "Effect." + std::to_string(toSlot) + ".category");
    appendAttributeEdit(edits, document, fromSlotRecord->modified,
        toType == EffectType::Empty ? "0" : toSlotRecord->modified.value,
        "Effect." + std::to_string(fromSlot) + ".modified");
    appendAttributeEdit(edits, document, toSlotRecord->modified, "1",
        "Effect." + std::to_string(toSlot) + ".modified");
    if (!document.effectChain())
        return {{}, {missing("The EFFECT_CHAIN tag is missing.")}};
    appendEffectChainModified(edits, document);

    const std::map<std::size_t, std::size_t> slotMap = {{fromSlot, toSlot}, {toSlot, fromSlot}};
    std::map<std::size_t, std::vector<const ParameterRecord*>> settings;
    for (std::size_t source : {fromSlot, toSlot})
    {
        for (const auto* record : parametersWithPrefix(document, effectPrefix(source)))
        {
            if (record->id == effectPrefix(source) + "Type"
                || record->id == effectPrefix(source) + "Enabled")
                continue;
            const auto type = parsedEffectType(document, source);
            if (!type || !effectSetting(source, *type, *record))
                continue;
            if (!ownedLineRecord(raw(document, record->span), "<PARAM"))
                return {{}, {blocked("An effect setting shares its line with unknown bytes.")}};
            settings[slotMap.at(source)].push_back(record);
            edits.push_back(replacement(document, record->span, "", "PARAM.effect.move"));
        }
    }
    std::string appended;
    for (const auto& [target, records] : settings)
    {
        for (const auto* record : records)
        {
            std::string text = raw(document, record->span);
            const std::string oldPrefix = "Effect " + std::to_string(slotMap.at(target)) + " ";
            const std::size_t prefixOffset = text.find(oldPrefix);
            if (prefixOffset == std::string::npos)
                return {{}, {blocked("An effect setting ID cannot be moved without changing unknown bytes.")}};
            text.replace(prefixOffset, oldPrefix.size(), effectPrefix(target));
            appended += text;
        }
    }
    if (!appended.empty())
    {
        const std::size_t insertion = rootInsertion(*document.bytes());
        if (insertion == std::string::npos)
            return {{}, {blocked("The root close tag is missing.")}};
        edits.push_back(replacement(document, {insertion, insertion}, std::move(appended),
            "PARAM.effect.move.append"));
    }
    if (const auto routeError = appendRouteMoves(edits, document, slotMap))
        return {{}, {*routeError}};
    return plan(document, std::move(edits));
}

PlanResult planModMatrixAdd(const PresetDocument& document, std::string source, std::string destination,
    std::string weight)
{
    if (!validText(source) || !validText(destination) || source.find(':') == std::string::npos)
        return {{}, {{"invalid-metadata", "Route source and destination use quoted route text."}}};
    const auto weightValue = number(weight);
    if (!weightValue || *weightValue < -2.0L || *weightValue > 2.0L)
        return {{}, {{"invalid-number", "The route weight must be a number from -2 to 2."}}};
    const auto rank = destinationRank(destination);
    if (!rank)
        return {{}, {blocked("The destination \"" + destination + "\" is not proven in structural fixtures.")}};
    if (destination.compare(0, 7, "Effect ") == 0)
    {
        const std::size_t colon = destination.find(':');
        const auto slotValue = number(std::string_view(destination).substr(7, colon - 7));
        if (!slotValue || std::floor(*slotValue) != *slotValue)
            return {{}, {blocked("The effect route slot is invalid.")}};
        const std::size_t slot = static_cast<std::size_t>(*slotValue);
        const auto type = parsedEffectType(document, slot);
        const std::string index = destination.substr(colon + 1);
        if (!provenEffectRoute(type, index))
            return {{}, {blocked("The effect route index is not proven for the effect type in slot "
                + std::to_string(slot) + ".")}};
    }
    else if (!provenRoute(destination))
        return {{}, {blocked("The destination \"" + destination + "\" is not proven in route evidence.")}};
    if (routePairExists(document, source, destination))
        return plan(document, {});
    const std::size_t insertion = routeInsertionPoint(document, *rank);
    if (insertion == std::string::npos)
        return {{}, {blocked("The MODMATRIX insertion point is not available.")}};
    std::vector<Edit> edits{replacement(document, {insertion, insertion},
        nativeRoute(document, source, destination, weight), "MODMATRIX.connection.add")};
    if (destination.compare(0, 7, "Effect ") == 0)
    {
        const std::size_t colon = destination.find(':');
        const std::size_t slot = static_cast<std::size_t>(
            *number(std::string_view(destination).substr(7, colon - 7)));
        const auto* enabled = parameter(document, effectPrefix(slot) + "Enabled");
        if (!enabled)
            return {{}, {missing("The routed effect power record is missing.")}};
        appendAttributeEdit(edits, document, enabled->value, "1.0",
            "Effect." + std::to_string(slot) + ".enabled");
    }
    return plan(document, std::move(edits));
}

PlanResult planModMatrixRemove(const PresetDocument& document, std::size_t connectionIndex)
{
    if (connectionIndex >= document.connections().size())
        return {{}, {missing("The selected modulation connection is not present.")}};
    const auto& connection = document.connections()[connectionIndex];
    if (!knownConnection(document, connection))
        return {{}, {blocked("The selected modulation connection contains an unsupported attribute or child.")}};
    return plan(document, {replacement(document, connection.span, "",
        "MODMATRIX.connection." + std::to_string(connectionIndex) + ".remove")});
}

std::optional<RouteDestinationField> routeDestinationField(std::string_view destination)
{
    const auto colon = destination.rfind(':');
    if (colon == std::string_view::npos)
        return std::nullopt;
    const auto module = destination.substr(0, colon);
    const auto indexText = destination.substr(colon + 1);
    if (indexText.empty() || indexText.size() > 4 || indexText.find_first_not_of("0123456789") != std::string_view::npos
        || (indexText.size() > 1 && indexText.front() == '0'))
        return std::nullopt;
    const auto index = static_cast<std::size_t>(std::stoul(std::string(indexText)));

    // Splits "<prefix><N><suffix>" and returns N as text.
    const auto instance = [module](std::string_view prefix, std::string_view suffix) -> std::optional<std::string>
    {
        if (module.size() <= prefix.size() + suffix.size() || module.substr(0, prefix.size()) != prefix
            || module.substr(module.size() - suffix.size()) != suffix)
            return std::nullopt;
        const auto number = module.substr(prefix.size(), module.size() - prefix.size() - suffix.size());
        if (number.find_first_not_of("0123456789") != std::string_view::npos || number.front() == '0')
            return std::nullopt;
        return std::string(number);
    };
    const auto scale = [](bool half) { return half ? 0.5 : 1.0; };

    if (const auto slot = instance("Effect ", ""))
    {
        for (const auto& route : provenEffectRoutes)
            if (route.index == index)
                return RouteDestinationField { "Effect " + *slot + " " + std::string(route.setting), scale(route.half) };
        return std::nullopt;
    }

    using Names = std::vector<std::string_view>;
    static const Names envelope { "Attack", "Decay", "Sustain", "Release", "Level", "Pluck Off Level", "Pluck Off Width" };
    static const Names lfo { "Frequency", "Level", "Fade" };
    static const Names math { "Source 1 Amount", "Source 2 Amount", "Scale Factor", "Quantise Resolution", "Lag Amount" };
    static const Names multiMod { "Frequency", "Level" };
    // Equator2 shows other names for some of these settings. For example, index 4 shows Wavetable Offset,
    // 10 shows Wavetable FM Amount 1, 17 shows Granular Grain Width, and 20 shows Granular Frequency Random Depth.
    static const Names source { "Level", "Coarse", "Fine", "Pan", "Wavetable Position", "Wavetable Pulse Width",
        "Wavetable Symmetry", "Wavetable Unison", "Wavetable Detune", "Wavetable Stereo Spread", "FM Source Amount 1",
        "FM Source Amount 2", "Ring Mod Amount", "Noise Width", "Noise Density", "Granular Rate",
        "Granular Position", "Granular Grain Size", "Granular Grain Tilt", "Granular Grain Shape",
        "Granular Pitch Random Depth", "Granular Start Position Random Depth", "Granular Stereo Width",
        "Granular Sampler Index", "Granular Scan Rate", "Granular Grain Direction", "Sampler Start Offset" };
    static const Names filter { "Cutoff", "Resonance", "Drive", "Comb Delay", "Comb Mix", "Comb Feedback",
        "Waveshaper Bias", "Waveshaper Level", "Tone HPF", "Tone LPF" };
    static const Names fiveOutputs { "Filter 1", "Filter 2", "FX 1", "FX 2", "Dry" };
    static const Names threeOutputs { "FX 1", "FX 2", "Dry" };

    // proven is the instance in the route index evidence. owner and names give the PARAM ID.
    struct Family
    {
        std::string proven;
        std::string owner;
        const Names* names;
        bool mixer;
    };
    std::optional<Family> family;
    if (module == "Amp Envelope")
        family = Family { "Amp Envelope", "Amp Envelope", &envelope, false };
    else if (module == "Ring Modulator Mixer Gain")
        family = Family { "Ring Modulator Mixer Gain", "Ring Mod", &fiveOutputs, true };
    else if (module == "Output Mixer Gain")
        family = Family { "Output Mixer Gain", "Output", &threeOutputs, true };
    else if (const auto n = instance("Source ", " Mixer Gain"))
        family = Family { "Source 1 Mixer Gain", "Source " + *n, &fiveOutputs, true };
    else if (const auto n = instance("Filter ", " Mixer Gain"))
        family = Family { "Filter 1 Mixer Gain", "Input " + *n, &threeOutputs, true };
    else if (const auto n = instance("Source ", " Filter"))
        family = Family { "Source 1 Filter", "Source " + *n + " Filter", &filter, false };
    else if (const auto n = instance("Envelope ", ""))
        family = Family { "Envelope 2", "Envelope " + *n, &envelope, false };
    else if (const auto n = instance("LFO ", ""))
        family = Family { "LFO 2", "LFO " + *n, &lfo, false };
    else if (const auto n = instance("Math ", ""))
        family = Family { "Math 1", "Math " + *n, &math, false };
    else if (const auto n = instance("Multi-mod ", ""))
        family = Family { "Multi-mod 1", "Multi-mod " + *n, &multiMod, false };
    else if (const auto n = instance("Source ", ""))
        family = Family { "Source 1", "Source " + *n, &source, false };
    else if (const auto n = instance("Filter ", ""))
        family = Family { "Filter 1", "Filter " + *n, &filter, false };

    const auto provenHalf = [](const std::string& proven) -> std::optional<bool>
    {
        for (const auto& route : provenRoutes)
            if (route.destination == proven)
                return route.half;
        return std::nullopt;
    };
    if (module == "FX Routing Gain")
    {
        const auto half = provenHalf("FX Routing Gain:" + std::to_string(index));
        if (!half || index != 0)
            return std::nullopt;
        return RouteDestinationField { "Effect Routing Feedback", scale(*half) };
    }
    if (!family || index >= family->names->size())
        return std::nullopt;
    const auto half = provenHalf(family->proven + ":" + std::to_string(index));
    if (!half)
        return std::nullopt;
    const auto name = std::string((*family->names)[index]);
    return RouteDestinationField {
        family->mixer ? family->owner + " to " + name + " Mixer Gain" : family->owner + " " + name, scale(*half)
    };
}

std::pair<const ParameterDefault*, std::size_t> sourceDefaults(SourceType type)
{
    switch (type)
    {
    case SourceType::Wavetable: return {wavetableDefaults, std::size(wavetableDefaults)};
    case SourceType::Noise: return {noiseDefaults, std::size(noiseDefaults)};
    case SourceType::Sampler: return {samplerDefaults, std::size(samplerDefaults)};
    case SourceType::Granular: return {granularDefaults, std::size(granularDefaults)};
    }
    return {nullptr, 0};
}

bool sourceTypeRoute(SourceType type, std::size_t index)
{
    if (index <= 3)
        return true;
    switch (type)
    {
    case SourceType::Wavetable: return index <= 12;
    case SourceType::Sampler: return index == 26;
    case SourceType::Noise: return index == 13 || index == 14;
    case SourceType::Granular: return index >= 15 && index <= 25;
    }
    return false;
}

bool knownSamplerBlock(const PresetDocument& document);

PlanResult planSourceType(const PresetDocument& document, std::size_t source, SourceType type)
{
    if (source < 1 || source > 6)
        return {{}, {blocked("Source numbers must be from 1 to 6.")}};
    const std::string prefix = "Source " + std::to_string(source) + " ";
    const auto* typeRecord = parameter(document, prefix + "Type");
    if (!typeRecord)
        return {{}, {missing("The source type record is missing.")}};
    const auto currentValue = storedNumber(typeRecord->value.value);
    if (!currentValue || std::floor(*currentValue) != *currentValue
        || *currentValue < static_cast<int>(SourceType::Wavetable)
        || *currentValue > static_cast<int>(SourceType::Granular))
        return {{}, {blocked("The current source type is not supported.")}};
    const auto current = static_cast<SourceType>(static_cast<int>(*currentValue));
    const bool usesSample = type == SourceType::Sampler || type == SourceType::Granular
        || current == SourceType::Sampler || current == SourceType::Granular;
    if (usesSample)
    {
        if (!knownSamplerBlock(document))
            return {{}, {blocked("The SAMPLER block contains unknown bytes or duplicate modules.")}};
        const std::size_t module = source - 1;
        const auto found = std::find_if(
            document.samplerInstruments().begin(), document.samplerInstruments().end(),
            [module](const SamplerInstrument& instrument) {
                return instrument.source == module;
            });
        if (found == document.samplerInstruments().end()
            || !validInstrumentUuid(found->uuid.value)
            || std::count_if(document.samplerInstruments().begin(),
                document.samplerInstruments().end(),
                [module](const SamplerInstrument& instrument) {
                    return instrument.source == module;
                }) != 1)
            return {{}, {blocked(
                "The source needs one selected sampler instrument with a hyphenated UUID.")}};
    }
    if (current == type)
        return plan(document, {});
    const auto [newDefaults, newCount] = sourceDefaults(type);
    if (!newDefaults)
        return {{}, {blocked("The source type is not supported.")}};

    std::vector<Edit> edits;
    appendAttributeEdit(edits, document, typeRecord->value,
        std::to_string(static_cast<int>(type)) + ".0", "Source." + std::to_string(source) + ".type");
    const auto [oldDefaults, oldCount] = sourceDefaults(current);
    std::vector<std::string> resetFields;
    const std::string routeGroup = "Source " + std::to_string(source) + ":";
    const PlanResult::Warning routeWarning = missingDestinationWarning(document,
        [&routeGroup, type](const ModMatrixConnection& connection) {
            if (connection.destination.compare(0, routeGroup.size(), routeGroup) != 0)
                return false;
            const auto index = number(connection.destination.substr(routeGroup.size()));
            return !index || std::floor(*index) != *index || *index < 0 || *index > 26
                || !sourceTypeRoute(type, static_cast<std::size_t>(*index));
        });
    for (std::size_t index = 0; index < oldCount; ++index)
    {
        const std::string id = prefix + oldDefaults[index].name;
        const bool alsoNew = std::any_of(newDefaults, newDefaults + newCount,
            [&id, &prefix](const ParameterDefault& target) {
                return id == prefix + target.name;
            });
        if (alsoNew)
            continue;
        if (const auto* record = parameter(document, id))
        {
            if (!ownedLineRecord(raw(document, record->span), "<PARAM"))
                return {{}, {blocked("A source setting shares its line with unknown bytes.")}};
            edits.push_back(replacement(document, record->span, "", "PARAM." + id + ".remove"));
            resetFields.push_back(id);
        }
    }
    std::vector<const ParameterDefault*> missingDefaults;
    for (std::size_t index = 0; index < newCount; ++index)
    {
        const std::string id = prefix + newDefaults[index].name;
        if (const auto* record = parameter(document, id))
        {
            if (!ownedLineRecord(raw(document, record->span), "<PARAM"))
                return {{}, {blocked("A target source setting shares its line with unknown bytes.")}};
            appendAttributeEdit(edits, document, record->value, newDefaults[index].value,
                "PARAM." + id + ".value");
        }
        else
            missingDefaults.push_back(&newDefaults[index]);
        resetFields.push_back(id);
    }
    if (!missingDefaults.empty())
    {
        const std::size_t insertion = rootInsertion(*document.bytes());
        const std::size_t close = document.bytes()->rfind("</EQUATOR_PRESET>");
        if (insertion == std::string::npos || close == std::string::npos)
            return {{}, {blocked("The root close tag is missing.")}};
        if (!standaloneLineIndent(
            *document.bytes(), close, "</EQUATOR_PRESET>"))
            return {{}, {blocked("The root close tag shares its line with unknown bytes.")}};
        const auto indent = parameterInsertionIndent(
            *document.bytes(), insertion);
        if (!indent)
            return {{}, {blocked("The parameter insertion has unknown indentation.")}};
        const std::string lineEnd = newline(*document.bytes(), insertion);
        std::string output;
        for (const auto* defaultValue : missingDefaults)
            output += *indent + "<PARAM id=\"" + prefix + defaultValue->name
                + "\" value=\"" + defaultValue->value + "\"/>" + lineEnd;
        edits.push_back(replacement(document, {insertion, insertion},
            std::move(output), "PARAM.source.defaults"));
    }
    std::vector<PlanResult::Warning> warnings{{
        "settings-reset",
        "The source type change resets source settings to native defaults.",
        std::move(resetFields),
    }};
    if (!routeWarning.fields.empty())
        warnings.push_back(routeWarning);
    return plan(document, std::move(edits), std::move(warnings));
}

PlanResult planWavetableChoice(const PresetDocument& document, std::size_t source,
    std::string id, std::optional<std::string> name)
{
    if (source < 1 || source > 6 || !validText(id) || (name && !validText(*name)))
        return {{}, {{"invalid-metadata", "Wavetable ID and name use the observed quoted text form."}}};
    const auto slot = std::find_if(document.wavetableSlots().begin(), document.wavetableSlots().end(),
        [source](const WavetableSlot& item) { return item.source == source - 1; });
    if (slot == document.wavetableSlots().end())
        return {{}, {missing("The wavetable slot is missing.")}};
    std::vector<Edit> edits;
    appendAttributeEdit(edits, document, slot->id, id, "WAVETABLE.slot." + std::to_string(source) + ".id");
    if (name && slot->name)
        appendAttributeEdit(edits, document, *slot->name, *name,
            "WAVETABLE.slot." + std::to_string(source) + ".name");
    else if (name)
    {
        const std::string line = raw(document, slot->span);
        const std::size_t close = line.rfind("/>");
        if (close == std::string::npos)
            return {{}, {blocked("The wavetable slot is not self-closing.")}};
        edits.push_back(replacement(document,
            {slot->span.start + close, slot->span.start + close},
            " name=\"" + *name + "\"", "WAVETABLE.slot." + std::to_string(source) + ".name"));
    }
    else if (slot->name)
    {
        std::size_t start = slot->name->valueSpan.start;
        while (start > slot->span.start && (*document.bytes())[start - 1] != ' '
            && (*document.bytes())[start - 1] != '\t')
            --start;
        --start;
        const std::size_t end = slot->name->valueSpan.end + 1;
        edits.push_back(replacement(document, {start, end}, "",
            "WAVETABLE.slot." + std::to_string(source) + ".name"));
    }
    return plan(document, std::move(edits));
}

std::string_view trimHorizontal(std::string_view text)
{
    const std::size_t first = text.find_first_not_of(" \t");
    if (first == std::string_view::npos)
        return {};
    const std::size_t last = text.find_last_not_of(" \t");
    return text.substr(first, last - first + 1);
}

bool knownSamplerBlock(const PresetDocument& document)
{
    const auto block = std::find_if(document.blocks().begin(), document.blocks().end(),
        [](const TopLevelBlock& item) { return item.name == "SAMPLER"; });
    if (block == document.blocks().end())
        return false;
    const std::string rawBlock = raw(document, block->span);
    std::istringstream lines(rawBlock);
    std::string line;
    bool sawOpen = false;
    bool sawClose = false;
    std::optional<std::size_t> module;
    std::set<std::size_t> modules;
    bool sawInstrument = false;
    while (std::getline(lines, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        const std::string_view text = trimHorizontal(line);
        if (text.empty())
            continue;
        if (!sawOpen)
        {
            if (text != "<SAMPLER>")
                return false;
            sawOpen = true;
            continue;
        }
        if (sawClose)
            return false;
        if (!module)
        {
            if (text == "</SAMPLER>")
            {
                sawClose = true;
                continue;
            }
            if (text.size() != 9 || text.substr(0, 7) != "<MODULE"
                || text[7] < '0' || text[7] > '5' || text[8] != '>')
                return false;
            const std::size_t next = static_cast<std::size_t>(text[7] - '0');
            if (!modules.insert(next).second)
                return false;
            module = next;
            sawInstrument = false;
            continue;
        }
        const std::string closeModule = "</MODULE" + std::to_string(*module) + ">";
        if (!sawInstrument)
        {
            const auto instrument = std::find_if(
                document.samplerInstruments().begin(),
                document.samplerInstruments().end(),
                [&module](const SamplerInstrument& item) {
                    return item.source == *module;
                });
            if (instrument == document.samplerInstruments().end()
                || !validText(instrument->name.value))
                return false;
            const std::string expected = "<INSTRUMENT uuid=\"" + instrument->uuid.value
                + "\" name=\"" + instrument->name.value + "\"/>";
            if (text != expected)
                return false;
            sawInstrument = true;
            continue;
        }
        if (text != closeModule)
            return false;
        module.reset();
    }
    return sawOpen && sawClose && !module;
}

PlanResult planSamplerInstrumentChoice(const PresetDocument& document, std::size_t source,
    std::string uuid, std::string name)
{
    if (source < 1 || source > 6 || !validInstrumentUuid(uuid) || !validText(name))
        return {{}, {{"invalid-metadata", "Sampler UUID and name use the observed quoted text form."}}};
    const std::size_t module = source - 1;
    const auto sampler = std::find_if(document.blocks().begin(), document.blocks().end(),
        [](const TopLevelBlock& block) { return block.name == "SAMPLER"; });
    if (sampler != document.blocks().end() && !knownSamplerBlock(document))
        return {{}, {blocked("The sampler block contains unknown bytes.")}};
    const auto instrument = std::find_if(
        document.samplerInstruments().begin(), document.samplerInstruments().end(),
        [module](const SamplerInstrument& item) { return item.source == module; });
    if (instrument != document.samplerInstruments().end())
    {
        std::vector<Edit> edits;
        appendAttributeEdit(edits, document, instrument->uuid, uuid,
            "SAMPLER.module." + std::to_string(source) + ".uuid");
        appendAttributeEdit(edits, document, instrument->name, std::move(name),
            "SAMPLER.module." + std::to_string(source) + ".name");
        return plan(document, std::move(edits));
    }

    if (sampler != document.blocks().end())
        return {{}, {missing("The sampler instrument record is missing.")}};
    return {{}, {missing("The SAMPLER block is missing.")}};
}

const ExpressionCurve* expressionCurve(const PresetDocument& document, std::string_view name)
{
    const auto curve = std::find_if(document.expressionCurves().begin(), document.expressionCurves().end(),
        [name](const ExpressionCurve& item) { return item.name == name; });
    return curve == document.expressionCurves().end() ? nullptr : &*curve;
}

bool orderedExpression(const ExpressionCurve& curve)
{
    if (curve.points.size() > 1)
    {
        std::optional<long double> previous;
        for (const auto& point : curve.points)
        {
            const auto x = number(point.x.value);
            if (!x || (previous && *x <= *previous))
                return false;
            previous = x;
        }
    }
    else if (curve.points.size() == 1 && !number(curve.points.front().x.value))
        return false;
    return !curve.points.empty();
}

std::string expressionNodeTag(const CurvePoint& point)
{
    std::string result = "<NODE x=\"" + point.x.value + "\" y=\"" + point.y.value + "\"";
    if (point.coef)
        result += " coef=\"" + point.coef->value + "\"";
    return result + "/>";
}

bool knownExpressionBlock(const PresetDocument& document, const ExpressionCurve& curve)
{
    std::vector<std::string> actual;
    std::istringstream lines(raw(document, curve.span));
    std::string line;
    while (std::getline(lines, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        const std::string_view text = trimHorizontal(line);
        if (!text.empty())
            actual.emplace_back(text);
    }

    std::vector<std::string> expected{"<" + curve.name + ">"};
    if (curve.points.empty())
        expected.emplace_back("<CURVE_STATE/>");
    else
    {
        expected.emplace_back("<CURVE_STATE>");
        for (const auto& point : curve.points)
            expected.push_back(expressionNodeTag(point));
        expected.emplace_back("</CURVE_STATE>");
    }
    expected.push_back("</" + curve.name + ">");
    return actual == expected;
}

bool ownedExpressionPointLine(const PresetDocument& document, const CurvePoint& point)
{
    const std::string line = raw(document, point.span);
    const std::size_t start = line.find('<');
    const std::size_t end = line.find('>', start == std::string::npos ? 0 : start);
    if (start == std::string::npos || end == std::string::npos
        || line.substr(0, start).find_first_not_of(" \t\r\n") != std::string::npos
        || line.substr(end + 1).find_first_not_of(" \t\r\n") != std::string::npos)
        return false;
    const std::string expected = expressionNodeTag(point);
    return line.substr(start, end - start + 1) == expected;
}

std::optional<std::pair<std::string, std::string>> expressionBounds(
    const PresetDocument& document, std::string_view curve)
{
    if (curve.rfind("STRIKE", 0) == 0 || curve.rfind("PRESS", 0) == 0
        || curve.rfind("LIFT", 0) == 0)
        return std::pair<std::string, std::string>{"0.0", "1.0"};
    if (curve.rfind("GLIDE", 0) == 0)
        return std::pair<std::string, std::string>{"-1.0", "1.0"};
    if (curve.rfind("SLIDE", 0) != 0)
        return std::nullopt;
    const auto* mode = parameter(document, "Slide Absolute To Relative Mode Enabled");
    if (!mode)
        return std::nullopt;
    const auto value = storedNumber(mode->value.value);
    if (!value || (*value != 0 && *value != 1))
        return std::nullopt;
    return *value == 0
        ? std::pair<std::string, std::string>{"0.0", "1.0"}
        : std::pair<std::string, std::string>{"-1.0", "1.0"};
}

PlanResult planExpressionPointMove(const PresetDocument& document, std::string curve,
    std::size_t pointIndex, std::string x, std::string y)
{
    const auto* expression = expressionCurve(document, curve);
    if (!expression)
        return {{}, {missing("The MPE Expression curve is missing.")}};
    const auto xValue = number(x);
    const auto yValue = number(y);
    if (!xValue || !yValue)
        return {{}, {{"invalid-number", "Expression point values must be decimal tokens."}}};
    if (!knownExpressionBlock(document, *expression))
        return {{}, {blocked("The Expression curve contains unknown bytes.")}};
    if (!orderedExpression(*expression))
        return {{}, {blocked("The Expression points do not have a strictly increasing x order.")}};
    if (pointIndex >= expression->points.size() || pointIndex == 0
        || pointIndex + 1 == expression->points.size())
        return {{}, {blocked("Only an interior Expression point can move.")}};
    const auto previous = number(expression->points[pointIndex - 1].x.value);
    const auto next = number(expression->points[pointIndex + 1].x.value);
    if (!previous || !next || *previous >= *xValue || *xValue >= *next)
        return {{}, {blocked("The moved Expression point must remain between its neighbors.")}};
    const auto& point = expression->points[pointIndex];
    std::vector<Edit> edits;
    appendAttributeEdit(edits, document, point.x, std::move(x),
        expression->name + ".point." + std::to_string(pointIndex) + ".x");
    appendAttributeEdit(edits, document, point.y, std::move(y),
        expression->name + ".point." + std::to_string(pointIndex) + ".y");
    return plan(document, std::move(edits));
}

PlanResult planExpressionPointAdd(const PresetDocument& document, std::string curve,
    std::string x, std::string y)
{
    const auto* expression = expressionCurve(document, curve);
    if (!expression)
        return {{}, {missing("The MPE Expression curve is missing.")}};
    const auto xValue = number(x);
    const auto yValue = number(y);
    if (!xValue || !yValue)
        return {{}, {{"invalid-number", "Expression point values must be decimal tokens."}}};
    if (!knownExpressionBlock(document, *expression))
        return {{}, {blocked("The Expression curve contains unknown bytes.")}};

    if (expression->points.empty())
    {
        const auto bounds = expressionBounds(document, expression->name);
        if (!bounds)
            return {{}, {blocked("The empty Expression curve has no proven linear domain.")}};
        const auto minimum = number(bounds->first);
        const auto maximum = number(bounds->second);
        if (!minimum || !maximum || *xValue <= *minimum || *xValue >= *maximum)
            return {{}, {blocked("A new Expression point must be between the boundary points.")}};
        const std::string empty = raw(document, expression->curveStateSpan);
        if (empty != "<CURVE_STATE/>")
            return {{}, {blocked("The empty Expression curve has unknown bytes.")}};
        const std::string& bytes = *document.bytes();
        const auto indent = standaloneLineIndent(
            bytes, expression->curveStateSpan.start, "<CURVE_STATE/>");
        if (!indent)
            return {{}, {blocked("The Expression curve state shares its line with unknown bytes.")}};
        const std::string lineEnd = newline(bytes, expression->curveStateSpan.start);
        const std::string output = "<CURVE_STATE>" + lineEnd
            + *indent + "  <NODE x=\"" + bounds->first + "\" y=\"" + bounds->first + "\" coef=\"0.0\"/>" + lineEnd
            + *indent + "  <NODE x=\"" + x + "\" y=\"" + y + "\" coef=\"0.0\"/>" + lineEnd
            + *indent + "  <NODE x=\"" + bounds->second + "\" y=\"" + bounds->second + "\"/>" + lineEnd
            + *indent + "</CURVE_STATE>";
        return plan(document, {replacement(document, expression->curveStateSpan,
            output, expression->name + ".point.add")});
    }

    if (!orderedExpression(*expression) || expression->points.size() < 2)
        return {{}, {blocked("The Expression points do not have a valid ordered boundary pair.")}};
    if (expression->points.size() >= 16)
        return {{}, {blocked("An Expression curve can have at most 16 points.")}};
    if (std::any_of(expression->points.begin(), expression->points.end(),
        [&xValue](const CurvePoint& point) { return number(point.x.value) == xValue; }))
        return {{}, {blocked("A new Expression point needs a distinct x value.")}};
    auto destination = expression->points.end();
    for (auto point = expression->points.begin(); point != expression->points.end(); ++point)
    {
        const auto pointX = number(point->x.value);
        if (!pointX)
            return {{}, {{"invalid-number", "A stored Expression x value is invalid."}}};
        if (*xValue < *pointX)
        {
            destination = point;
            break;
        }
    }
    if (destination == expression->points.begin() || destination == expression->points.end())
        return {{}, {blocked("A new Expression point must be between the boundary points.")}};
    const std::string targetLine = raw(document, destination->span);
    const std::size_t tag = targetLine.find("<NODE");
    if (tag == std::string::npos)
        return {{}, {blocked("The Expression point has an unknown line.")}};
    const auto lineIndent = standaloneLineIndent(*document.bytes(),
        destination->span.start + tag, expressionNodeTag(*destination));
    if (!lineIndent)
        return {{}, {blocked("The Expression point shares its line with unknown bytes.")}};
    const std::string record = *lineIndent + "<NODE x=\"" + x + "\" y=\"" + y
        + "\" coef=\"0.0\"/>" + newline(*document.bytes(), destination->span.start);
    return plan(document, {replacement(document, {destination->span.start, destination->span.start},
        record, expression->name + ".point.add")});
}

PlanResult planExpressionPointRemove(const PresetDocument& document, std::string curve,
    std::size_t pointIndex)
{
    const auto* expression = expressionCurve(document, curve);
    if (!expression)
        return {{}, {missing("The MPE Expression curve is missing.")}};
    if (!orderedExpression(*expression))
        return {{}, {blocked("The Expression points do not have a strictly increasing x order.")}};
    if (!knownExpressionBlock(document, *expression))
        return {{}, {blocked("The Expression curve contains unknown bytes.")}};
    if (expression->points.size() <= 2)
        return {{}, {blocked("An Expression curve must keep its two boundary points.")}};
    if (pointIndex >= expression->points.size() || pointIndex == 0
        || pointIndex + 1 == expression->points.size())
        return {{}, {blocked("Only an interior Expression point can be removed.")}};
    const auto& point = expression->points[pointIndex];
    if (!ownedExpressionPointLine(document, point))
        return {{}, {blocked("The Expression point shares its line with unknown bytes.")}};
    return plan(document, {replacement(document, point.span, "",
        expression->name + ".point.remove")});
}

PlanResult planExpressionPointCoef(const PresetDocument& document, std::string curve,
    std::size_t pointIndex, std::string coef)
{
    const auto* expression = expressionCurve(document, curve);
    if (!expression)
        return {{}, {missing("The MPE Expression curve is missing.")}};
    const auto bend = number(coef);
    if (!bend || *bend < -1 || *bend > 1)
        return {{}, {{"invalid-number", "An Expression bend must be a decimal token from -1 to 1."}}};
    if (!knownExpressionBlock(document, *expression))
        return {{}, {blocked("The Expression curve contains unknown bytes.")}};
    const std::string field = expression->name + ".point." + std::to_string(pointIndex) + ".coef";
    const PlanResult unchanged{{document.revision(), {}}, {}, {}};

    if (expression->points.empty())
    {
        if (pointIndex != 0)
            return {{}, {blocked("An empty Expression curve has one segment.")}};
        if (*bend == 0)
            return unchanged;
        const auto bounds = expressionBounds(document, expression->name);
        if (!bounds)
            return {{}, {blocked("The empty Expression curve has no proven linear domain.")}};
        if (raw(document, expression->curveStateSpan) != "<CURVE_STATE/>")
            return {{}, {blocked("The empty Expression curve has unknown bytes.")}};
        const std::string& bytes = *document.bytes();
        const auto indent = standaloneLineIndent(
            bytes, expression->curveStateSpan.start, "<CURVE_STATE/>");
        if (!indent)
            return {{}, {blocked("The Expression curve state shares its line with unknown bytes.")}};
        const std::string lineEnd = newline(bytes, expression->curveStateSpan.start);
        const std::string output = "<CURVE_STATE>" + lineEnd
            + *indent + "  <NODE x=\"" + bounds->first + "\" y=\"" + bounds->first + "\" coef=\"" + coef + "\"/>" + lineEnd
            + *indent + "  <NODE x=\"" + bounds->second + "\" y=\"" + bounds->second + "\"/>" + lineEnd
            + *indent + "</CURVE_STATE>";
        return plan(document, {replacement(document, expression->curveStateSpan, output, field)});
    }

    if (!orderedExpression(*expression))
        return {{}, {blocked("The Expression points do not have a strictly increasing x order.")}};
    if (pointIndex + 1 >= expression->points.size())
        return {{}, {blocked("Only a point with a following segment can bend.")}};
    const auto& point = expression->points[pointIndex];
    if (point.coef)
    {
        if (number(point.coef->value) == bend)
            return unchanged;
        return plan(document, {attributeReplacement(document, *point.coef, std::move(coef), field)});
    }
    if (*bend == 0)
        return unchanged;
    const std::size_t quote = point.y.valueSpan.end;
    if (quote >= document.bytes()->size() || (*document.bytes())[quote] != '"')
        return {{}, {blocked("The Expression point y value has no closing quote.")}};
    return plan(document, {replacement(document, {quote + 1, quote + 1},
        " coef=\"" + coef + "\"", field)});
}

std::optional<std::string> ownedNodeLineIndent(const PresetDocument& document, ByteSpan line)
{
    const std::string text = raw(document, line);
    const std::size_t tag = text.find('<');
    if (tag == std::string::npos || text.compare(tag, 5, "<NODE") != 0
        || text.find('<', tag + 1) != std::string::npos)
        return std::nullopt;
    const std::size_t close = text.find("/>", tag);
    if (close == std::string::npos)
        return std::nullopt;
    return standaloneLineIndent(*document.bytes(), line.start + tag,
        std::string_view(text).substr(tag, close + 2 - tag));
}

PlanResult planModMatrixNodeAdd(const PresetDocument& document, std::size_t connectionIndex,
    std::string x, std::string y)
{
    if (connectionIndex >= document.connections().size())
        return {{}, {missing("The selected modulation connection is not present.")}};
    const auto& connection = document.connections()[connectionIndex];
    const auto xValue = number(x);
    if (!xValue || !number(y))
        return {{}, {{"invalid-number", "Route curve node values must be decimal tokens."}}};
    if (!knownConnection(document, connection, true) || connection.nodes.size() < 2)
        return {{}, {blocked("The route curve contains unknown bytes.")}};
    // Equator2 route curves hold at most 16 nodes.
    if (connection.nodes.size() >= 16)
        return {{}, {blocked("A route curve can have at most 16 nodes.")}};
    std::optional<std::size_t> destination;
    for (std::size_t index = 1; index < connection.nodes.size(); ++index)
    {
        const auto previous = number(connection.nodes[index - 1].x.value);
        const auto next = number(connection.nodes[index].x.value);
        if (!previous || !next || *next < *previous)
            return {{}, {blocked("The route curve nodes do not have an increasing x order.")}};
        if (!destination && *previous < *xValue && *xValue < *next)
            destination = index;
    }
    if (!destination)
        return {{}, {blocked("A new route node must be inside a curve segment.")}};
    const auto& next = connection.nodes[*destination];
    const auto indent = ownedNodeLineIndent(document, next.span);
    if (!indent)
        return {{}, {blocked("The route curve node shares its line with unknown bytes.")}};
    const std::string record = *indent + "<NODE x=\"" + x + "\" y=\"" + y
        + "\" coef=\"0.0\"/>" + newline(*document.bytes(), next.span.start);
    return plan(document, {replacement(document, {next.span.start, next.span.start}, record,
        "MODMATRIX.connection." + std::to_string(connectionIndex) + ".node.add")});
}

PlanResult planModMatrixNodeRemove(const PresetDocument& document, std::size_t connectionIndex,
    std::size_t nodeIndex)
{
    if (connectionIndex >= document.connections().size())
        return {{}, {missing("The selected modulation connection is not present.")}};
    const auto& connection = document.connections()[connectionIndex];
    if (!knownConnection(document, connection, true))
        return {{}, {blocked("The route curve contains unknown bytes.")}};
    if (connection.nodes.size() <= 2 || nodeIndex == 0 || nodeIndex + 1 >= connection.nodes.size())
        return {{}, {blocked("Only an interior route curve node can be removed.")}};
    const auto& node = connection.nodes[nodeIndex];
    if (!ownedNodeLineIndent(document, node.span))
        return {{}, {blocked("The route curve node shares its line with unknown bytes.")}};
    return plan(document, {replacement(document, node.span, "",
        "MODMATRIX.connection." + std::to_string(connectionIndex) + ".node.remove")});
}

PlanResult planModMatrixCurveReset(const PresetDocument& document, std::size_t connectionIndex)
{
    if (connectionIndex >= document.connections().size())
        return {{}, {missing("The selected modulation connection is not present.")}};
    const auto& connection = document.connections()[connectionIndex];
    if (!knownConnection(document, connection, true))
        return {{}, {blocked("The route curve contains unknown bytes.")}};
    if (connection.nodes.size() < 2)
        return {{}, {blocked("The route curve has no nodes to reset.")}};
    const std::string prefix = "MODMATRIX.connection." + std::to_string(connectionIndex) + ".curve.reset";
    std::vector<Edit> edits;
    const auto set = [&](const AttributeValue& value, double target, const char* text)
    {
        const auto stored = number(value.value);
        if (!stored || *stored != target)
            edits.push_back(attributeReplacement(document, value, text, prefix));
    };
    const auto& first = connection.nodes.front();
    const auto& last = connection.nodes.back();
    set(first.x, 0.0, "0.0");
    set(first.y, 0.0, "0.0");
    if (first.coef)
        set(*first.coef, 0.0, "0.0");
    set(last.x, 1.0, "1.0");
    set(last.y, 1.0, "1.0");
    if (last.coef)
        set(*last.coef, 0.0, "0.0");
    for (std::size_t index = 1; index + 1 < connection.nodes.size(); ++index)
    {
        const auto& node = connection.nodes[index];
        if (!ownedNodeLineIndent(document, node.span))
            return {{}, {blocked("The route curve node shares its line with unknown bytes.")}};
        edits.push_back(replacement(document, node.span, "", prefix));
    }
    if (edits.empty())
        return {{document.revision(), {}}, {}, {}};
    return plan(document, std::move(edits));
}

std::vector<const KeytrackingPoint*> keytrackingCurve(
    const PresetDocument& document, std::size_t curve)
{
    std::vector<const KeytrackingPoint*> result;
    for (const auto& point : document.keytrackingPoints())
        if (point.curve == curve)
            result.push_back(&point);
    return result;
}

bool orderedKeytracking(const std::vector<const KeytrackingPoint*>& points)
{
    std::optional<long double> previous;
    for (const auto* point : points)
    {
        const auto value = number(point->pitch.value);
        if (!value || (previous && *value <= *previous))
            return false;
        previous = value;
    }
    return true;
}

PlanResult planKeytrackingPointAdd(const PresetDocument& document, std::size_t curve,
    std::string pitch, std::string amount)
{
    const auto pitchValue = number(pitch);
    const auto amountValue = number(amount);
    if (!pitchValue || !amountValue || curve < 1 || curve > 4)
        return {{}, {{"invalid-number", "Keytracking point values and curve numbers are invalid."}}};
    const auto points = keytrackingCurve(document, curve);
    if (points.size() < 2)
        return {{}, {missing("The Keytracking curve needs two boundary points.")}};
    if (!orderedKeytracking(points))
        return {{}, {blocked("The Keytracking points do not have a strictly increasing pitch order.")}};
    if (std::any_of(points.begin(), points.end(), [&pitchValue](const KeytrackingPoint* point) {
            return number(point->pitch.value) == pitchValue;
        }))
        return {{}, {blocked("A new Keytracking point needs a distinct pitch.")}};
    auto destination = points.end();
    for (auto point = points.begin(); point != points.end(); ++point)
    {
        const auto value = number((*point)->pitch.value);
        if (!value)
            return {{}, {{"invalid-number", "A stored Keytracking pitch is invalid."}}};
        if (*pitchValue < *value)
        {
            destination = point;
            break;
        }
    }
    if (destination == points.begin() || destination == points.end())
        return {{}, {blocked("A new Keytracking point must be between the boundary points.")}};
    const auto& target = **destination;
    const std::string targetLine = raw(document, target.span);
    const std::string lineIndent = targetLine.substr(0, targetLine.find("<NODE"));
    const std::string lineEnd = newline(*document.bytes(), target.span.start);
    const std::string record = lineIndent + "<NODE pitch=\"" + pitch + "\" amount=\"" + amount
        + "\"/>" + lineEnd;
    return plan(document, {replacement(document, {target.span.start, target.span.start},
        record, "KEYTRACKING." + std::to_string(curve) + ".point.add")});
}

PlanResult planKeytrackingPointMove(const PresetDocument& document, std::size_t curve,
    std::size_t pointIndex, std::string pitch, std::string amount)
{
    const auto pitchValue = number(pitch);
    const auto amountValue = number(amount);
    if (!pitchValue || !amountValue)
        return {{}, {{"invalid-number", "Keytracking point values must be decimal tokens."}}};
    const auto points = keytrackingCurve(document, curve);
    if (!orderedKeytracking(points))
        return {{}, {blocked("The Keytracking points do not have a strictly increasing pitch order.")}};
    if (pointIndex >= points.size() || pointIndex == 0 || pointIndex + 1 == points.size())
        return {{}, {blocked("Only an interior Keytracking point can move.")}};
    const auto previous = number(points[pointIndex - 1]->pitch.value);
    const auto next = number(points[pointIndex + 1]->pitch.value);
    if (!previous || !next || *previous >= *pitchValue || *pitchValue >= *next)
        return {{}, {blocked("The moved Keytracking point must remain between its neighbors.")}};
    std::vector<Edit> edits;
    appendAttributeEdit(edits, document, points[pointIndex]->pitch, std::move(pitch),
        "KEYTRACKING." + std::to_string(curve) + ".point." + std::to_string(pointIndex) + ".pitch");
    appendAttributeEdit(edits, document, points[pointIndex]->amount, std::move(amount),
        "KEYTRACKING." + std::to_string(curve) + ".point." + std::to_string(pointIndex) + ".amount");
    return plan(document, std::move(edits));
}

PlanResult planKeytrackingPointRemove(const PresetDocument& document, std::size_t curve,
    std::size_t pointIndex)
{
    const auto points = keytrackingCurve(document, curve);
    if (!orderedKeytracking(points))
        return {{}, {blocked("The Keytracking points do not have a strictly increasing pitch order.")}};
    if (points.size() <= 2)
        return {{}, {blocked("A Keytracking curve must keep its two boundary points.")}};
    if (pointIndex >= points.size() || pointIndex == 0 || pointIndex + 1 == points.size())
        return {{}, {blocked("Only an interior Keytracking point can be removed.")}};
    if (!ownedLineRecord(raw(document, points[pointIndex]->span), "<NODE"))
        return {{}, {blocked("The Keytracking point shares its line with unknown bytes.")}};
    return plan(document, {replacement(document, points[pointIndex]->span, "",
        "KEYTRACKING." + std::to_string(curve) + ".point.remove")});
}

PlanResult planParamAdd(const PresetDocument& document, const std::string& id, std::string value)
{
    if (id.empty() || !validText(id))
        return {{}, {blocked("The parameter ID is not valid.")}};
    if (!validNumber(value))
        return {{}, {{"invalid-number", "The value is not a decimal token.", 0}}};
    if (parameter(document, id)
        || std::find(document.placeholders().begin(), document.placeholders().end(), id)
            != document.placeholders().end())
        return {{}, {blocked("The preset already stores this parameter.")}};
    const std::size_t insertion = rootInsertion(*document.bytes());
    const std::size_t close = document.bytes()->rfind("</EQUATOR_PRESET>");
    if (insertion == std::string::npos || close == std::string::npos)
        return {{}, {blocked("The root close tag is missing.")}};
    if (!standaloneLineIndent(*document.bytes(), close, "</EQUATOR_PRESET>"))
        return {{}, {blocked("The root close tag shares its line with unknown bytes.")}};
    const auto indent = parameterInsertionIndent(*document.bytes(), insertion);
    if (!indent)
        return {{}, {blocked("The parameter insertion has unknown indentation.")}};
    return plan(document, {replacement(document, {insertion, insertion},
        *indent + "<PARAM id=\"" + id + "\" value=\"" + value + "\"/>"
            + newline(*document.bytes(), insertion),
        "PARAM." + id + ".add")});
}

std::string emitInitMpe(const std::string& uuid)
{
    const auto parsed = parse(emitCanonical(baseline(), uuid));
    auto document = parsed.document;
    for (std::size_t source = 1; parsed.valid() && source <= 2; ++source)
    {
        auto planned = planWavetableChoice(*document, source, "sine", std::string("Sine"));
        if (!planned.diagnostics.empty())
            break;
        auto applied = apply(*document, std::move(planned.plan));
        if (!applied.valid())
            break;
        document = applied.document;
        if (source == 2)
            return *document->bytes();
    }
    throw std::runtime_error("The built-in init MPE preset could not be made.");
}

} // namespace solstice::preset
