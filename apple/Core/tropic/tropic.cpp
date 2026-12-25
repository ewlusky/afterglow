// tropic.cpp: the C face of the Equator2 engine (see tropic.h). Ours, MIT. The engine underneath is Solstice's
// (github.com/sabbour/solstice, MIT, Copyright (c) 2026 Ahmed Sabbour) with fixes.py's fixes.
#include "tropic.h"

#include "AssetDecoder.h"
#include "Preset.h"
#include "RuntimePreset.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <memory>
#include <new>
#include <string>
#include <vector>

using namespace solstice;

namespace
{
constexpr std::size_t queueSize = 1024;

void say (char* why, std::size_t size, const std::string& text) noexcept
{
    if (why == nullptr || size == 0)
        return;
    const auto n = std::min (size - 1, text.size());
    std::memcpy (why, text.data(), n);
    why[n] = 0;
}

std::string plainId (std::string_view id)
{
    std::string key;
    for (const char c : id)
        if (c != '-' && c != '{' && c != '}')
            key.push_back (static_cast<char> (std::tolower (static_cast<unsigned char> (c))));
    return key;
}

// The five plain waves the synth has by itself, and the sample sets and wavetables the host hands over at open (copied,
// so the host may free its own). Nothing here reads a file.
class Assets final : public synth::AssetResolver
{
public:
    explicit Assets (const tropic_assets* host) : host (host)
    {
        const double tau = 6.283185307179586;
        for (const char* id : {"sine", "sawtooth", "square", "triangle", "pulse"})
        {
            synth::DecodedWavetable t;
            t.id = id;
            t.cycleLength = 2048;
            t.samples.resize (2048);
            for (int i = 0; i < 2048; ++i)
            {
                const double p = i / 2048.0;
                double s = 0;
                if (t.id == "sine") s = std::sin (tau * p);
                else if (t.id == "sawtooth") s = 2 * p - 1;
                else if (t.id == "square") s = p < 0.5 ? 1 : -1;
                else if (t.id == "triangle") s = 1 - 4 * std::fabs (p - 0.5);
                else s = p < 0.25 ? 1 : -1;
                t.samples[static_cast<std::size_t> (i)] = static_cast<float> (s);
            }
            tables.emplace (t.id, std::move (t));
        }
    }

    /* An Equator 1 preset calls the synth's waves by number: the plain ones, then the ones Equator2 calls digital_1 and
       on (the harmonics of 40 of them, measured on both, agree to four places). */
    static std::string named (std::string_view id)
    {
        static const char* const plain[] = {"pulse", "sine", "square", "triangle", "sawtooth"};
        if (id.empty() || id.size() > 2 || ! std::all_of (id.begin(), id.end(), [] (char c) { return c >= '0' && c <= '9'; }))
            return std::string (id);
        const int n = std::stoi (std::string (id));
        return n < 5 ? plain[n] : "digital_" + std::to_string (n - 4);
    }

    const synth::DecodedWavetable* resolveWavetable (std::string_view asked) const override
    {
        const auto id = named (asked);
        auto found = tables.find (std::string (id));
        if (found == tables.end())
            found = tables.find (plainId (id));
        if (found == tables.end() && host != nullptr && host->find_table != nullptr)
        {
            tropic_table given {};
            const auto key = plainId (id);
            if (host->find_table (host->context, std::string (id).c_str(), &given) == 1)
            {
                if (given.samples == nullptr || given.cycles < 1 || given.cycles > 4096)
                {
                    refused = "the wavetable " + std::string (id) + " is handed over in a shape the engine cannot take";
                    return nullptr;
                }
                // as the lab's kits hold them (kit.py --tables): each 16-bit sample / 32768
                synth::DecodedWavetable w;
                w.id = std::string (id);
                w.cycleLength = 2048;
                w.bitsPerSample = 16;
                w.sampleRate = 44100.0;
                const auto n = static_cast<std::size_t> (given.cycles) * 2048U;
                w.samples.resize (n);
                for (std::size_t i = 0; i < n; ++i)
                    w.samples[i] = static_cast<float> (given.samples[i]) / 32768.0F;
                found = tables.emplace (key, std::move (w)).first;
            }
        }
        if (found == tables.end())
        {
            missing.push_back ("the wavetable " + std::string (id));
            return nullptr;
        }
        return &found->second;
    }

