// SynthKit - the synth as an Audio Unit: an instrument, MIDI in, stereo out.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// One class for both ways it is played: a host such as AUM or GarageBand loads it through the plug-in (Extension/), and
// the app plays it in its own AVAudioEngine. The render block is one call into C (AU/synth_au.m): no Swift object is
// touched on the audio thread.

import AudioToolbox
import AVFoundation
import CoreAudioKit
import SynthCore
import SynthRender

public final class SynthAudioUnit: AUAudioUnit {
  /// What hosts find and what their projects name for good. The same numbers are in the plug-in's Info.plist
  /// (Synth/targets.yml).
  public static let component = description("syn1")
  /// The app's own, made inside the app: by a number of its own, so that nobody can take it for the plug-in.
  public static let inApp = description("syna")
  /// Before the first of those is made.
  static func register() { _ = registered }
  private static let registered: Void = AUAudioUnit.registerSubclass(SynthAudioUnit.self, as: inApp, name: "Evan Lusky: ATELIER Synth (in the app)", version: 1)

  private static func description(_ subtype: String) -> AudioComponentDescription {
    let code = { (s: String) in s.utf8.reduce(OSType(0)) { ($0 << 8) | OSType($1) } }
    return AudioComponentDescription(componentType: kAudioUnitType_MusicDevice, componentSubType: code(subtype),
                                     componentManufacturer: code("EvLu"), componentFlags: 0, componentFlagsMask: 0)
  }

  /// Stereo, 32-bit float, not interleaved.
  public static var format: AVAudioFormat { AVAudioFormat(standardFormatWithSampleRate: 48_000, channels: 2)! }

  /// The key our own part of the state is kept under, beside what every Audio Unit keeps.
  static let stateKey = "synth-patch"

  /// Its settings may be read and changed from any thread. A screen goes through `parameterTree` instead, so that the
  /// host and every other screen hear of it.
  public let engine: SynthEngine
  /// The name of the patch it plays.
  public private(set) var patchName = SynthPatch().name

  private let kernel: UnsafeMutablePointer<synth_au>
  private let bus: AUAudioUnitBus
  private let tree: AUParameterTree
  private var outputs: AUAudioUnitBusArray!
  private var inputs: AUAudioUnitBusArray!
  private var scratch: UnsafeMutablePointer<Float>?
  private var watch: NSObjectProtocol?

  public override init(componentDescription: AudioComponentDescription, options: AudioComponentInstantiationOptions = []) throws {
    guard let engine = SynthEngine(sampleRate: SynthAudioUnit.format.sampleRate) else {
      throw NSError(domain: NSOSStatusErrorDomain, code: Int(kAudioUnitErr_FailedInitialization))
    }
    self.engine = engine
    bus = try AUAudioUnitBus(format: SynthAudioUnit.format)
    tree = SynthAudioUnit.tree(of: engine)
    kernel = UnsafeMutablePointer<synth_au>.allocate(capacity: 1)
    kernel.initialize(to: synth_au(s: engine.raw, l: nil, r: nil, cap: 0, context: nil, transport: nil))
    try super.init(componentDescription: componentDescription, options: options)
    outputs = AUAudioUnitBusArray(audioUnit: self, busType: .output, busses: [bus])
    inputs = AUAudioUnitBusArray(audioUnit: self, busType: .input, busses: [])
    maximumFramesToRender = 4096
    // (kept on the plug-in's own screen, or by another one like it: a host shows its list of sounds anew)
    watch = NotificationCenter.default.addObserver(forName: SynthShelf.turned, object: nil, queue: .main) { [weak self] note in
      guard let self = self, note.object as? SynthShelf === self.shelf else { return }
      for key in ["userPresets", "currentPreset"] { self.willChangeValue(forKey: key) }
      for key in ["currentPreset", "userPresets"] { self.didChangeValue(forKey: key) }
    }
  }

