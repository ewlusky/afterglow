// lfc: compile a LittleFoot program with ROLI's own compiler (roli_blocks_basics, ISC) and run it in
// ROLI's own VM (littlefoot::Runner) with simple native-function stand-ins, to check what it draws.
//
//   lfc compile <src.littlefoot> <out.bin> [includeDir...]
//   lfc sim <prog.bin> op op op ...
//      ops: init | repaint | dump | msg:a,b,c | midi:a,b,c | cfg:item=value | btn:i | btnup:i
//           heap:offset=HEXBYTES | touch:i,x,y,z,vz | move:i,x,y,z,vz | end:i,x,y,z,vz
//           keys (a LUMI's 24 lights) | strike:key,velocity | lift:key,velocity
#include <juce_core/juce_core.h>
namespace littlefoot { using juce::readLittleEndianBitsInBuffer; }
#include "roli_LittleFootRunner.h"
#include "roli_LittleFootCompiler.h"
#include "natives.inc"
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace littlefoot;
using LFRunner = Runner<7200, 800>;   // Lightpad: padBlockProgramAndHeapSize, padBlockStackSize

static const int fbWidth = 24;        // the Lightpad's 15 columns; a LUMI's keys are the first row
static uint32_t fb[15][fbWidth];
static std::map<int, int> config;
static std::vector<std::string> events;
static int msCounter = 0;

static float F (int32 v) { float x; std::memcpy (&x, &v, 4); return x; }
static int32 I (float x) { int32 v; std::memcpy (&v, &x, 4); return v; }

static uint32_t blend (uint32_t base, uint32_t over)
{
    uint32_t a = over >> 24;
    auto ch = [&] (int s) { uint32_t b = (base >> s) & 255, o = (over >> s) & 255; return ((o * a + b * (255 - a)) / 255) & 255; };
    uint32_t ba = base >> 24, ra = a + ba * (255 - a) / 255;
    return (ra << 24) | (ch (16) << 16) | (ch (8) << 8) | ch (0);
}

static void rect (uint32_t c, int x, int y, int w, int h, bool doBlend)
{
    for (int yy = y; yy < y + h; ++yy)
        for (int xx = x; xx < x + w; ++xx)
            if (xx >= 0 && xx < fbWidth && yy >= 0 && yy < 15)
                fb[yy][xx] = doBlend ? blend (fb[yy][xx], c) : c;
}

static void logEvent (const char* name, const int32* a, int n)
{
    std::string s = name; s += "(";
    for (int i = 0; i < n; ++i) { char b[32]; std::snprintf (b, sizeof b, i ? ", %d" : "%d", a[i]); s += b; }
    events.push_back (s + ")");
}