    synth::ResolvedSample resolveSample (std::string_view id) const override
    {
        const auto key = plainId (id);
        auto found = sets.find (key);
        if (found == sets.end())
            found = sets.emplace (key, take (std::string (id))).first;
        if (! found->second || found->second->regions.empty())
        {
            missing.push_back ("the sample set " + std::string (id));
            return {};
        }
        const auto& s = *found->second;
        return {s.regions.front().audio, s.regions.data(), s.regions.size()};
    }

    std::size_t bytes() const noexcept
    {
        std::size_t n = 0;
        for (const auto& t : tables)
            n += t.second.samples.size() * sizeof (float);
        for (const auto& s : sets)
            if (s.second)
                for (const auto& a : s.second->audio)
                {
                    for (const auto& c : a->channels) n += c.size() * sizeof (c[0]);
                    for (const auto& c : a->channels16) n += c.owned() * sizeof (std::int16_t);
                }
        return n;
    }

    mutable std::vector<std::string> missing;
    mutable std::string refused;

private:
    struct Set
    {
        std::vector<std::unique_ptr<synth::DecodedAudio>> audio;
        std::vector<synth::SampleRegion> regions;
    };

    std::unique_ptr<Set> take (const std::string& id) const
    {
        if (host == nullptr || host->find_set == nullptr)
            return nullptr;
        tropic_set given {};
        if (host->find_set (host->context, id.c_str(), &given) != 1)
            return nullptr;
        auto set = std::make_unique<Set>();
        for (int a = 0; a < given.audio_count; ++a)
        {
            const auto& g = given.audio[a];
            if ((g.channels == nullptr && g.channels16 == nullptr) || g.channel_count < 1 || g.channel_count > 2
                || g.frames < 1 || ! (g.rate > 0))
            {
                refused = "the sample set " + id + " hands over audio the engine cannot take";
                return nullptr;
            }
            auto d = std::make_unique<synth::DecodedAudio>();
            d->sampleRate = g.rate;
            d->bitsPerSample = g.channels != nullptr ? 32 : 16;
            for (int c = 0; c < g.channel_count; ++c)
                if (g.channels != nullptr)
                    d->channels.emplace_back (g.channels[c], g.channels[c] + g.frames);
                else if (g.stay != 0)
                    d->channels16.emplace_back (g.channels16[c], static_cast<std::size_t> (g.frames));
                else
                    d->channels16.emplace_back (g.channels16[c], g.channels16[c] + g.frames);
            set->audio.push_back (std::move (d));
        }
        for (int r = 0; r < given.region_count; ++r)
        {
            const auto& g = given.regions[r];
            if (g.audio < 0 || g.audio >= given.audio_count)
            {
                refused = "the sample set " + id + " names audio it does not hand over";
                return nullptr;
            }
            synth::SampleRegion region;
            region.audio = set->audio[static_cast<std::size_t> (g.audio)].get();
            region.rootNote = g.root;
            region.lowNote = g.low_key;
            region.highNote = g.high_key;
            region.lowVelocity = g.low_velocity;
            region.highVelocity = g.high_velocity;
            const auto frames = static_cast<long> (region.audio->frameCount());
            region.startFrame = static_cast<std::size_t> (std::clamp (g.start, 0L, frames));
            region.endFrame = static_cast<std::size_t> (g.end <= 0 ? frames : std::min (g.end, frames));
            region.loop = g.loop != 0;
            region.loopStart = static_cast<std::size_t> (std::max (g.loop_start, 0L));
            region.loopEnd = static_cast<std::size_t> (std::max (g.loop_end, 0L));
            region.tune = static_cast<int> (std::lround (g.tune));
            region.transpose = static_cast<int> (std::lround (g.transpose));
            region.volume = g.volume_db;
            region.pan = g.pan;
            region.seqLength = g.seq_length > 1 ? g.seq_length : 0;
            region.seqPosition = std::max (g.seq_position, 1);
            set->regions.push_back (region);
        }
        return set;
    }

