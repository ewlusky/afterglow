// Compile these controls with the private slot states. The public header keeps those types opaque.
#include "EffectRack.cpp"

namespace solstice::synth
{
void EffectRack::setChorus (std::size_t slot, float speed, float mix) noexcept
{
    if (slot >= state->slots.size())
        return;
    if (auto& chorus = state->slots[slot].chorus)
    {
        chorus->setSpeed (speed);
        chorus->gains = ChorusState::mixGains (unit (mix, 0.25));
    }
}

void EffectRack::setChorus (
    const std::size_t slot, const float speed, const float mix,
    const float depth, const float stereoWidth) noexcept
{
    setChorus (slot, speed, mix);
    if (slot < state->slots.size())
        if (auto& chorus = state->slots[slot].chorus)
        {
            chorus->setDepth (depth);
            chorus->setWidth (stereoWidth);
        }
}

void EffectRack::setRoutingFeedback (const float feedback) noexcept
{
    if (! state->bypass && state->usesFeedback())
        state->feedback = unit (feedback, 0.0);
}

void EffectRack::setBigReverbMix (std::size_t slot, float mix) noexcept
{
    if (slot < state->slots.size())
        if (auto& reverb = state->slots[slot].bigReverb)
            reverb->dryWet = unit (mix, 0.4);
}

void EffectRack::setBigReverbDampingGain (
    const std::size_t slot, const float dampingGain) noexcept
{
    if (slot < state->slots.size())
        if (auto& reverb = state->slots[slot].bigReverb)
            reverb->setDampingGain (dampingGain);
}

void EffectRack::setBigReverbDecay (std::size_t slot, float decay) noexcept
{
    if (slot < state->slots.size())
        if (auto& reverb = state->slots[slot].bigReverb)
            reverb->setDecay (decay);
}

void EffectRack::setBigReverbDensity (
    std::size_t slot, float density) noexcept
{
    if (slot < state->slots.size())
        if (auto& reverb = state->slots[slot].bigReverb)
            reverb->setDensity (density);
}

void EffectRack::setCompressor (
    const std::size_t slot, const std::array<float, 7>& values) noexcept
{
    if (slot < state->slots.size())
        if (auto& compressor = state->slots[slot].compressor)
            compressor->set (values);
}

void EffectRack::setGrainDelay (
    const std::size_t slot, const std::array<float, 11>& values) noexcept
{
    if (slot >= state->slots.size())
        return;
    if (auto& delay = state->slots[slot].grainDelay)
    {
        delay->settings.time = unit (values[0], 0.1157894730567932);
        delay->settings.rate = unit (values[1], 0.2);
        delay->settings.density = unit (values[2], 0.6);
        delay->settings.tilt = unit (values[3], 0.5);
        delay->settings.spread = unit (values[4], 0.5);
        delay->settings.detune = unit (values[5], 0.0);
        delay->settings.pitch = unit (values[6], 1.0);
        delay->settings.width = unit (values[7], 0.4);
        delay->settings.dry = unit (values[8], 1.0);
        delay->settings.wet = unit (values[9], 0.4);
        delay->settings.feedback = unit (values[10], 0.15);
        delay->dry = mixerGain (
            static_cast<float> (delay->settings.dry));
        delay->wet = mixerGain (
            static_cast<float> (delay->settings.wet));
        delay->feedback = static_cast<float> (
            delay->settings.feedback);
        delay->tilt = static_cast<float> (delay->settings.tilt);
        delay->width = static_cast<float> (delay->settings.width);
        delay->detune = 1.0F + static_cast<float> (
            delay->settings.detune);
        const auto semitones = 24.0F * static_cast<float> (
            delay->settings.pitch) - 12.0F;
        const auto x = (semitones / 12.0F) * std::log (2.0F);
        delay->pitch = (128.0F + x) / (128.0F - x);
        for (int index = 0; index < 6; ++index)
            delay->pitch *= delay->pitch;
        delay->pitch *= 440.0F;
        delay->tempo = 0.0;
    }
}

void EffectRack::setUtilityGain (
    const std::size_t slot, const float gain) noexcept
{
    if (slot >= state->slots.size())
        return;
    auto& utility = state->slots[slot].utility;
    if (state->slots[slot].type == EffectType::UtilityGain
        && state->slots[slot].enabled)
    {
        const auto decibels = -100.0 + 136.0 * std::pow (
            unit (gain, 0.5), 1.0 / 2.254249334335327);
        utility.gain.select (
            static_cast<float> (std::pow (10.0, decibels / 20.0)));
    }
}

void EffectRack::setBitcrusher (
    const std::size_t slot, const std::array<float, 6>& values) noexcept
{
    if (slot >= state->slots.size())
        return;
    if (auto& effect = state->slots[slot].bitcrusher)
        effect->set (values);
}

void EffectRack::setSimpleDistortion (
    const std::size_t slot, const std::array<float, 7>& values) noexcept
{
    if (slot < state->slots.size())
        if (auto& effect = state->slots[slot].simpleDistortion)
            effect->set (values);
}

void EffectRack::setModelDelay (
    const std::size_t slot, const std::array<float, 10>& values) noexcept
{
    if (slot >= state->slots.size())
        return;
    if (auto& effect = state->slots[slot].delay)
        if (effect->kind == EffectType::ModelDelay)
            effect->setModel (values);
}

void EffectRack::setEqualizerGain (
    const std::size_t slot, const std::size_t band,
    const float gain) noexcept
{
    if (slot < state->slots.size())
        if (auto& effect = state->slots[slot].equalizer)
            effect->setGain (band, gain);
}

void EffectRack::setPhaserMix (
    const std::size_t slot, const float mix) noexcept
{
    if (slot < state->slots.size())
        if (auto& effect = state->slots[slot].phaser)
            effect->setMix (mix);
}

void EffectRack::setFlangerMix (
    const std::size_t slot, const float mix) noexcept
{
    if (slot < state->slots.size())
        if (auto& effect = state->slots[slot].flanger)
            effect->setMix (mix);
}

void EffectRack::setSimpleDelay (
    const std::size_t slot, const std::array<float, 6>& values) noexcept
{
    if (slot >= state->slots.size())
        return;
    if (auto& effect = state->slots[slot].delay)
        if (effect->kind == EffectType::SimpleDelay)
        {
            effect->timing.length[0] = unit (values[0], 0.25);
            effect->timing.length[1] = unit (values[3], 0.25);
            effect->tempo = 0.0;
            effect->feedback[0] = unit (values[1], 0.1);
            effect->wet[0] = unit (values[2], 0.6);
            effect->feedback[1] = unit (values[4], 0.1);
            effect->wet[1] = unit (values[5], 0.6);
        }
}

void EffectRack::setModelDistortion (std::size_t slot, const std::array<float, 6>& values) noexcept
{
    for (std::size_t index = 0; index < values.size(); ++index)
        setSlotControl (slot, 75 + index, values[index]);
}

void EffectRack::setRoomReverb (std::size_t slot, const std::array<float, 4>& values) noexcept
{
    for (std::size_t index = 0; index < values.size(); ++index)
        setSlotControl (slot, 44 + index, values[index]);
}

void EffectRack::setBigReverb (std::size_t slot, const std::array<float, 10>& values) noexcept
{
    setBigReverbRoomSize (slot, values[0]);
    setBigReverbDecay (slot, values[1]);
    setBigReverbDensity (slot, values[2]);
    setBigReverbDampingGain (slot, values[3]);
    setBigReverbDampingFrequency (slot, values[4]);
    setBigReverbPreDelay (slot, values[5]);
    setBigReverbEarlyGain (slot, values[6]);
    setBigReverbLateGain (slot, values[7]);
    setBigReverbStereoWidth (slot, values[8]);
    setBigReverbMix (slot, values[9]);
}

void EffectRack::setBigReverbRoomSize (std::size_t slot, float value) noexcept { setSlotControl (slot, 48, value); }
void EffectRack::setBigReverbDampingFrequency (std::size_t slot, float value) noexcept { setSlotControl (slot, 52, value); }
void EffectRack::setBigReverbPreDelay (std::size_t slot, float value) noexcept { setSlotControl (slot, 53, value); }
void EffectRack::setBigReverbEarlyGain (std::size_t slot, float value) noexcept { setSlotControl (slot, 54, value); }
void EffectRack::setBigReverbLateGain (std::size_t slot, float value) noexcept { setSlotControl (slot, 55, value); }
void EffectRack::setBigReverbStereoWidth (std::size_t slot, float value) noexcept { setSlotControl (slot, 56, value); }

void EffectRack::setEqualizer (std::size_t slot, std::size_t band, const std::array<float, 3>& values) noexcept
{
    if (band < 5)
        for (std::size_t index = 0; index < values.size(); ++index)
            setSlotControl (slot, 81 + 3 * band + index, values[index]);
}

void EffectRack::setEqualizerFrequency (std::size_t slot, std::size_t band, float value) noexcept
{
    if (band < 5) setSlotControl (slot, 81 + 3 * band, value);
}

void EffectRack::setEqualizerQ (std::size_t slot, std::size_t band, float value) noexcept
{
    if (band < 5) setSlotControl (slot, 83 + 3 * band, value);
}

void EffectRack::setFilter (std::size_t slot, const std::array<float, 11>& values) noexcept
{
    for (std::size_t index = 0; index < values.size(); ++index)
        setSlotControl (slot, index == 10 ? 121 : 58 + index, values[index]);
}

void EffectRack::setFlanger (std::size_t slot, const std::array<float, 6>& values) noexcept
{
    for (std::size_t index = 0; index < values.size(); ++index)
        setSlotControl (slot, 96 + index, values[index]);
}

void EffectRack::setPhaser (std::size_t slot, const std::array<float, 5>& values) noexcept
{
    for (std::size_t index = 0; index < values.size(); ++index)
        setSlotControl (slot, 104 + index, values[index]);
}

void EffectRack::setNoiseGate (std::size_t slot, const std::array<float, 8>& values) noexcept
{
    for (std::size_t index = 0; index < values.size(); ++index)
        setSlotControl (slot, 110 + index, values[index]);
}

void EffectRack::setUtilityPan (std::size_t slot, float value) noexcept { setSlotControl (slot, 119, value); }
void EffectRack::setUtilityWidth (std::size_t slot, float value) noexcept { setSlotControl (slot, 120, value); }

void EffectRack::setSlotControl (
    const std::size_t slot, const std::size_t index, const float value) noexcept
{
    if (slot >= state->slots.size() || ! std::isfinite (value))
        return;
    auto& effect = state->slots[slot];
    if (! effect.enabled)
        return;
    if (index >= 44 && index <= 47 && effect.roomReverb)
        effect.roomReverb->setControl (index, value);
    else if ((index == 48 || (index >= 52 && index <= 56)) && effect.bigReverb)
        effect.bigReverb->setControl (index, value);
    else if (index >= 75 && index <= 80 && effect.modelDistortion)
        effect.modelDistortion->setControl (index, value);
    else if (index >= 81 && index <= 95 && effect.equalizer)
        effect.equalizer->setBand ((index - 81) / 3, (index - 81) % 3, value);
    else if (((index >= 58 && index <= 67) || index == 121) && effect.filter)
        effect.filter->setControl (index, value);
    else if (index >= 96 && index <= 101 && effect.flanger)
        effect.flanger->setControl (index, value);
    else if (index >= 104 && index <= 108 && effect.phaser)
        effect.phaser->setControl (index, value);
    else if (index >= 110 && index <= 117 && effect.noiseGate)
        effect.noiseGate->setControl (index, value);
    else if (index == 119 && effect.type == EffectType::UtilityGain)
        effect.utility.angle.retarget (0.5F * (std::clamp (value, -1.0F, 1.0F) + 1.0F)
            * 1.5707963267948966F, effect.utility.rampFrames);
    else if (index == 120 && effect.type == EffectType::UtilityGain)
        effect.utility.side.retarget (2.0F * static_cast<float> (unit (value, 0.5)), effect.utility.rampFrames);
}
} // namespace solstice::synth