  deinit {
    if let w = watch { NotificationCenter.default.removeObserver(w) }
    synth_au_host(kernel, nil, nil)
    kernel.deinitialize(count: 1)
    kernel.deallocate()
    scratch?.deallocate()
  }

  // MARK: parameters

  /// The core's table as a host's tree: a parameter's key is its key path ("amp.attack"), its number its address, and
  /// its value the thing itself (decibels, seconds, the place of a choice).
  private static func tree(of engine: SynthEngine) -> AUParameterTree {
    var groups: [(key: String, name: String, params: [AUParameter])] = []
    for p in SynthParam.all {
      let made = AUParameterTree.createParameter(
        withIdentifier: p.ownKey, name: p.fullName, address: AUParameterAddress(p.id),
        min: p.range.lowerBound, max: p.range.upperBound, unit: unit(of: p), unitName: p.unit.isEmpty ? nil : p.unit,
        flags: flags(of: p), valueStrings: p.kind == .choice ? p.choices : nil, dependentParameters: nil)
      made.value = p.start
      if groups.last?.key != p.groupKey { groups.append((p.groupKey, p.group, [])) }
      groups[groups.count - 1].params.append(made)
    }
    let tree = AUParameterTree.createTree(withChildren: groups.map {
      AUParameterTree.createGroup(withIdentifier: $0.key, name: $0.name, children: $0.params)
    })
    // (these run on whatever thread a value is set or asked for on; they hold the engine, not the unit. The tree keeps
    // its values itself and asks the engine only when the system thinks one is out of date: see catchUp)
    tree.implementorValueObserver = { param, value in engine.set(UInt32(param.address), value) }
    tree.implementorValueProvider = { param in engine.value(UInt32(param.address)) }
    tree.implementorStringFromValueCallback = { param, value in
      SynthParam.numbered(UInt32(param.address))?.text(value?.pointee ?? param.value) ?? ""
    }
    return tree
  }

  private static func unit(of p: SynthParam) -> AudioUnitParameterUnit {
    if p.kind == .choice { return .indexed }
    switch p.unit {
    case "dB": return .decibels
    case "%": return .percent
    case "s": return .seconds
    case "st": return .relativeSemiTones
    case "ct": return .cents
    case "Hz": return .hertz
    case "oct": return .octaves
    case ":1": return .ratio
    case "m": return .meters
    default: return .generic
    }
  }

  private static func flags(of p: SynthParam) -> AudioUnitParameterOptions {
    var flags: AudioUnitParameterOptions = [.flag_IsReadable, .flag_IsWritable]
    if p.kind == .number { flags.insert(.flag_CanRamp) }
    if p.byRatio { flags.insert(.flag_DisplayLogarithmic) }
    return flags
  }

  public override var parameterTree: AUParameterTree? {
    get { tree }
    set {}
  }

  /// Tells the host and every screen what the engine has set by itself: the two bend ranges, which a controller sends when
  /// it is plugged in. The screen calls this while it is open, and it is done before a host saves its project.
  public func catchUp() {
    for id in [SYNTH_PLAY_BEND_NOTE, SYNTH_PLAY_BEND_ALL] {
      let played = engine.value(UInt32(id))
      guard let shown = tree.parameter(withAddress: AUParameterAddress(id)), shown.value != played else { continue }
      shown.value = played
    }
  }

  // MARK: patches and a host's projects

  /// The patch it plays. Set, the sound changes all at once, and the host and the screens hear of every parameter.
  public var patch: SynthPatch {
    get { SynthPatch(name: patchName, values: engine.values, routes: engine.routes, waves: engine.waves) }
    set {
      willChangeValue(forKey: "currentPreset")       // (a host shows which one it is)
      patchName = newValue.name
      didChangeValue(forKey: "currentPreset")
      engine.play(newValue)
      for p in SynthParam.all { tree.parameter(withAddress: AUParameterAddress(p.id))?.value = newValue.values[p.index] }
    }
  }