using Impl = NativeFunction::ImplementationFunction;
static std::map<std::string, Impl> impls =
{
    { "min/iii",   [] (void*, const int32* a) -> int32 { return a[0] < a[1] ? a[0] : a[1]; } },
    { "max/iii",   [] (void*, const int32* a) -> int32 { return a[0] > a[1] ? a[0] : a[1]; } },
    { "min/fff",   [] (void*, const int32* a) -> int32 { return I (std::min (F (a[0]), F (a[1]))); } },
    { "max/fff",   [] (void*, const int32* a) -> int32 { return I (std::max (F (a[0]), F (a[1]))); } },
    { "clamp/iiii",[] (void*, const int32* a) -> int32 { return a[2] < a[0] ? a[0] : (a[2] > a[1] ? a[1] : a[2]); } },
    { "clamp/ffff",[] (void*, const int32* a) -> int32 { float v = F (a[2]); return I (v < F (a[0]) ? F (a[0]) : (v > F (a[1]) ? F (a[1]) : v)); } },
    { "abs/ii",    [] (void*, const int32* a) -> int32 { return a[0] < 0 ? -a[0] : a[0]; } },
    { "abs/ff",    [] (void*, const int32* a) -> int32 { return I (std::fabs (F (a[0]))); } },
    { "map/ffffff",[] (void*, const int32* a) -> int32 { float v = F (a[0]), s0 = F (a[1]), s1 = F (a[2]), d0 = F (a[3]), d1 = F (a[4]);
                                                          return I (d0 + (v - s0) * (d1 - d0) / (s1 - s0)); } },
    { "mod/iii",   [] (void*, const int32* a) -> int32 { if (a[1] == 0) return 0; int r = a[0] % a[1]; return r < 0 ? r + a[1] : r; } },
    { "makeARGB/iiiii", [] (void*, const int32* a) -> int32 { return (int32) (((uint32_t) (a[0] & 255) << 24) | ((a[1] & 255) << 16) | ((a[2] & 255) << 8) | (a[3] & 255)); } },
    { "blendARGB/iii",  [] (void*, const int32* a) -> int32 { return (int32) blend ((uint32_t) a[0], (uint32_t) a[1]); } },
    { "fillPixel/viii", [] (void*, const int32* a) -> int32 { rect ((uint32_t) a[0], a[1], a[2], 1, 1, false); return 0; } },
    { "blendPixel/viii",[] (void*, const int32* a) -> int32 { rect ((uint32_t) a[0], a[1], a[2], 1, 1, true); return 0; } },
    { "fillRect/viiiii",[] (void*, const int32* a) -> int32 { rect ((uint32_t) a[0], a[1], a[2], a[3], a[4], false); return 0; } },
    { "blendRect/viiiii",[] (void*, const int32* a) -> int32 { rect ((uint32_t) a[0], a[1], a[2], a[3], a[4], true); return 0; } },
    { "blendGradientRect/viiiiiiii", [] (void*, const int32* a) -> int32 { rect ((uint32_t) a[0], a[4], a[5], a[6], a[7], true); return 0; } },
    { "clearDisplay/v", [] (void*, const int32*) -> int32 { rect (0xff000000u, 0, 0, fbWidth, 15, false); return 0; } },
    { "clearDisplay/vi",[] (void*, const int32* a) -> int32 { rect ((uint32_t) a[0], 0, 0, fbWidth, 15, false); return 0; } },
    { "getLocalConfig/ii",  [] (void*, const int32* a) -> int32 { return config[a[0]]; } },
    { "setLocalConfig/vii", [] (void*, const int32* a) -> int32 { config[a[0]] = a[1]; logEvent ("setLocalConfig", a, 2); return 0; } },
    { "setUseDefaultKeyHandler/vbb", [] (void*, const int32* a) -> int32 { logEvent ("setUseDefaultKeyHandler", a, 2); return 0; } },
    { "isConnectedToHost/b",[] (void*, const int32*) -> int32 { return 1; } },
    { "getMillisecondCounter/i", [] (void*, const int32*) -> int32 { return msCounter; } },
    { "assignChannel/ii",   [] (void*, const int32*) -> int32 { return 1; } },
    { "getControlChannel/i",[] (void*, const int32*) -> int32 { return 0; } },
    { "sendMessageToHost/viii", [] (void*, const int32* a) -> int32 { logEvent ("sendMessageToHost", a, 3); return 0; } },
    { "sendCC/viii",        [] (void*, const int32* a) -> int32 { logEvent ("sendCC", a, 3); return 0; } },
    { "sendNoteOn/viii",    [] (void*, const int32* a) -> int32 { logEvent ("sendNoteOn", a, 3); return 0; } },
    { "sendNoteOff/viii",   [] (void*, const int32* a) -> int32 { logEvent ("sendNoteOff", a, 3); return 0; } },
    { "sendPitchBend/vii",  [] (void*, const int32* a) -> int32 { logEvent ("sendPitchBend", a, 2); return 0; } },
    { "sendChannelPressure/vii", [] (void*, const int32* a) -> int32 { logEvent ("sendChannelPressure", a, 2); return 0; } },
};

static std::vector<NativeFunction> natives;
static std::vector<std::string> nativeNames;

