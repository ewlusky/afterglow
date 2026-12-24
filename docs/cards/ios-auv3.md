---
card: ios-auv3
read-when: writing GlowKit (the Swift/ObjC AUAudioUnit around GlowCore), the render block, parameters, presets/state, MIDI in/out, host sync, or reviewing anything that runs on the audio thread
verified: 17 and 22 Dec 2026 (pointers by check_pointers.py). Apple-API facts marked [Apple, unverified here] come from training: developer.apple.com could not be read; confirm in Xcode's headers on the Mac.
---
# AUv3 on iPhone/iPad: render-thread rules, and what two real MIT/zlib codebases get right and wrong

Our design is already set: GlowCore owns two engine copies, 4 lock-free SPSC rings, a fixed
32-frame quantum under any host block, a triple-buffered snapshot. This card checks that design against shipping code.

## Rules (each with the source that shows why)
1. **Nothing on the render thread may block.** iPlug2's AUv3 takes a mutex around every buffer it processes:
   @src iPlug2 IPlug/AUv3/IPlugAUv3.mm#L184 "ProcessBuffers(0.f, framesRemaining); // what about bufferOffset"
   with @src iPlug2 IPlug/IPlugPlatform.h#L55 "#define ENTER_PARAMS_MUTEX mParams_mutex.Enter();"
   (it is uncontended most of the time, which is why nobody hears it until the UI thread holds it during a preset load).
   GlowCore's rings are the right answer; do not "simplify" to a lock.
2. **Events are sample-accurate or explicitly quantised.** iPlug2 computes each MIDI event's offset but renders the whole
   buffer in one call; its segment-splitting loop is commented out:
   @src iPlug2 IPlug/AUv3/IPlugAUv3.mm#L195 "//  while (framesRemaining > 0) {"
   GlowCore lands events at the start of their 32-frame quantum (<=0.67 ms at 48 kHz). State that bound in GlowKit's
   docs and keep the judge (golden.mjs) covering the host-offset path.
3. **Refuse or split blocks larger than allocated, never allocate.** iPlug2 returns an error when frameCount exceeds
   maximumFramesToRender: @src iPlug2 IPlug/AUv3/IPlugAUAudioUnit.mm#L569 "if (frameCount > pPlug->GetBlockSize())"
   after sizing everything in allocateRenderResources: @src iPlug2 IPlug/AUv3/IPlugAUAudioUnit.mm#L499 "const int maxBlockSize = self.maximumFramesToRender;"
   GlowCore renders any host block in 32-frame quanta, so it needs no error path: better.
4. **Audio -> UI goes through a lock-free queue, throttled.** AudioKit Synth One posts playing-note state to the main
   thread at most every 2048 samples: @src AudioKitSynthOne AudioKitSynthOne/DSP/Kernel/S1DSPKernel+process.mm#L39 "/// throttle main thread notification to < 30hz"
   via TAAE's message queue: @src AudioKitSynthOne AudioKitSynthOne/DSP/Kernel/S1DSPKernel+didChanges.mm#L15 "AEMessageQueuePerformSelectorOnMainThread"
   Our snapshot every 384 frames (8 ms at 48 kHz) is the same idea without Objective-C on the audio thread.
5. **Parameter ramps are part of the contract.** Synth One leaves startRamp empty:
   @src AudioKitSynthOne AudioKitSynthOne/DSP/Kernel/S1DSPKernel+parameters.mm#L69 "void S1DSPKernel::startRamp"
   iPlug2 treats AURenderEventParameterRamp as a jump. Hosts (AUM, Logic) send ramps for automation: honour
   rampDurationSampleFrames with a linear per-sample ramp (stmlib ParameterInterpolator pattern, dsp-core card).
6. **Host tempo/transport is read inside the render block**, from blocks captured before rendering:
   @src iPlug2 IPlug/AUv3/IPlugAUAudioUnit.mm#L605 "_musicalContextCapture(&tempo"
   That is how AFTERGLOW's loops and arp follow AUM's clock. Capture musicalContextBlock/transportStateBlock outside
   the render block, call them inside it.

