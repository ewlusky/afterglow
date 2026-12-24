// The synth's face - a hand on a patch: values and routes changed, taken back, done again; and how far a mover takes a
// setting.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import Foundation

/// Where in a movement a value is set. A host that records wants to know when a finger comes and when it goes.
enum FaceTouch { case touched, moved, letGo }

/// The synth behind the screen: on a device the Audio Unit (Kit/SynthView.swift), in a test the engine itself.
protocol FaceSynth: AnyObject {
  var name: String { get }
  var values: [Float] { get }
  var routes: [SynthRoute?] { get }
  /// What each of the two oscillators has as its own wave.
  var waves: [SynthWave?] { get }
  /// Beats a minute, the host's.
  var tempo: Double { get }
  /// No host has a tempo: here it is the person's to set.
  var alone: Bool { get }
  /// The tempo stays as it is when another sound comes.
  var steady: Bool { get set }
  /// How many notes sound now, and how many were ever struck, whoever plays them.
  var voices: Int { get }
  var struck: UInt64 { get }
  /// What all of them do now.
  var played: SynthPlayed { get }
  func set(_ p: SynthParam, _ value: Float, _ touch: FaceTouch)
  func set(_ route: SynthRoute?, at place: Int)
  func set(_ wave: SynthWave?, of osc: Int)
  func play(_ patch: SynthPatch)
  func midi(_ bytes: [UInt8])
  /// The tempo of a sound of ours, where no host has one.
  func keep(tempo: Double)
  /// It is as it was, under another name.
  func call(_ name: String)
  /// Where the person's own sounds are.
  var shelf: SynthShelf { get }
}

/// One hand's changes. A step that is taken back changes only what it had changed: what a host has turned in the meantime
/// stays where the host has it.
final class FaceEdit {
  struct Step {
    var values: [Int: (from: Float, to: Float)] = [:]
    var routes: [Int: (from: SynthRoute?, to: SynthRoute?)] = [:]
    var waves: [Int: (from: SynthWave?, to: SynthWave?)] = [:]
    var name: (from: String, to: String)?
    /// That of the sound. In a host it is the host's: no sound changes it, and none is noted.
    var tempo: (from: Double, to: Double)?
    /// A sound was kept, or taken off the shelf: what stood there under that name before, and since.
    var kept: (name: String, from: SynthPatch?, to: SynthPatch?)?
    var empty: Bool { values.isEmpty && routes.isEmpty && waves.isEmpty && name == nil && tempo == nil && kept == nil }

    // (from where it stood before the step, however often it changes in it)
    mutating func note(_ i: Int, from: Float, to: Float) { values[i] = (values[i]?.from ?? from, to) }
    mutating func note(_ i: Int, from: SynthRoute?, to: SynthRoute?) { routes[i] = (routes[i].map { $0.from } ?? from, to) }
    mutating func note(wave i: Int, from: SynthWave?, to: SynthWave?) { waves[i] = (waves[i].map { $0.from } ?? from, to) }
    mutating func note(from: String, to: String) { name = (name?.from ?? from, to) }
    mutating func note(tempo from: Double, to: Double) { tempo = (tempo?.from ?? from, to) }
  }

  let synth: FaceSynth
  /// Anything changed.
  var changed: () -> Void = {}
  private var past: [Step] = []
  private var ahead: [Step] = []
  private var open: Step?
  private var fingers = 0
  private var touched: Set<Int> = []

  init(_ synth: FaceSynth) { self.synth = synth }

  var canUndo: Bool { !past.isEmpty }
  var canRedo: Bool { !ahead.isEmpty }
  var values: [Float] { synth.values }
  var routes: [SynthRoute?] { synth.routes }
  var waves: [SynthWave?] { synth.waves }
  subscript(_ key: String) -> Double { Double(synth.values[FaceTable.at(key)]) }
  /// How often an LFO goes round in a second: in time, that is a matter of the tempo.
  func pace(_ lfo: String) -> Double { pace(at: Int(self[lfo + ".note"]), lfo) ?? self[lfo + ".rate"] }
  private func pace(at c: Int, _ lfo: String) -> Double? {
    FaceTable.beats(FaceTable.params[FaceTable.at(lfo + ".note")].choices[c]).map { max(10, synth.tempo) / (60 * $0) }
  }
  /// An LFO keeps the song's time from now on, or goes by itself. Either way it goes on as fast as it went: in time, as
  /// near as a plain note comes to that; and one that is let go at once has the rate it had.
  func time(_ lfo: String, _ on: Bool) {
    let note = FaceTable.at(lfo + ".note"), rate = FaceTable.at(lfo + ".rate"), was = self[lfo + ".rate"]
    let names = FaceTable.params[note].choices, plain = names.indices.dropFirst().filter { !names[$0].contains(" ") }
    let near = plain.min { abs(log(pace(at: $0, lfo)! / was)) < abs(log(pace(at: $1, lfo)! / was)) }!
    once {
      if on { return set(note, Float(near)) }
      if Int(values[note]) != near { set(rate, Float(pace(lfo))) }
      set(note, 0)
    }
  }
  func choice(_ key: String) -> String { let i = FaceTable.at(key); return FaceTable.params[i].choices[Int(synth.values[i])] }

