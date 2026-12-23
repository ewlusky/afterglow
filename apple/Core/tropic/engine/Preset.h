#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Exact preset format 2.0.11 byte-level preset module.
// The module uses pure C++ and no XML DOM, JUCE, or Windows path types.
// Parsing, planning, and emission allocate memory and must not run on the audio thread.

namespace solstice::preset
{

/// A half-open source byte range. The end offset points one byte past the last byte.
/// A span uses offsets into PresetDocument::bytes() and stays valid while that document lives.
struct ByteSpan
{
    std::size_t start = 0;
    std::size_t end = 0;
};

/// A copied attribute value and its owned-document byte span.
/// The value owns its text. The span remains meaningful only with the source document.
struct AttributeValue
{
    std::string value;
    ByteSpan valueSpan;
};

/// One parse, plan, or apply error. offset is a byte offset into the relevant source.
struct Diagnostic
{
    std::string code;
    std::string message;
    std::size_t offset = 0;
};

/// One PARAM record. id is the native Equator2 parameter ID.
/// value owns the copied text. span includes the line. tagSpan and idSpan
/// locate exact conversion spans. Values and spans use the document lifetime.
struct ParameterRecord
{
    std::string id;
    AttributeValue value;
    ByteSpan span;
    ByteSpan tagSpan;
    ByteSpan idSpan;
    std::size_t attributeCount = 0;
};

/// One top-level element range. span is half-open.
/// The span covers the tag, or both paired tags and their content.
struct TopLevelBlock
{
    std::string name;
    ByteSpan span;
};

/// One modulation curve node. The coef attribute is optional because a CURVE_STATE outside MODMATRIX omits it on the last node.
/// span covers the full source line of the NODE tag, with its line ending.
struct ModMatrixNode
{
    AttributeValue x;
    AttributeValue y;
    std::optional<AttributeValue> coef;
    ByteSpan span;
};

/// One modulation connection with its weight and ordered curve nodes.
/// Equator 1 stores a transfer coefficient in optional mapping and no curve nodes.
struct ModMatrixConnection
{
    std::string source;
    std::string destination;
    AttributeValue sourceAttribute;
    AttributeValue destinationAttribute;
    AttributeValue weight;
    std::optional<AttributeValue> mapping;
    std::vector<ModMatrixNode> nodes;
    ByteSpan span;
    /// True for an endpoint pair from an older file. Edits keep this flag in memory.
    bool inherited = false;
};

/// One effect slot in EFFECT_CHAIN. The values and span share the source document lifetime.
struct EffectSlot
{
    std::size_t index = 0;
    AttributeValue categoryId;
    AttributeValue modified;
    ByteSpan span;
};

/// The opening EFFECT_CHAIN tag and its optional modified attribute.
struct EffectChain
{
    ByteSpan span;
    std::optional<AttributeValue> modified;
};

/// One direct NODE in one KEYTRACKING block.
struct KeytrackingPoint
{
    std::size_t curve = 0;
    AttributeValue pitch;
    AttributeValue amount;
    ByteSpan span;
};

/// One native KEYTRACKING block and its ordered points.
/// The values own their text. Spans remain meaningful only with the source document.
struct KeytrackingCurve
{
    std::size_t curve = 0;
    AttributeValue mode;
    std::vector<KeytrackingPoint> points;
    ByteSpan span;
};

/// One ordered point in an MPE Expression curve.
/// The values own their text. Spans remain meaningful only with the source document.
struct CurvePoint
{
    AttributeValue x;
    AttributeValue y;
    std::optional<AttributeValue> coef;
    ByteSpan span;
};

/// One STRIKE, GLIDE, SLIDE, PRESS, or LIFT block and its ordered points.
/// The curve name and points own their values. Spans use the source document.
struct ExpressionCurve
{
    std::string name;
    std::vector<CurvePoint> points;
    ByteSpan span;
    ByteSpan curveStateSpan;
};

/// One native MM_INSTANCE block and its ordered curve points.
/// The values own their text. Spans remain meaningful only with the source document.
struct MultiModCurve
{
    std::size_t instance = 0;
    std::vector<CurvePoint> points;
    ByteSpan span;
    ByteSpan curveStateSpan;
};

/// One Multi-mod instance reference in the MULTI_MOD block.
/// The values own their text. Spans remain meaningful only with the source document.
struct MultiModReference
{
    std::size_t instance = 0;
    AttributeValue uuid;
    AttributeValue modified;
    ByteSpan span;
};

/// One source slot in WAVETABlE.
struct WavetableSlot
{
    std::size_t source = 0;
    AttributeValue id;
    std::optional<AttributeValue> name;
    ByteSpan span;
};

/// One source slot in SAMPLER.
/// UUID and name values own their text. Spans use the source document.
struct SamplerInstrument
{
    std::size_t source = 0;
    AttributeValue uuid;
    AttributeValue name;
    ByteSpan span;
};

/// One legacy `Macro:n` value. The index is zero-based.
/// The value owns its text. The span remains meaningful only with the source document.
struct LegacyMacroValue
{
    std::size_t index = 0;
    AttributeValue value;
    ByteSpan span;
};

/// An immutable parsed document that shares its exact source bytes.
/// Read access is safe from multiple threads. The document contains no parse or edit mutation API.
class PresetDocument
{
public:
    /// Opaque state that clients cannot construct.
    struct Data;