static int32 stub (void*, const int32*) { return 0; }

static LFRunner runner;

static void installNatives()
{
    for (auto p = lfNatives; *p != nullptr; ++p)
    {
        auto f = impls.find (*p);
        natives.push_back (NativeFunction (*p, f != impls.end() ? f->second : &stub));
    }
    runner.setNativeFunctions (natives.data(), (int) natives.size(), nullptr);
}

static void runCtx (LFRunner::FunctionExecutionContext& ctx, const char* sig)
{
    int ops = 0;
    auto e = ctx.run ([&ops] { return ++ops > 200000; });
    if (e != LFRunner::ErrorCode::ok)
        std::printf ("  %s -> error: %s\n", sig, LFRunner::getErrorDescription (e));
}

// No-argument callbacks: the context's initial push serves as the return address.
static void call (const char* sig)
{
    LFRunner::FunctionExecutionContext ctx (runner, sig);
    if (! ctx.isValid()) { std::printf ("  (%s not in program)\n", sig); return; }
    runCtx (ctx, sig);
}

template <typename A0, typename... Args>
static void call (const char* sig, A0 a0, Args... args)
{
    LFRunner::FunctionExecutionContext ctx (runner, sig);
    if (! ctx.isValid()) { std::printf ("  (%s not in program)\n", sig); return; }
    ctx.setArguments (a0, args...);
    runCtx (ctx, sig);
}


static void flushEvents()
{
    for (auto& e : events) std::printf ("  event: %s\n", e.c_str());
    events.clear();
}

static std::vector<long long> nums (const std::string& s)
{
    std::vector<long long> v; size_t i = 0;
    while (i < s.size()) { size_t j = s.find (',', i); if (j == std::string::npos) j = s.size();
                           v.push_back (std::stoll (s.substr (i, j - i), nullptr, 0)); i = j + 1; }
    return v;
}

static std::vector<float> fnums (const std::string& s)
{
    std::vector<float> v; size_t i = 0;
    while (i < s.size()) { size_t j = s.find (',', i); if (j == std::string::npos) j = s.size();
                           v.push_back (std::stof (s.substr (i, j - i))); i = j + 1; }
    return v;
}

static int doCompile (int argc, char** argv)
{
    auto src = juce::File (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2])).loadFileAsString();
    juce::Array<juce::File> paths;
    for (int i = 4; i < argc; ++i) paths.add (juce::File::getCurrentWorkingDirectory().getChildFile (argv[i]));

    Compiler compiler;
    compiler.addNativeFunctions (lfNatives);
    auto r = compiler.compile (src, 512, paths);   // 512 = default heap size, as BlockImplementation::compileProgram
    if (r.failed()) { std::fprintf (stderr, "compile error: %s\n", r.getErrorMessage().toRawUTF8()); return 1; }

    auto& code = compiler.compiledObjectCode;
    auto prog = compiler.getCompiledProgram();
    juce::File (juce::File::getCurrentWorkingDirectory().getChildFile (argv[3])).replaceWithData (code.begin(), (size_t) code.size());

    std::printf ("program size %d bytes, functions %u, globals %u, heap %u, total %u of 7200, checksum ok %d\n",
                 code.size(), prog.getNumFunctions(), (unsigned) prog.getNumGlobals(), (unsigned) prog.getHeapSizeBytes(),
                 prog.getTotalSpaceNeeded(), (int) prog.checksumMatches());
    for (uint32 i = 0; i < prog.getNumFunctions(); ++i)
        std::printf ("  function %u id 0x%04X at %d\n", i, (unsigned) (uint16) prog.getFunctionID (i),
                     (int) (prog.getFunctionStartAddress (i) - prog.programStart));
    std::printf ("const uint8_t program[%d] = {", code.size());
    for (int i = 0; i < code.size(); ++i) std::printf ("%s0x%02X", i % 16 ? ", " : (i ? ",\n    " : "\n    "), code[i]);
    std::printf ("\n};\n");
   #if JUCE_DEBUG
    juce::MemoryOutputStream m; prog.dumpAllFunctions (m);
    juce::File (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[3]) + ".asm")).replaceWithText (m.toString());
   #endif
    return 0;
}

