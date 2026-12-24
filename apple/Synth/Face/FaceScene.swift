// The synth's face - the screen as one thing: what is open, what each finger holds, what a touch does, what the line at the
// top says. FaceLayout.swift says where things lie, FaceDraw.swift how they look.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// How it works: drag a picture or a line to change it. Tap a line for its exact number. Tap a mover in the row below, and
// the same pictures and lines say how far it moves them, in white. "More" has every setting with a sentence. Whatever is
// done can be taken back.

import Foundation

enum FaceLayer: CaseIterable { case still, live, card }

final class FaceScene {
  let edit: FaceEdit
  let player: FacePlayer
  private let synth: FaceSynth

  /// A layer has to be drawn again.
  var wake: (FaceLayer) -> Void = { _ in }
  /// The person asked the device for less movement.
  var calm = false

  // what is open
  private(set) var mover: FaceMover?
  private(set) var sheet: FaceSheet?
  private(set) var card: FaceCard?
  /// The effect that is large.
  private(set) var effect = "reverb"
  private(set) var keeps = false                     // ("Hold")
  private(set) var low = 48                          // (the lowest key)
  private(set) var words = ""
  /// A number is being written on the card: the device's own field stands there, and its keys are out.
  var typing = false {
    didSet {
      if typing != oldValue { wake(.card) }
      if typing { lettersUp() }                      // (from now on they are written)
    }
  }
  var type: () -> Void = {}
  /// What stands in that field.
  var typed: () -> String? = { nil }
  /// The name that is being written for a sound.
  private(set) var naming = ""
  private var wordsEnd = Double.infinity
  /// What the button for instruments does; without it there is none.
  var find: (() -> Void)? { didSet { redo() } }
  /// Asks the person for a file that oscillator 0 or 1 is to have as its own wave.
  var fetch: ((Int) -> Void)?
  /// The files that are being listened to, for which oscillator.
  private(set) var listening: [Int: String] = [:]
  /// Those whose file was for a sound that is gone: it comes too late.
  private var late: Set<Int> = []
  /// A file is held over that oscillator: there it goes if it is let go.
  private(set) var over: Int?
  /// The instruments that play the synth, by name.
  var instruments: [String] = [] { didSet { plugged(oldValue) } }

  // the sound's picture
  private(set) var dots: [SoundPicture.Dot] = []
  private(set) var more: [SoundPicture.Dot]?
  /// Those of the sounds in the list, by name, and of what each was made.
  private(set) var gallery: [String: (of: SynthPatch, dots: [SoundPicture.Dot])] = [:]
  /// The picture is not that of the sound any more.
  private(set) var unseen = true

  // time
  private(set) var clock = 0.0
  private(set) var struck = -100.0
  private(set) var freed = -100.0
  private var count: UInt64 = 0
  private(set) var sounding = false
  /// The wheel as it was heard last.
  private var wheel = 0.0

  init(_ synth: FaceSynth) {
    self.synth = synth
    edit = FaceEdit(synth)
    player = FacePlayer(synth)
    count = synth.struck
    words = idle
    lookAtWhatIsHeard()
    edit.changed = { [weak self] in self?.refresh() }
  }

  // MARK: the size, and where things lie

  var screen = FaceScreen() { didSet { if screen != oldValue { redo() } } }
  private var rolled: [FaceRoll: Double] = [:]
  private var made: FaceLayout?

  var ink: FaceInk { FaceInk(sound?.ink ?? FaceSound.ink(of: synth.name)) }

  /// The routes the list shows: all, or those of the mover that is chosen.
  var listed: [Int] { synth.routes.indices.filter { synth.routes[$0] != nil && (mover == nil || synth.routes[$0]!.from == mover!.source) } }

  /// The mover that is chosen is an LFO that keeps the song's time.
  var timed: Bool { mover.map { $0.isLFO && edit[$0.key + ".note"] > 0 } ?? false }

  private var files: [FaceFile] { [0, 1].map { FaceTable.owns(edit.values, $0) ? (edit.waves[$0] == nil ? .asked : .there) : .no } }

  var layout: FaceLayout {
    if let l = made { return l }
    var pose = FacePose(mover: mover, timed: timed, sheet: sheet, card: card, row: edit.row, effect: effect, files: files, routes: listed, name: synth.name, changed: changed, yours: yours, own: own != nil,
                        finds: find != nil, beats: synth.alone, rolled: rolled)
    var l = FaceLayout(screen, pose)
    // (a list that has become shorter, a window that has become larger)
    let kept = rolled.filter { r, at in l.rooms[r].map { at <= $0.most + 0.01 } ?? true }
    if kept.count != rolled.count {
      for (r, at) in rolled { if let room = l.rooms[r] { rolled[r] = min(at, room.most) } }
      pose.rolled = rolled
      l = FaceLayout(screen, pose)
    }
    made = l
    return l
  }

  /// Something lies elsewhere now.
  private func redo() {
    made = nil
    FaceLayer.allCases.forEach(wake)
  }
  /// A value or a route has changed, here or in the host.
  func refresh() {
    unseen = true
    redo()
  }

  // MARK: the line at the top

  private var idle: String {
    guard let m = mover else { return "Drag any picture. Tap below to choose what moves it." }
    return (m.turns ? "Turn it to hear it. " : "") + "Drag what \(m.name) should move."
  }
  func say(_ s: String, stay: Bool = false) {
    wordsEnd = stay ? .infinity : clock + 3.8
    guard words != s else { return }
    words = s
    wake(.still)
  }
  private func tell(_ i: Int) { say("\(FaceWords.full(i)) \(edit.text(i)). \(FaceWords.help(i))", stay: true) }
  private func told(_ to: SynthTarget) {
    guard let m = mover else { return }
    let d = edit.depth(m.source, to)
    say(d == 0 ? "\(m.name) leaves \(FaceWords.what(to)) alone." : "\(m.name) moves \(FaceWords.what(to)) by \(to.text(Float(d))).", stay: true)
  }