    /// Returns the shared, immutable source bytes.
    const std::shared_ptr<const std::string>& bytes() const;
    /// Returns the edit revision. Parsing starts at zero.
    /// apply stores the source revision plus one in each returned revised document.
    std::uint64_t revision() const;
    /// Returns the root version and its source span.
    const AttributeValue& version() const;
    /// Returns the root UUID and its source span.
    const AttributeValue& uuid() const;
    /// Returns the root tags and their source span.
    const AttributeValue& tags() const;
    /// Returns the root description and its source span.
    const AttributeValue& description() const;
    /// Returns immutable parsed parameter records.
    const std::vector<ParameterRecord>& parameters() const;
    /// Returns the occupied IDs of valueless template and Equator 1 PARAM records.
    /// The strings share the document lifetime. The operation cannot fail.
    const std::vector<std::string>& placeholders() const;
    /// Returns immutable top-level block ranges.
    const std::vector<TopLevelBlock>& blocks() const;
    /// Returns immutable modulation connections and curve nodes.
    const std::vector<ModMatrixConnection>& connections() const;
    /// Returns the 12 effect slots in source order.
    const std::vector<EffectSlot>& effectSlots() const;
    /// Returns the parsed EFFECT_CHAIN opening tag.
    const std::optional<EffectChain>& effectChain() const;
    /// Returns all Keytracking points in curve and source order.
    const std::vector<KeytrackingPoint>& keytrackingPoints() const;
    /// Returns the four native Keytracking curves in source order.
    const std::vector<KeytrackingCurve>& keytrackingCurves() const;
    /// Returns all 20 MPE Expression curves in source order.
    const std::vector<ExpressionCurve>& expressionCurves() const;
    /// Returns both native Multi-mod curves in source order.
    const std::vector<MultiModCurve>& multiModCurves() const;
    /// Returns both Multi-mod references in source order.
    const std::vector<MultiModReference>& multiModReferences() const;
    /// Returns all six wavetable slots in source order.
    const std::vector<WavetableSlot>& wavetableSlots() const;
    /// Returns all parsed sampler instruments in document order.
    const std::vector<SamplerInstrument>& samplerInstruments() const;
    /// Returns legacy Macro values in source order. The current format returns an empty list.
    /// The values and spans own no bytes outside the document lifetime. The operation cannot fail.
    const std::vector<LegacyMacroValue>& legacyMacroValues() const;
    /// Returns all parser diagnostics.
    const std::vector<Diagnostic>& diagnostics() const;
    /// Returns true when the parser found no diagnostic.
    bool valid() const;

private:
    explicit PresetDocument(std::shared_ptr<const Data> data);
    std::shared_ptr<const Data> data_;

