#include "Preset.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <clocale>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace solstice::preset
{

struct PresetDocument::Data
{
    std::shared_ptr<const std::string> bytes;
    std::uint64_t revision = 0;
    AttributeValue version;
    AttributeValue uuid;
    AttributeValue tags;
    AttributeValue description;
    std::vector<ParameterRecord> parameters;
    std::vector<std::string> placeholders;
    std::vector<TopLevelBlock> blocks;
    std::vector<ModMatrixConnection> connections;
    std::vector<EffectSlot> effectSlots;
    std::optional<EffectChain> effectChain;
    std::vector<KeytrackingPoint> keytrackingPoints;
    std::vector<KeytrackingCurve> keytrackingCurves;
    std::vector<ExpressionCurve> expressionCurves;
    std::vector<MultiModCurve> multiModCurves;
    std::vector<MultiModReference> multiModReferences;
    std::vector<WavetableSlot> wavetableSlots;
    std::vector<SamplerInstrument> samplerInstruments;
    std::vector<LegacyMacroValue> legacyMacroValues;
    std::vector<Diagnostic> diagnostics;
};

PresetDocument::PresetDocument(std::shared_ptr<const Data> data)
    : data_(std::move(data))
{
}

const std::shared_ptr<const std::string>& PresetDocument::bytes() const
{
    return data_->bytes;
}

std::uint64_t PresetDocument::revision() const
{
    return data_->revision;
}

const AttributeValue& PresetDocument::version() const
{
    return data_->version;
}

const AttributeValue& PresetDocument::uuid() const
{
    return data_->uuid;
}

const AttributeValue& PresetDocument::tags() const
{
    return data_->tags;
}

const AttributeValue& PresetDocument::description() const
{
    return data_->description;
}

const std::vector<ParameterRecord>& PresetDocument::parameters() const
{
    return data_->parameters;
}

const std::vector<std::string>& PresetDocument::placeholders() const
{
    return data_->placeholders;
}

const std::vector<TopLevelBlock>& PresetDocument::blocks() const
{
    return data_->blocks;
}

const std::vector<ModMatrixConnection>& PresetDocument::connections() const
{
    return data_->connections;
}

const std::vector<EffectSlot>& PresetDocument::effectSlots() const
{
    return data_->effectSlots;
}

const std::optional<EffectChain>& PresetDocument::effectChain() const
{
    return data_->effectChain;
}

const std::vector<KeytrackingPoint>& PresetDocument::keytrackingPoints() const
{
    return data_->keytrackingPoints;
}

const std::vector<KeytrackingCurve>& PresetDocument::keytrackingCurves() const
{
    return data_->keytrackingCurves;
}

const std::vector<ExpressionCurve>& PresetDocument::expressionCurves() const
{
    return data_->expressionCurves;
}

const std::vector<MultiModCurve>& PresetDocument::multiModCurves() const
{
    return data_->multiModCurves;
}

const std::vector<MultiModReference>& PresetDocument::multiModReferences() const
{
    return data_->multiModReferences;
}

const std::vector<WavetableSlot>& PresetDocument::wavetableSlots() const
{
    return data_->wavetableSlots;
}

const std::vector<SamplerInstrument>& PresetDocument::samplerInstruments() const
{
    return data_->samplerInstruments;
}

const std::vector<LegacyMacroValue>& PresetDocument::legacyMacroValues() const
{
    return data_->legacyMacroValues;
}

const std::vector<Diagnostic>& PresetDocument::diagnostics() const
{
    return data_->diagnostics;
}

bool PresetDocument::valid() const
{
    return data_->diagnostics.empty();
}

bool ParseResult::valid() const
{
    return document && diagnostics().empty();
}

const std::vector<Diagnostic>& ParseResult::diagnostics() const
{
    static const std::vector<Diagnostic> none;
    return document ? document->diagnostics() : none;
}

class DocumentFactory
{
public:
    static std::shared_ptr<const PresetDocument> create(std::shared_ptr<const PresetDocument::Data> data)
    {
        return std::shared_ptr<const PresetDocument>(new PresetDocument(std::move(data)));
    }
};

namespace
{

constexpr std::array<const char*, 33> requiredBlocks = {
    // Exact case is part of the preset format 2.0.11 document contract.
    "MODMATRIX",
    "KEYTRACKING1",
    "KEYTRACKING2",
    "KEYTRACKING3",
    "KEYTRACKING4",
    "MacroToAliasState",
    "MacroValues",
    "TouchDimensionsConfiguration",
    "STRIKE0",
    "STRIKE1",
    "STRIKE2",
    "STRIKE3",
    "GLIDE0",
    "GLIDE1",
    "GLIDE2",
    "GLIDE3",
    "SLIDE0",
    "SLIDE1",
    "SLIDE2",
    "SLIDE3",
    "PRESS0",
    "PRESS1",
    "PRESS2",
    "PRESS3",
    "LIFT0",
    "LIFT1",
    "LIFT2",
    "LIFT3",
    "WAVETABlE",
    "EFFECT_CHAIN",
    "MM_INSTANCE1",
    "MM_INSTANCE2",
    "MULTI_MOD",
};

struct Tag
{
    std::string name;
    std::size_t start = 0;
    std::size_t end = 0;
    bool closing = false;
    bool selfClosing = false;
    std::vector<std::pair<std::string, AttributeValue>> attributes;
};

struct StackEntry
{
    std::string name;
    std::size_t start = 0;
    std::optional<std::size_t> topLevelIndex;
    std::optional<std::size_t> connectionIndex;
    std::optional<std::size_t> keytrackingCurve;
    std::optional<std::size_t> expressionCurve;
    std::optional<std::size_t> multiModCurve;
    std::optional<std::size_t> samplerModule;
};

void addDiagnostic(PresetDocument::Data& data, std::string_view code, std::string_view message, std::size_t offset)
{
    data.diagnostics.push_back({std::string(code), std::string(message), offset});
}

bool isNameCharacter(char character)
{
    // Equator2 permits non-XML names such as MacroDescription:N and exact spellings such as WAVETABlE.
    return (character >= 'a' && character <= 'z')
        || (character >= 'A' && character <= 'Z')
        || (character >= '0' && character <= '9')
        || character == '_' || character == ':' || character == '-';
}

bool scanTag(const std::string& bytes, std::size_t start, Tag& tag, std::size_t& errorOffset)
{
    // Byte offsets preserve exact bytes and avoid decoding this non-XML Equator2 format.
    const std::size_t size = bytes.size();
    std::size_t end = start + 1;
    bool quoted = false;
    // The first unquoted > ends the tag. Attribute values can contain the > byte.
    while (end < size)
    {
        const char character = bytes[end++];
        if (character == '"')
            quoted = !quoted;
        else if (character == '>' && !quoted)
            break;
    }
    if (end > size || bytes[end - 1] != '>' || quoted)
    {
        errorOffset = start;
        return false;
    }

    tag.start = start;
    tag.end = end;
    std::size_t cursor = start + 1;
    if (cursor < end && bytes[cursor] == '?')
    {
        tag.name = "?";
        tag.selfClosing = true;
        return true;
    }
    if (cursor < end && bytes[cursor] == '/')
    {
        tag.closing = true;
        ++cursor;
    }
    const std::size_t nameStart = cursor;
    while (cursor < end && isNameCharacter(bytes[cursor]))
        ++cursor;
    tag.name.assign(bytes, nameStart, cursor - nameStart);
    if (tag.name.empty())
    {
        errorOffset = start;
        return false;
    }
    if (tag.closing)
        return true;

    // Find / only after the name and attributes. A slash inside a value has no syntax role.
    std::size_t last = end - 2;
    while (last > cursor && (bytes[last] == ' ' || bytes[last] == '\t' || bytes[last] == '\r' || bytes[last] == '\n'))
        --last;
    tag.selfClosing = last >= cursor && bytes[last] == '/';

    while (cursor < end - 1)
    {
        while (cursor < end - 1 && (bytes[cursor] == ' ' || bytes[cursor] == '\t' || bytes[cursor] == '\r' || bytes[cursor] == '\n'))
            ++cursor;
        const std::size_t attributeNameStart = cursor;
        while (cursor < end - 1 && isNameCharacter(bytes[cursor]))
            ++cursor;
        if (cursor == attributeNameStart)
        {
            ++cursor;
            continue;
        }
        const std::string attributeName(bytes, attributeNameStart, cursor - attributeNameStart);
        while (cursor < end - 1 && (bytes[cursor] == ' ' || bytes[cursor] == '\t'))
            ++cursor;
        if (cursor >= end - 1 || bytes[cursor] != '=')
        {
            errorOffset = attributeNameStart;
            return false;
        }
        ++cursor;
        if (cursor >= end - 1 || bytes[cursor] != '"')
        {
            errorOffset = cursor;
            return false;
        }
        const std::size_t valueStart = ++cursor;
        while (cursor < end - 1 && bytes[cursor] != '"')
            ++cursor;
        if (cursor >= end - 1)
        {
            errorOffset = valueStart;
            return false;
        }
        tag.attributes.push_back({
            attributeName,
            {std::string(bytes, valueStart, cursor - valueStart), {valueStart, cursor}},
        });
        ++cursor;
    }
    return true;
}

const AttributeValue* findAttribute(const Tag& tag, const std::string& name)
{
    const auto found = std::find_if(tag.attributes.begin(), tag.attributes.end(),
        [&name](const auto& attribute) { return attribute.first == name; });
    return found == tag.attributes.end() ? nullptr : &found->second;
}

bool validNumber(std::string_view token)
{
    // The preset format 2.0.11 schema observes decimal text with an optional minus and fraction, but no plus or exponent.
    if (token.empty())
        return false;
    std::size_t cursor = token.front() == '-' ? 1 : 0;
    if (cursor == token.size())
        return false;
    bool digit = false;
    // Consume digits before the optional decimal point. The observed format requires digits in the integer part.
    while (cursor < token.size() && token[cursor] >= '0' && token[cursor] <= '9')
    {
        digit = true;
        ++cursor;
    }
    if (cursor < token.size() && token[cursor] == '.')
    {
        ++cursor;
        // A decimal point always has one or more observed fractional digits.
        bool fraction = false;
        while (cursor < token.size() && token[cursor] >= '0' && token[cursor] <= '9')
        {
            fraction = true;
            ++cursor;
        }
        if (!fraction)
            return false;
    }
    return digit && cursor == token.size();
}

bool validUuid(const std::string& value)
{
    // The format requires 32 lowercase hexadecimal characters. It has no braces or hyphens.
    if (value.size() != 32)
        return false;
    return std::all_of(value.begin(), value.end(), [](char character) {
        return (character >= '0' && character <= '9')
            || (character >= 'a' && character <= 'f');
    });
}

void validateAttributeNumber(PresetDocument::Data& data, const AttributeValue& value, std::string_view field)
{
    if (!validNumber(value.value))
        addDiagnostic(data, "invalid-number", std::string(field) + " has an invalid decimal token.", value.valueSpan.start);
}

void validateStoredNumber(PresetDocument::Data& data, const AttributeValue& value, std::string_view field)
{
    if (!parseStoredNumber(value.value))
        addDiagnostic(data, "invalid-number", std::string(field) + " has an invalid stored-number token.", value.valueSpan.start);
}

bool insideModMatrix(const std::vector<StackEntry>& stack)
{
    return std::any_of(stack.begin(), stack.end(), [](const StackEntry& entry) {
        return entry.name == "MODMATRIX";
    });
}

bool expressionBlock(std::string_view name)
{
    static constexpr std::array<std::string_view, 5> dimensions = {
        "STRIKE", "GLIDE", "SLIDE", "PRESS", "LIFT",
    };
    for (const auto dimension : dimensions)
        if (name.size() == dimension.size() + 1
            && name.substr(0, dimension.size()) == dimension
            && name.back() >= '0' && name.back() <= '3')
            return true;
    return false;
}

std::optional<std::string> legacyExpressionName(std::string_view name)
{
    if (name.size() >= 2U && name.back() >= '0' && name.back() <= '3')
    {
        const auto family = name.substr(0, name.size() - 1U);
        if (family == "BEND")
            return "GLIDE" + std::string(1, name.back());
        if (family == "RISEY")
            return "SLIDE" + std::string(1, name.back());
    }
    return std::nullopt;
}

constexpr std::array<std::string_view, 13> templatePlaceholderIds = {{
    "Lift Mapping Coef",
    "Pressure Mapping Coef 2", "Pressure Mapping Coef 3", "Pressure Mapping Coef 4",
    "Strike Mapping Coef 2", "Strike Mapping Coef 3", "Strike Mapping Coef 4",
    "Lift Mapping Coef 2", "Lift Mapping Coef 3", "Lift Mapping Coef 4",
    "Pitch Bend Mapping Coef 2", "Pitch Bend Mapping Coef 3", "Pitch Bend Mapping Coef 4",
}};

bool templatePlaceholderId(std::string_view id)
{
    return std::find(templatePlaceholderIds.begin(), templatePlaceholderIds.end(), id)
        != templatePlaceholderIds.end();
}

ByteSpan lineSpan(const std::string& bytes, std::size_t tagStart, std::size_t tagEnd)
{
    std::size_t start = tagStart;
    while (start > 0 && bytes[start - 1] != '\r' && bytes[start - 1] != '\n')
        --start;
    std::size_t end = tagEnd;
    if (end < bytes.size() && bytes[end] == '\r')
        ++end;
    if (end < bytes.size() && bytes[end] == '\n')
        ++end;
    return {start, end};
}

std::optional<std::size_t> namedIndex(std::string_view name, std::string_view prefix)
{
    if (name.size() <= prefix.size() || name.substr(0, prefix.size()) != prefix)
        return std::nullopt;
    std::size_t value = 0;
    for (const char character : name.substr(prefix.size()))
    {
        if (character < '0' || character > '9')
            return std::nullopt;
        value = value * 10 + static_cast<std::size_t>(character - '0');
    }
    return value;
}

std::optional<std::size_t> keytrackingCurveIndex(std::string_view name)
{
    if (name == "KEYTRACKING")
        return 1;
    return namedIndex(name, "KEYTRACKING");
}

std::shared_ptr<const PresetDocument> parseDocument(std::string bytes, std::uint64_t revision,
    const PresetDocument* previous = nullptr)
{
    auto data = std::make_shared<PresetDocument::Data>();
    // One shared immutable byte string owns every source span returned by the parser.
    data->bytes = std::make_shared<const std::string>(std::move(bytes));
    data->revision = revision;
    std::vector<StackEntry> stack;
    std::set<std::string> parameterIds;
    struct Placeholder
    {
        std::string id;
        std::size_t offset = 0;
    };
    std::vector<Placeholder> placeholders;
    std::set<std::string> presentBlocks;
    std::set<std::pair<std::string_view, std::string_view>> inheritedRoutes;
    std::vector<std::size_t> routeCurveStates;
    if (previous)
        for (const auto& route : previous->connections())
            if (route.inherited || previous->version().value != "2.0.11")
                inheritedRoutes.emplace(route.source, route.destination);
    bool sawRoot = false;
    bool rootClosed = false;

    std::size_t cursor = 0;
    // The stack tracks close order and open tags. presentBlocks tracks required top-level presence.
    while (cursor < data->bytes->size())
    {
        const std::size_t start = data->bytes->find('<', cursor);
        if (start == std::string::npos)
            break;
        Tag tag;
        std::size_t errorOffset = start;
        if (!scanTag(*data->bytes, start, tag, errorOffset))
        {
            addDiagnostic(*data, "malformed-tag", "Cannot parse the tag.", errorOffset);
            break;
        }
        cursor = tag.end;
        if (tag.name == "?")
            continue;

        if (tag.closing)
        {
            if (stack.empty() || stack.back().name != tag.name)
            {
                addDiagnostic(*data, "unbalanced-tag", "Closing tag does not match the open tag.", tag.start);
                if (!stack.empty())
                    stack.pop_back();
                continue;
            }
            StackEntry entry = stack.back();
            stack.pop_back();
            // Pair-tag block spans end only after a matching close tag arrives.
            if (entry.topLevelIndex)
                data->blocks[*entry.topLevelIndex].span.end = tag.end;
            if (entry.connectionIndex)
                data->connections[*entry.connectionIndex].span =
                    lineSpan(*data->bytes, entry.start, tag.end);
            if (entry.expressionCurve)
            {
                if (tag.name == "CURVE_STATE"
                    && data->expressionCurves[*entry.expressionCurve].curveStateSpan.start
                        == entry.start)
                    data->expressionCurves[*entry.expressionCurve].curveStateSpan.end = tag.end;
                else if (tag.name == entry.name && entry.topLevelIndex.has_value())
                    data->expressionCurves[*entry.expressionCurve].span.end = tag.end;
            }
            if (entry.multiModCurve)
            {
                if (tag.name == "CURVE_STATE"
                    && data->multiModCurves[*entry.multiModCurve].curveStateSpan.start
                        == entry.start)
                    data->multiModCurves[*entry.multiModCurve].curveStateSpan.end = tag.end;
                else if (entry.name
                         == "MM_INSTANCE" + std::to_string(
                             data->multiModCurves[*entry.multiModCurve].instance))
                    data->multiModCurves[*entry.multiModCurve].span.end = tag.end;
            }
            if (entry.keytrackingCurve)
            {
                const auto curve = std::find_if(
                    data->keytrackingCurves.begin(), data->keytrackingCurves.end(),
                    [&entry](const KeytrackingCurve& item)
                    { return item.span.start == entry.start; });
                if (curve != data->keytrackingCurves.end())
                    curve->span.end = tag.end;
            }
            if (tag.name == "EQUATOR_PRESET")
                rootClosed = true;
            continue;
        }

        const bool isTopLevel = stack.size() == 1 && stack.front().name == "EQUATOR_PRESET";
        std::optional<std::size_t> topLevelIndex;
        if (isTopLevel)
        {
            // Self-closing and paired top-level tags both count as required block presence.
            topLevelIndex = data->blocks.size();
            data->blocks.push_back({tag.name, {tag.start, tag.end}});
            if (!tag.selfClosing)
                presentBlocks.insert(tag.name);
            else
                presentBlocks.insert(tag.name);
        }

        if (tag.name == "EQUATOR_PRESET" && stack.empty())
        {
            if (sawRoot)
                addDiagnostic(*data, "duplicate-root", "The document has more than one root.", tag.start);
            sawRoot = true;
            const AttributeValue* version = findAttribute(tag, "version");
            const AttributeValue* uuid = findAttribute(tag, "uuid");
            const AttributeValue* tags = findAttribute(tag, "tags");
            const AttributeValue* description = findAttribute(tag, "description");
            const bool legacy = version && isEquator1Version(version->value);
            if (!version || !uuid || !tags || (!description && !legacy))
                addDiagnostic(*data, "missing-root-attribute", "The root is missing a required attribute.", tag.start);
            if (version)
                data->version = *version;
            if (uuid)
                data->uuid = *uuid;
            if (tags)
                data->tags = *tags;
            if (description)
                data->description = *description;
        }

        if (tag.name == "PARAM" && isTopLevel)
        {
            const AttributeValue* id = findAttribute(tag, "id");
            const AttributeValue* value = findAttribute(tag, "value");
            if (id && !value && tag.selfClosing && tag.attributes.size() == 1U)
            {
                placeholders.push_back({id->value, id->valueSpan.start});
                if (!parameterIds.insert(id->value).second)
                    addDiagnostic(*data, "duplicate-param", "A PARAM id occurs more than once.", id->valueSpan.start);
            }
            else if (!id || !value)
                addDiagnostic(*data, "invalid-param", "PARAM requires id and value attributes.", tag.start);
            else
            {
                data->parameters.push_back({
                    id->value,
                    *value,
                    lineSpan(*data->bytes, tag.start, tag.end),
                    {tag.start, tag.end},
                    id->valueSpan,
                    tag.attributes.size(),
                });
                // The parser keeps a duplicate record for diagnostics and still rejects the document.
                validateStoredNumber(*data, *value, id->value);
                if (!parameterIds.insert(id->value).second)
                    addDiagnostic(*data, "duplicate-param", "A PARAM id occurs more than once.", id->valueSpan.start);
            }
        }

        std::optional<std::size_t> connectionIndex;
        if (tag.name == "CONNECTION" && insideModMatrix(stack))
        {
            const AttributeValue* source = findAttribute(tag, "source");
            const AttributeValue* destination = findAttribute(tag, "dest");
            const AttributeValue* weight = findAttribute(tag, "weight");
            const AttributeValue* mapping = findAttribute(tag, "mapping");
            if (!source || !destination || !weight)
                addDiagnostic(*data, "invalid-connection", "CONNECTION requires source, dest, and weight attributes.", tag.start);
            else
            {
                if (!mapping && isEquator1Version(data->version.value))
                    addDiagnostic(*data, "invalid-connection",
                        "Equator 1 CONNECTION requires mapping.", tag.start);
                connectionIndex = data->connections.size();
                data->connections.push_back({
                    source->value, destination->value, *source, *destination, *weight,
                    mapping ? std::optional<AttributeValue>(*mapping) : std::nullopt,
                    {}, {tag.start, tag.end},
                    inheritedRoutes.count({source->value, destination->value}) != 0,
                });
                routeCurveStates.push_back(0);
                validateStoredNumber(*data, *weight, "MODMATRIX weight");
                if (mapping)
                    validateStoredNumber(*data, *mapping, "MODMATRIX mapping");
            }
        }
        else if (tag.name == "CURVE_STATE" && stack.size() > 1
            && stack.back().name == "CONNECTION" && stack.back().connectionIndex)
        {
            ++routeCurveStates[*stack.back().connectionIndex];
        }
        else if (tag.name == "NODE" && insideModMatrix(stack))
        {
            const auto connection = std::find_if(stack.rbegin(), stack.rend(), [](const StackEntry& entry) {
                return entry.connectionIndex.has_value();
            });
            if (connection != stack.rend())
            {
                const bool directCurve = tag.selfClosing && stack.size() > 1
                    && stack.back().name == "CURVE_STATE"
                    && stack[stack.size() - 2].connectionIndex == connection->connectionIndex;
                if (!directCurve)
                    addDiagnostic(*data, "invalid-node",
                        "MODMATRIX NODE must be a self-closing child of CURVE_STATE.", tag.start);
                else
                {
                    // The nearest open CONNECTION owns ordered curve NODE records.
                    const AttributeValue* x = findAttribute(tag, "x");
                    const AttributeValue* y = findAttribute(tag, "y");
                    const AttributeValue* coef = findAttribute(tag, "coef");
                    if (!x || !y)
                        addDiagnostic(*data, "invalid-node", "MODMATRIX NODE requires x and y attributes.", tag.start);
                    else
                    {
                        ModMatrixNode node{*x, *y, coef ? std::optional<AttributeValue>(*coef) : std::nullopt,
                            lineSpan(*data->bytes, tag.start, tag.end)};
                        data->connections[*connection->connectionIndex].nodes.push_back(std::move(node));
                        validateStoredNumber(*data, *x, "MODMATRIX node x");
                        validateStoredNumber(*data, *y, "MODMATRIX node y");
                        if (coef)
                            validateStoredNumber(*data, *coef, "MODMATRIX node coef");
                    }
                }
            }
        }

        std::optional<std::size_t> expressionCurveIndex;
        std::optional<std::size_t> multiModCurveIndex;
        const auto legacyExpression = legacyExpressionName(tag.name);
        if ((expressionBlock(tag.name) || legacyExpression) && isTopLevel)
        {
            expressionCurveIndex = data->expressionCurves.size();
            data->expressionCurves.push_back({
                legacyExpression ? *legacyExpression : tag.name,
                {}, {tag.start, tag.end}, {}});
        }
        else if (tag.name == "CURVE_STATE" && stack.size() == 2
            && stack.back().expressionCurve.has_value()
            && stack.back().name
                == data->expressionCurves[*stack.back().expressionCurve].name)
        {
            expressionCurveIndex = stack.back().expressionCurve;
        }
        else if (tag.name == "NODE" && stack.size() == 3
            && stack[1].expressionCurve.has_value()
            && stack.back().name == "CURVE_STATE")
        {
            expressionCurveIndex = stack[1].expressionCurve;
        }
        else if (tag.name == "Point" && stack.size() == 2
            && stack.back().expressionCurve.has_value())
        {
            expressionCurveIndex = stack.back().expressionCurve;
        }
        if (const auto instance = namedIndex(tag.name, "MM_INSTANCE"))
        {
            if (isTopLevel)
            {
                multiModCurveIndex = data->multiModCurves.size();
                data->multiModCurves.push_back({
                    *instance, {}, {tag.start, tag.end}, {},
                });
            }
        }
        else if (tag.name == "CURVE_STATE" && stack.size() == 2
            && stack.back().multiModCurve.has_value())
        {
            multiModCurveIndex = stack.back().multiModCurve;
        }
        else if (tag.name == "NODE" && stack.size() == 3
            && stack[1].multiModCurve.has_value()
            && stack.back().name == "CURVE_STATE")
        {
            multiModCurveIndex = stack[1].multiModCurve;
        }

        std::optional<std::size_t> samplerModule;
        const bool directSampler = stack.size() == 2
            && stack.front().name == "EQUATOR_PRESET"
            && stack.back().name == "SAMPLER"
            && stack.back().topLevelIndex.has_value();
        if (directSampler && (namedIndex(tag.name, "MODULE") || namedIndex(tag.name, "Module_")))
            samplerModule = namedIndex(tag.name, "MODULE")
                ? namedIndex(tag.name, "MODULE") : namedIndex(tag.name, "Module_");
        else if (stack.size() == 3
            && stack.front().name == "EQUATOR_PRESET"
            && stack[1].name == "SAMPLER"
            && stack[1].topLevelIndex.has_value()
            && stack.back().samplerModule.has_value()
            && (stack.back().name == "MODULE" + std::to_string(*stack.back().samplerModule)
                || stack.back().name == "Module_" + std::to_string(*stack.back().samplerModule)))
        {
            samplerModule = stack.back().samplerModule;
        }

        if (tag.name == "EFFECT_CHAIN" && !tag.closing)
        {
            data->effectChain = EffectChain{
                {tag.start, tag.end},
                findAttribute(tag, "modified")
                    ? std::optional<AttributeValue>(*findAttribute(tag, "modified"))
                    : std::nullopt,
            };
        }
        else if (const auto slot = namedIndex(tag.name, "EFFECT_SLOT"))
        {
            const AttributeValue* categoryId = findAttribute(tag, "categoryId");
            const AttributeValue* modified = findAttribute(tag, "modified");
            if (!categoryId || !modified)
                addDiagnostic(*data, "invalid-effect-slot", "EFFECT_SLOT requires categoryId and modified.", tag.start);
            else
                data->effectSlots.push_back({*slot, *categoryId, *modified, lineSpan(*data->bytes, tag.start, tag.end)});
        }
        else if (const auto curve = keytrackingCurveIndex(tag.name))
        {
            const AttributeValue* mode = findAttribute(tag, "mode");
            if (!mode && !isEquator1Version(data->version.value))
                addDiagnostic(*data, "invalid-keytracking-curve",
                    "KEYTRACKING requires a mode attribute.", tag.start);
            else
            {
                const AttributeValue resolvedMode = mode
                    ? *mode
                    : AttributeValue {"2", {tag.end, tag.end}};   // tropic: no kind written is Limit MAX (fixes.py, "Equator 1's blank key tracking curves")
                data->keytrackingCurves.push_back({
                    *curve, resolvedMode, {}, {tag.start, tag.end},
                });
                if (mode)
                    validateAttributeNumber(*data, *mode, "Keytracking mode");
            }
            if (!tag.selfClosing)
                stack.push_back({tag.name, tag.start, topLevelIndex, std::nullopt, curve,
                    std::nullopt, std::nullopt, std::nullopt});
            continue;
        }
        else if (tag.name == "NODE" && !insideModMatrix(stack))
        {
            const auto keytracking = std::find_if(stack.rbegin(), stack.rend(), [](const StackEntry& entry) {
                return entry.keytrackingCurve.has_value();
            });
            if (keytracking != stack.rend())
            {
                const AttributeValue* pitch = findAttribute(tag, "pitch");
                const AttributeValue* amount = findAttribute(tag, "amount");
                if (!pitch || !amount)
                    addDiagnostic(*data, "invalid-keytracking-node",
                        "KEYTRACKING NODE requires pitch and amount.", tag.start);
                else
                {
                    const KeytrackingPoint point {
                        *keytracking->keytrackingCurve, *pitch, *amount,
                        lineSpan(*data->bytes, tag.start, tag.end),
                    };
                    data->keytrackingPoints.push_back(point);
                    const auto matchingCurve = std::find_if(
                        data->keytrackingCurves.begin(), data->keytrackingCurves.end(),
                        [&point](const KeytrackingCurve& item) { return item.curve == point.curve; });
                    if (matchingCurve != data->keytrackingCurves.end())
                        matchingCurve->points.push_back(point);
                    // tropic: fixes.py, "odd key tracking curves": small numbers are written with an exponent
                    validateStoredNumber(*data, *pitch, "Keytracking pitch");
                    validateStoredNumber(*data, *amount, "Keytracking amount");
                }
            }
            if (expressionCurveIndex && tag.selfClosing && stack.size() == 3
                && stack[1].expressionCurve.has_value()
                && stack.back().name == "CURVE_STATE")
            {
                const AttributeValue* x = findAttribute(tag, "x");
                const AttributeValue* y = findAttribute(tag, "y");
                const AttributeValue* coef = findAttribute(tag, "coef");
                if (!x || !y)
                    addDiagnostic(*data, "invalid-expression-node",
                        "Expression NODE requires x and y attributes.", tag.start);
                else
                {
                    data->expressionCurves[*expressionCurveIndex].points.push_back({
                        *x, *y,
                        coef ? std::optional<AttributeValue>(*coef) : std::nullopt,
                        lineSpan(*data->bytes, tag.start, tag.end),
                    });
                    validateStoredNumber(*data, *x, "Expression node x");
                    validateStoredNumber(*data, *y, "Expression node y");
                    if (coef)
                        validateStoredNumber(*data, *coef, "Expression node coef");
                }
            }
            if (multiModCurveIndex && tag.selfClosing && stack.size() == 3
                && stack[1].multiModCurve.has_value()
                && stack.back().name == "CURVE_STATE")
            {
                const AttributeValue* x = findAttribute(tag, "x");
                const AttributeValue* y = findAttribute(tag, "y");
                const AttributeValue* coef = findAttribute(tag, "coef");
                if (!x || !y)
                    addDiagnostic(*data, "invalid-multi-mod-node",
                        "Multi-mod NODE requires x and y attributes.", tag.start);
                else
                {
                    data->multiModCurves[*multiModCurveIndex].points.push_back({
                        *x, *y,
                        coef ? std::optional<AttributeValue>(*coef) : std::nullopt,
                        lineSpan(*data->bytes, tag.start, tag.end),
                    });
                    validateStoredNumber(*data, *x, "Multi-mod node x");
                    validateStoredNumber(*data, *y, "Multi-mod node y");
                    if (coef)
                        validateStoredNumber(*data, *coef, "Multi-mod node coef");
                }
            }
        }
        else if (tag.name == "Point" && tag.selfClosing && expressionCurveIndex
            && stack.size() == 2 && stack.back().expressionCurve.has_value())
        {
            const AttributeValue* x = findAttribute(tag, "X");
            const AttributeValue* y = findAttribute(tag, "Y");
            const AttributeValue* coefficient = findAttribute(tag, "Coefficient");
            if (!x || !y)
                addDiagnostic(*data, "invalid-expression-node",
                    "Legacy Point requires X and Y attributes.", tag.start);
            else
            {
                data->expressionCurves[*expressionCurveIndex].points.push_back({
                    *x, *y,
                    coefficient ? std::optional<AttributeValue>(*coefficient)
                                : std::nullopt,
                    lineSpan(*data->bytes, tag.start, tag.end),
                });
                validateStoredNumber(*data, *x, "Expression point X");
                validateStoredNumber(*data, *y, "Expression point Y");
                if (coefficient)
                    validateStoredNumber(
                        *data, *coefficient, "Expression point Coefficient");
            }
        }
        else if (const auto instance = namedIndex(tag.name, "MM_INSTANCE"))
        {
            if (stack.size() == 2 && stack.front().name == "EQUATOR_PRESET"
                && stack.back().name == "MULTI_MOD" && stack.back().topLevelIndex)
            {
                const AttributeValue* uuid = findAttribute(tag, "uuid");
                const AttributeValue* modified = findAttribute(tag, "modified");
                if (!uuid || !modified)
                    addDiagnostic(*data, "invalid-multi-mod-reference",
                        "Multi-mod references require uuid and modified attributes.", tag.start);
                else
                {
                    data->multiModReferences.push_back({
                        *instance, *uuid, *modified, lineSpan(*data->bytes, tag.start, tag.end),
                    });
                    validateAttributeNumber(*data, *modified, "Multi-mod modified");
                }
            }
        }
        else if ((tag.name == "INSTRUMENT" || tag.name == "Instrument")
            && samplerModule && stack.size() == 3
            && (stack.back().name
                    == "MODULE" + std::to_string(*samplerModule)
                || stack.back().name
                    == "Module_" + std::to_string(*samplerModule)))
        {
            const AttributeValue* uuid = findAttribute(tag, "uuid");
            const AttributeValue* legacyUuid = findAttribute(tag, "UUID");
            const AttributeValue* name = findAttribute(tag, "name");
            const AttributeValue* legacyName = findAttribute(tag, "Name");
            uuid = uuid ? uuid : legacyUuid;
            name = name ? name : legacyName;
            if (!uuid || !name)
                addDiagnostic(*data, "invalid-sampler-instrument",
                    "SAMPLER INSTRUMENT requires uuid and name attributes.", tag.start);
            else
                data->samplerInstruments.push_back({
                    *samplerModule + (isEquator1Version(data->version.value) ? 3 : 0),
                    *uuid, *name, lineSpan(*data->bytes, tag.start, tag.end),
                });
        }
        else if (const auto source = namedIndex(tag.name, "SLOT"))
        {
            if (stack.size() == 2 && stack.front().name == "EQUATOR_PRESET"
                && stack.back().name == "WAVETABlE" && stack.back().topLevelIndex)
            {
                const AttributeValue* id = findAttribute(tag, "id");
                const AttributeValue* name = findAttribute(tag, "name");
                if (!id)
                    addDiagnostic(*data, "invalid-wavetable-slot", "WAVETABlE SLOT requires id.", tag.start);
                else
                    data->wavetableSlots.push_back({
                        *source, *id,
                        name ? std::optional<AttributeValue>(*name) : std::nullopt,
                        lineSpan(*data->bytes, tag.start, tag.end),
                    });
            }
        }

        if ((tag.name == "Macro:0" || tag.name == "Macro:1" || tag.name == "Macro:2"
            || tag.name == "Macro:3" || tag.name == "Macro:4")
            && isEquator1Version(data->version.value)
            && (isTopLevel || (stack.size() == 2
                && stack.front().name == "EQUATOR_PRESET"
                && stack.back().name == "MacroValues")))
        {
            const AttributeValue* value = findAttribute(tag, "Value");
            if (!value)
                addDiagnostic(*data, "invalid-macro", "Legacy Macro requires a Value attribute.", tag.start);
            else
            {
                validateStoredNumber(*data, *value, "Macro value");
                data->legacyMacroValues.push_back({
                    static_cast<std::size_t>(tag.name.back() - '0'),
                    *value, lineSpan(*data->bytes, tag.start, tag.end)});
            }
        }

        if (tag.name == "CURVE_STATE" && expressionCurveIndex
            && stack.size() == 2
            && stack.back().name == data->expressionCurves[*expressionCurveIndex].name)
            data->expressionCurves[*expressionCurveIndex].curveStateSpan = {tag.start, tag.end};
        if (tag.name == "CURVE_STATE" && multiModCurveIndex
            && stack.size() == 2 && stack.back().multiModCurve.has_value())
            data->multiModCurves[*multiModCurveIndex].curveStateSpan = {tag.start, tag.end};

        if (!tag.selfClosing)
        {
            stack.push_back({tag.name, tag.start, topLevelIndex, connectionIndex,
                std::nullopt, expressionCurveIndex, multiModCurveIndex, samplerModule});
        }
    }

    if (!sawRoot)
        addDiagnostic(*data, "missing-root", "EQUATOR_PRESET root is missing.", 0);
    if (sawRoot && !rootClosed)
        addDiagnostic(*data, "unbalanced-root", "EQUATOR_PRESET root is not closed.", 0);
    for (const StackEntry& entry : stack)
        addDiagnostic(*data, "unclosed-tag", std::string("Tag ") + entry.name + " is not closed.", entry.start);
    for (std::size_t route = 0; route < data->connections.size(); ++route)
        if (routeCurveStates[route] != 1 && !isEquator1Version(data->version.value))
            addDiagnostic(*data, "invalid-connection",
                "CONNECTION requires exactly one direct CURVE_STATE.", data->connections[route].span.start);
    if (data->version.value != "2.0.11")
        addDiagnostic(*data, "invalid-version", "Preset format must be 2.0.11.", data->version.valueSpan.start);
    if (!validUuid(data->uuid.value))
        addDiagnostic(*data, "invalid-uuid", "Preset UUID must be 32 lowercase hexadecimal characters.", data->uuid.valueSpan.start);
    // Presence is separate from nesting balance because required blocks can be empty or self-closing.
    if (!isEquator1Version(data->version.value))
        for (const char* required : requiredBlocks)
        {
            if (presentBlocks.find(required) == presentBlocks.end())
                addDiagnostic(*data, "missing-block", std::string("Required top-level block is missing: ") + required + ".", 0);
        }

    if (!placeholders.empty())
    {
        std::set<std::string> seen;
        bool validTemplate = data->version.value == "2.0.11"
            && placeholders.size() == templatePlaceholderIds.size();
        for (const auto& placeholder : placeholders)
        {
            if (!templatePlaceholderId(placeholder.id)
                || !seen.insert(placeholder.id).second)
                validTemplate = false;
        }
        if (!validTemplate && !isEquator1Version(data->version.value))
            addDiagnostic(*data, "invalid-param",
                "Valueless PARAM records must be the complete 2.0.11 template set.",
                placeholders.front().offset);
        for (const auto& placeholder : placeholders)
            data->placeholders.push_back(placeholder.id);
    }

    return DocumentFactory::create(std::move(data));
}

} // namespace

ParseResult parse(std::string bytes)
{
    return {parseDocument(std::move(bytes), 0)};
}

bool isEquator1Version(std::string_view version) noexcept
{
    static constexpr std::array<std::string_view, 11> supported {
        "1.9.0", "1.9.1", "1.9.3", "1.9.4", "1.9.6",
        "1.9.7", "1.10.2", "1.11.0", "1.12.1",
        "1.2.0", "1.11.1"};   // tropic: fixes.py, "two more Equator 1 versions"
    return std::find(supported.begin(), supported.end(), version) != supported.end();
}

bool readDecimal(std::string_view token, bool fixedOnly, double& value) noexcept
{
    // tropic (portable): Preset.h says what this is for
    std::size_t at = !token.empty() && token[0] == '-' ? 1U : 0U;
    std::size_t digits = 0;
    bool point = false;
    for (; at < token.size(); ++at)
    {
        if (token[at] >= '0' && token[at] <= '9')
            ++digits;
        else if (token[at] == '.' && !point)
            point = true;
        else
            break;
    }
    if (digits == 0)
        return false;
    if (!fixedOnly && at < token.size() && (token[at] == 'e' || token[at] == 'E'))
    {
        auto end = at + 1;
        if (end < token.size() && (token[end] == '+' || token[end] == '-'))
            ++end;
        const auto first = end;
        while (end < token.size() && token[end] >= '0' && token[end] <= '9')
            ++end;
        if (end != first)
            at = end;   // (an exponent with no digits is left unread, as from_chars leaves it)
    }
    char text[512];
    if (at != token.size() || token.size() >= sizeof(text) - 1)
        return false;
    const char localPoint = *std::localeconv()->decimal_point;
    for (std::size_t i = 0; i < token.size(); ++i)
        text[i] = token[i] == '.' ? localPoint : token[i];
    text[token.size()] = '\0';
    char* end = nullptr;
    value = std::strtod(text, &end);
    return end == text + token.size();
}

std::optional<double> parseStoredNumber(std::string_view token) noexcept
{
    if (token.empty())
        return std::nullopt;
    std::size_t cursor = token.front() == '-' ? 1U : 0U;
    const auto scanDigits = [&] {
        const auto start = cursor;
        while (cursor < token.size() && token[cursor] >= '0' && token[cursor] <= '9')
            ++cursor;
        return cursor != start;
    };
    if (!scanDigits())
        return std::nullopt;
    if (cursor < token.size() && token[cursor] == '.')
    {
        ++cursor;
        if (!scanDigits())
            return std::nullopt;
    }
    if (cursor < token.size() && (token[cursor] == 'e' || token[cursor] == 'E'))
    {
        ++cursor;
        if (cursor < token.size() && (token[cursor] == '+' || token[cursor] == '-'))
            ++cursor;
        if (!scanDigits())
            return std::nullopt;
    }
    if (cursor != token.size())
        return std::nullopt;

    const auto exponent = std::find_if(token.begin(), token.end(),
        [](char character) { return character == 'e' || character == 'E'; });
    const bool nonzeroMantissa = std::any_of(token.begin(), exponent,
        [](char character) { return character >= '1' && character <= '9'; });
    if (!nonzeroMantissa)
        return token.front() == '-' ? -0.0 : 0.0;

    double value = 0.0;
    if (!readDecimal(token, false, value)   // tropic (portable): not std::from_chars (Preset.h says why)
        || !std::isfinite(value) || value == 0.0)
        return std::nullopt;
    return value;
}

bool playable(const PresetDocument& document)
{
    if (document.valid())
        return true;
    if (document.version().value.empty()
        || document.version().value == "2.0.11"
        || ! validUuid(document.uuid().value))
        return false;

    static constexpr std::array<std::string_view, 4> fatalStructure = {
        "missing-root",
        "duplicate-root",
        "unbalanced-root",
        "unclosed-tag",
    };
    return std::none_of(
        document.diagnostics().begin(),
        document.diagnostics().end(),
        [](const Diagnostic& item)
        {
            return std::find(
                fatalStructure.begin(),
                fatalStructure.end(),
                item.code) != fatalStructure.end();
        });
}

bool PlanResult::valid() const
{
    return diagnostics.empty();
}

bool ApplyResult::valid() const
{
    return document && diagnostics.empty();
}

namespace
{

Diagnostic diagnostic(std::string code, std::string message, std::size_t offset = 0)
{
    return {std::move(code), std::move(message), offset};
}

PlanResult planAttribute(const PresetDocument& document, const AttributeValue& value,
    std::string replacement, std::string fieldId)
{
    if (value.valueSpan.start > value.valueSpan.end
        || value.valueSpan.end > document.bytes()->size())
        return {{}, {diagnostic("invalid-span", "The field span is outside the document.")}};
    const std::string original = document.bytes()->substr(
        value.valueSpan.start, value.valueSpan.end - value.valueSpan.start);
    if (original != value.value)
        return {{}, {diagnostic("span-mismatch", "The parsed span no longer matches the document.", value.valueSpan.start)}};
    // The plan retains exact source bytes so apply detects a changed source before mutation.
    return {{
        document.revision(),
        {{value.valueSpan.start, value.valueSpan.end, std::move(replacement), std::move(fieldId), std::move(original)}},
    }, {}};
}

PlanResult planNumber(const PresetDocument& document, const AttributeValue& value,
    std::string replacement, std::string fieldId)
{
    const auto stored = parseStoredNumber(value.value);
    const auto replacementNumber = parseStoredNumber(replacement);
    if (stored && replacementNumber && *stored == *replacementNumber)
        return {{document.revision(), {}}, {}, {}};
    if (!validNumber(replacement))
        return {{}, {diagnostic("invalid-number", "Replacement must be an observed decimal token.")}};
    return planAttribute(document, value, std::move(replacement), std::move(fieldId));
}

bool validMetadata(const std::string& value)
{
    // Equator2 metadata escaping is unknown, so the planner accepts only observed text.
    return value.find_first_of("\"&<\r\n") == std::string::npos;
}

PlanResult planMetadata(const PresetDocument& document, const AttributeValue& value,
    std::string replacement, std::string fieldId)
{
    if (!validMetadata(replacement))
        return {{}, {diagnostic("invalid-metadata", "Metadata must not contain quotes, ampersands, angle brackets, or line breaks.")}};
    return planAttribute(document, value, std::move(replacement), std::move(fieldId));
}

PlanResult fieldMissing(std::string field)
{
    return {{}, {diagnostic("missing-field", "Parsed field is not present: " + std::move(field) + ".")}};
}

class RandomDeviceSource final : public RandomSource
{
public:
    std::uint32_t nextUInt32() override
    {
        return static_cast<std::uint32_t>(device_());
    }

private:
    std::random_device device_;
};

} // namespace

PlanResult planParamValue(const PresetDocument& document, const std::string& id, std::string replacement)
{
    const auto found = std::find_if(document.parameters().begin(), document.parameters().end(),
        [&id](const ParameterRecord& parameter) { return parameter.id == id; });
    if (found == document.parameters().end())
        return fieldMissing(id);
    return planNumber(document, found->value, std::move(replacement), "PARAM." + id + ".value");
}

PlanResult planModMatrixWeight(const PresetDocument& document, std::size_t connectionIndex, std::string replacement)
{
    if (connectionIndex >= document.connections().size())
        return fieldMissing("MODMATRIX.connection.weight");
    return planNumber(document, document.connections()[connectionIndex].weight,
        std::move(replacement), "MODMATRIX.connection." + std::to_string(connectionIndex) + ".weight");
}

PlanResult planModMatrixNodeX(const PresetDocument& document, std::size_t connectionIndex,
    std::size_t nodeIndex, std::string replacement)
{
    if (connectionIndex >= document.connections().size()
        || nodeIndex >= document.connections()[connectionIndex].nodes.size())
        return fieldMissing("MODMATRIX.connection.node.x");
    return planNumber(document, document.connections()[connectionIndex].nodes[nodeIndex].x,
        std::move(replacement), "MODMATRIX.connection." + std::to_string(connectionIndex)
            + ".node." + std::to_string(nodeIndex) + ".x");
}

PlanResult planModMatrixNodeY(const PresetDocument& document, std::size_t connectionIndex,
    std::size_t nodeIndex, std::string replacement)
{
    if (connectionIndex >= document.connections().size()
        || nodeIndex >= document.connections()[connectionIndex].nodes.size())
        return fieldMissing("MODMATRIX.connection.node.y");
    return planNumber(document, document.connections()[connectionIndex].nodes[nodeIndex].y,
        std::move(replacement), "MODMATRIX.connection." + std::to_string(connectionIndex)
            + ".node." + std::to_string(nodeIndex) + ".y");
}

PlanResult planModMatrixNodeCoef(const PresetDocument& document, std::size_t connectionIndex,
    std::size_t nodeIndex, std::string replacement)
{
    if (connectionIndex >= document.connections().size()
        || nodeIndex >= document.connections()[connectionIndex].nodes.size())
        return fieldMissing("MODMATRIX.connection.node.coef");
    const auto& node = document.connections()[connectionIndex].nodes[nodeIndex];
    std::string field = "MODMATRIX.connection." + std::to_string(connectionIndex)
        + ".node." + std::to_string(nodeIndex) + ".coef";
    const auto bend = parseStoredNumber(replacement);
    if (!validNumber(replacement) || !bend || *bend < -1.0 || *bend > 1.0)
        return {{}, {diagnostic("invalid-number", "A curve bend must be a decimal token from -1 to 1.")}};
    if (node.coef)
        return planNumber(document, *node.coef, std::move(replacement), std::move(field));
    if (nodeIndex + 1 == document.connections()[connectionIndex].nodes.size())
        return fieldMissing("MODMATRIX.connection.node.coef");
    if (*bend == 0.0)
        return {{document.revision(), {}}, {}, {}};
    const std::size_t quote = node.y.valueSpan.end;
    if (quote >= document.bytes()->size() || (*document.bytes())[quote] != '"')
        return {{}, {diagnostic("span-mismatch", "The curve node y value has no closing quote.", quote)}};
    return {{
        document.revision(),
        {{quote + 1, quote + 1, " coef=\"" + replacement + "\"", std::move(field), ""}},
    }, {}};
}

PlanResult planRootUuid(const PresetDocument& document, std::string replacement)
{
    if (!validUuid(replacement))
        return {{}, {diagnostic("invalid-uuid", "Replacement UUID must be 32 lowercase hexadecimal characters.")}};
    return planAttribute(document, document.uuid(), std::move(replacement), "EQUATOR_PRESET.uuid");
}

PlanResult planRootTags(const PresetDocument& document, std::string replacement)
{
    return planMetadata(document, document.tags(), std::move(replacement), "EQUATOR_PRESET.tags");
}

std::optional<PresetType> rootPresetType(const PresetDocument& document)
{
    const auto& tags = document.tags().value;
    const auto comma = tags.rfind(',');
    std::string_view last(tags.data() + (comma == std::string::npos ? 0 : comma + 1),
                          tags.size() - (comma == std::string::npos ? 0 : comma + 1));
    while (!last.empty() && std::isspace(static_cast<unsigned char>(last.front())))
        last.remove_prefix(1);
    while (!last.empty() && std::isspace(static_cast<unsigned char>(last.back())))
        last.remove_suffix(1);
    if (last == "5D")
        return PresetType::Mpe;
    if (last == "2D")
        return PresetType::Standard;
    return std::nullopt;
}

PlanResult planRootPresetType(const PresetDocument& document, PresetType type)
{
    const auto& tags = document.tags();
    const auto comma = tags.value.rfind(',');
    const std::size_t start = comma == std::string::npos ? 0 : comma + 1;
    std::size_t first = start;
    std::size_t end = tags.value.size();
    while (first < end && std::isspace(static_cast<unsigned char>(tags.value[first])))
        ++first;
    while (end > first && std::isspace(static_cast<unsigned char>(tags.value[end - 1])))
        --end;
    const std::string_view last(tags.value.data() + first, end - first);
    const std::string replacement = type == PresetType::Mpe ? "5D" : "2D";
    if (last == "5D" || last == "2D")
    {
        AttributeValue typeTag { std::string(last),
            {tags.valueSpan.start + first, tags.valueSpan.start + end} };
        return planAttribute(document, typeTag, replacement, "EQUATOR_PRESET.tags.type");
    }
    AttributeValue append { {}, {tags.valueSpan.end, tags.valueSpan.end} };
    const std::string addition = (tags.value.empty() ? "" : ",") + replacement;
    return planAttribute(document, append, addition, "EQUATOR_PRESET.tags.type");
}

PlanResult planRootDescription(const PresetDocument& document, std::string replacement)
{
    return planMetadata(document, document.description(), std::move(replacement), "EQUATOR_PRESET.description");
}

PlanResult planReplacement(const PresetDocument& document, const AttributeValue& value,
    std::string replacement, std::string fieldId)
{
    return planAttribute(document, value, std::move(replacement), std::move(fieldId));
}

ApplyResult apply(const PresetDocument& document, EditPlan plan)
{
    // Revision binding rejects a plan produced for another snapshot of the same bytes.
    if (document.revision() != plan.sourceRevision)
        return {{}, {diagnostic("stale-revision", "The edit plan belongs to another document revision.", plan.sourceRevision)}};

    // The sort gives overlap checks and reverse splices one stable byte-offset order.
    std::sort(plan.edits.begin(), plan.edits.end(), [](const Edit& left, const Edit& right) {
        if (left.start != right.start)
            return left.start < right.start;
        return left.end < right.end;
    });
    for (std::size_t index = 0; index < plan.edits.size(); ++index)
    {
        const Edit& edit = plan.edits[index];
        if (edit.start > edit.end || edit.end > document.bytes()->size())
            return {{}, {diagnostic("invalid-span", "The edit span is outside the document.", edit.start)}};
        if (document.bytes()->substr(edit.start, edit.end - edit.start) != edit.expectedOriginal)
            return {{}, {diagnostic("expected-original", "The source bytes do not match the edit plan.", edit.start)}};
        if (index > 0
            && (edit.start < plan.edits[index - 1].end
                || edit.start == plan.edits[index - 1].start))
            return {{}, {diagnostic("overlap", "The edit spans overlap.", edit.start)}};
    }

    std::string edited = *document.bytes();
    // Reverse splices keep every earlier source offset valid when replacements change length.
    for (auto edit = plan.edits.rbegin(); edit != plan.edits.rend(); ++edit)
        edited.replace(edit->start, edit->end - edit->start, edit->replacement);
    // One full reparse validates all structure and refreshes spans for the revised document.
    auto parsed = parseDocument(std::move(edited), document.revision() + 1, &document);
    return {parsed, parsed->diagnostics()};
}

std::string newPresetUuid(RandomSource& source)
{
    std::ostringstream output;
    output << std::hex << std::nouppercase << std::setfill('0');
    for (int index = 0; index < 4; ++index)
        output << std::setw(8) << source.nextUInt32();
    return output.str();
}

std::string newPresetUuid()
{
    RandomDeviceSource source;
    return newPresetUuid(source);
}

std::string emitCanonical(const Baseline& source, const std::string& uuid)
{
    if (!validUuid(uuid))
        throw std::invalid_argument("uuid must be 32 lowercase hexadecimal characters");

    std::string output = source.layout.xmlDeclaration;
    output += source.layout.newline;
    // Blank lines and the wrapped description are format bytes, not presentation.
    for (int line = 0; line < source.layout.blankLinesAfterDeclaration; ++line)
        output += source.layout.newline;
    output += "<EQUATOR_PRESET version=\"" + source.version + "\" uuid=\"" + uuid
        + "\" tags=\"" + source.tags + "\"" + source.layout.newline
        + source.layout.rootContinuationIndent + "description=\"" + source.description
        + "\">" + source.layout.newline;
    for (const BaselinePart& part : source.parts)
    {
        // Opaque segments preserve the exact order and text of all unsupported sections.
        if (part.kind == BaselinePartKind::Opaque)
        {
            output += part.opaqueText;
            continue;
        }
        if (part.parameterIndex >= source.parameters.size())
            throw std::invalid_argument("baseline parameter index is out of range");
        const BaselineParameter& parameter = source.parameters[part.parameterIndex];
        // Parameter parts keep schema order, exact IDs, and exact default numeric tokens.
        output += source.layout.elementIndent + "<PARAM id=\"" + parameter.id
            + "\" value=\"" + parameter.defaultToken + "\"/>" + source.layout.newline;
    }
    // The final newline belongs to the observed document and the generated bytes.
    output += "</EQUATOR_PRESET>" + source.layout.newline;
    return output;
}

} // namespace solstice::preset