  /// An instrument has come, or one has gone.
  private func plugged(_ before: [String]) {
    let new = instruments.filter { !before.contains($0) }, gone = before.filter { !instruments.contains($0) }
    if !new.isEmpty {
      say("\(FaceWords.list(new)) \(new.count == 1 ? "is" : "are") connected. Play \(new.count == 1 ? "it" : "them").")
    } else if !gone.isEmpty {
      say("\(FaceWords.list(gone)) \(gone.count == 1 ? "is" : "are") gone.")
    }
    wake(.still)
  }

  // MARK: what is open

  func choose(_ m: FaceMover?) {
    mover = m
    card = nil
    typing = false
    if m != nil {
      sheet = nil
      rolled[.sheet] = nil
    }
    rolled[.routes] = nil
    unseen = true
    redo()
    if let m = m, let at = layout.box(.mover(FaceMover.place(m.key))), let room = layout.rooms[.movers] {
      // (all of its tile shows)
      if at.x < room.box.x { glide(.movers, to: (rolled[.movers] ?? 0) + at.x - room.box.x) }
      if at.right > room.box.right { glide(.movers, to: (rolled[.movers] ?? 0) + at.right - room.box.right) }
    }
    say(m.map { "\($0.name): \($0.about.lowercased()). \(idle)" } ?? idle, stay: m != nil)
  }

  /// Brings an effect out large.
  func bring(_ e: String) {
    guard e != effect else { return }
    effect = e
    redo()
  }
  /// Another sound: the effect that was large may be off in it. Then the last that is heard comes out.
  private func lookAtWhatIsHeard() {
    if !edit.heard(effect), let last = edit.row.last(where: edit.heard) { bring(last) }
  }

  func open(_ s: FaceSheet?) {
    if s != nil, mover != nil { choose(nil) }
    sheet = s
    card = nil
    typing = false
    rolled[.sheet] = nil
    rolling[.sheet] = nil
    redo()
  }

  func open(_ c: FaceCard?) {
    guard card != c else { return }
    if c == .sounds {
      synth.shelf.look()                             // (a file may have come or gone)
      rolling[.sounds] = nil
      rolled[.sounds] = nil
    }
    card = c
    typing = false
    redo()
    // (the one that plays is to be seen in a long list)
    if c == .sounds, let at = layout.box(.offer(number)), let room = layout.rooms[.sounds], room.most > 0, at.bottom > room.box.bottom {
      rolled[.sounds] = min(at.midY - room.box.midY, room.most)
      redo()
    }
  }

  // MARK: the list of sounds

  private var list: (version: Int, all: [FaceSound]) = (-1, [])
  /// The person's own, then ours.
  var sounds: [FaceSound] {
    let v = synth.shelf.version
    if v != list.version { list = (v, synth.shelf.sounds.map(FaceSound.init(own:)) + FaceSound.all) }
    return list.all
  }
  var yours: Int { sounds.count - FaceSound.all.count }
  /// Which of them it is; one that a host has brought stands before the first.
  var number: Int { sounds.firstIndex { $0.name == synth.name } ?? -1 }
  var sound: FaceSound? { sounds.first { $0.name == synth.name } }
  /// It is one of the person's own.
  var own: FaceSound? { sounds.prefix(yours).first { $0.name == synth.name } }
  /// It is not as it was kept, or as it was made. (How far notes bend is not looked at: an instrument sets that itself)
  var changed: Bool {
    guard let s = sound?.patch else { return false }
    let v = synth.values
    if synth.alone, !synth.steady, abs(synth.tempo - (sound?.bpm ?? synth.tempo)) > 0.01 { return true }
    return s.routes.filter { $0 != nil } != synth.routes.filter { $0 != nil } || s.waves != synth.waves || v.indices.contains { v[$0] != s.values[$0] && !FaceTable.params[$0].key.hasPrefix("play.bend") }
  }

  func load(_ i: Int) {
    let all = sounds, s = all[((i % all.count) + all.count) % all.count]
    player.silence()
    late.formUnion(listening.keys)
    listening = [:]
    edit.once { edit.load(s.patch, tempo: pace(of: s)) }
    lookAtWhatIsHeard()
    say("\(s.name). Play it, or tap Show me.")
  }

  func load(named name: String) { if let i = sounds.firstIndex(where: { SynthShelf.same($0.name, name) }) { load(i) } }

  private func taken(_ name: String) -> Bool { synth.shelf.taken(name) }
  /// Asks for a name: its own, or the next one that is free.
  /// The tempo a sound comes with, or the one that stays.
  private func pace(of s: FaceSound) -> Double { synth.steady ? synth.tempo : s.bpm }

  // MARK: the tempo, where no host has one

  /// That of the sound, as it was made or kept.
  var ownTempo: Double { sound?.bpm ?? 120 }
  private var taps = FaceTaps()
  /// These taps have changed the tempo: what they do on is the same step.
  private var tapping = false

  private func tellTempo() { say("\(FaceWords.tempo(synth.tempo)) beats a minute. Echoes and LFOs in the song’s time keep to it.") }
  /// The beat is tapped: what counts is when a finger comes, not when it goes.
  private func beaten() {
    typing = false
    let now = taps.tap(clock)
    if taps.count < 3 { tapping = false }
    guard let t = now else { return say("And again, in time.") }
    if edit.keep(tempo: t.rounded(), joined: tapping) { tapping = true }
    tellTempo()
  }
  /// One more, or one less.
  func faster(_ way: Int) {
    let t = synth.tempo
    edit.keep(tempo: way > 0 ? (t + 0.001).rounded(.down) + 1 : (t - 0.001).rounded(.up) - 1)
    tellTempo()
  }