    friend class DocumentFactory;
};

/// The parse result. parse() always stores a non-null document, including an invalid document.
/// A default-constructed result has no document and is invalid.
struct ParseResult
{
    std::shared_ptr<const PresetDocument> document;
    /// Returns true only when document exists and has no diagnostic.
    bool valid() const;
    /// Returns the document diagnostics, or an empty static list when document is null.
    const std::vector<Diagnostic>& diagnostics() const;
};

/// Parses exact source bytes and returns format errors as diagnostics.
/// The function does not use an XML DOM. Allocation exceptions propagate.
ParseResult parse(std::string bytes);

/// Parses the stored-number grammar for a PARAM value or MODMATRIX weight.
/// The call is thread-safe and has no retained state. It returns no value for
/// malformed, nonfinite, overflow, or nonzero underflow tokens.
std::optional<double> parseStoredNumber(std::string_view token) noexcept;

/// Returns true for an Equator 1 version that the native translator supports.
/// Any thread can call it. The function owns no state and cannot fail.
bool isEquator1Version(std::string_view version) noexcept;

/// Returns true when the host can play the parsed document.
/// Any thread can call it. It reads immutable state, owns no result state, and cannot fail.
bool playable(const PresetDocument& document);

/// One exact replacement. start and end form a half-open range, and fieldId names the owned field.
struct Edit
{
    std::size_t start = 0;
    std::size_t end = 0;
    std::string replacement;
    std::string fieldId;
    std::string expectedOriginal;
};

/// A value-owned plan for an apply operation.
/// sourceRevision binds the plan to one document revision.
struct EditPlan
{
    std::uint64_t sourceRevision = 0;
    std::vector<Edit> edits;
};

/// A typed edit plan and its planning diagnostics.
/// Planners return format errors in diagnostics. They allocate and propagate allocation exceptions.
/// Planners read an immutable document and do not retain document references.
struct PlanResult
{
    EditPlan plan;
    std::vector<Diagnostic> diagnostics;
    struct Warning
    {
        std::string code;
        std::string message;
        std::vector<std::string> fields;
    };
    std::vector<Warning> warnings;
    /// Returns true when diagnostics is empty.
    bool valid() const;
};

/// Native Equator2 effect type numbers. Empty is 0.
enum class EffectType
{
    Empty = 0,
    Bitcrusher = 1,
    SimpleDist = 2,
    Eq = 3,
    Chorus = 4,
    SimpleDelay = 5,
    ModelDelay = 6,
    GrainDelay = 7,
    RoomReverb = 8,
    BigReverb = 9,
    Filter = 10,
    Compressor = 11,
    ModelDist = 12,
    Flanger = 13,
    Phaser = 14,
    NoiseGate = 15,
    UtilityGain = 16,
};

/// Native source engine type numbers.
enum class SourceType
{
    Wavetable = 0,
    Sampler = 1,
    Noise = 2,
    Granular = 3,
};

/// An apply result. Preflight failures leave document null and the source document unchanged.
/// Reparse failures leave a non-null revised document with diagnostics.
struct ApplyResult
{
    std::shared_ptr<const PresetDocument> document;
    std::vector<Diagnostic> diagnostics;
    /// Returns true only when document exists and has no diagnostic.
    bool valid() const;
};

/// The preset type that Studio Player reads from the last root tag.
/// The value owns no state and cannot fail.
enum class PresetType
{
    Mpe,
    Standard
};

/// Returns the type in the last root tag when it is 5D or 2D.
/// The caller owns the returned value. This read is thread-safe. No file I/O occurs.
std::optional<PresetType> rootPresetType(const PresetDocument& document);
/// Plans one root-tag type edit. Existing 5D or 2D bytes are the only replaced
/// span. A missing type appends one tag. The planner owns the plan and returns
/// format errors in diagnostics.
PlanResult planRootPresetType(const PresetDocument& document, PresetType type);

/// Plans one PARAM value replacement with field ID PARAM.<id>.value.
/// The planner validates the observed decimal token and returns format errors as diagnostics.
PlanResult planParamValue(const PresetDocument& document, const std::string& id, std::string replacement);
/// Plans one new PARAM line before the root close tag with field ID PARAM.<id>.add.
/// Use it to set a field that an upgraded older preset does not store.
/// The new line copies the indent of the last PARAM line and the file line ending.
/// The planner returns a diagnostic when the ID is present or unsafe, when the
/// value is not a decimal token, or when the insertion point has unknown bytes.
PlanResult planParamAdd(const PresetDocument& document, const std::string& id, std::string value);
/// Plans one modulation weight replacement with field ID MODMATRIX.connection.<i>.weight.
/// The planner returns missing-field or invalid-number diagnostics.
PlanResult planModMatrixWeight(const PresetDocument& document, std::size_t connectionIndex, std::string replacement);
/// Plans one curve x replacement with field ID MODMATRIX.connection.<i>.node.<j>.x.
/// The planner returns missing-field or invalid-number diagnostics.
PlanResult planModMatrixNodeX(const PresetDocument& document, std::size_t connectionIndex,
    std::size_t nodeIndex, std::string replacement);
/// Plans one curve y replacement with field ID MODMATRIX.connection.<i>.node.<j>.y.
/// The planner returns missing-field or invalid-number diagnostics.
PlanResult planModMatrixNodeY(const PresetDocument& document, std::size_t connectionIndex,
    std::size_t nodeIndex, std::string replacement);
/// Plans one curve coef (segment bend) change with field ID MODMATRIX.connection.<i>.node.<j>.coef.
/// A stored coef gets a replacement. A node without coef, other than the last node, gets
/// ` coef="<v>"` after its y value. A zero bend on a node without coef is an empty plan.
/// The planner returns missing-field, or invalid-number for a token outside -1 to 1.
PlanResult planModMatrixNodeCoef(const PresetDocument& document, std::size_t connectionIndex,
    std::size_t nodeIndex, std::string replacement);
/// Adds one route curve node as its own line inside a segment with positive width.
/// The new node writes coef="0.0". The x value must be strictly between the x values of its
/// neighbors. The curve keeps at most 16 nodes. Unknown connection bytes return blocked-plan.
/// Pure function. Any thread can call it. Allocation can throw an exception.
PlanResult planModMatrixNodeAdd(const PresetDocument& document, std::size_t connectionIndex,
    std::string x, std::string y);
/// Removes one interior route curve node with its own line. The end nodes and a two-node
/// curve stay in place. Unknown connection bytes return blocked-plan.
/// Pure function. Any thread can call it. Allocation can throw an exception.
PlanResult planModMatrixNodeRemove(const PresetDocument& document, std::size_t connectionIndex,
    std::size_t nodeIndex);
/// Sets a route curve back to the straight line from (0,0) to (1,1). The plan removes each
/// interior node line and writes only the end node values that differ from 0 or 1 and each
/// nonzero end bend. A straight curve gives an empty plan. The weight, the endpoints of the
/// connection, and the other bytes stay. Unknown connection bytes, a curve with fewer than two
/// nodes, or a node that shares its line return blocked-plan.
/// Pure function. Any thread can call it. Allocation can throw an exception.
PlanResult planModMatrixCurveReset(const PresetDocument& document, std::size_t connectionIndex);
/// Plans one exact effect type change. Routes to removed settings stay in place.
/// A missing-destination warning names those routes. Slot numbers are one-based.
/// The plan owns all replacements and returns unsupported-format errors.
PlanResult planEffectType(const PresetDocument& document, std::size_t slot, EffectType type);
/// Moves an effect to an empty slot, or swaps it with an occupied slot.
/// Slot numbers are one-based. The planner rejects unproven route destinations.
PlanResult planEffectMove(const PresetDocument& document, std::size_t fromSlot, std::size_t toSlot);
/// Adds a modulation route in native destination order. A duplicate pair returns an empty plan.
/// The planner accepts proven destinations and returns blocked-plan for all other destinations.
/// The new route writes weight as given. A weight that is not a number from -2 to 2
/// returns invalid-number. One add with a weight is one edit and one undo step.
PlanResult planModMatrixAdd(const PresetDocument& document, std::string source, std::string destination,
    std::string weight = "1.0");
/// Removes one connection by its position in the source revision.
PlanResult planModMatrixRemove(const PresetDocument& document, std::size_t connectionIndex);
/// The PARAM ID that one MODMATRIX destination modulates, and the scale of the
/// Equator2 MOD MATRIX AMOUNT. The shown amount in percent is weight * 100 * amountScale.
struct RouteDestinationField
{
    std::string field;
    double amountScale { 1.0 };
};
/// Maps a destination such as "Source 2:3" or "Effect 4:119" to its PARAM ID, for example
/// "Source 2 Pan" or "Effect 4 Utility Pan". The route index evidence gives the names and the
/// scales for instance 1 of each module. The same index names the same setting in each instance.
/// Returns no value for an unknown module or an index without a proven setting.
/// Pure function. Any thread can call it.
std::optional<RouteDestinationField> routeDestinationField(std::string_view destination);
/// One setting of an effect type: the PARAM name after "Effect N ", the native default token,
/// and the raw range from the VST3 readback evidence. A step of 0 gives a continuous value.
struct EffectSetting
{
    std::string name;
    std::string defaultValue;
    double minimum { 0.0 };
    double maximum { 1.0 };
    double step { 0.0 };
};
/// Returns the settings of an effect type in native order. Empty gives no settings.
/// Pure function. Any thread can call it. Allocation can throw an exception.
std::vector<EffectSetting> effectSettings(EffectType type);
/// Changes one source between any two of Wavetable, Sampler, Noise, and Granular. The plan removes the
/// settings of the old type and writes the native defaults of the new type. It keeps the WAVETABlE and
/// SAMPLER references and the routes to removed settings. Source numbers are one-based.
/// A transition to or from Sampler or Granular needs a known SAMPLER block that selects one instrument
/// with a hyphenated UUID for the source. Otherwise the plan is blocked.
/// Warnings use settings-reset for settings and missing-destination for routes.
/// Pure function. Any thread can call it. Allocation can throw an exception.
PlanResult planSourceType(const PresetDocument& document, std::size_t source, SourceType type);
/// Plans one wavetable ID and optional name change for one source.
PlanResult planWavetableChoice(const PresetDocument& document, std::size_t source,
    std::string id, std::optional<std::string> name);
/// Plans one sampler UUID and name change for one source.
/// A missing SAMPLER block returns a planning diagnostic.
/// The planner never invents references for unselected modules.
PlanResult planSamplerInstrumentChoice(const PresetDocument& document, std::size_t source,
    std::string uuid, std::string name);
/// Adds one Keytracking point at the position selected by pitch order.
PlanResult planKeytrackingPointAdd(const PresetDocument& document, std::size_t curve,
    std::string pitch, std::string amount);
/// Moves one Keytracking point while it remains between its source neighbors.
PlanResult planKeytrackingPointMove(const PresetDocument& document, std::size_t curve,
    std::size_t point, std::string pitch, std::string amount);
/// Removes one Keytracking point while at least two points remain.
PlanResult planKeytrackingPointRemove(const PresetDocument& document, std::size_t curve,
    std::size_t point);
/// Moves one interior MPE Expression point while it remains between its source neighbors.
/// The first and last points cannot move.
PlanResult planExpressionPointMove(const PresetDocument& document, std::string curve,
    std::size_t point, std::string x, std::string y);
/// Adds one interior MPE Expression point.
/// The planner expands an empty native curve to its linear end points and the new point.
PlanResult planExpressionPointAdd(const PresetDocument& document, std::string curve,
    std::string x, std::string y);
/// Removes one interior MPE Expression point with a proven node line.
/// The first and last points stay in place.
PlanResult planExpressionPointRemove(const PresetDocument& document, std::string curve,
    std::size_t point);
/// Sets the bend coef of the segment that starts at one MPE Expression point.
/// The last point has no segment and returns blocked-plan. A point without coef gets
/// ` coef="<v>"` after its y value. An empty native curve expands to its linear end points
/// with the bend on the first point. Equal values give an empty plan. A token outside
/// -1 to 1 returns invalid-number. Pure function. Any thread can call it.
PlanResult planExpressionPointCoef(const PresetDocument& document, std::string curve,
    std::size_t point, std::string coef);
/// Plans a 32-character lowercase hexadecimal root UUID.
/// The planner returns invalid-uuid for another form.
PlanResult planRootUuid(const PresetDocument& document, std::string replacement);
/// Plans root tags. The planner rejects `"`, `&`, `<`, carriage return, and line feed.
/// These characters stay unsupported because metadata escaping has no observed rule.
/// The planner returns invalid-metadata for a rejected character.
PlanResult planRootTags(const PresetDocument& document, std::string replacement);
/// Plans root description text with the same character rule as tags.
/// The planner returns invalid-metadata for a rejected character.
PlanResult planRootDescription(const PresetDocument& document, std::string replacement);
/// Plans a replacement without number or metadata validation.
/// Use this low-level planner only after the caller validates the replacement.
/// The planner checks the document span and returns invalid-span or span-mismatch.
PlanResult planReplacement(const PresetDocument& document, const AttributeValue& value,
    std::string replacement, std::string fieldId);
/// Applies a plan without changing the source document.
/// Stale revisions, mismatched bytes, and overlap return diagnostics and a null result document.
/// Allocation exceptions propagate. Reparse errors return a non-null result document with diagnostics.
ApplyResult apply(const PresetDocument& document, EditPlan plan);

/// An upgrade result. Failures leave document null and report diagnostics.
/// The caller owns the returned value. Allocation exceptions propagate.
struct UpgradeResult
{
    std::shared_ptr<const PresetDocument> document;
    std::vector<Diagnostic> diagnostics;
    /// Returns true only when document exists and has no diagnostic.
    bool valid() const;
};

/// Returns true when the older preset document can upgrade to format 2.0.11.
/// Any non-audio thread can call it. It reads immutable state and allocates memory.
bool canUpgradeTo2011(const PresetDocument& document);

/// Converts a supported older preset document (2.0.6 through 2.0.10) to format 2.0.11.
/// The result shares immutable bytes and does not mutate the source document.
/// Non-audio threads can call it. Allocation exceptions propagate.
/// Unsupported versions or structures return a null document and diagnostics.
UpgradeResult upgradeTo2011(const PresetDocument& document);

/// Supplies four 32-bit values for a preset UUID. Implementations own their state and thread contract.
class RandomSource
{
public:
    virtual ~RandomSource() = default;
    /// Returns the next 32-bit value.
    virtual std::uint32_t nextUInt32() = 0;
};

/// Builds a lowercase 32-hex UUID from four source values. The caller owns source synchronization.
/// The function does not retain source. The returned string owns its bytes.
std::string newPresetUuid(RandomSource& source);
/// Builds a UUID from std::random_device. Construction or generation exceptions propagate.
/// The returned string owns its bytes.
std::string newPresetUuid();

/// One generated baseline parameter in source order. The value owns its strings.
struct BaselineParameter
{
    std::string id;
    std::string defaultToken;
};

/// Selects generated parameter text or preserved opaque baseline text.
enum class BaselinePartKind
{
    Parameter,
    Opaque,
};

/// One ordered baseline segment. parameterIndex applies only to Parameter parts.
struct BaselinePart
{
    BaselinePartKind kind = BaselinePartKind::Opaque;
    std::size_t parameterIndex = 0;
    std::string opaqueText;
};

/// Exact text layout used by the canonical baseline emitter.
struct BaselineLayout
{
    std::string xmlDeclaration;
    std::string newline;
    int blankLinesAfterDeclaration = 0;
    std::string elementIndent;
    std::string rootContinuationIndent;
};

/// A caller-owned byte-generation model for the canonical preset format 2.0.11 document.
/// The model has value ownership. The caller must synchronize concurrent mutation and reads.
struct Baseline
{
    std::string version;
    std::string tags;
    std::string description;
    BaselineLayout layout;
    std::vector<BaselineParameter> parameters;
    std::vector<BaselinePart> parts;
};

/// Returns the generated baseline. Function-local static initialization is thread-safe.
/// The returned object remains valid for process lifetime and must not change.
const Baseline& baseline();
/// Emits canonical preset format 2.0.11 bytes. Invalid UUID or baseline parameter index throws std::invalid_argument.
/// The function does not retain source, and the returned string owns its bytes. Allocation exceptions propagate.
std::string emitCanonical(const Baseline& source, const std::string& uuid);
/// Emits the init MPE preset that Solstice opens and that New creates. It is the canonical baseline with
/// the built-in `sine` wavetable in the Source 1 and Source 2 slots. The export uses factory wavetables
/// there, and a computer without the Factory Library cannot play them.
/// Pure function. Any thread can call it. An invalid UUID throws std::invalid_argument. A baseline that
/// the slot edit cannot change throws std::runtime_error. Allocation exceptions propagate.
/// The returned string owns its bytes.
std::string emitInitMpe(const std::string& uuid);

/// tropic (portable): a number of a preset's text read as std::from_chars reads it, through strtod with the point
/// made the locale's own (strtod rounds correctly in glibc and in Apple's C library alike, as from_chars does):
/// Apple's C++ library has no from_chars for a double on the systems the apps run on. fixedOnly takes no exponent,
/// as std::chars_format::fixed. The text is "-" or nothing, digits with at most one point, then (unless fixedOnly) an
/// exponent; false for anything else, for text not read to its end, and for text over 500 characters (no preset
/// writes one). Neither allocates nor throws.
bool readDecimal(std::string_view token, bool fixedOnly, double& value) noexcept;

} // namespace solstice::preset
