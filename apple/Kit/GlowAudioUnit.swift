// GlowKit – AFTERGLOW's engine as an Audio Unit (an instrument: MIDI in, stereo out).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// The same class serves the app (inside its own AVAudioEngine) and, later, the AUv3 extension a host such as AUM loads.
// The render block is one call into C (AU/glow_au.m): no Swift object is touched on the audio thread.

import AudioToolbox
import AVFoundation
import GlowCore
import GlowAU

public final class GlowAudioUnit: AUAudioUnit {
  public static let componentDescription = AudioComponentDescription(
    componentType: kAudioUnitType_MusicDevice,
    componentSubType: fourCC("aglw"),
    componentManufacturer: fourCC("EvLu"),
    componentFlags: 0,
    componentFlagsMask: 0)

  /// 48 kHz, stereo, 32-bit float, not interleaved: what the engine makes.
  public static var format: AVAudioFormat { AVAudioFormat(standardFormatWithSampleRate: 48_000, channels: 2)! }

  /// Frames the next unit's engine makes at a time. 0 is the usual 32; a test sets 128 to compare with a page's blocks.
  public static var quantum = 0

  private static var registered = false
  /// Makes the unit known inside this program, so that AVAudioUnit.instantiate finds it. Main thread.
  public static func register() {
    if registered { return }
    registered = true
    AUAudioUnit.registerSubclass(GlowAudioUnit.self, as: componentDescription, name: "Evan Lusky: AFTERGLOW", version: 1)
  }

  /// The engine this unit plays. Settings, the screen's notes and the names go through it, on the main thread.
  public let engine: GlowEngine

  private let kernel: UnsafeMutablePointer<glow_au>
  private let bus: AUAudioUnitBus
  private var outputs: AUAudioUnitBusArray!
  private var inputs: AUAudioUnitBusArray!
  private var scratch: UnsafeMutablePointer<Float>?

  public override init(componentDescription: AudioComponentDescription, options: AudioComponentInstantiationOptions = []) throws {
    guard let e = GlowEngine(sampleRate: 48_000, quantum: GlowAudioUnit.quantum) else {
      throw NSError(domain: NSOSStatusErrorDomain, code: Int(kAudioUnitErr_FailedInitialization))
    }
    engine = e
    bus = try AUAudioUnitBus(format: GlowAudioUnit.format)
    kernel = UnsafeMutablePointer<glow_au>.allocate(capacity: 1)
    kernel.initialize(to: glow_au(g: e.raw, l: nil, r: nil, cap: 0))
    glow_au_setup()
    try super.init(componentDescription: componentDescription, options: options)
    outputs = AUAudioUnitBusArray(audioUnit: self, busType: .output, busses: [bus])
    inputs = AUAudioUnitBusArray(audioUnit: self, busType: .input, busses: [])
    maximumFramesToRender = 4096
  }

  deinit {
    kernel.deinitialize(count: 1)
    kernel.deallocate()
    scratch?.deallocate()
  }

  public override var outputBusses: AUAudioUnitBusArray { outputs }
  public override var inputBusses: AUAudioUnitBusArray { inputs }
  public override var channelCapabilities: [NSNumber]? { [0, 2] }
  public override var supportsMPE: Bool { true }
  /// Cable 0 is a keyboard (channel 1 keys, channels 2 to 16 fingers); cable 1 a pad (every channel a finger).
  public override var virtualMIDICableCount: Int { 2 }

  public override func shouldChange(to format: AVAudioFormat, for bus: AUAudioUnitBus) -> Bool {
    format.channelCount == 2 && format.isStandard
  }

  public override func allocateRenderResources() throws {
    let rate = bus.format.sampleRate
    if rate != engine.sampleRate {
      // A host that runs at another rate: a fresh engine at that rate (what was set before this is gone).
      kernel.pointee.g = nil
      let opened = engine.reopen(sampleRate: rate)
      kernel.pointee.g = engine.raw
      if !opened { throw NSError(domain: NSOSStatusErrorDomain, code: Int(kAudioUnitErr_FormatNotSupported)) }
    }
    let cap = Int(maximumFramesToRender)
    scratch?.deallocate()
    let buffers = UnsafeMutablePointer<Float>.allocate(capacity: cap * 2)
    buffers.initialize(repeating: 0, count: cap * 2)
    scratch = buffers
    kernel.pointee.l = buffers
    kernel.pointee.r = buffers + cap
    kernel.pointee.cap = UInt32(cap)
    try super.allocateRenderResources()
  }

  public override func deallocateRenderResources() {
    super.deallocateRenderResources()
    kernel.pointee.cap = 0
    kernel.pointee.l = nil
    kernel.pointee.r = nil
    scratch?.deallocate()
    scratch = nil
  }

  public override var internalRenderBlock: AUInternalRenderBlock {
    let k = UnsafePointer(kernel)
    return { _, timestamp, frames, _, out, events, _ in
      glow_au_render(k, timestamp, frames, out, events)
    }
  }
}

func fourCC(_ s: String) -> FourCharCode {
  s.utf8.reduce(0) { ($0 << 8) | FourCharCode($1) }
}