  private func ask() {
    naming = own?.name ?? (synth.name == SynthPatch().name ? SynthShelf.free("My sound", taken) : SynthShelf.free(SynthShelf.name(synth.name), taken))
    open(.naming)
    type()
  }
  /// Somebody else's file, or a sound of ours, never gives way to it.
  var replaces: Bool { synth.shelf.named(SynthShelf.name(naming)) != nil }
  func wrote(_ s: String) {
    naming = s
    wake(.card)
  }

  /// From now on it stands in the list under this name.
  private func keep(as written: String) {
    var name = SynthShelf.name(written)
    guard !name.isEmpty else { return say("Write a name for it.") }
    if taken(name), synth.shelf.named(name) == nil { name = SynthShelf.free(name, taken) }
    var p = SynthPatch(name: name, values: synth.values, routes: synth.routes, waves: synth.waves)
    p.tempo = synth.tempo
    p.like = own?.patch.like ?? sound?.name
    open(nil as FaceCard?)
    edit.once {
      do {
        try edit.shelve(name, p)
        edit.call(name)
        say("\(name) is kept. It stands in the list of sounds.")
      } catch { say("It could not be kept. \(error.localizedDescription)") }
    }
  }

  private func remove() {
    guard let s = own else { return }
    let at = number
    player.silence()
    edit.once {
      do {
        try edit.shelve(s.name, nil)
        let next = sounds[at]                        // (there are always ours after them)
        edit.load(next.patch, tempo: pace(of: next))
        say("\(s.name) is gone. Undo brings it back.")
      } catch { say("It could not be taken away. \(error.localizedDescription)") }
    }
  }

  // MARK: a finger comes, moves and goes

  private enum Hold {
    /// Nothing decided yet: a tap, a drag, or it scrolls.
    case waiting
    case dragging
    case rolling(FaceRoll, from: Double)
    case key(FacePlayer.Holder, wide: Double)
    case nothing
  }
  private struct Finger {
    var thing: FaceThing?
    var hold = Hold.waiting
    /// Where it came down, or where its drag began; where it is.
    var from: (x: Double, y: Double)
    var at: (x: Double, y: Double)
    /// Its last moves, for how fast it lets go of what scrolls.
    var trail: [(t: Double, x: Double, y: Double)] = []
    var edits = false
    // what it found
    var grips: (x: FaceGrip?, y: FaceGrip?) = (nil, nil)
    var knob = (x: 0.0, y: 0.0)
    var depth = (x: 0.0, y: 0.0)
    var across: Bool?
  }
  private var fingers: [Int: Finger] = [:]
  private var lastTap: (item: FaceItem, at: Double)?

  /// What a finger lies on now: it is a little lighter.
  func pressed(_ item: FaceItem) -> Bool {
    fingers.values.contains { f in
      guard f.thing?.item == item, case .waiting = f.hold else { return false }
      return true
    }
  }

  /// The effect that a finger carries along the row.
  var carried: String? {
    for f in fingers.values { if case .link(let e)? = f.thing?.item, case .dragging = f.hold, mover == nil { return e } }
    return nil
  }

  /// What a finger can do something with.
  static func answers(_ item: FaceItem) -> Bool {
    switch item {
    case .ground, .word, .sound: return false
    default: return true
    }
  }

  func thing(_ x: Double, _ y: Double) -> FaceThing? {
    let things = layout.things
    // (a card's own ground keeps a finger from what lies under it)
    return things.last { t in t.clip.holds(x, y) && t.box.holds(x, y) && (FaceScene.answers(t.item) || t.card) }
  }

  func began(_ id: Int, _ x: Double, _ y: Double, now: Double) {
    clock = now
    ended(id, now: now, taken: true)
    var f = Finger(thing: thing(x, y), from: (x, y), at: (x, y))
    f.trail = [(now, x, y)]
    if card != nil, f.thing?.card != true {
      // (beside a card: it closes. A second tap on what had opened it only closes it)
      var opener: FaceItem
      switch card! {
      case .sounds: opener = .button(.name)
      case .choices(let i):
        opener = .opens(i)
        if f.thing?.item == .wave(i) { opener = .wave(i) }
      case .by(let place): opener = .by(place)
      case .tempo: opener = .button(.beat)
      case .exact, .naming: opener = .field          // (nothing there: a second tap on a line means something else)
      }
      open(nil as FaceCard?)
      if f.thing?.item == opener { f.thing = nil }
    }
    for r in layout.rooms.keys where f.thing?.rolls.contains(r) ?? layout.rooms[r]!.box.holds(x, y) { rolling[r] = nil }
    if let thing = f.thing { came(thing, &f, id) }
    fingers[id] = f
    wake(.still)
    wake(.live)
    if card != nil { wake(.card) }
  }

