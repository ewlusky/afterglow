---
card: sample-streaming
read-when: a sampled sound is too big for memory, sounds load slowly, or you are about to change how glow_packs.c cuts a sound to its budget or how GlowSlots makes room
verified: 22 Dec 2026 (pointers by check_pointers.py; HISE read, not run; one person's 20 NOISE packs counted; nothing built or measured on a device)
---
# Playing samples from disk: how HISE does it, and what that would buy us

## Why
A pack sound is decoded whole into memory, at most 128 MB, and is cut to fit: stereo to mono, then fewer layers, then
shorter long notes (afterglow apple/README.md). Large multisampled sounds are the ones this hurts most.
The arithmetic with HISE's numbers, 16-bit stereo: 8192 frames kept a sample = 32 KB, so 400 samples = 13 MB instead of
everything; two buffers of 4096 a voice = 32 KB, so 64 voices = 2 MB.

## The design (GPL: the idea only)
- Keep the start of every sample in memory; a voice begins there at once:
  @src HISE hi_streaming/hi_streaming/StreamingSampler.h#L238 "#define PRELOAD_SIZE 8192"
  @src HISE hi_streaming/hi_streaming/StreamingSamplerVoice.cpp#L111 "readBuffer = localReadBuffer;"
  At 48 kHz that is 171 ms at the sample's own pitch and 85 ms an octave up: the time the disk has to answer.
- Two buffers a voice. While one plays, one background thread fills the other; when the first ends they swap and the
  next is asked for: @src HISE hi_streaming/hi_streaming/StreamingSamplerVoice.cpp#L402 "const bool queueIsFree = requestNewData();"
  4096 frames each, and fixed at that on iOS: @src HISE hi_streaming/hi_streaming/StreamingSamplerVoice.cpp#L77 "idealBufferSize = 4096;"
- Requests go through a lock-free queue to that one thread: @src HISE hi_streaming/hi_streaming/SampleThreadPool.cpp#L39 "jobQueue(8192)"
- If the data is late, silence for what is missing, and the voice ends: never wait.
  @src HISE hi_streaming/hi_streaming/StreamingSampler.h#L257 "KILL_VOICES_WHEN_STREAMING_IS_BLOCKED 1"
- A sample start that can be moved by touch makes the kept part longer by that range:
  @src HISE hi_streaming/hi_streaming/StreamingSamplerSound.cpp#L197 "internalPreloadSize = preloadSize + (int)sampleStartMod;"
- A loop's crossfade is worked out ahead and written into the kept part, not mixed as it plays:
  @src HISE hi_streaming/hi_streaming/StreamingSamplerSound.cpp#L313 "applyCrossfadeToInternalBuffers();"

## What we would do differently
- HISE's queue wakes its thread from the audio thread. Ours should set a flag and let the thread look every few ms.
- Late data should fade the voice over 5 ms, not cut it, and count it where a screen can show it.
- Packs hold FLAC, which cannot be read from the middle cheaply. Decode a sound once into a plain 16-bit file in Caches (iOS may
  delete it; decode again), and stream that. Reading a mapped file on the audio thread can stall it: read() on the background thread.
- Keep loops in memory whole when short: only the tail before the loop needs the disk.
- Native only. The web build and the FM-1 keep whole samples, so engine.wasm must not move.

## Counted on 20 real packs (22 Dec 2026): it can wait
The pages' own planner (afterglow ipad/core/packs.js `slotPlan`, which `glow_pack_plan` answers like) over the 20 zips,
from each sample's first bytes.
- 167 sounds, 4,853 samples (counted a sound). Whole, as 16-bit with stereo kept: 3,977 MB. A sound: median 11.3 MB, three in four under
  24.8, nine in ten under 65.5; 10 are over 96 MB.
- **Cut to fit at 128 MB: 1 of 167.** One sound of 88 samples is 256.9 MB whole: it is made mono and its longest notes
  lose 1.2 s of 36. No sound loses a layer, none is refused.
- All slots together may take four tenths of what iOS gives the app, 256 MB to 2 GB (afterglow apple/README.md), and
  the sound not asked for longest makes way: three instruments on a stage are 400 MB at the very worst.
- Streaming (the first 8192 frames of a sample kept) would hold all 167 at once in 136 MB, the largest in 3.2 MB.
- Loading: GlowCore decodes FLAC at 70 to 90 MB of PCM a second on one 2.1 GHz Xeon core (made-up files packed 2 to 1
  and 3 to 1, clang -O2), so there a sound over 96 MB takes one to two seconds and the median one a sixth of a second;
  a plain 16-bit file reads at 600 MB a second. Not measured on a device.

So with these packs neither memory nor loading asks for streaming: do not build it for them. Take it up again when
- packs with larger sounds arrive: count them the same way first (`node ipad/tools/packcheck.mjs ZIP... --json
  report.json` gives each sound's plan). An Equator2 sound may layer several sampled instruments, and many of those are over 128 MB; or
- a device shows a sound loading slowly. Then first decode a sound's files on several threads, or keep the decoded
  sound as a plain file in Caches and read that (the first half of the design above, without its disk thread).

## Built for TROPIC (24 Dec 2026)
`apple/Core/glow_store.c`: a set of 16 MB or more is decoded once into a plain file in Caches and mapped. The first quarter second of each zone
is read and locked in memory at load; a thread, woken by each note, reads the rest of that key's zones ahead. It differs from the design above on purpose:
the engine reads any place of a sample at any time (grains, moved starts, loops), which two buffers a voice cannot follow and a mapping can.
- What it costs: if the thread is late, or iOS has let go of a page, the audio thread waits for the storage; it does not fade. Not yet
  measured on a device. If it is heard there, lengthen the held part first (`HELD_SECONDS`).
- Tried on a PC with the largest real presets (740 MB to 1.7 GB of samples each): all play, with 21 to 64 MB held in memory.
- The player's own engine (kits, SFZ, NOISE packs) still keeps whole samples.

## When it is built for the rest
Zips made by `tools/openpacks` are ready for it: FLAC with blocks of one size and a seek point for each, stored and not deflated, so a sample can be read from any
block without decoding what comes before. That replaces "decode once into a plain file in Caches" above for those packs: decode ahead on the background thread.
Keeping only the first 8192 frames of each sample brings a sound of 50 MB down to about 2 MB. Start with whole sets where they fit 128 MB, then this design for the rest.

## Judge
A streamed sound must equal the in-memory one to the last bit on the golden scripts (disk always on time), and
with a disk made slow in the test it must fade, never click, never block.