## What our Audio Unit still lacks as a plug-in in AUM or Logic (checked against JUCE's wrapper, 22 Dec 2026)
apple/Kit/GlowAudioUnit.swift has the busses, MPE, two MIDI cables and the render block, enough inside our own app. For
the extension it still needs, most wanted first:
1. `fullState` (tracks, sounds, macros): without it a saved AUM session opens with the default sounds. Say when it changed.
2. an `AUParameterTree` with the macros, and ramps honoured. AUv3Support (MIT) splits the render at each event and gives
   the ramp its length: @src AUv3Support Sources/DSPHeaders/include/DSPHeaders/EventProcessor.hpp#L362 "event->parameter.rampDurationSampleFrames"
   Do not copy its os_log calls there (audio thread), nor its MIDIEventList case, which is empty; ours handles that.
3. `reset`, `tailTime` (the reverb's), `factoryPresets` and `currentPreset`, `supportedViewConfigurations`.
4. MIDI out, transport and `musicalContextBlock`, captured in allocateRenderResources.
- choc (ISC) cuts a block at each MIDI event with a least piece of 32 frames, our own quantum, an outside sign that the size is right:
  @src choc choc/audio/choc_AudioMIDIBlockDispatcher.h#L122 "midiTimingGranularityFrames = 32"
- iOS 18 before 18.7.3 can report the wrong session sample rate: @src JUCE-1222 modules/juce_audio_devices/native/juce_Audio_ios.cpp#L548 "On iOS 18 the AVAudioSession sample rate is not always accurate"
  Ours renders at 48 kHz whatever is reported, so only the number a screen shows is touched.

## [Apple, unverified here] facts to confirm on the Mac before relying on them
- internalRenderBlock must not capture self (retain cycle, ObjC messaging on the audio thread); capture C pointers.
- AUParameterTree: implementorValueObserver/Provider run off the audio thread; push values into the SPSC ring.
- fullState / fullStateForDocument carry presets; AUM saves sessions through fullState.
- MIDI out: MIDIOutputEventBlock (and MIDIOutputNames) for the arp/chords to drive other apps in AUM.
- MIDI 2.0/UMP: AUAudioUnit's MIDIEventList path (AURenderEventMIDIEventList) for MPE at high resolution.
- Denormals: arm64 has FPCR.FZ; set it at the start of each render call (GlowCore "next" list) and measure CPU with
  a decaying reverb tail before/after.
- AVAudioSession: preferredIOBufferDuration is a request; read the actual ioBufferDuration and sampleRate after
  activation; route changes (AirPods) can switch 48 -> 44.1/16 kHz, and the engine must re-init coefficients.

## Judges for this card
- golden.mjs + glowtest (afterglow apple/Core/test): bit-exact against engine.wasm for host-offset MIDI.
- Proposed, once the extension exists: Apple's own `auval -strict -v aumu aglw EvLu` on the Mac, then `-stress 120`,
  `-r 5` and, with sudo, `-real-time-safety`; run the app once first so the extension is registered.
  @src audio-plugin-dev-skills plugins/audio-plugin-validators/skills/validate-audiounit/SKILL.md#L120 "auval -real-time-safety"
- Proposed (not built): the same notes in random blocks down to 1 frame with a re-allocation in the middle, at 44.1, 48 and
  96 kHz: no NaN, no infinity, and silent after the declared tail. A check that could not run is reported, never a pass.
  @src audio-plugin-coder templates/audio-test-harness/README.md#L46 "stress pattern (random block sizes down to 1, re-prepare cycles, bypass blocks)"
- Proposed (not built): a symbol scan of the AUv3 binary's render path (nm on the static lib: no malloc/free/
  objc_msgSend/pthread_mutex_lock reachable from glow_render), and RTSan (clang -fsanitize=realtime, clang 20+) on
  glowtest in Linux CI.