  private func came(_ thing: FaceThing, _ f: inout Finger, _ id: Int) {
    func begin() {
      f.edits = true
      edit.begin()
    }
    let x = f.at.x - thing.box.x
    switch thing.item {
    case .keys: f.hold = press(id, f.at.x, f.at.y)
    case .fader(let i, let own):
      begin()
      hold(&f, x: FaceArt.grip(i, w: thing.box.w))
      guard let m = mover, !own else { return tell(i) }
      if let to = FaceTable.target[i] { say("\(m.name) can move \(FaceWords.what(to)). Drag to say how far.", stay: true) } else { say("\(m.name) cannot move this.") }
    case .only(let key):
      begin()
      let to = FaceTable.targets[key]!
      f.depth.x = Double(to.knob(Float(mover.map { edit.depth($0.source, to) } ?? 0)))
      say(mover.map { "\($0.name) can move \(FaceWords.what(to)). Drag to say how far." } ?? "Tap a mover below first, then drag here.", stay: true)
    case .semis(let i):
      begin()
      f.knob.x = Double(edit.values[i])
      tell(i)
    case .button(.beat):
      begin()
      f.knob.x = synth.tempo
    case .button(.tap): beaten()
    case .link(let e):
      begin()
      f.knob.x = Double(edit.row.firstIndex(of: e)!)
    case .picture(let p):
      begin()
      let g = FaceArt(edit: edit, ink: ink, mover: mover, lit: false).grips(p, at: x, w: thing.box.w, h: thing.box.h)
      hold(&f, x: g.x, y: g.y)
      guard let m = mover else { if let g = p.small ? g.y : g.x ?? g.y { tell(g.param) }; return }
      let can = g.x?.target != nil || g.y?.target != nil
      say(can ? "\(m.name): drag to say how far it goes." : "\(m.name) cannot move this.", stay: can)
    case .mover(let i):
      let m = FaceMover.all[i]
      guard m.turns else { return }
      begin()
      f.knob.x = m.macro.map { Double(edit.values[$0]) } ?? 100 * player.wheel
    default: break
    }
  }
  private func hold(_ f: inout Finger, x: FaceGrip?, y: FaceGrip? = nil) {
    func stands(_ g: FaceGrip?) -> (Double, Double) {
      guard let g = g else { return (0, 0) }
      return (edit.knob(g.param), g.target.flatMap { to in mover.map { edit.depth($0.source, to) } } ?? 0)
    }
    f.grips = (x, y)
    (f.knob.x, f.depth.x) = stands(x)
    (f.knob.y, f.depth.y) = stands(y)
  }

  /// How far a finger may tremble and still mean a tap.
  private static let tremble = 6.0

  func moved(_ id: Int, _ x: Double, _ y: Double, now: Double) {
    guard var f = fingers[id] else { return }
    clock = now
    f.at = (x, y)
    f.trail = f.trail.suffix(5) + [(now, x, y)]
    let dx = x - f.from.x, dy = y - f.from.y
    if case .waiting = f.hold, hypot(dx, dy) > FaceScene.tremble {
      f.hold = decide(f, dx, dy)
      // (it goes on from here, with no jump)
      f.from = (x, y)
      fingers[id] = f
      wake(.still)
      wake(.live)
      return
    }
    switch f.hold {
    case .dragging: if let thing = f.thing { drag(thing, &f, dx, dy) }
    case .rolling(let r, let from): roll(r, to: from - (layout.rooms[r]?.across == true ? dx : dy))
    case .key(let who, let wide):
      let up = -dy, side = abs(dx) < 9 ? 0 : (dx - (dx < 0 ? -9 : 9)) / wide * 2
      player.lean(who, press: bounded((up - 6) / 100), slide: bounded(0.5 + up / 200), bend: bounded(side, -24, 24))
      wake(.live)
    default: break
    }
    fingers[id] = f
  }

  /// A finger has begun to move: does it turn what it lies on, or scroll what that lies in? A picture takes every drag. A line
  /// takes those along it, and what lies in a row that scrolls those across the row.
  private func decide(_ f: Finger, _ dx: Double, _ dy: Double) -> Hold {
    let across = abs(dx) >= abs(dy)
    func scrolls(_ a: Bool) -> FaceRoll? {
      let under = f.thing?.rolls ?? layout.rooms.keys.filter { layout.rooms[$0]!.box.holds(f.from.x, f.from.y) }
      return under.last { r in layout.rooms[r].map { $0.across == a && $0.most > 0.5 } ?? false }
    }
    switch f.thing?.item {
    case .picture, .button(.beat): return .dragging
    case .fader, .only, .link: if across || scrolls(false) == nil { return .dragging }
    case .semis: if !across || scrolls(true) == nil { return .dragging }
    case .mover(let i): if FaceMover.all[i].turns, !across || scrolls(true) == nil { return .dragging }
    default: break
    }
    return scrolls(across).map { .rolling($0, from: rolled[$0] ?? 0) } ?? .nothing
  }

  private func drag(_ thing: FaceThing, _ f: inout Finger, _ dx: Double, _ dy: Double) {
    switch thing.item {
    case .fader(_, let own): turn(f.grips.x!, f.knob.x, f.depth.x, dx, own: own)
    case .only(let key):
      guard let m = mover else { return }
      let to = FaceTable.targets[key]!, k = bounded(f.depth.x + 2 * dx / (thing.box.w - 16), -1, 1)
      reach(m, to, abs(k) < 0.03 ? 0 : Double(to.turn(Float(k))))
    case .semis(let i):
      edit.set(i, Float(f.knob.x + ((dx - dy) / 9).rounded()))
      tell(i)
    case .button(.beat):
      edit.keep(tempo: (f.knob.x + (dx - dy) / 3).rounded())
      tellTempo()
    case .link(let e):
      if let m = mover { return say("\(m.name) cannot move this.") }
      carry(e, to: Int(bounded((f.knob.x + dx / thing.box.w).rounded(), 0, Double(FaceTable.effects.count - 1))))
    case .mover(let i): turnKnob(FaceMover.all[i], f.knob.x + (dx - dy) / 1.6)
    case .picture(let p):
      if p.small, mover == nil {                     // (one way at a time here too: a hair sideways would put its copies out of tune)
        if f.across == nil { f.across = abs(dx) > abs(dy) }
        turn(f.across! ? f.grips.x! : f.grips.y!, f.across! ? f.knob.x : f.knob.y, 0, f.across! ? dx : -dy, own: false)
        return
      }
      if mover == nil {
        for (g, k, d) in [(f.grips.x, f.knob.x, dx), (f.grips.y, f.knob.y, -dy)] {
          if let g = g { edit.set(g.param, FaceTable.params[g.param].turn(Float(bounded(k + d / g.way)))) }
        }
        say([f.grips.x, f.grips.y].compactMap { $0 }.map { "\(FaceTable.params[$0.param].name) \(edit.text($0.param))" }.joined(separator: ", ") + ".", stay: true)
        return
      }
      // (a mover goes one way at a time: the way the finger went first, where there is something to move)
      if f.across == nil { f.across = f.grips.x?.target != nil && (f.grips.y?.target == nil || abs(dx) >= abs(dy)) }
      if f.across!, let g = f.grips.x {
        turn(g, f.knob.x, f.depth.x, dx, own: false)
      } else if !f.across!, let g = f.grips.y {
        turn(g, f.knob.y, f.depth.y, -dy, own: false)
      }
    default: break
    }
  }

