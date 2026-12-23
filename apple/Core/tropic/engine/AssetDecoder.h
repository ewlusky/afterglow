#pragma once
// The plain asset types the engine reads. Types only: nothing here opens a file.
// Field names follow Solstice's AssetDecoder.h (MIT, Copyright (c) 2026 Ahmed Sabbour), so that
// its engine sources compile unchanged. Its readers of ROLI's file formats are not part of this tree.
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace solstice::synth
{
struct DecodedAudio
{
    std::uint32_t version = 0;
    std::uint32_t bitsPerSample = 0;
    double sampleRate = 0.0;
    std::uint64_t loopStart = 0;
    std::uint64_t loopEnd = 0;
    std::vector<std::vector<float>> channels;
    std::vector<std::vector<std::int16_t>> channels16;   // tropic: or 16-bit samples, read as value / 32768

    [[nodiscard]] std::uint64_t frameCount() const noexcept
    {
        return ! channels.empty() ? channels.front().size() : channels16.empty() ? 0U : channels16.front().size();
    }
};

struct DecodedWavetable
{
    std::string id;
    std::string category;
    std::uint32_t cycleLength = 0;
    std::uint32_t bitsPerSample = 0;
    double sampleRate = 0.0;
    std::vector<float> samples;

    [[nodiscard]] std::size_t waveformCount() const noexcept
    {
        return cycleLength == 0 ? 0U : samples.size() / cycleLength;
    }
};

enum class InstrumentPropertyType { Integer, Boolean, Double, String };

struct InstrumentProperty
{
    InstrumentPropertyType type = InstrumentPropertyType::Integer;
    std::int64_t integer = 0;
    double number = 0.0;
    bool boolean = false;
    std::string text;
};

struct InstrumentRegion
{
    std::filesystem::path sampleFile;
    std::string sampleName;
    std::int32_t lowKey = 0;
    std::int32_t highKey = 127;
    std::int32_t lowVelocity = 0;
    std::int32_t highVelocity = 127;
    std::int32_t pitchKeyCenter = 60;
    std::int32_t tune = 0;
    std::int32_t transpose = 0;
    double volume = 0.0;
    double pan = 0.0;
    std::uint64_t offset = 0;
    std::int32_t loopMode = 0;
    std::uint64_t loopStart = 0;
    std::uint64_t loopEnd = 0;
    std::uint64_t end = 0;
    std::int32_t loopCrossfadeMode = 0;
    std::uint64_t loopCrossfadeLength = 0;
    std::int32_t sequencePosition = 0;
    std::int32_t sequenceLength = 0;
    std::int32_t roundRobinGroup = 0;
    std::int32_t roundRobinPosition = 0;
    std::int32_t roundRobinLength = 0;
    double lowRandom = 0.0;
    double highRandom = 1.0;
    std::string layerName;
    std::map<std::string, InstrumentProperty> properties;
};

struct DecodedInstrument
{
    std::uint32_t version = 0;
    std::string uuid;
    std::vector<InstrumentRegion> regions;
};
} // namespace solstice::synth