  /// It is kept under another name from now on.
  func call(_ name: String) {
    for key in ["allParameterValues", "currentPreset"] { willChangeValue(forKey: key) }
    patchName = name
    for key in ["currentPreset", "allParameterValues"] { didChangeValue(forKey: key) }
  }

  /// A route by hand. The routes are part of the patch and no parameters: what a host can automate is the four macros. It is
  /// told that something other than one parameter has changed, so that it knows its project is no longer as it was saved.
  public func set(_ route: SynthRoute?, at place: Int) {
    willChangeValue(forKey: "allParameterValues")
    engine.set(route, at: place)
    didChangeValue(forKey: "allParameterValues")
  }

  /// The same for a wave of the person's own.
  public func set(_ wave: SynthWave?, of osc: Int) {
    willChangeValue(forKey: "allParameterValues")
    engine.set(wave, of: osc)
    didChangeValue(forKey: "allParameterValues")
  }

  /// What a host keeps in its project: every Audio Unit's own part (the parameters by number), and our patch, which
  /// names them. A state with our patch in it is read from the patch; one without, by the numbers.
  public override var fullState: [String: Any]? {
    get {
      catchUp()                                      // (so that both parts say the same)
      var state = super.fullState ?? [:]
      state[SynthAudioUnit.stateKey] = patch.data()
      return state
    }
    set {
      super.fullState = newValue
      if let data = newValue?[SynthAudioUnit.stateKey] as? Data, let kept = try? SynthPatch(data: data) { patch = kept }
    }
  }

  // MARK: the host's list of sounds

  /// The person's own sounds, here the plug-in's, in the app the app's.
  var shelf = SynthShelf.own

  /// Ours, by their places.
  public override var factoryPresets: [AUAudioUnitPreset]? { FaceSound.all.map { SynthAudioUnit.preset($0.name, $0.number) } }
  public override var supportsUserPresets: Bool { true }
  /// Theirs, by numbers below 0 that a name keeps.
  public override var userPresets: [AUAudioUnitPreset] {
    shelf.look()
    return shelf.sounds.map { SynthAudioUnit.preset($0.name, SynthAudioUnit.number($0.name)) }
  }
  private static func preset(_ name: String, _ number: Int) -> AUAudioUnitPreset {
    let p = AUAudioUnitPreset()
    (p.name, p.number) = (name, number)
    return p
  }
  private static func number(_ name: String) -> Int { -1 - Int(name.lowercased().utf8.reduce(UInt32(2_166_136_261)) { ($0 ^ UInt32($1)) &* 16_777_619 } >> 2) }
  private func patch(of p: AUAudioUnitPreset) -> SynthPatch? {
    if p.number >= 0 { return FaceSound.all.first { $0.number == p.number }?.patch }
    return shelf.named(p.name) ?? shelf.sounds.first { SynthAudioUnit.number($0.name) == p.number }
  }

  /// The one it plays, as long as it goes by its name. Nil: a sound that is in neither list.
  public override var currentPreset: AUAudioUnitPreset? {
    get {
      let name = patchName
      if shelf.named(name) != nil { return SynthAudioUnit.preset(name, SynthAudioUnit.number(name)) }
      return FaceSound.named(name).map { SynthAudioUnit.preset(name, $0.number) }
    }
    set { if let p = newValue, let found = patch(of: p) { patch = found } }
  }