  /// An effect goes to another place in the row, and comes out large.
  func carry(_ e: String, to place: Int) {
    bring(e)
    edit.move(e, to: place)
    say(FaceWords.stands(e, in: edit.row), stay: true)
  }

  /// Takes a setting so many points further than where the finger found it, or a mover's reach.
  private func turn(_ g: FaceGrip, _ knob: Double, _ depth: Double, _ way: Double, own: Bool) {
    let p = FaceTable.params[g.param]
    guard let m = mover, !own else {
      edit.set(g.param, max(FaceTable.least(g.param), p.turn(Float(bounded(knob + way / g.way)))))
      tell(g.param)
      return
    }
    guard let to = g.target else { return }
    if to.unit == "st" {                             // (a wave's pitch: its reach is in semitones, on a scale of its own)
      let k = bounded(Double(to.knob(Float(depth))) + way / g.way, -1, 1)
      reach(m, to, abs(k) < 0.03 ? 0 : Double(to.turn(Float(k))))
    } else {
      let v = p.turn(Float(bounded(edit.knob(g.param, to, by: depth) + way / g.way)))
      reach(m, to, abs(Double(p.knob(v)) - edit.knob(g.param)) < 0.012 ? 0 : edit.depth(g.param, to, reaching: Double(v)))
    }
  }
  private func reach(_ m: FaceMover, _ to: SynthTarget, _ d: Double) {
    if edit.setDepth(m, to, d) { told(to) } else { say("All \(SynthRoute.places) places for movers are taken.") }
  }

  private func turnKnob(_ m: FaceMover, _ v: Double) {
    if let i = m.macro { edit.set(i, Float(v)) } else { player.turnWheel(v / 100) }
    say("\(m.name) \(Int(bounded(v, 0, 100).rounded())).", stay: true)
    wake(.live)
  }

  func ended(_ id: Int, now: Double, taken: Bool = false) {
    guard let f = fingers.removeValue(forKey: id) else { return }
    clock = now
    switch f.hold {
    case .waiting: if !taken, let thing = f.thing { tapped(thing, f) }
    case .rolling(let r, let from):
      // (as fast as it went in its last tenth of a second)
      let tail = f.trail.filter { now - $0.t < 0.1 }
      let across = layout.rooms[r]?.across == true
      var speed = 0.0
      if !taken, let a = tail.first, let b = tail.last, b.t - a.t > 0.005 { speed = -((across ? b.x - a.x : b.y - a.y) / (b.t - a.t)) }
      letGo(r, speed: speed, from: from)
    case .key(let who, _): if case .finger = who { off(who) }
    default: break
    }
    if f.edits {
      if let m = mover { edit.tidy(m) }
      edit.end()
    }
    if wordsEnd == .infinity, mover == nil || f.edits { wordsEnd = now + 3.8 }
    wake(.still)
    wake(.live)
    if card != nil { wake(.card) }
  }

  /// All fingers are taken away: the app goes, the window closes.
  func leave(now: Double) {
    for id in Array(fingers.keys) { ended(id, now: now, taken: true) }
    letters = []
    player.silence()
    freed = now
    wake(.live)
  }

  // MARK: a tap

  private func tapped(_ thing: FaceThing, _ f: Finger) {
    let twice = lastTap.map { $0.item == thing.item && clock - $0.at < 0.35 } ?? false
    lastTap = twice ? nil : (thing.item, clock)
    if twice, again(thing.item, f) { return }
    if thing.item == .button(.tap) { return }        // (it was heard as the finger came)
    if case .semis(let i) = thing.item {
      let up: Float = f.at.y < thing.box.midY ? 1 : -1
      edit.set(i, edit.values[i] + up)
      tell(i)
      return
    }
    tap(thing.item)
  }

  /// A second tap at once: back to where it starts, or the mover lets it be.
  private func again(_ item: FaceItem, _ f: Finger) -> Bool {
    func back(_ g: FaceGrip?, _ own: Bool) {
      guard let g = g else { return }
      if let m = mover, !own { if let to = g.target { reach(m, to, 0) } } else {
        edit.set(g.param, FaceTable.params[g.param].start)
        tell(g.param)
      }
    }
    switch item {
    case .fader(_, let own):
      open(nil as FaceCard?)
      back(f.grips.x, own)
    case .picture(let p):
      if p.small, mover == nil { return false }      // (quick taps: one copy more with each)
      back(f.grips.y, false)
      back(f.grips.x, false)
    case .only(let key): if let m = mover { reach(m, FaceTable.targets[key]!, 0) }
    default: return false
    }
    return true
  }