    const tropic_assets* host;
    mutable std::map<std::string, std::unique_ptr<Set>> sets;
    mutable std::map<std::string, synth::DecodedWavetable> tables;
};

struct Queued
{
    long frame = 0;
    synth::MidiEvent event;
};
} // namespace

struct tropic
{
    std::unique_ptr<Assets> assets;
    std::unique_ptr<synth::RuntimePreset> preset;
    std::unique_ptr<synth::PresetProcessor> engine;
    std::array<Queued, queueSize> queue {};
    std::size_t queued = 0;
    std::array<synth::MidiEvent, queueSize> now {};
    std::array<float, 5> macros {};
    std::array<float, 5> stored {};
    double tempo = 120.0;
    bool failed = false;
    int leftOut = 0;
    synth::StereoBlock block;
};

namespace
{
/* Modulators that move each other in a ring: the routes of the weakest link in it, numbered from 1 as diagnostics are.
   Studio goes round such a ring; the engine works them out one after another and cannot. */
std::vector<std::size_t> weakestLink (const preset::PresetDocument& document)
{
    const auto unit = [] (const std::string& port) { return port.substr (0, port.rfind (':')); };
    struct Link { double weight = 0.0; std::vector<std::size_t> routes; };
    std::map<std::string, std::map<std::string, Link>> links;
    for (std::size_t i = 0; i < document.connections().size(); ++i)
    {
        const auto& c = document.connections()[i];
        if (unit (c.source) == unit (c.destination)) continue;
        auto& l = links[unit (c.source)][unit (c.destination)];
        l.weight += std::abs (preset::parseStoredNumber (c.weight.value).value_or (0.0));
        l.routes.push_back (i + 1);
    }
    const Link* weakest = nullptr;
    for (const auto& from : links)
        for (const auto& to : from.second)
        {
            std::vector<std::string> open {to.first};   // does it come back from there?
            std::set<std::string> seen {to.first};
            while (! open.empty() && seen.count (from.first) == 0)
            {
                const auto next = links.find (open.back());
                open.pop_back();
                if (next != links.end())
                    for (const auto& l : next->second)
                        if (seen.insert (l.first).second) open.push_back (l.first);
            }
            if (seen.count (from.first) != 0 && (weakest == nullptr || to.second.weight < weakest->weight)) weakest = &to.second;
        }
    return weakest == nullptr ? std::vector<std::size_t> {} : weakest->routes;
}

/* The text without the routes the engine will not take, so that the rest of the preset plays; how many there were
   in left. Empty when something else stands in the way too, or a route is not where it says. */
std::string withoutRoutes (const std::string& text, const preset::PresetDocument& document,
                           std::vector<synth::RuntimePresetResult::Diagnostic> all, int& left)
{
    if (all.size() == 1 && all[0].route == 0 && all[0].error == synth::RuntimePresetError::UnsupportedRoute)
    {
        const auto ring = all[0];
        all.clear();
        for (const auto route : weakestLink (document)) { all.push_back (ring); all.back().route = route; }
        if (all.empty()) return {};
    }
    std::map<std::size_t, std::size_t> spans;   // (by where they start: they are changed from the last to the first)
    for (const auto& d : all)
    {
        if (d.route == 0 || d.route > document.connections().size()
            || (d.error != synth::RuntimePresetError::UnsupportedRoute && d.error != synth::RuntimePresetError::DuplicateRoute
                && d.error != synth::RuntimePresetError::UnsupportedCurveShape && d.error != synth::RuntimePresetError::UnsupportedModulationRule))
            return {};
        const auto& c = document.connections()[d.route - 1];
        const auto s = c.span;                  // (its lines, from the opening tag's to the closing tag's)
        if (s.end <= s.start || s.end > text.size()) return {};
        const auto it = text.substr (s.start, s.end - s.start);
        const auto one = it.find ("<CONNECTION");
        if (one == std::string::npos || it.find ("<CONNECTION", one + 1) != std::string::npos
            || (it.find ("</CONNECTION>") == std::string::npos && it.find ("/>") == std::string::npos))   // (Equator 1's close themselves)
            return {};
        spans[s.start] = s.end;
    }
    std::string out = text;
    for (auto s = spans.rbegin(); s != spans.rend(); ++s) out.erase (s->first, s->second - s->first);
    left += static_cast<int> (spans.size());
    return out;
}
/* The first presets of Equator 1 call the player's gestures by older names: the same ones under today's. */
void todaysNames (std::string& text)
{
    static const char* const names[][2] = {{"Bend 1:0", "Glide 1:0"}, {"Pitch Bend:0", "Glide 1:0"}, {"Pressure:0", "Press 1:0"},
        {"Note On Velocity:0", "Strike 1:0"}, {"Strike On:0", "Strike 1:0"}, {"Initial Pitch:0", "Keytracking 1:0"}};
    const auto head = text.find ("<EQUATOR_PRESET");
    if (head == std::string::npos || text.find (" version=\"1.", head) >= text.find ('>', head)) return;
    for (const auto& n : names)
    {
        const std::string from = std::string ("<CONNECTION source=\"") + n[0] + '"', to = std::string ("<CONNECTION source=\"") + n[1] + '"';
        for (auto at = text.find (from); at != std::string::npos; at = text.find (from, at + to.size()))
            text.replace (at, from.size(), to);
    }
    // a macro written with two points is read up to the second, as a number read from text is
    for (auto at = text.find ("<Macro:"); at != std::string::npos; at = text.find ("<Macro:", at + 1))
    {
        const auto from = text.find ("Value=\"", at), to = from == std::string::npos ? from : text.find ('"', from + 7);
        const auto point = to == std::string::npos ? to : text.find ('.', from);
        const auto second = point < to ? text.find ('.', point + 1) : std::string::npos;
        if (second < to && to < text.find ('>', at)) text.erase (second, to - second);
    }
}

/* A setting without a value says nothing, and is taken out: one that stands there again with a value, and any other
   but the curve numbers ("... Mapping Coef ...") that a preset of format 2.0.11 has to name. */
void emptySettings (std::string& text)
{
    for (auto at = text.find ("<PARAM id=\""); at != std::string::npos; at = text.find ("<PARAM id=\"", at + 1))
    {
        const auto end = text.find ('"', at + 11);
        if (end == std::string::npos) return;
        if (text.compare (end, 3, "\"/>") != 0) continue;
        if (text.substr (at, end - at).find (" Mapping Coef") == std::string::npos
            || text.find (text.substr (at, end + 1 - at) + " value=\"") != std::string::npos) { text.erase (at, end + 3 - at); if (at > 0) --at; }
    }
}

/* A preset's text (format 2.0.11) with its numbers changed. */
struct Pen
{
    std::string text;

