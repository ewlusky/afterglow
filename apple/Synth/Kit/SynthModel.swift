// SynthKit - the synth as its screen sees it: one Audio Unit's settings, and the way to change them.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// It speaks to the unit the way any host's screen does: values through the parameter tree, so that a host that records
// hears of them. Its notes go straight to the engine, as a hand of their own, beside the host's. What a host changes
// itself, its automation among it, is seen by looking twenty times a second, or for every picture while something moves.

import AudioToolbox

/// Main thread.
public final class SynthModel {
  public private(set) var values: [Float]
  public private(set) var routes: [SynthRoute?]
  public private(set) var waves: [SynthWave?]
  private(set) var name: String
  private(set) var tempo: Double
  /// The app's tempo stays as it is when another sound comes (SynthHost keeps it for the next time).
  public var steady = false
  var alone: Bool { unit.alone }
  /// Something has been changed that the screen did not change itself.
  var changed: () -> Void = {}
  /// Twenty times a second.
  var beat: () -> Void = {}
  /// Every finger is to let go.
  var quiet: () -> Void = {}
  /// The instruments that play it, by name. In a host they are the host's, and nobody tells of them here.
  public internal(set) var instruments: [String] = [] { didSet { if instruments != oldValue { plugged() } } }
  var plugged: () -> Void = {}
  /// A sound that has come from outside, by its name on the shelf: the screen loads it, so that it can be taken back.
  var come: ((_ name: String) -> Void)?
  private let unit: SynthAudioUnit
  private var watch: Timer?
  /// How much sound had been made when somebody looked last, and how often it has been the same since while notes wait.
  private var made: UInt64 = 0
  private var stalls = 0

  public init(unit: SynthAudioUnit) {
    self.unit = unit
    unit.catchUp()
    values = unit.engine.values
    routes = unit.engine.routes
    waves = unit.engine.waves
    name = unit.patchName
    tempo = Double(unit.engine.stats.tempo)
    let t = Timer(timeInterval: 0.05, repeats: true) { [weak self] _ in
      self?.look()
      self?.stall()
      self?.unit.engine.tidy()
      self?.beat()
    }
    t.tolerance = 0.01
    // (also while a finger scrolls something else)
    RunLoop.main.add(t, forMode: .common)
    watch = t
  }

  deinit { watch?.invalidate() }

  /// Is all as the screen has it? A host may have moved a parameter or opened another project.
  func look() {
    unit.catchUp()
    let v = unit.engine.values, r = unit.engine.routes, w = unit.engine.waves, n = unit.patchName, t = Double(unit.engine.stats.tempo)
    guard v != values || r != routes || w != waves || n != name || t != tempo else { return }
    (values, routes, waves, name, tempo) = (v, r, w, n, t)
    changed()
  }

  /// Nothing makes any sound (a telephone call, a host that stands still), and somebody plays: what waits must not burst out
  /// all at once when the sound comes back.
  private func stall() {
    let now = unit.engine.stats.frames
    stalls = now == made && unit.engine.unheard > 0 ? stalls + 1 : 0
    made = now
    if stalls >= 5 { unit.engine.hush() }
  }

  /// Plays one of the person's own.
  func open(_ patch: SynthPatch) {
    if let come = come { return come(patch.name) }
    play(patch)
    if let t = patch.tempo, !steady { keep(tempo: t) }
    changed()
  }

  /// Every note stops, the screen's own among them.
  func hush() {
    quiet()
    unit.reset()
  }
}

extension SynthModel: FaceSynth {
  var voices: Int { Int(unit.engine.stats.voices) }
  var struck: UInt64 { unit.engine.stats.notes }
  var played: SynthPlayed { unit.engine.played }

  func set(_ p: SynthParam, _ value: Float, _ touch: FaceTouch) {
    let v = p.fit(value)
    values[p.index] = v
    unit.engine.set(p.id, v)                         // (the tree does it too, in its own time)
    let kind: AUParameterAutomationEventType = touch == .touched ? .touch : touch == .letGo ? .release : .value
    unit.parameterTree?.parameter(withAddress: AUParameterAddress(p.id))?.setValue(v, originator: nil, atHostTime: 0, eventType: kind)
  }

  public func set(_ route: SynthRoute?, at place: Int) {
    unit.set(route, at: place)
    routes = unit.engine.routes
  }

  func set(_ wave: SynthWave?, of osc: Int) {
    unit.set(wave, of: osc)
    waves = unit.engine.waves
  }

  func play(_ patch: SynthPatch) {
    unit.patch = patch
    (values, routes, waves, name) = (unit.engine.values, unit.engine.routes, unit.engine.waves, unit.patchName)
  }

  func call(_ name: String) {
    unit.call(name)
    self.name = name
  }
  var shelf: SynthShelf { unit.shelf }

  func midi(_ bytes: [UInt8]) { unit.engine.say(SynthEngine.screen, bytes) }

  func keep(tempo t: Double) {
    unit.keep(tempo: t)
    tempo = Double(unit.engine.stats.tempo)
  }
}