  func tap(_ item: FaceItem) {
    switch item {
    case .fader(let i, let own): if mover == nil || own { open(FaceTable.params[i].kind == .choice ? .choices(i) : .exact(i)) }
    case .picture(let p):                            // (one more, and after the most one again)
      guard p.small, mover == nil else { return }
      let i = FaceTable.at(p.group + ".unison"), most = FaceTable.params[i].range.upperBound
      edit.once { edit.set(i, edit.values[i] < most ? edit.values[i] + 1 : 1) }
      tell(i)
    case .tab(let stage):
      if sheet != nil { open(nil as FaceSheet?) }
      if let room = layout.rooms[.flow], let at = layout.starts[stage] { glide(.flow, to: min(at, room.most)) }
    case .head(let stage): open(stage.sheet)
    case .effect(let key): open(.one(key))
    case .link(let e):
      bring(e)
      say("\(FaceWords.effects[e]!) \(mover == nil ? "Drag it along the row to change the order." : idle)", stay: mover != nil)
    case .pick(let i, let c): pick(i, c, asks: true)
    case .opens(let i), .wave(let i): open(.choices(i))
    case .step(let i, let up):                       // (round and round)
      let n = FaceTable.params[i].choices.count
      pick(i, (Int(edit.values[i]) + (up ? 1 : n - 1)) % n, asks: false)
    case .file(let o): ask(for: o)
    case .by(let place): open(.by(place))
    case .route(let place): 
      guard mover == nil, let r = edit.routes[place] else { return }
      if let e = FaceTable.effects.first(where: { r.to.key.hasPrefix($0 + ".") }) { bring(e) }
      choose(FaceMover.of(r.from))
    case .drop(let place):
      edit.once { edit.set(nil, at: place) }
      say("Taken away. Undo brings it back.")
    case .mover(let i): choose(mover?.key == FaceMover.all[i].key ? nil : FaceMover.all[i])
    case .offer(let i): offered(i)
    case .field: type()
    case .button(let b): push(b)
    default: break
    }
  }

  private func offered(_ i: Int) {
    let c = card
    open(nil as FaceCard?)
    switch c {
    case .sounds: load(i)
    case .choices(let p): pick(p, i, asks: true, whose: "\(FaceWords.full(p)): ")
    case .by(let place):
      guard let m = mover, var r = edit.routes[place] else { return }
      let who = FaceLayout.partners(m)[i]
      r.by = who?.source
      r.byBothWays = false
      edit.once { edit.set(r, at: place) }
      say(who.map { "Now \(m.name) works only as much as \($0.name) does." } ?? "\(m.name) always works.")
    default: break
    }
  }

  /// One of a setting's choices. `asks`: whoever chooses a wave of their own and has none, or chooses it once more, is asked for
  /// a file. (Not whoever only comes past it.)
  private func pick(_ i: Int, _ c: Int, asks: Bool, whose: String = "") {
    let before = Int(edit.values[i]), name = FaceTable.params[i].choices[c], osc = name == FaceTable.own ? FaceTable.shapes.firstIndex(of: i) : nil
    edit.once { edit.set(i, Float(c)) }
    say("\(whose)\(name). \(osc.flatMap { edit.waves[$0] }.map(FaceWords.own) ?? FaceWords.help(i, choice: c))")
    if let o = osc, asks, before == c || edit.waves[o] == nil { fetch?(o) }
  }

  // MARK: a wave of the person's own

  private func ask(for o: Int) {
    say(FaceWords.help(FaceTable.shapes[o], choice: FaceTable.ownPlace))
    fetch?(o)
  }
  /// A file has come and is being listened to.
  func listens(_ o: Int, to file: String) {
    listening[o] = file
    late.remove(o)
    say("Listening to “\(FaceWords.short(file))”.", stay: true)
    wake(.still)
  }
  /// And this is what came of it. -> whether anybody waits for it still
  @discardableResult func took(_ found: Result<SynthWave.Found, SynthWave.Unfit>, for o: Int, from file: String) -> Bool {
    if late.remove(o) != nil { return false }
    listening[o] = nil
    switch found {
    case .success(let f):
      edit.once {
        edit.set(f.wave, of: o)
        edit.set(FaceTable.shapes[o], Float(FaceTable.ownPlace))
      }
      say(FaceWords.found(f))
    case .failure(let why): say(FaceWords.unfit(why, file))
    }
    redo()
    return true
  }

  /// Which oscillator (0, 1) something belongs to.
  private static func oscillator(_ item: FaceItem) -> Int? {
    func of(_ i: Int) -> Int? { ["osc1", "osc2"].firstIndex(of: FaceTable.params[i].groupKey) }
    switch item {
    case .file(let o): return o
    case .picture(let p): return ["osc1", "osc2"].firstIndex(of: p.group)
    case .semis(let i), .wave(let i), .step(let i, _), .pick(let i, _), .opens(let i), .fader(let i, _): return of(i)
    default: return nil
    }
  }
  /// A file is held over the screen there, or is no longer (nil). -> which oscillator takes it if it is let go
  @discardableResult func hover(_ at: (x: Double, y: Double)?) -> Int? {
    var there: Int?
    if let (x, y) = at, card == nil {
      for o in 0...1 {
        let all = layout.things.filter { $0.shown && FaceScene.oscillator($0.item) == o }.map { $0.box.cut($0.clip) }
        guard let first = all.first else { continue }
        // (between two of its things too)
        let (l, t) = all.reduce((first.x, first.y)) { (min($0.0, $1.x), min($0.1, $1.y)) }, (r, b) = all.reduce((first.right, first.bottom)) { (max($0.0, $1.right), max($0.1, $1.bottom)) }
        if FaceBox(l, t, r - l, b - t).holds(x, y) { there = o }
      }
    }
    if there != over {
      over = there
      if let o = there { say("Let go, and it is wave \(o + 1).", stay: true) } else if at == nil || listening.isEmpty { say(idle, stay: true) }
      wake(.still)
    }
    return there
  }

