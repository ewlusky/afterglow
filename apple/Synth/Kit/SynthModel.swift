// SynthKit - the synth as its screen sees it: one Audio Unit's settings, and the way to change them.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// It speaks to the unit the way any host's screen does: values through the parameter tree, so that a host that records
// hears of them, and notes through the unit's own MIDI block. What a host changes itself, its automation among it, is seen
// by looking twenty times a second, or for every picture while something moves.

import AudioToolbox

/// Main thread.
public final class SynthModel {
  public private(set) var values: [Float]
  public private(set) var routes: [SynthRoute?]
  private(set) var name: String
  private(set) var tempo: Double
  /// Something has been changed that the screen did not change itself.
  var changed: () -> Void = {}
  /// Twenty times a second.
  var beat: () -> Void = {}
  /// Every finger is to let go.
  var quiet: () -> Void = {}
  private let unit: SynthAudioUnit
  private var watch: Timer?

  public init(unit: SynthAudioUnit) {
    self.unit = unit
    unit.catchUp()
    values = unit.engine.values
    routes = unit.engine.routes
    name = unit.patchName
    tempo = Double(unit.engine.stats.tempo)
    let t = Timer(timeInterval: 0.05, repeats: true) { [weak self] _ in
      self?.look()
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
    let v = unit.engine.values, r = unit.engine.routes, n = unit.patchName, t = Double(unit.engine.stats.tempo)
    guard v != values || r != routes || n != name || t != tempo else { return }
    (values, routes, name, tempo) = (v, r, n, t)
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

  func play(_ patch: SynthPatch) {
    unit.patch = patch
    (values, routes, name) = (unit.engine.values, unit.engine.routes, unit.patchName)
  }

  func midi(_ bytes: [UInt8]) { unit.scheduleMIDIEventBlock?(AUEventSampleTimeImmediate, 0, bytes.count, bytes) }

  func keep(tempo t: Double) {
    unit.keep(tempo: t)
    tempo = Double(unit.engine.stats.tempo)
  }
}