static int doSim (int argc, char** argv)
{
    juce::MemoryBlock mb;
    juce::File (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2])).loadFileAsData (mb);
    installNatives();
    for (size_t i = 0; i < mb.getSize(); ++i) runner.setDataByte ((uint32) i, ((uint8*) mb.getData())[i]);
    auto progSize = runner.program.getProgramSize();
    std::printf ("loaded %u bytes, checksum ok %d\n", (unsigned) progSize, (int) runner.program.checksumMatches());

    for (int i = 3; i < argc; ++i)
    {
        std::string op = argv[i], arg;
        auto colon = op.find (':');
        if (colon != std::string::npos) { arg = op.substr (colon + 1); op = op.substr (0, colon); }
        std::printf ("> %s%s%s\n", op.c_str(), arg.empty() ? "" : " ", arg.c_str());
        if (op == "repaint") msCounter += 40;                     // (a frame; 'wait:ms' moves the clock on between touches)

        if (op == "init") call ("initialise/v");
        else if (op == "repaint") call ("repaint/v");
        else if (op == "wait") msCounter += std::stoi (arg);
        else if (op == "msg")  { auto v = nums (arg); call ("handleMessage/viii", (int32) v[0], (int32) v[1], (int32) v[2]); }
        else if (op == "midi") { auto v = nums (arg); call ("handleMIDI/viii", (int32) v[0], (int32) v[1], (int32) v[2]); }
        else if (op == "btn")  call ("handleButtonDown/vi", (int32) std::stoi (arg));
        else if (op == "btnup") call ("handleButtonUp/vi", (int32) std::stoi (arg));
        else if (op == "cfg")  { auto eq = arg.find ('='); config[std::stoi (arg.substr (0, eq))] = (int) std::stoll (arg.substr (eq + 1), nullptr, 0); }
        else if (op == "heap")
        {
            auto eq = arg.find ('='); int off = std::stoi (arg.substr (0, eq)); auto hex = arg.substr (eq + 1);
            for (size_t k = 0; k + 1 < hex.size(); k += 2)
                runner.setDataByte ((uint32) (progSize + off + k / 2), (uint8) std::stoi (hex.substr (k, 2), nullptr, 16));
        }
        else if (op == "touch" || op == "move" || op == "end")
        {
            auto v = fnums (arg);
            const char* sig = op == "touch" ? "touchStart/viffff" : (op == "move" ? "touchMove/viffff" : "touchEnd/viffff");
            call (sig, (int32) v[0], v[1], v[2], v[3], v[4]);
        }
        else if (op == "strike") { auto v = nums (arg); call ("keyStrike/viii", (int32) v[0], (int32) 0, (int32) v[1]); }
        else if (op == "lift")   { auto v = nums (arg); call ("keyLift/viii", (int32) v[0], (int32) 0, (int32) v[1]); }
        else if (op == "keys")
        {
            std::printf ("  ");
            for (int x = 0; x < 24; ++x) std::printf ("%06X ", fb[0][x] & 0xffffff);
            std::printf ("\n");
        }
        else if (op == "dump")
        {
            for (int y = 0; y < 15; ++y)
            {
                std::printf ("  ");
                for (int x = 0; x < 15; ++x) std::printf ("%06X ", fb[y][x] & 0xffffff);
                std::printf ("\n");
            }
        }
        flushEvents();
    }
    return 0;
}

int main (int argc, char** argv)
{
    if (argc >= 4 && std::strcmp (argv[1], "compile") == 0) return doCompile (argc, argv);
    if (argc >= 3 && std::strcmp (argv[1], "sim") == 0) return doSim (argc, argv);
    std::fprintf (stderr, "usage: lfc compile <src> <out.bin> [includeDir...] | lfc sim <bin> ops...\n");
    return 2;
}