  public override func saveUserPreset(_ p: AUAudioUnitPreset) throws {
    var kept = patch
    kept.name = SynthShelf.name(p.name)
    // (never in the place of a file that is no sound to us, and never a second of the name of one of ours)
    if kept.name.isEmpty || (shelf.taken(kept.name) && shelf.named(kept.name) == nil) {
      kept.name = SynthShelf.free(kept.name.isEmpty ? "My sound" : kept.name, shelf.taken)
    }
    kept.like = shelf.named(patchName)?.like ?? FaceSound.named(patchName)?.name
    try shelf.keep(kept)
    call(kept.name)
  }
  public override func deleteUserPreset(_ p: AUAudioUnitPreset) throws {
    guard p.number < 0, let name = patch(of: p)?.name else { return }
    try shelf.remove(name)
  }
  public override func presetState(for p: AUAudioUnitPreset) throws -> [String: Any] {
    guard let found = patch(of: p) else { throw NSError(domain: NSOSStatusErrorDomain, code: Int(kAudioUnitErr_InvalidPropertyValue)) }
    let d = componentDescription
    return [kAUPresetVersionKey: 0, kAUPresetTypeKey: Int(d.componentType), kAUPresetSubtypeKey: Int(d.componentSubType),
            kAUPresetManufacturerKey: Int(d.componentManufacturer), kAUPresetNameKey: found.name, SynthAudioUnit.stateKey: found.data()]
  }

  // MARK: sound

  public override var outputBusses: AUAudioUnitBusArray { outputs }
  public override var inputBusses: AUAudioUnitBusArray { inputs }
  public override var channelCapabilities: [NSNumber]? { [0, 2] }
  public override var supportsMPE: Bool { true }
  public override var virtualMIDICableCount: Int { 1 }
  public override var audioUnitMIDIProtocol: MIDIProtocolID { ._1_0 }

  public override func shouldChange(to format: AVAudioFormat, for bus: AUAudioUnitBus) -> Bool {
    // (super: not while it renders, or the core would go on at the old rate and play out of tune)
    super.shouldChange(to: format, for: bus) && format.channelCount == 2 && format.isStandard
  }

  public override func allocateRenderResources() throws {
    // (a host's own rate: the engine keeps every parameter, so a project loaded before this is still there)
    if bus.format.sampleRate != engine.sampleRate, !engine.change(sampleRate: bus.format.sampleRate) {
      throw NSError(domain: NSOSStatusErrorDomain, code: Int(kAudioUnitErr_FormatNotSupported))
    }
    let cap = Int(maximumFramesToRender)
    scratch?.deallocate()
    let buffers = UnsafeMutablePointer<Float>.allocate(capacity: cap * 2)
    buffers.initialize(repeating: 0, count: cap * 2)
    scratch = buffers
    kernel.pointee.l = buffers
    kernel.pointee.r = buffers + cap
    kernel.pointee.cap = UInt32(cap)
    synth_au_host(kernel, alone ? nil : musicalContextBlock, alone ? nil : transportStateBlock)    // (the host has set them by now)
    try super.allocateRenderResources()
  }

  public override func deallocateRenderResources() {
    super.deallocateRenderResources()
    synth_au_host(kernel, nil, nil)
    kernel.pointee.cap = 0
    kernel.pointee.l = nil
    kernel.pointee.r = nil
    scratch?.deallocate()
    scratch = nil
  }

  /// In the app no host knows a tempo: there it is that of the sound (`keep`), and an AVAudioEngine is not asked for one.
  var alone: Bool { componentDescription.componentSubType == SynthAudioUnit.inApp.componentSubType }
  /// Beats a minute, for echoes that keep time. A host's own tempo is not touched.
  public func keep(tempo: Double) { if alone { synth_tempo(engine.raw, tempo) } }

  /// The screen has a shape for every size (Face/FaceLayout.swift), so a host may give it any.
  public override func supportedViewConfigurations(_ offered: [AUAudioUnitViewConfiguration]) -> IndexSet { IndexSet(integersIn: offered.indices) }

  /// How long a host that renders to a file has to go on after the last note: the release, the echoes and the reverb.
  public override var tailTime: TimeInterval { engine.tail }

  /// Every note stops, and every echo: a host's transport jumped, or it wants quiet.
  public override func reset() {
    engine.hush()
    super.reset()
  }

  public override var internalRenderBlock: AUInternalRenderBlock {
    let k = UnsafePointer(kernel)
    return { _, timestamp, frames, _, out, events, _ in
      synth_au_render(k, timestamp, frames, out, events)
    }
  }
}