    static std::string plain (double v)
    {
        char b[40];
        std::snprintf (b, sizeof b, "%.9f", v);
        return b;
    }
    void set (const std::string& id, const std::string& value)
    {
        const auto head = "<PARAM id=\"" + id + "\" value=\"";
        const auto at = text.find (head);
        if (at != std::string::npos)
        {
            const auto from = at + head.size(), to = text.find ('"', from);
            if (to != std::string::npos) text.replace (from, to - from, value);
        }
        else if (const auto end = text.rfind ("</EQUATOR_PRESET>"); end != std::string::npos)
            text.insert (end, "  " + head + value + "\"/>\n");
    }
    double get (const std::string& id) const
    {
        const auto head = "<PARAM id=\"" + id + "\" value=\"";
        const auto at = text.find (head);
        if (at == std::string::npos) return 0.0;
        const auto from = at + head.size(), to = text.find ('"', from);
        return to == std::string::npos ? 0.0 : preset::parseStoredNumber (text.substr (from, to - from)).value_or (0.0);
    }
    /* an effect's place is empty: its type 0, and none of the numbers it had */
    void empty (int slot)
    {
        const auto mine = "<PARAM id=\"Effect " + std::to_string (slot) + " ";
        for (auto at = text.find (mine); at != std::string::npos; at = text.find (mine, at))
        {
            const auto end = text.find ("/>", at);
            if (end == std::string::npos) return;
            text.erase (at, end + 2 - at);
        }
        effect (slot, 0, false);
    }
    void effect (int slot, int type, bool on)
    {
        const auto mine = "Effect " + std::to_string (slot);
        set (mine + " Type", std::to_string (type) + ".0");
        set (mine + " Enabled", on ? "1.0" : "0.0");
        const auto at = text.find ("<EFFECT_SLOT" + std::to_string (slot - 1) + " ");
        const auto from = at == std::string::npos ? at : text.find ("categoryId=\"", at), end = at == std::string::npos ? at : text.find ('>', at);
        if (from < end && end != std::string::npos)
            if (const auto to = text.find ('"', from + 12); to != std::string::npos) text.replace (from + 12, to - from - 12, std::to_string (type));
    }
    /* the curve of the block by this name (<GLIDE0> ...) */
    bool curve (const std::string& block, const std::string& points)
    {
        const auto end = text.find ("</" + block + ">"), at = end == std::string::npos ? end : text.rfind ("<" + block, end);
        const auto open = at == std::string::npos ? at : text.find ('>', at) + 1;   // (its tag may say how it was drawn)
        if (at == std::string::npos || open > end) return false;
        text.replace (open, end - open, "<CURVE_STATE>" + points + "</CURVE_STATE>");
        return true;
    }
};

/* What moved the effects goes with them. */
std::string withoutEffectRoutes (const std::string& text)
{
    const auto parsed = preset::parse (text);
    std::vector<synth::RuntimePresetResult::Diagnostic> all;
    for (std::size_t i = 0; parsed.document && i < parsed.document->connections().size(); ++i)
        if (parsed.document->connections()[i].destination.compare (0, 7, "Effect ") == 0)
        {
            synth::RuntimePresetResult::Diagnostic d {};
            d.error = synth::RuntimePresetError::UnsupportedRoute;
            d.route = i + 1;
            all.push_back (d);
        }
    int none = 0;
    const auto out = all.empty() ? std::string {} : withoutRoutes (text, *parsed.document, all, none);
    return out.empty() ? text : out;
}

/* The preset with the module in it; a text for why it does not go. */
std::string withModule (Pen& pen, const std::string& module)
{
    std::vector<std::vector<std::string>> lines;
    for (std::size_t at = 0; at < module.size();)
    {
        auto end = module.find ('\n', at);
        if (end == std::string::npos) end = module.size();
        std::vector<std::string> parts;
        for (auto from = at; from <= end;)
        {
            auto to = module.find ('\t', from);
            if (to == std::string::npos || to > end) to = end;
            parts.push_back (module.substr (from, to - from));
            if (! parts.back().empty() && parts.back().back() == '\r') parts.back().pop_back();
            from = to + 1;
        }
        at = end + 1;
        if (parts[0] == "module" && ! lines.empty()) break;
        for (const auto& p : parts) if (p.find_first_of ("\"<>&") != std::string::npos && parts[0] != "module") return "a module that is not written as one";
        if (! parts[0].empty()) lines.push_back (std::move (parts));
    }
    if (lines.empty() || lines[0].size() < 3 || lines[0][0] != "module") return "no module";
    const auto& kind = lines[0][2];
    const auto num = [] (const std::vector<std::string>& l, std::size_t i, double low, double high)
    { return i < l.size() ? std::clamp (preset::parseStoredNumber (l[i]).value_or (0.0), low, high) : 0.0; };
    const auto points = [&] {
        std::string out;
        for (const auto& l : lines)
            if (l[0] == "node") out += "<NODE x=\"" + Pen::plain (num (l, 1, -1, 1)) + "\" y=\"" + Pen::plain (num (l, 2, -1, 1)) + "\" coef=\"" + Pen::plain (num (l, 3, -1, 1)) + "\"/>";
        return out; };

    if (kind == "effect" || kind == "chain")
    {
        int slot = 0;
        if (kind == "chain")
        {
            pen.text = withoutEffectRoutes (pen.text);
            for (int s = 1; s <= 12; ++s) pen.empty (s);
        }
        else
        {
            for (int s = 1; s <= 12; ++s) if (pen.get ("Effect " + std::to_string (s) + " Type") > 0.5) slot = s;
            if (++slot > 12)
                for (slot = 1; slot <= 12 && pen.get ("Effect " + std::to_string (slot) + " Type") > 0.5;) ++slot;
            if (slot > 12) return "all twelve of its effect places are taken";
        }
        int now = 0;
        for (const auto& l : lines)
            if (l[0] == "route") pen.set ("Effect Routing Type", Pen::plain (std::round (num (l, 1, 0, 3))));
            else if (l[0] == "slot")
            {
                now = kind == "chain" ? static_cast<int> (num (l, 1, 1, 12)) : slot;
                if (kind == "effect") pen.empty (now);
                pen.effect (now, static_cast<int> (num (l, 2, 0, 16)), num (l, 3, 0, 1) > 0.5);
            }
            else if (l[0] == "set" && now > 0 && l.size() == 3) pen.set ("Effect " + std::to_string (now) + " " + l[1], Pen::plain (num (l, 2, -1e6, 1e6)));
        if (now == 0 && kind == "effect") return "an effect that is none";
        pen.set ("Effects Bypass", "0.0");
        return {};
    }
    if (kind == "curve")
    {
        std::string touch;
        for (const auto& l : lines) if (l[0] == "touch" && l.size() > 1) touch = l[1];
        return pen.curve (touch + "0", points()) ? "" : "this sound has no such touch";
    }
    if (kind == "modulator")
    {
        const auto first = pen.text.find ("source=\"Multi-mod 1:"), second = pen.text.find ("source=\"Multi-mod 2:");
        if (first == std::string::npos && second == std::string::npos) return "nothing in this sound listens to a modulator";
        const std::string n = first == std::string::npos ? "2" : "1";
        for (const auto& l : lines) if (l[0] == "set" && l.size() == 3) pen.set ("Multi-mod " + n + " " + l[1], Pen::plain (num (l, 2, -1e6, 1e6)));
        return pen.curve ("MM_INSTANCE" + n, points()) ? "" : "this sound has no modulator";
    }
    return "a kind of module nobody knows";
}
} // namespace