  private func push(_ b: FaceButton) {
    if typing {                                      // (a number that is half written counts, whatever is tapped on the card)
      if b != .start, b != .tap, let s = typed() { put(s) }
      typing = false
    }
    switch b {
    case .before: load(number < 0 ? sounds.count - 1 : number - 1)
    case .after: load(number + 1)
    case .name: open(.sounds)
    case .undo:
      guard edit.canUndo else { return say("There is nothing to take back.") }
      edit.undo()
      tapping = false
      say("Taken back.")
    case .redo:
      guard edit.canRedo else { return say("There is nothing to do again.") }
      edit.redo()
      say("Done again.")
    case .find:
      say(instruments.isEmpty ? "An instrument on a cable plays at once. One by Bluetooth is connected here." : "\(FaceWords.list(instruments)) \(instruments.count == 1 ? "plays" : "play") it now.")
      find?()
    case .done: choose(nil)
    case .time:
      guard let m = mover, m.isLFO else { return }
      edit.time(m.key, !timed)
      say(timed ? "\(m.name) keeps the song’s time: once round in \(edit.choice(m.key + ".note")). Drag the line for another note."
                : "\(m.name) goes at a speed of its own: \(edit.text(FaceTable.at(m.key + ".rate"))).")
    case .more: if let m = mover { open(.one(m.key)) }
    case .close: open(nil as FaceSheet?)
    case .show: show()
    case .hold:
      keeps.toggle()
      if !keeps { player.dropKept() }
      say(keeps ? "Notes stay until you tap them again." : "Notes stop when you let go.")
    case .down: low = max(12, low - 12)
    case .up: low = min(84, low + 12)
    case .beat:
      taps = FaceTaps()
      open(.tempo)
      say("Tap the beat, or write how many it has in a minute.")
    case .tap: beaten()
    case .steady:
      synth.steady.toggle()
      say(synth.steady ? "It stays for every sound now." : "Each sound brings its own now.")
    case .less, .greater:
      if case .exact(let i) = card { step(i, b == .less ? -1 : 1) }
      if card == .tempo { faster(b == .less ? -1 : 1) }
    case .start:
      if card == .tempo {
        edit.keep(tempo: ownTempo)
        tellTempo()
        return open(nil as FaceCard?)
      }
      guard case .exact(let i) = card else { return }
      edit.once { edit.set(i, FaceTable.params[i].start) }
      tell(i)
      open(nil as FaceCard?)
    case .set: if card == .naming { keep(as: naming) } else { open(nil as FaceCard?) }
    case .keep: ask()
    case .remove: remove()
    }
    redo()
  }

  /// A little more or less: a hundredth of a line, or the next whole one.
  func step(_ i: Int, _ way: Int) {
    let p = FaceTable.params[i], v = edit.values[i]
    edit.once { edit.set(i, p.kind == .number ? p.turn(Float(bounded(Double(p.knob(v)) + 0.01 * Double(way)))) : max(FaceTable.least(i), v + Float(way))) }
    tell(i)
    wordsEnd = clock + 3.8
  }

  /// What a person has written for the setting whose card is open. A comma is a point too. False: that is no number.
  @discardableResult func exact(_ written: String) -> Bool {
    guard let v = Float(written.replacingOccurrences(of: ",", with: ".").trimmingCharacters(in: .whitespaces)), v.isFinite else { return false }
    if card == .tempo {
      edit.keep(tempo: (10 * Double(v)).rounded() / 10)
      tellTempo()
      return true
    }
    guard case .exact(let i) = card else { return false }
    edit.once { edit.set(i, v) }
    tell(i)
    wordsEnd = clock + 3.8
    return true
  }
  /// What stands in the field is what is meant: a number counts at once, a name when it is kept.
  func put(_ written: String) { if card == .naming { wrote(written) } else { exact(written) } }
  /// The keys' own "done".
  func entered(_ written: String) {
    if card == .naming { return keep(as: written) }
    if exact(written) { open(nil as FaceCard?) } else { say("Write a number.") }
  }
  /// What the field on the card is for.
  var writes: (text: String, label: String, number: Bool)? {
    switch card {
    case .exact(let i): return (written(i), FaceWords.full(i), true)
    case .naming: return (naming, "Its name", false)
    case .tempo: return (FaceWords.tempo(synth.tempo), "Tempo", true)
    default: return nil
    }
  }
  /// The number as it stands on that card: no more places than it has, three at most.
  func written(_ i: Int) -> String {
    var s = String(format: "%.3f", edit.values[i])
    while s.hasSuffix("0") { s.removeLast() }
    if s.hasSuffix(".") { s.removeLast() }
    return s == "-0" ? "0" : s
  }

  // MARK: notes

  /// What the finger does that came down last, here or on an instrument, and whether it is still there.
  var hand: (last: FacePlayer.Note, live: Bool) {
    let all = synth.played
    if player.notes.isEmpty, let key = all.key, let note = FacePlayer.Note(key, of: all) { return (note, true) }
    return (player.last, !player.notes.isEmpty)
  }

  private func press(_ id: Int, _ x: Double, _ y: Double) -> Hold {
    guard let box = layout.box(.keys), let key = FaceKeys(box, from: low).at(x, y),
          let who = on(.finger(id), key.note, strike: 0.45 + 0.5 * bounded((y - box.y) / box.h)) else { return .nothing }
    say("Drag up the key to press harder, sideways to bend.")
    return .key(who, wide: key.box.w)
  }
  /// Whose the note is from now on. Nil: it was tapped away.
  private func on(_ who: FacePlayer.Holder, _ key: Int, strike: Double) -> FacePlayer.Holder? {
    player.stop()
    if let same = player.notes.first(where: { $0.value.key == key })?.key {
      off(same)
      if keeps { return nil }
    }
    let who = keeps ? FacePlayer.Holder.kept(key) : who
    player.on(who, key, strike: strike)
    struck = clock
    return who
  }
  private func off(_ who: FacePlayer.Holder) {
    player.off(who)
    if player.notes.isEmpty { freed = clock }
  }

  /// The letters of a computer's keyboard that are down.
  private var letters: Set<Int> = []
  private var lettersKnown = false