  /// What several fingers do at once is one step: from the first that comes to the last that goes.
  func begin() {
    fingers += 1
    if open == nil { open = Step() }
  }
  func end() {
    fingers = max(0, fingers - 1)
    guard fingers == 0, var step = open else { return }
    open = nil
    for i in touched { synth.set(FaceTable.params[i], synth.values[i], .letGo) }
    touched = []
    step.values = step.values.filter { $0.value.from != $0.value.to }
    step.routes = step.routes.filter { $0.value.from != $0.value.to }
    step.waves = step.waves.filter { $0.value.from != $0.value.to }
    if step.name.map({ $0.from == $0.to }) == true { step.name = nil }
    if step.tempo.map({ $0.from == $0.to }) == true { step.tempo = nil }
    guard !step.empty else { return }
    past.append(step)
    if past.count > 200 { past.removeFirst() }
    ahead = []
    changed()
  }
  /// One step by itself.
  func once(_ what: () -> Void) {
    begin()
    what()
    end()
  }

  func set(_ i: Int, _ value: Float) {
    let p = FaceTable.params[i], v = p.fit(value), was = synth.values[i]
    guard v != was else { return }
    if touched.insert(i).inserted { synth.set(p, was, .touched) }
    synth.set(p, v, .moved)
    open?.note(i, from: was, to: v)
    if open == nil { letGo() }
    changed()
  }
  private func letGo() {
    for i in touched { synth.set(FaceTable.params[i], synth.values[i], .letGo) }
    touched = []
  }

  func set(_ route: SynthRoute?, at place: Int) {
    let was = synth.routes[place]
    guard was != route else { return }
    synth.set(route, at: place)
    open?.note(place, from: was, to: synth.routes[place])
    changed()
  }

  func set(_ wave: SynthWave?, of osc: Int) {
    let was = synth.waves[osc]
    guard was != wave else { return }
    synth.set(wave, of: osc)
    open?.note(wave: osc, from: was, to: wave)
    changed()
  }

  func load(_ patch: SynthPatch, tempo: Double) {
    let v = synth.values, r = synth.routes, w = synth.waves, n = synth.name, t = synth.tempo
    synth.play(patch)
    synth.keep(tempo: tempo)
    for i in v.indices { open?.note(i, from: v[i], to: synth.values[i]) }
    for i in r.indices { open?.note(i, from: r[i], to: synth.routes[i]) }
    for i in w.indices { open?.note(wave: i, from: w[i], to: synth.waves[i]) }
    open?.note(from: n, to: patch.name)
    open?.note(tempo: t, to: synth.tempo)
    changed()
  }

  /// How slow and how fast a person can set the tempo.
  static let tempos = 20.0...300.0
  /// The tempo, where it is the person's to set. `joined`: it is one step with the change of tempo just before.
  /// -> whether it is another one now.
  @discardableResult func keep(tempo t: Double, joined: Bool = false) -> Bool {
    let was = synth.tempo, to = bounded(t, FaceEdit.tempos.lowerBound, FaceEdit.tempos.upperBound)
    guard synth.alone, to != was else { return false }
    if joined, open == nil, var last = past.last, last.tempo != nil, last.name == nil, last.values.isEmpty, last.routes.isEmpty, last.waves.isEmpty {
      synth.keep(tempo: to)
      last.tempo!.to = synth.tempo
      past[past.count - 1] = last
      ahead = []
    } else {
      once {
        synth.keep(tempo: to)
        open?.note(tempo: was, to: synth.tempo)
      }
    }
    changed()
    return true
  }

  /// Puts a sound on the shelf, or takes one off, and leaves the synth as it is.
  func shelve(_ name: String, _ patch: SynthPatch?) throws {
    let was = synth.shelf.named(name)
    try put(name, patch)
    open?.kept = (name, was, patch)
  }
  private func put(_ name: String, _ patch: SynthPatch?) throws {
    if let p = patch { try synth.shelf.keep(p) } else { try synth.shelf.remove(name) }
  }
  func call(_ name: String) {
    open?.note(from: synth.name, to: name)
    synth.call(name)
    changed()
  }