extern "C" char* tropic_with_module (const char* text, size_t length, const char* module, size_t moduleLength, size_t* outLength,
                                     char* why, size_t whySize)
{
    try
    {
        if (outLength != nullptr) *outLength = 0;
        if (text == nullptr || module == nullptr) { say (why, whySize, "no preset text"); return nullptr; }
        Pen pen {std::string (text, length)};
        todaysNames (pen.text);
        emptySettings (pen.text);
        auto parsed = preset::parse (pen.text);
        if (! parsed.document) { say (why, whySize, "not an Equator2 preset"); return nullptr; }
        if (preset::isEquator1Version (parsed.document->version().value)) { say (why, whySize, "an Equator (1) sound keeps the effects it has"); return nullptr; }
        if (parsed.document->version().value != "2.0.11")
        {
            const auto newer = preset::upgradeTo2011 (*parsed.document);
            if (! newer.document || ! newer.document->bytes())
            {
                say (why, whySize, newer.diagnostics.empty() ? "it cannot be changed" : newer.diagnostics.front().message);
                return nullptr;
            }
            pen.text = *newer.document->bytes();
        }
        const auto reason = withModule (pen, std::string (module, moduleLength));
        if (! reason.empty()) { say (why, whySize, reason); return nullptr; }
        auto* out = static_cast<char*> (std::malloc (pen.text.size() + 1));
        if (out == nullptr) { say (why, whySize, "out of memory"); return nullptr; }
        std::memcpy (out, pen.text.c_str(), pen.text.size() + 1);
        if (outLength != nullptr) *outLength = pen.text.size();
        say (why, whySize, "");
        return out;
    }
    catch (const std::exception& e) { say (why, whySize, std::string ("the engine refused it: ") + e.what()); }
    return nullptr;
}
extern "C" void tropic_text_free (char* text) { std::free (text); }