  /// One goes down or comes up. False: it means nothing here, and is for somebody else to hear.
  func letter(_ usage: Int, down: Bool) -> Bool {
    guard down else {
      guard letters.remove(usage) != nil else { return false }
      if player.notes[.letter(usage)] != nil { off(.letter(usage)) }
      wake(.live)
      return true
    }
    guard !typing, let what = FaceLetter(usage) else { return false }
    guard letters.insert(usage).inserted else { return true }        // (a computer says a key that stays down again and again)
    switch what {
    case .lower: tap(.button(.down))
    case .higher: tap(.button(.up))
    case .key(let n): _ = on(.letter(usage), low + n, strike: 0.72)
    }
    if !lettersKnown { say("The letters play: A is C, the row above has the black keys. Z and X change the octave.") }
    lettersKnown = true
    wake(.live)
    return true
  }
  /// None of them is held any more, as far as anybody can tell.
  func lettersUp() { for l in letters { _ = letter(l, down: false) } }

  func show() {
    if player.showing {
      player.stop()
    } else {
      player.start(sound ?? FaceSound.all.last!, now: clock)
      say(mover.map { "This is \($0.name) at work." } ?? "Listen, and watch what moves.")
    }
    redo()
  }

  // MARK: time

  private struct Rolling {
    var speed = 0.0
    var goal: Double?
  }
  private var rolling: [FaceRoll: Rolling] = [:]

  func rolledTo(_ r: FaceRoll) -> Double { rolled[r] ?? 0 }
  private func roll(_ r: FaceRoll, to x: Double) {
    guard let room = layout.rooms[r] else { return }
    let at = bounded(x, 0, room.most)
    guard at != rolled[r] ?? 0 else { return }
    rolled[r] = at
    redo()
  }
  func glide(_ r: FaceRoll, to x: Double) {
    if calm { return roll(r, to: x) }
    rolling[r] = Rolling(goal: x)
    wake(.live)
  }
  /// It rolls on, and slows down as everything on the device does; a row with places to rest comes to one of them.
  private func letGo(_ r: FaceRoll, speed: Double, from: Double) {
    guard let room = layout.rooms[r] else { return }
    if room.stops.isEmpty || shapeIsLow {
      if abs(speed) > 30, !calm { rolling[r] = Rolling(speed: speed) }
    } else {
      let ahead = (rolled[r] ?? 0) + speed / 4, start = room.stops.firstIndex { $0 >= from - 1 } ?? 0
      let near = room.stops.indices.min { abs(room.stops[$0] - ahead) < abs(room.stops[$1] - ahead) }!
      // (one page at a time)
      glide(r, to: room.stops[min(max(near, start - 1), start + 1, room.stops.count - 1)])
    }
    wake(.live)
  }
  private var shapeIsLow: Bool { layout.shape == .low }

  /// Time goes on. Called for every picture while anything moves, and now and then while nothing does.
  func tick(_ now: Double) {
    let dt = min(0.1, max(0, now - clock))
    clock = now
    for (r, was) in rolling {
      guard let room = layout.rooms[r] else {
        rolling[r] = nil
        continue
      }
      let at = rolled[r] ?? 0
      var next = was
      if let goal = was.goal {
        let x = goal + (at - goal) * exp(-dt * 14)
        roll(r, to: abs(x - goal) < 0.4 ? goal : x)
        next.goal = abs(x - goal) < 0.4 || rolled[r] ?? 0 == at && dt > 0 ? nil : goal
      } else {
        roll(r, to: at + was.speed * dt)
        next.speed *= exp(-dt * 2)
        if rolled[r] ?? 0 <= 0 || rolled[r] ?? 0 >= room.most { next.speed = 0 }
      }
      rolling[r] = next.goal == nil && abs(next.speed) < 8 ? nil : next
    }
    if player.showing {
      let before = player.last
      if !player.play(now: now) {
        freed = now
        redo()
      }
      if player.last.channel != before.channel || player.last.key != before.key { struck = now }
    }
    // (notes of a host, or of an instrument that is plugged in)
    let n = synth.struck
    if n != count {
      count = n
      if player.notes.isEmpty { struck = now }
    }
    // (and their wheel, but not against a finger that turns the one here)
    let turned = synth.played.wheel
    if turned != wheel {
      wheel = turned
      if !fingers.values.contains(where: { f in if case .mover(let i)? = f.thing?.item { return FaceMover.all[i].isWheel } else { return false } }) {
        player.wheelIs(turned)
        wake(.live)
      }
    }
    let on = !player.notes.isEmpty || synth.voices > 0
    if on != sounding {
      sounding = on
      if !on, freed < struck { freed = now }
      wake(.still)
      wake(.live)
    }
    if now >= wordsEnd {
      say(idle, stay: true)
    }
  }

  /// Something in the live layer moves, or is about to.
  var moving: Bool { sounding || player.showing || !rolling.isEmpty || clock - struck < 0.5 || clock - freed < 0.6 }
  /// When a tick is due though nothing moves.
  var due: Double? { wordsEnd.isFinite ? wordsEnd : nil }

  // MARK: the sound's picture

  /// The next picture to be made; nil: there is none to make.
  func look() -> FaceLook? {
    guard unseen else { return nil }
    unseen = false
    return FaceLook(synth.values, synth.routes, synth.waves, key: sound?.key ?? 60, mover: mover)
  }
  func took(_ made: (plain: [SoundPicture.Dot], with: [SoundPicture.Dot]?)) {
    dots = made.plain
    more = made.with
    wake(.live)
  }
  /// The next in the list that has no picture yet.
  var unseenSound: FaceSound? { sounds.first { gallery[$0.name]?.of != $0.patch } }
  func took(_ s: FaceSound, _ dots: [SoundPicture.Dot]) {
    gallery[s.name] = (s.patch, dots)
    wake(.card)
  }
}