  func undo() {
    guard fingers == 0, let step = past.popLast() else { return }
    ahead.append(step)
    if let k = step.kept { try? put(k.name, k.from) }
    apply(step.values.mapValues { $0.from }, step.routes.mapValues { $0.from }, step.waves.mapValues { $0.from }, step.name?.from, step.tempo?.from)
  }
  func redo() {
    guard fingers == 0, let step = ahead.popLast() else { return }
    past.append(step)
    if let k = step.kept { try? put(k.name, k.to) }
    apply(step.values.mapValues { $0.to }, step.routes.mapValues { $0.to }, step.waves.mapValues { $0.to }, step.name?.to, step.tempo?.to)
  }
  private func apply(_ values: [Int: Float], _ routes: [Int: SynthRoute?], _ waves: [Int: SynthWave?], _ name: String?, _ tempo: Double?) {
    if let name = name, values.isEmpty, routes.isEmpty, waves.isEmpty {
      synth.call(name)
    } else if let name = name {                      // (another sound: all of it at once)
      var p = SynthPatch(name: name, values: synth.values, routes: synth.routes, waves: synth.waves)
      for (i, v) in values { p.values[i] = v }
      for (i, r) in routes { p.routes[i] = r }
      for (i, w) in waves { p.waves[i] = w }
      synth.play(p)
    } else {
      for (i, v) in values {
        let p = FaceTable.params[i]
        synth.set(p, synth.values[i], .touched)
        synth.set(p, v, .moved)
        synth.set(p, v, .letGo)
      }
      for (i, r) in routes { synth.set(r, at: i) }
      for (i, w) in waves { synth.set(w, of: i) }
    }
    if let t = tempo { synth.keep(tempo: t) }
    changed()
  }

  // MARK: the row of effects

  /// In the order the sound goes through them.
  var row: [String] {
    let v = synth.values, at = FaceTable.effects.map { v[FaceTable.at($0 + ".place")] }
    return at.indices.sorted { (at[$0], $0) < (at[$1], $1) }.map { FaceTable.effects[$0] }
  }
  /// Moves one of them. From then on they stand at 1, 2, 3 ... whatever numbers they had.
  func move(_ effect: String, to place: Int) {
    var all = row
    all.remove(at: all.firstIndex(of: effect)!)
    all.insert(effect, at: place)
    for (i, e) in all.enumerated() { set(FaceTable.at(e + ".place"), Float(i + 1)) }
  }
  /// It does something, or a mover can make it do something.
  func heard(_ effect: String) -> Bool {
    if effect == "eq" { return ["eq.low", "eq.mid", "eq.high"].contains { self[$0] != 0 } }
    return self[effect + ".mix"] != 0 || FaceTable.targets[effect + ".mix"].map { !all(to: $0).isEmpty } ?? false
  }

  // MARK: what a mover does to a setting

  func place(_ from: SynthSource, _ to: SynthTarget) -> Int? { synth.routes.firstIndex { $0?.from == from && $0?.to == to } }
  func depth(_ from: SynthSource, _ to: SynthTarget) -> Double { place(from, to).map { Double(synth.routes[$0]!.depth) } ?? 0 }
  func all(to: SynthTarget) -> [SynthRoute] { synth.routes.compactMap { $0?.to == to ? $0 : nil } }

  /// False: every place is taken.
  @discardableResult func setDepth(_ mover: FaceMover, _ to: SynthTarget, _ depth: Double) -> Bool {
    let d = Float(bounded(depth, -Double(to.most), Double(to.most)))
    if let i = place(mover.source, to) {
      var r = synth.routes[i]!
      r.depth = d
      set(r, at: i)
      return true
    }
    guard d != 0 else { return true }
    guard let free = synth.routes.firstIndex(of: nil) else { return false }
    set(SynthRoute(mover.source, bothWays: mover.bothWays, to: to, depth: d), at: free)
    return true
  }
  /// A route that moves nothing is none.
  func tidy(_ mover: FaceMover) {
    for (i, r) in synth.routes.enumerated() where r?.from == mover.source && r?.depth == 0 { set(nil, at: i) }
  }

  /// A level as it is heard: 0 to 1 for the decibels, and back.
  static func share(_ db: Double) -> Double { db <= -60 ? 0 : pow(10, db / 20) }
  static func level(_ share: Double) -> Double { share <= 0.001 ? -60 : 20 * log10(share) }

  /// Where a setting stands once a depth is added to it (the core's own law), and the depth that would bring it there.
  func moved(_ i: Int, _ to: SynthTarget, by d: Double) -> Double {
    let v = Double(values[i])
    if to.unit == "oct" { return v * exp2(d) }
    return to.unit == "%" && FaceTable.params[i].unit == "dB" ? FaceEdit.level(bounded(FaceEdit.share(v) + d / 100)) : v + d
  }
  func depth(_ i: Int, _ to: SynthTarget, reaching v: Double) -> Double {
    let a = Double(values[i])
    if to.unit == "oct" { return log2(v / a) }
    return to.unit == "%" && FaceTable.params[i].unit == "dB" ? 100 * (FaceEdit.share(v) - FaceEdit.share(a)) : v - a
  }
  /// Where a line's knob would stand then, 0 to 1.
  func knob(_ i: Int, _ to: SynthTarget, by d: Double) -> Double {
    let p = FaceTable.params[i]
    return Double(p.knob(p.fit(Float(moved(i, to, by: d)))))
  }
  func knob(_ i: Int) -> Double { Double(FaceTable.params[i].knob(values[i])) }
  func text(_ i: Int) -> String { FaceTable.params[i].text(values[i]) }
}