extern "C" tropic* tropic_open (const char* text, size_t length, double rate, const tropic_assets* assets, char* why, size_t whySize)
{
    try
    {
        if (text == nullptr || length == 0) { say (why, whySize, "no preset text"); return nullptr; }
        if (! (rate >= 8000.0 && rate <= 384000.0)) { say (why, whySize, "a rate the engine does not play"); return nullptr; }
        std::string own (text, length);
        todaysNames (own);
        emptySettings (own);
        auto parsed = preset::parse (own);
        if (! parsed.document) { say (why, whySize, "not an Equator2 preset"); return nullptr; }
        auto t = std::make_unique<tropic>();
        t->assets = std::make_unique<Assets> (assets);
        auto compiled = synth::compileRuntimePreset (*parsed.document, *t->assets);
        for (int tries = 0; ! compiled.preset && tries < 4; ++tries)
        {
            auto less = withoutRoutes (own, *parsed.document, compiled.diagnostics, t->leftOut);
            if (less.empty()) break;
            auto again = preset::parse (less);
            if (! again.document) break;
            own = std::move (less);
            parsed = std::move (again);
            compiled = synth::compileRuntimePreset (*parsed.document, *t->assets);
        }
        if (! compiled.preset)
        {
            std::string reason = compiled.errorMessage (*parsed.document);
            if (! t->assets->refused.empty()) reason = t->assets->refused;
            else if (! t->assets->missing.empty()) reason += " (needs " + t->assets->missing.front() + ")";
            say (why, whySize, reason);
            return nullptr;
        }
        t->preset = std::make_unique<synth::RuntimePreset> (std::move (*compiled.preset));
        t->engine = std::make_unique<synth::PresetProcessor> (*t->preset, rate);
        for (std::size_t i = 0; i < 5; ++i)
            t->macros[i] = t->stored[i] = t->preset->macroDefaults[i];
        say (why, whySize, "");
        return t.release();
    }
    catch (const std::bad_alloc&) { say (why, whySize, "out of memory"); }
    catch (const std::exception& e) { say (why, whySize, std::string ("the engine refused it: ") + e.what()); }
    catch (...) { say (why, whySize, "the engine refused it"); }
    return nullptr;
}

extern "C" void tropic_close (tropic* t)
{
    try { delete t; } catch (...) {}
}

extern "C" int tropic_restart (tropic* t, double rate)
{
    if (t == nullptr || ! (rate >= 8000.0 && rate <= 384000.0))
        return 0;
    try
    {
        auto fresh = std::make_unique<synth::PresetProcessor> (*t->preset, rate);
        t->engine = std::move (fresh);
        t->queued = 0;
        t->failed = false;
        return 1;
    }
    catch (...) {}
    return 0;
}
extern "C" int tropic_left_out (const tropic* t) { return t == nullptr ? 0 : t->leftOut; }
extern "C" size_t tropic_bytes (const tropic* t) { return t == nullptr ? 0 : t->assets->bytes(); }

namespace
{
int put (tropic* t, long frame, synth::MidiEvent e) noexcept
{
    // (what moves a note never takes the last places: a note must always end)
    const bool ends = e.type == synth::MidiEvent::Type::NoteOff || e.type == synth::MidiEvent::Type::AllNotesOff
        || e.type == synth::MidiEvent::Type::AllSoundOff;
    if (t == nullptr || t->queued >= (ends ? queueSize : queueSize - 64))
        return 0;
    // kept in order of frame, events of one frame in the order they came
    std::size_t at = t->queued;
    const long f = std::max (frame, 0L);
    while (at > 0 && t->queue[at - 1].frame > f)
    {
        t->queue[at] = t->queue[at - 1];
        --at;
    }
    t->queue[at].frame = f;
    t->queue[at].event = e;
    ++t->queued;
    return 1;
}
int clamp7 (int v) noexcept { return std::clamp (v, 0, 127); }
synth::MidiEvent midi (synth::MidiEvent::Type type, int channel) noexcept
{
    synth::MidiEvent e;
    e.type = type;
    e.channel = std::clamp (channel, 1, 16);
    return e;
}
} // namespace

extern "C" int tropic_note_on (tropic* t, long frame, int channel, int key, int velocity)
{
    auto e = midi (synth::MidiEvent::Type::NoteOn, channel);
    e.note = clamp7 (key);
    e.velocity = std::clamp (velocity, 1, 127);
    return put (t, frame, e);
}
extern "C" int tropic_note_off (tropic* t, long frame, int channel, int key, int lift)
{
    auto e = midi (synth::MidiEvent::Type::NoteOff, channel);
    e.note = clamp7 (key);
    e.velocity = clamp7 (lift);
    return put (t, frame, e);
}
extern "C" int tropic_press (tropic* t, long frame, int channel, int value)
{
    auto e = midi (synth::MidiEvent::Type::ChannelPressure, channel);
    e.value = clamp7 (value);
    return put (t, frame, e);
}
extern "C" int tropic_bend (tropic* t, long frame, int channel, int value)
{
    auto e = midi (synth::MidiEvent::Type::PitchBend, channel);
    e.value = std::clamp (value, 0, 16383);
    return put (t, frame, e);
}
extern "C" int tropic_cc (tropic* t, long frame, int channel, int number, int value)
{
    auto e = midi (synth::MidiEvent::Type::ControlChange, channel);
    e.controller = clamp7 (number);
    e.value = clamp7 (value);
    return put (t, frame, e);
}
extern "C" int tropic_all_notes_off (tropic* t, long frame)
{
    return put (t, frame, midi (synth::MidiEvent::Type::AllNotesOff, 1));
}

extern "C" int tropic_all_sound_off (tropic* t, long frame)
{
    int all = 1;
    for (int c = 1; c <= 16; ++c)
        all &= put (t, frame, midi (synth::MidiEvent::Type::AllSoundOff, c));
    return all;
}

extern "C" void tropic_macro (tropic* t, int number, float value)
{
    if (t != nullptr && number >= 1 && number <= 5 && std::isfinite (value))
        t->macros[static_cast<std::size_t> (number - 1)] = std::clamp (value, 0.0F, 1.0F);
}
extern "C" void tropic_tempo (tropic* t, double bpm)
{
    if (t != nullptr && std::isfinite (bpm) && bpm >= 20.0 && bpm <= 999.0)
        t->tempo = bpm;
}
extern "C" float tropic_macro_stored (const tropic* t, int number)
{
    return t != nullptr && number >= 1 && number <= 5 ? t->stored[static_cast<std::size_t> (number - 1)] : 0.0F;
}
extern "C" int tropic_failed (const tropic* t) { return t == nullptr || t->failed ? 1 : 0; }

extern "C" void tropic_render (tropic* t, float* left, float* right, long frames)
{
    if (left == nullptr || right == nullptr || frames <= 0)
        return;
    if (t == nullptr || t->failed)
    {
        std::fill (left, left + frames, 0.0F);
        std::fill (right, right + frames, 0.0F);
        return;
    }
    try
    {
        synth::PerformanceSnapshot snap;
        snap.macro1 = t->macros[0]; snap.macro2 = t->macros[1]; snap.macro3 = t->macros[2];
        snap.x = t->macros[3]; snap.y = t->macros[4];
        snap.tempoBpm = t->tempo;
        long done = 0;
        while (done < frames)
        {
            const long n = std::min<long> (static_cast<long> (synth::StereoBlock::frames), frames - done);
            // the events of this piece, at their frames within it
            std::size_t count = 0, used = 0;
            while (used < t->queued && t->queue[used].frame < done + n)
            {
                auto e = t->queue[used].event;
                e.sampleOffset = static_cast<std::size_t> (std::max (t->queue[used].frame - done, 0L));
                t->now[count++] = e;
                ++used;
            }
            if (used > 0)
            {
                std::move (t->queue.begin() + static_cast<long> (used), t->queue.begin() + static_cast<long> (t->queued), t->queue.begin());
                t->queued -= used;
            }
            t->engine->processBlock (t->block, t->now.data(), count, static_cast<std::size_t> (n), snap);
            for (long i = 0; i < n; ++i)
            {
                const float l = t->block.left[static_cast<std::size_t> (i)], r = t->block.right[static_cast<std::size_t> (i)];
                left[done + i] = std::isfinite (l) ? l : 0.0F;
                right[done + i] = std::isfinite (r) ? r : 0.0F;
            }
            done += n;
        }
        // what was queued for later moves to this call's end
        for (std::size_t i = 0; i < t->queued; ++i)
            t->queue[i].frame -= frames;
    }
    catch (...)
    {
        t->failed = true;
        std::fill (left, left + frames, 0.0F);
        std::fill (right, right + frames, 0.0F);
    }
}
