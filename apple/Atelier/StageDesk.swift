// ATELIER for the iPad – what the screens need beyond the model: which page is up and which player stands in front, the line
// that says what to do, the settings the stage itself does not keep, the sounds' pictures, and "Show me", the app's own
// finger.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import Combine
import UIKit
import GlowKit
import GlowCore

final class StageDesk: ObservableObject {
  @Published var page = StagePage.stage { didSet { if page != oldValue { left(oldValue) } } }
  @Published var panel: StagePanel? {
    didSet {
      guard panel != oldValue else { return }
      quiet()
      if oldValue == .sounds { leaveEmpties() }
    }
  }
  /// The player in front: the one tapped last, or on the stage the one somebody plays. Its sound, chords and Record are
  /// what the screens are about.
  @Published private(set) var front = 1
  var line: Line { moves.line }
  /// The way back, while the line tells of a change to the loops.
  var offer: LineOffer? { moves.offer }
  /// What each player does, under its name.
  var states: [String] { moves.states }
  let moves = StageMoves()
  @Published private(set) var dials = Dials()
  /// The knobs of modules' sounds that a person turned.
  @Published private(set) var synthKnobs = SynthKnobs.kept(in: .standard) ?? SynthKnobs()
  /// The loops by letter: the song that is built of them, and playing them by hand (Arrange/).
  let jam = JamDesk()
  /// The effects that stand in places of their own.
  @Published private(set) var chains = EffectChains.kept(in: .standard) ?? EffectChains()
  /// What stood there before a ready-made chain was put on: all chains as they were, and what the effects of that one were turned to.
  @Published private(set) var chainBefore: (chain: Int, id: String, all: EffectChains, knobs: [String: [String: Double]], cables: Cables)?
  @Published private(set) var cables = Cables.kept(in: .standard) ?? Cables()
  /// The open face is turned over, to where the cables go in.
  @Published var faceBack = false
  /// The synth's own face lies over all.
  @Published var synthFace = false { didSet { if !synthFace { (placeOpen, faceBack) = (nil, false) } } }
  /// The face that is open is that of the effect in this place; nil: of the sound of the player in front.
  @Published private(set) var placeOpen: Int?
  /// What a new song has of them.
  private var new = Dials()
  /// The shapes a person gave the chords, and the place of the one that was touched last.
  @Published private(set) var book = ChordBook.kept(in: .standard) ?? ChordBook()
  @Published private(set) var chosen: Int?
  private var pressed: Set<Int> = []
  let strings = StringsRinging()
  private let strum = ChordStrum()
  private var heard: DispatchWorkItem?
  /// The sounds that are loved, and those a person stayed with.
  @Published private(set) var finds = SoundShelf.kept(in: .standard) ?? SoundShelf()
  func shelve(_ change: (inout SoundShelf) -> Void) {
    change(&finds)
    finds.keep(in: .standard)
  }
  /// The bench: its setups; whether its sounds are folded away; what is on the screen of it (told by the page); the module
  /// that is to be brought into sight.
  @Published private(set) var bench = BenchBook.kept(in: .standard) ?? BenchBook()
  @Published private(set) var folded = false
  var benchShown: Set<BenchModule> = []
  @Published var benchSeek: BenchModule?
  private var scaleRun = 0
  /// "Show me" is under way.
  @Published private(set) var shows = false
  /// The keys on the glass start from this C.
  @Published var low = 48
  /// What the picture on the sound's page shows in white, in words.
  @Published var shown = "" { didSet { if shown != oldValue { speak() } } }
  /// The engine is there and the stage stands.
  @Published private(set) var ready = false
  /// Beats of count-in still to go before the loop of `recordTrack`.
  var count: Int { moves.count }
  /// Something is heard.
  var sounds: Bool { moves.sounds }

  let pictures = SoundPictures()
  /// Plays a touch away from the instruments, for the page that shows what it adds.
  let player = HandPlayer()
  let band = Band()
  weak var answer: AnswerSurface?

  private(set) weak var model: AtelierModel?
  private var watching: Set<AnyCancellable> = []
  private var kept: DispatchWorkItem?
  /// The engine was given cables.
  private var strung = false
  /// The surfaces that are on the screen: woken when something sounds.
  private struct Weak { weak var it: LightSurface? }
  private var surfaces: [Weak] = []
  private var seats: [Int: Weak] = [:]
  // who played last, and when each was last heard to
  private var playedNotes = 0
  /// The notes of a person since there was a loop.
  private var played = 0
  private var playedAt = [Double](repeating: 0, count: GlowStage.tracks)
  private var take = TakeClock()
  private var countAt = (count: 0, at: 0.0)
  private var note = (text: "", at: -99.0)
  private var showLine: Line?
  private var showTimer: CADisplayLink?
  private var showAt = 0.0
  private var hit = -1
  /// What fingers hold on the app's own pads and on the wheel.
  private var held = Strikes()
  /// The layout a person gave the pads for a sound, by the sound; and which sound each player had when it was last looked.
  private var laidOut = UserDefaults.standard.dictionary(forKey: StageDesk.layoutsKept) as? [String: Int] ?? [:]
  private var layoutOf = [String?](repeating: nil, count: GlowStage.tracks)
  private static let layoutsKept = "desk.layouts.v1"

  // MARK: following the model

  func follow(_ model: AtelierModel) {
    guard self.model == nil else { return }
    self.model = model
    model.synthKnobs = { [weak self] id in self?.synthKnobs.of[id] ?? [:] }
    model.wired = { [weak self] key in self?.wires(into: key) ?? [] }
    band.now = { [weak self] in self?.now() ?? [] }
    band.pictures = { [weak self] in self?.faces() ?? [] }
    band.sets = { [weak model] in model?.picture.sets ?? [] }
    band.lay = { [weak self] t in self?.model?.record(track: t) }
    player.emit = { [weak self] status, d1, d2 in self?.send(status, d1, d2) }
    model.$picture.receive(on: DispatchQueue.main).sink { [weak self] p in
      self?.begin(p)
      self?.look()
    }.store(in: &watching)
    model.live.$now.receive(on: DispatchQueue.main).sink { [weak self] _ in self?.tick() }.store(in: &watching)
    model.$note.receive(on: DispatchQueue.main).sink { [weak self] n in
      self?.note = (n, CACurrentMediaTime())
      self?.speak()
      if !n.isEmpty { DispatchQueue.main.asyncAfter(deadline: .now() + 7.1) { self?.speak() } }
    }.store(in: &watching)
    model.$loading.receive(on: DispatchQueue.main).sink { [weak self] _ in
      self?.leaveEmpties()
      self?.speak()
    }.store(in: &watching)
    model.$returning.receive(on: DispatchQueue.main).sink { [weak self] _ in self?.look() }.store(in: &watching)
    model.$packs.receive(on: DispatchQueue.main).sink { [weak self] _ in self?.wantFaces() }.store(in: &watching)
    model.steered = { [weak self] in self?.wake() }
    $cables.receive(on: DispatchQueue.main).sink { [weak self] _ in self?.lightSteers() }.store(in: &watching)
    model.$turned.removeDuplicates().sink { [weak self] now in self?.turned(from: model.turned, to: now) }.store(in: &watching)
    pictures.objectWillChange.receive(on: DispatchQueue.main).sink { [weak self] in self?.wake() }.store(in: &watching)
    pictures.start()
  }

  /// The stage stands for the first time: what was kept is put back.
  private func begin(_ p: GlowStage.Picture) {
    lightSteers()
    guard !ready, !p.strips.isEmpty, let engine = model?.engine else { return }
    (new, dials) = Dials.begin(engine, .standard)
    model?.loopsFollowKey()
    model?.stage?.useLetters()
    model?.wearSynthKnobs()
    if let model = model { jam.begin(model, self) }
    model?.wear(chains)
    front = 1
    model?.choose(track: front)
    ready = true
    wantFaces()
    model?.quads?.onChange = { [weak self] in self?.quadsChanged() }
#if DEBUG
    pose()
#endif
  }

  /// Something changed that a person or an instrument did.
  private func look() {
    guard ready else { return }
    leaveEmpties()
    read()
    wire()
    layoutsFollow()
    wantFaces()
    speak()
    wake()
  }

  /// Thirty times a second while anything moves.
  private func tick() {
    guard ready, let model = model else { return }
    band.step(CACurrentMediaTime())
    if let p = model.engine?.played, p.notes != playedNotes {
      let new = max(0, p.notes - playedNotes)
      playedNotes = p.notes
      // (the app's own finger's notes are not a person's)
      if model.picture.strips.contains(where: { $0.loop.state != .empty }) { played = 0 } else if !shows { played += new }
      let now = CACurrentMediaTime()
      playedAt[p.track] = now
      // (with two people playing it stays with the one it is on, until that one rests)
      if page == .stage, panel == nil, p.track != front, now - playedAt[front] > 1.6, model.picture.recording < 0 { step(to: p.track) }
    }
    followKeys()
    jam.follow()
    let live = model.live.now, some = live.peaks.contains { $0 > 0.0004 }
    if live.countIn != count { moves.count = live.countIn }
    if some != sounds { moves.sounds = some }
    read()
    speak()
    wake()
  }

  /// The settings as the engine has them: an instrument or a layout's strip may have moved one.
  private func read() {
    guard ready, let engine = model?.engine else { return }
    let now = Dials(reading: engine)
    guard now != dials else { return }
    dials = now
    keepSoon()
  }

  /// The settings as they are kept: the knobs in them are the first sound's (the stage keeps the second's: GlowStage.Second).
  private var keptDials: Dials {
    var d = dials
    for t in 0..<GlowStage.tracks { d.tracks[t].knobs = model?.firstKnobs(t) ?? d.tracks[t].knobs }
    return d
  }

  private func keepSoon() {
    kept?.cancel()
    let w = DispatchWorkItem { [weak self] in
      self?.keptDials.keep(in: .standard)
      self?.model?.stage?.keepSeconds()
      self?.synthKnobs.keep(in: .standard)
      self?.cables.keep(in: .standard)
    }
    kept = w
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.6, execute: w)
  }

  /// The app is about to leave the screen: what was turned a moment ago is kept now, and no finger stays down.
  func rest() {
    kept?.cancel()
    if ready {
      keptDials.keep(in: .standard)
      model?.stage?.keepSeconds()
      synthKnobs.keep(in: .standard)
      cables.keep(in: .standard)
      jam.keep()
    }
    quiet()
    for s in surfaces { (s.it as? FingerSurface)?.releaseAll() }
  }

  // MARK: another song (Look/SongKeeper.swift says when)

  /// Its settings and the shapes of its chords; its players are on the stage already. All of it is kept at once.
  private func wear(_ song: SongBody) {
    guard let engine = model?.engine else { return }
    kept?.cancel()
    dials = Dials.wear(song.dials, engine)
    dials.keep(in: .standard)
    synthKnobs = song.turned
    synthKnobs.keep(in: .standard)
    model?.wearSynthKnobs()
    chains = song.chains
    cables = song.cables
    cables.stay(with: chains)
    cables.keep(in: .standard)
    // (what a pad held was the other song's)
    for s in model?.steers ?? [] {
      s.hold = false
      s.letGo()
    }
    if let m = model {
      // (a pad that showed Steer comes up on its notes: the chord pad would alter what the keys play)
      for p in m.steering.subtracting(song.steers) where m.turned.contains(p) { m.turnOver(p) }
      m.put(steers: Set(song.steers))
    }
    chainBefore = nil
    chains.keep(in: .standard)
    model?.wear(chains)
    wire()
    book = song.book
    book.keep(in: .standard)
    chosen = nil
    shown = ""
    band.shelf = LoopShelf(tracks: GlowStage.tracks)
    jam.wear(song.jams)
    look()
  }

  // MARK: settings

  /// Settings changed by a person: onto the engine at once.
  func turn(_ change: (inout Dials) -> Void) {
    guard let engine = model?.engine else { return }
    var d = dials
    change(&d)
    guard d != dials else { return }
    d.put(on: engine, over: dials)
    // (what the engine made of it: a new effect comes with knobs of its own)
    dials = Dials(reading: engine)
    keepSoon()
  }

  func turnTrack(_ change: (inout Dials.Track) -> Void) { let t = front; turn { change(&$0.tracks[t]) } }

  /// The synth that a player plays, when its sound is a module's.
  func synth(_ t: Int) -> (id: String, of: GlowInstrument, sound: Int)? { mineOn(t).flatMap { s in s.instrument.map { (id: s.id, of: $0.of, sound: $0.sound) } } }
  /// Where one of its knobs stands. (The player's own three move it from there.)
  func knob(_ s: (id: String, of: GlowInstrument, sound: Int), _ row: Int) -> Double { synthKnobs.of[s.id]?[s.of.rows[row].key] ?? s.of.sounds[s.sound].knobs[row] }
  func turn(_ s: (id: String, of: GlowInstrument, sound: Int), _ row: Int, to v: Double) {
    let r = s.of.rows[row], v = r.held(v), own = r.held(s.of.sounds[s.sound].knobs[row])
    guard v != knob(s, row) else { return }
    synthKnobs.set(s.id, r.key, v == own ? nil : v)
    model?.turn(s.id, row: row, to: v)
    keepSoon()
  }
  /// The sound of the same synth so many places further on, for the player in front.
  func next(_ s: (id: String, of: GlowInstrument, sound: Int), _ by: Int) {
    let n = s.of.sounds.count, to = ((s.sound + by) % n + n) % n
    if let p = GlowLibrary.instruments.lazy.flatMap({ $0.sounds }).first(where: { $0.instrument?.of.id == s.of.id && $0.instrument?.sound == to }) {
      if let at = placeOpen { exchange(at, for: p.id) } else { choose(p) }
    }
  }

  // MARK: the effects in places of their own (Chains.swift)

  func effect(at place: Int) -> (id: String, of: GlowInstrument, sound: Int)? {
    guard let o = chains[place], let i = mine(o.sound)?.instrument else { return nil }
    return (id: o.key, of: i.of, sound: i.sound)
  }
  func open(place: Int) {
    guard effect(at: place) != nil else {
      if chains[place] != nil { model?.note = "This effect is not in this version of Atelier. Hold it to take it out." }
      return
    }
    placeOpen = place
    synthFace = true
  }
  /// Onto the end of a chain. False: it has four already.
  @discardableResult
  func add(effect sound: String, to chain: Int) -> Bool {
    guard let p = chains.room(in: chain) else {
      model?.note = "\(Seats.whole(chain)) has four effects already. Take one out first."
      return false
    }
    change { $0.put(sound, at: p) }
    return true
  }
  /// A ready-made chain in place of what a chain had, which can come back until something else is changed there.
  func wear(_ ready: ReadyChain, on c: Int) {
    let old = chains.inChain(c).compactMap { $0 }, knobs = synthKnobs, all = chains, strung = cables
    var now = chains
    let keys = now.fill(c, with: ready.effects.map { $0.id })
    for o in old { synthKnobs.reset(o.key) }
    for (key, e) in zip(keys, ready.effects) { for (k, v) in e.knobs ?? [:] { synthKnobs.set(key, k, v) } }
    synthKnobs.keep(in: .standard)
    change { $0 = now }
    chainBefore = (chain: c, id: ready.id, all: all, knobs: knobs.of.filter { k, _ in old.contains { $0.key == k } }, cables: strung)
  }
  /// An effect in place of the one that is there, which can come back with its knobs and cables for as long.
  func replace(_ place: Int, with sound: String) {
    guard let old = chains[place], old.sound != sound else { return }
    let knobs = synthKnobs, all = chains, strung = cables
    synthKnobs.reset(old.key)
    synthKnobs.keep(in: .standard)
    // (put over the old one, not after it: so it never has the old one's tag, by which a cable would find it)
    change { $0.put(sound, at: place) }
    chainBefore = (chain: EffectChains.chain(of: place), id: sound, all: all, knobs: knobs.of.filter { k, _ in k == old.key }, cables: strung)
  }
  func unwear() {
    guard let b = chainBefore else { return }
    // (an effect that stayed keeps what was turned on it since)
    let now = Set(chains.of.values.map { $0.key }), then = Set(b.all.of.values.map { $0.key })
    for key in now.subtracting(then) { synthKnobs.reset(key) }
    for (key, of) in b.knobs where !now.contains(key) { for (k, v) in of { synthKnobs.set(key, k, v) } }
    synthKnobs.keep(in: .standard)
    change { $0 = b.all }
    cable { $0 = b.cables }
  }
  func exchange(_ place: Int, for sound: String) {
    if let o = chains[place], o.sound != sound { synthKnobs.reset(o.key) }
    change { $0.exchange(place, for: sound) }
  }
  func takeOut(_ place: Int) {
    if let o = chains[place] { synthKnobs.reset(o.key) }
    change { $0.clear(place) }
  }
  func change(_ how: (inout EffectChains) -> Void) {
    var c = chains
    how(&c)
    guard c != chains else { return }
    chains = c
    chainBefore = nil
    chains.keep(in: .standard)
    model?.wear(chains)
    cables.stay(with: chains)
    cables.keep(in: .standard)
    wire()
    keepSoon()
  }

  // MARK: the cables (Cables.swift)

  func cable(_ how: (inout Cables) -> Void) {
    var c = cables
    how(&c)
    c.stay(with: chains)
    guard c != cables else { return }
    cables = c
    chainBefore = nil
    wire()
    keepSoon()
  }
  /// The modules at an end of a cable, as they stand now, and their seats in the engine: of a player those of both its sounds,
  /// whichever is up, for its loops play on with the other.
  private func all(at end: Cables.End) -> [Cables.Stands] {
    switch end {
    case .player(let t): return (model?.packSounds(track: t) ?? []).compactMap { id -> Cables.Stands? in mine(id)?.instrument.flatMap { s in model?.slot(of: id).map { (of: s.of, seat: $0) } } }
    case .effect(let tag):
      guard let p = chains.of.first(where: { $0.value.tag == tag })?.key, let e = effect(at: p) else { return [] }
      return [(of: e.of, seat: Int(GLOW_SEAT_PLACE) + p)]
    }
  }
  func stands(_ end: Cables.End, _ module: String) -> Cables.Stands? { all(at: end).first { $0.of.id == module } }
  /// The ends that a module's copy is, by its name: the players that play that sound, or an effect.
  private func ends(_ key: String) -> [Cables.End] {
    if let e = chains.of.values.first(where: { $0.key == key }) { return [.effect(e.tag)] }
    return (0..<GlowStage.tracks).filter { model?.packSounds(track: $0).contains(key) ?? false }.map { .player($0) }
  }
  private func wires(into key: String) -> [GlowWire] {
    guard !cables.isEmpty else { return [] }
    let at = ends(key)
    guard let of = mine(key)?.instrument?.of ?? at.first.flatMap({ self.all(at: $0).first?.of }) else { return [] }
    // (what a module gives itself comes from this copy of it: a player may have two sounds of one module)
    let own = model?.slot(of: key)
    return cables.wires(into: at, of: of) { end, module in
      if let seat = own, module == of.id, at.contains(end) { return (of: of, seat: seat) }
      return self.stands(end, module)
    }
  }
  /// (a sound may have come into another slot, or an effect into its place)
  private func wire() {
    guard !cables.isEmpty || strung else { return }
    strung = !cables.isEmpty
    model?.wire()
  }
  /// The end whose face is open.
  var endOpen: Cables.End { placeOpen.flatMap { chains[$0] }.map { .effect($0.tag) } ?? .player(front) }
  /// Every module that gives something, where it stands.
  var givers: [(key: String, end: Cables.End, of: GlowInstrument)] { standing { !$0.gives.isEmpty } }
  /// Every module that has a knob a cable can move.
  var takers: [(key: String, end: Cables.End, of: GlowInstrument)] { standing { $0.rows.contains { !$0.steps } } }
  private func standing(_ fits: (GlowInstrument) -> Bool) -> [(key: String, end: Cables.End, of: GlowInstrument)] {
    let ends = (0..<GlowStage.tracks).map { Cables.End.player($0) } + chains.of.sorted { $0.key < $1.key }.map { .effect($0.value.tag) }
    var give: [(key: String, end: Cables.End, of: GlowInstrument)] = []
    for e in ends {
      for s in all(at: e) where fits(s.of) {
        let key = e.word + "/" + s.of.id
        if !give.contains(where: { $0.key == key }) { give.append((key: key, end: e, of: s.of)) }
      }
    }
    return give
  }
  /// "Left pad"; "Keys, effect 2".
  func says(_ end: Cables.End) -> String {
    switch end {
    case .player(let t): return Seats.name(t)
    case .effect(let tag): return chains.of.first { $0.value.tag == tag }.map { "\(Seats.whole(EffectChains.chain(of: $0.key))), effect \($0.key % EffectChains.long + 1)" } ?? "Taken out"
    }
  }
  func says(_ from: Cables.From) -> String {
    switch from {
    case .player(let t, let d): return "\(Seats.name(t)): \(d.title.prefix(1).lowercased() + d.title.dropFirst())"
    case .steer(let h, let p): return "\(StageDesk.pad(h)) steers: \(p.title.prefix(1).lowercased() + p.title.dropFirst())"
    case .wave(let w, let b): return "\(w.title), \(b == 1 ? "1 beat" : "\(b) beats")"
    case .out(let e, let m, let p):
      guard let s = stands(e, m), let g = s.of.gives.first(where: { $0.key == p }) else { return "\(says(e)): not there now" }
      return "\(s.of.name) (\(says(e))): \(g.name)"
    }
  }
  /// The effect in the open place goes one further along its chain, and the page with it.
  func moveOpen(by n: Int) {
    guard let p = placeOpen, chains.canMove(p, by: n) else { return }
    change { $0.move(p, by: n) }
    placeOpen = p + n
  }

  /// Every knob as the sound came.
  func reset(_ s: (id: String, of: GlowInstrument, sound: Int)) {
    synthKnobs.reset(s.id)
    model?.wearSynthKnobs()
    keepSoon()
  }

  /// Another effect onto a card, with the knobs it comes with.
  func change(card: Int, to kind: Int) {
    guard let engine = model?.engine, card < Dials.cards else { return }
    touch(card: card, nil)
    engine.set(GS_FX_KIND, card, Float(kind))
    dials = Dials(reading: engine)
    if dials.slots[card].stays { leave(card: card, on: true) }
    keepSoon()
  }

  /// An effect is left on, or only there for a finger again.
  func leave(card: Int, on: Bool) {
    guard let engine = model?.engine else { return }
    turn { $0.slots.leave(card, on: on) { Effects.shares($0, $1, engine) } }
  }

  /// A finger on an effect's field: its two knobs, and it is on while the finger is there.
  func touch(card: Int, _ at: (x: Double, y: Double)?) {
    guard let engine = model?.engine else { return }
    if let k = at {
      turn {
        $0.slots[card].x = k.x
        $0.slots[card].y = k.y
      }
      if !touched.contains(card) {
        touched.insert(card)
        engine.post(.screen, HubPE.fx, card, 1)
      }
    } else if touched.remove(card) != nil {
      engine.post(.screen, HubPE.fx, card, 0)
    }
  }
  @Published private(set) var touched: Set<Int> = []

  // MARK: the punch-ins

  /// The Effects page shows them in place of its four cards.
  @Published var punching = false {
    didSet {
      guard punching != oldValue else { return }
      for card in touched { touch(card: card, nil) }
      speak()
    }
  }
  /// The fingers on them, at each player's place and on the page.
  private var punches = [PunchHands](repeating: PunchHands(), count: GlowStage.tracks + 1)

  /// The player whose sound they are, when its loop would record them. (The extra one is played from the screen only while it
  /// stands in front.)
  var punchTrack: Int? {
    let all = (model?.picture.strips ?? []).filter { $0.sound == GlowEngine.punchIns && !$0.muted && ($0.track < 3 || front == 3) }.map { $0.track }
    return all.contains(front) ? front : all.first
  }

  /// A finger on one of them leans in so far, 0 ... 1; nil: it left.
  func punch(_ pad: Int, _ lean: Double?, track: Int? = nil) {
    let t = track ?? punchTrack, place = track ?? GlowStage.tracks
    jam.padded(pad, lean)
    // (whose they are steps to the front, as whoever is played does on the stage: Record is then for them)
    if lean != nil, !punches[place].holds(pad), let t = t, t != front, model?.picture.recording ?? -1 < 0 { step(to: t) }
    punches[place].touch(pad, lean, track: t, own: { [weak self] in self?.model?.punch($0, $1) }) { [weak self] in self?.send($0, $1, $2, track: $3) }
  }

  func givePunches(to t: Int) {
    guard let model = model else { return }
    step(to: t)
    letGo()
    model.setSound(GlowEngine.punchIns, track: t)
    model.setMuted(false, track: t)
    fresh(t, atSecond(t))
  }

  /// Which of the dice's sixteen patterns they play: the player's own, else the screen's.
  func punchDeal(_ track: Int?) -> Int {
    let v = (track ?? punchTrack).map { dials.tracks[$0].knobs[0] } ?? Double(model?.engine?.get(GS_PUNCH, 0) ?? 0.5)
    return min(15, max(0, Int(v * 16)))
  }
  func dealPunches() {
    let next = (Double((punchDeal(nil) + 1) % 16) + 0.5) / 16
    if let t = punchTrack { turn { $0.tracks[t].knobs[0] = next } } else {
      model?.engine?.set(GS_PUNCH, 0, Float(next))
      objectWillChange.send()
    }
  }

  /// The sixteen by name; the last four are the effects on the page's cards.
  func punchNames() -> [String] {
    let own = Punch.pads.prefix(Punch.effects).map { Said.name($0.name) }
    guard let engine = model?.engine else { return own + Punch.pads.suffix(Dials.cards).map { $0.name } }
    return own + dials.slots.map { Said.name(Effects.name($0.kind, engine)) }
  }

  // MARK: the chord pad (AtelierModel.quads, QuadPad.swift)

  private static let chordTrack = GlowStage.Seat.keys.rawValue

  private func quadsChanged() {
    guard let model = model, let q = model.quads else { return }
    let was = (model.quadWords.turn, model.quadWords.wide), now = q.state
    model.quadWords.read(now)
    if was != (now.turn, now.wide) { keepQuadsSoon() }
    wake()
  }
  private var quadsKept: DispatchWorkItem?
  private func keepQuadsSoon() {
    quadsKept?.cancel()
    let w = DispatchWorkItem { [weak self] in self?.model?.keepQuads() }
    quadsKept = w
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.6, execute: w)
  }

  /// It came up somewhere, on the glass or on a Lightpad: the keys play chords from now on, or there would be nothing to alter.
  private func turned(from old: Set<Int>, to new: Set<Int>) {
    guard ready, !new.subtracting(old).subtracting(model?.steering ?? []).isEmpty else { return }
    let t = StageDesk.chordTrack
    if strip(t)?.kit ?? false {
      model?.note = "The chord pad alters the keys’ chords: give the keys a sound with notes"
    } else {
      turn { $0.tracks[t].chords = true }
      if isSingle(t) { model?.note = "The keys’ sound plays one note at a time: pick another to hear chords" }
    }
  }

  /// What lies behind a pad's notes; and the pad shows it.
  func puts(steer: Bool, behind place: Int) {
    guard let model = model else { return }
    if model.steering.contains(place) != steer {
      model.put(steers: steer ? model.steering.union([place]) : model.steering.subtracting([place]))
      if !steer, model.turned.contains(place) { turned(from: [], to: [place]) }
      keepSoon()
    }
    if !model.turned.contains(place) { model.turnOver(place) }
  }
  /// "Left pad"; one that sits nowhere has no name.
  static func pad(_ hand: Int) -> String { hand < GlowStage.tracks ? Seats.name(hand) : "Loose pad" }
  /// The cables that come from a pad that steers, by their places among all.
  func steered(_ hand: Int, _ way: Cables.Push? = nil) -> [Int] {
    cables.all.indices.filter { if case .steer(hand, let p) = cables.all[$0].from { return way == nil || p == way } else { return false } }
  }
  /// The knob a cable moves, as its module calls it.
  func knob(_ i: Int) -> String {
    guard cables.all.indices.contains(i) else { return "" }
    let c = cables.all[i]
    return all(at: c.to).first { $0.of.id == c.module }?.of.rows.first { $0.key == c.row }?.name ?? "Not here now"
  }
  func steers(_ hand: Int, _ way: Cables.Push, _ end: Cables.End, _ of: GlowInstrument, _ row: String) {
    var fits = true
    cable { fits = $0.put(Cables.One(from: .steer(hand, way), to: end, module: of.id, row: row, depth: 0.5)) }
    if !fits { model?.note = "\(of.name) has \(Cables.most) cables already. Pull one out first." }
  }

  var chordPadSlot: Int { model?.quads?.slot ?? 0 }
  func giveChordPad(slot: Int) {
    model?.quads?.slot = slot
    model?.keepQuads()
    objectWillChange.send()
  }
  func straighten() {
    model?.quads?.turn = 0
    model?.quads?.wide = 0
  }
  var keysChords: PlayerDials { dials.tracks[StageDesk.chordTrack] }
  func turnKeys(_ change: (inout PlayerDials) -> Void) { turn { change(&$0.tracks[StageDesk.chordTrack]) } }

  // MARK: the players

  /// A player steps to the front.
  func step(to t: Int) {
    guard t != front, t >= 0, t < GlowStage.tracks else { return }
    stopShowing()
    letGo()
    front = t
    leaveEmpties()
    shown = ""
    model?.choose(track: t)
    // (a panel that is about one pad goes to the other one, or away)
    if case .layouts = panel { panel = GlowStage.Seat(rawValue: t).flatMap { canLayOut($0) ? .layouts($0) : nil } }
    followKeys()
    speak()
    wake()
  }

  /// A pad on the glass, played by hand: a Lightpad has its own grid, a kit its own drums, and the keys are keys.
  func canLayOut(_ seat: GlowStage.Seat) -> Bool {
    guard seat != .keys, let s = strip(seat.rawValue) else { return false }
    return !s.kit && !s.instruments.contains { $0.kind == .lightpad }
  }

  /// How a person wants a pad laid out for the sound it has; nil: as it suits the sound.
  func layOut(_ n: Int?, _ seat: GlowStage.Seat) {
    laidOut[layoutKey(seat.rawValue)] = n
    UserDefaults.standard.set(laidOut, forKey: StageDesk.layoutsKept)
    model?.setLayout(n, seat: seat)
  }
  private func layoutKey(_ t: Int) -> String {
    if let id = model?.packSound(track: t) { return "mine: " + GlowPackSound.base(of: id) }
    return "own: " + (strip(t)?.name ?? "")
  }
  /// A layout stays with the sound it was picked for: another sound on the pad brings its own.
  private func layoutsFollow() {
    for seat in [GlowStage.Seat.left, .right] {
      let t = seat.rawValue, k = layoutKey(t)
      guard k != layoutOf[t] else { continue }
      layoutOf[t] = k
      model?.setLayout(laidOut[k], seat: seat)
    }
  }

  /// How loud a player is at this moment, 0 to 1, for a fader to read as it draws.
  func meter(_ t: Int) -> () -> Double {
    { [weak self] in
      let live = self?.model?.live.now.peaks ?? []
      return t < live.count ? min(1, Double(live[t]).squareRoot()) : 0
    }
  }
  func strip(_ t: Int) -> GlowStage.Strip? { model.flatMap { t < $0.picture.strips.count ? $0.picture.strips[t] : nil } }

  /// The players' sounds as a screen says them.
  @Published private(set) var names = ["", "", "", ""]
  func name(_ t: Int) -> String { names[t] }
  private func rename() {
    let now = (0..<GlowStage.tracks).map { t in mineOn(t)?.name ?? strip(t).map { Said.name($0.name) } ?? "" }
    if now != names { names = now }
  }

  /// A person's own sound by its id.
  func mine(_ id: String) -> GlowPackSound? { model.flatMap { GlowLibrary.sound(id, of: $0.packs, $0.modules) } }
  func key(_ t: Int) -> SoundKey {
    if let id = model?.packSound(track: t) { return .mine(id) }
    return .builtIn(strip(t)?.sound ?? 0)
  }
  func mineOn(_ t: Int) -> GlowPackSound? { model?.packSound(track: t).flatMap { mine($0) } }

  private func faces() -> [SoundPicture?] { (0..<GlowStage.tracks).map { pictures.all[key($0)] } }
  private func wantFaces() {
    rename()
    for t in 0..<GlowStage.tracks { if let s = mineOn(t) { pictures.want(s) } }
  }

  /// "A minor".
  func keyWords() -> String {
    guard let engine = model?.engine else { return "" }
    let scale = Said.scale(engine.scaleName(dials.scale))
    return Said.key(engine.keyName(dials.key)) + " " + scale.prefix(1).lowercased() + scale.dropFirst()
  }

  /// A player's sound by its name on the shelf of loved ones.
  func shelfName(_ t: Int) -> String {
    if let id = model?.packSound(track: t) { return SoundShelf.mine(GlowPackSound.base(of: id)) }
    return SoundShelf.own(model?.engine?.soundName(strip(t)?.sound ?? 0) ?? "")
  }

  /// The same for the place it is at: "" while nothing in that place can be heard.
  func placeName(_ t: Int) -> String { isSilent(t) ? "" : shelfName(t) }
  /// And for the place it is not at. Nil: that one is empty.
  func otherName(_ t: Int) -> String? {
    guard let stage = model?.stage, let engine = model?.engine, atSecond(t) || stage.hasSecond(t) else { return nil }
    let second = !atSecond(t), n = Int(engine.get(second ? GS_TWO_SOUND : GS_SOUND, t)), id = stage.pack(t, second: second)
    if n < 0 { return nil }
    return engine.isOwn(sound: n) || id.isEmpty ? SoundShelf.own(engine.soundName(n)) : SoundShelf.mine(GlowPackSound.base(of: id))
  }

  /// What each player had before the sound it has now, in its first place and then in its second.
  @Published private var before = [SoundKey?](repeating: nil, count: 2 * GlowStage.tracks)
  private var place: Int { front | (atSecond(front) ? 4 : 0) }
  private func remember(_ new: SoundKey) {
    let old = key(front)
    if old != new, !isEmpty(front) { before[place] = old }
  }
  /// That sound's name, for the player in front. Nil: there is no way back.
  var beforeName: String? {
    if before[place] == key(front) || isEmpty(front) { return nil }        // (a song that was opened brought it)
    switch before[place] {
    case .builtIn(let n): return model?.engine.map { Said.name($0.soundName(n)) }
    case .mine(let id): return mine(id)?.name
    case nil: return nil
    }
  }
  /// The sound it had before, and with another tap the one it has now.
  func putBack() {
    switch before[place] {
    case .builtIn(let n): choose(n)
    case .mine(let id): if let s = mine(id) { choose(s) }
    case nil: break
    }
  }

  // MARK: a player's two sounds (GlowStage.Second)

  /// It is at its second place.
  func atSecond(_ t: Int) -> Bool { model?.stage?.atSecond[t] ?? false }
  /// It is there, and nothing is in it yet, nor on its way: the next sound that is picked goes there.
  func isEmpty(_ t: Int) -> Bool { atSecond(t) && !(model?.stage?.hasSecond(t) ?? false) }
  /// The player in front goes to one of its places, or to its other one.
  func flip(_ t: Int, toSecond: Bool? = nil) {
    step(to: t)
    stopShowing()
    model?.flip(track: t, toSecond: toSecond)
    read()      // (the knobs are the other sound's now)
    shown = ""
  }
  /// The second place is up, and nothing that is in it can be heard: it is empty, or its sound is on its way or gone.
  private func isSilent(_ t: Int) -> Bool { atSecond(t) && !(model?.stage?.isUp(t) ?? false) }
  /// An empty second place is there to pick a sound for: a player that nobody does that for is at its first again (also
  /// one that came to a letter where it has only one sound).
  private func leaveEmpties() {
    guard let model = model else { return }
    let picks = panel == .sounds || page == .hub || page == .bench && !folded && bench.now.has(.sounds)
    for t in 0..<GlowStage.tracks where isEmpty(t) && !(t == front && picks) && !model.isComingSecond(t) { model.flip(track: t, toSecond: false) }
  }

  /// A sound for the player in front, its knobs where it was made. (The one it has already stays as it is.)
  func choose(_ sound: Int) {
    guard let model = model, key(front) != .builtIn(sound) || isSilent(front) || model.isReturning(front) || model.isLoading(front) else { return }
    letGo()
    remember(.builtIn(sound))
    let second = atSecond(front)
    model.setSound(sound, track: front)
    fresh(front, second)
  }
  func choose(_ sound: GlowPackSound) {
    guard let model = model, key(front) != .mine(sound.id) || isSilent(front) || model.isLoading(front) else { return }
    if atSecond(front), sound.isEffect {
      model.note = "An effect goes in a player’s first place"
      return
    }
    letGo()
    remember(.mine(sound.id))
    model.choose(track: front)
    model.play(sound) { [weak self] t, second in self?.fresh(t, second) }
  }
  /// Its sound with something put into it or taken out: the knobs stay where they are.
  func change(to sound: GlowPackSound) {
    guard let model = model, model.loading == nil else { return }
    letGo()
    model.choose(track: front)
    model.play(sound)
  }
  private func fresh(_ t: Int, _ second: Bool) {
    if t == front { shown = "" }
    // (it came to the place the player is not at now)
    if let engine = model?.engine, second != (model?.stage?.isUp(t) ?? false) {
      for i in 0..<3 { engine.set(second ? GS_TWO_MACRO : GS_MACRO, t | i << 2, 0.5) }
      return keepSoon()
    }
    read()
    // (an arp would hold the punch-ins after the finger, and a kit's page has no switch for it)
    let punches = model?.engine.map { Int($0.get(GS_NOW_SOUND, t)) == GlowEngine.punchIns } ?? false
    turn {
      $0.tracks[t].knobs = [0.5, 0.5, 0.5]
      if punches {
        $0.tracks[t].arp = false
        $0.tracks[t].stays = false
      }
    }
  }

  /// Its sound is on its way: decoded now, or on its way back after a launch.
  func isAway(_ t: Int) -> Bool { model.map { $0.isLoading(t) || $0.isReturning(t) } ?? false }
  /// Its chords are not heard: its sound plays one note at a time, and no arp plays the chord's notes in turn.
  func isSingle(_ t: Int) -> Bool {
    guard let engine = model?.engine, let s = strip(t), !dials.tracks[t].arp else { return false }
    return engine.soundIsMono(s.sound)
  }

  // MARK: the loops

  /// Record is for the one being recorded, else for the player in front.
  var recordTrack: Int { model.map { $0.picture.recording >= 0 ? $0.picture.recording : front } ?? front }
  func record() {
    letGo()
    within(reach: recordTrack)
    model?.record(track: recordTrack)
  }
  func record(_ t: Int) {
    letGo()
    step(to: t)
    within(reach: t)
    model?.record(track: t)
  }

  // MARK: the bench

  /// The bench is changed by a person. What a module that goes away held is let go.
  func setBench(_ how: (inout BenchBook) -> Void) {
    var b = bench
    how(&b)
    guard b != bench else { return }
    quiet()
    if b.on != bench.on { folded = false }
    bench = b
    bench.keep(in: .standard)
    leaveEmpties()
    speak()
  }
  func fold(_ on: Bool) {
    // (with every module on the bench there is nothing to fold them for)
    guard on != folded, !on || bench.now.behind != nil else { return }
    quiet()
    folded = on
    leaveEmpties()
  }
  /// Another screen of it: nothing the last one started plays on.
  func turnBench() { quiet() }

  /// The sounds: on the bench its own list, elsewhere a panel over the page.
  func openSounds() {
    guard page == .bench, bench.now.has(.sounds) else { return panel = .sounds }
    // (they may stand on another screen of it: nothing that is held stays behind)
    quiet()
    folded = false
    benchSeek = .sounds
  }

  /// There is something on the bench to play a player with.
  private func benchPlays(_ t: Int) -> Bool {
    if bench.now.keys, keysTrack == t { return true }
    if t == 0 && benchShown.contains(.leftPad) || t == 2 && benchShown.contains(.rightPad) || benchShown.contains(.sounds) { return true }
    return benchShown.contains(.chords) && !(strip(t)?.kit ?? true)
  }

  /// A take needs something to play on: where nobody sits at the player's seat and the page has nothing to play, the pads
  /// come up.
  private func within(reach t: Int) {
    guard let model = model, model.picture.recording < 0, strip(t)?.instruments.isEmpty ?? true else { return }
    if panel != nil, panel != .sounds { panel = nil }
    if page == .bench {
      if benchPlays(t) { return }
      if t != 3 || glassKeys { page = .stage }
    }
    if page == .effects, punching, punchTrack == t { return }
    // (the extra one has no seat of its own: while a keyboard lies at the keys its sound's page has pads to play it)
    if t == 3 && !glassKeys { if page != .sound && page != .chords { page = .sound } } else if page == .effects || page == .loops || page == .hub { page = .stage }
  }

  /// Undo takes back the last change to the loops, whoever's it was, or calls off what is being laid.
  var canUndo: Bool { model.map { $0.picture.recording >= 0 || $0.picture.canUndo } ?? false }
  func undo() { model?.undo() }
  func take(_ o: LineOffer) {
    switch o {
    case .stay: model?.stay()
    case .undo: model?.undo()
    case .redo: model?.redo()
    }
  }

  /// Whose playing "Keep that" makes a loop of: the player in front, when somebody has just played it, else the one that was
  /// played last.
  var keepTrack: Int {
    let last = model?.live.now.playedLast ?? -1
    return last < 0 || CACurrentMediaTime() - playedAt[front] < 12 ? front : last
  }
  func keep(_ t: Int? = nil) {
    letGo()
    model?.keep(track: t ?? keepTrack)
  }

  /// A finger on one of a player's twelve places. Another loop comes in on the next bar line, or a new one is recorded there
  /// from that line on; again, and it does not. Where its player is, an empty place is recorded.
  func bring(_ t: Int, _ row: Int) {
    guard let model = model else { return }
    let sets = model.picture.sets
    guard t < sets.count else { return }
    switch Parts.place(sets, t, row) {
    case .at:
      if sets[t].queued != nil {
        band.shelf.drop(t)
        model.queue(track: t, slot: row)                 // (what was to come in is called off)
      } else if sets[t].lays || !sets[t].filled(row) {
        return record(t)
      }
      step(to: t)
    case .comes:
      band.shelf.drop(t)
      model.queue(track: t, slot: row)
    case .waits:
      band.shelf.drop(t)
      model.queue(track: t, slot: row)
      go()
    case .free:
      letGo()
      band.shelf.lay(t, row)
      model.queue(track: t, slot: row)
      step(to: t)
      within(reach: t)
    }
    wake()
  }

  /// Every loop of every part goes, and each player is at its first place again.
  func clearLoops() {
    guard let model = model else { return }
    band.shelf.drop()
    model.clearAll()
    for (t, s) in model.picture.sets.enumerated() where s.at > 0 { model.queue(track: t, slot: 0) }
    wake()
  }

  /// (a loop that is brought in is heard: the clock starts if it stood)
  private func go() { if let model = model, !model.picture.playing, model.picture.recording < 0 { model.transport(play: true) } }

  func transport() { if let model = model { model.transport(play: !model.picture.playing) } }

  // MARK: what the light is made from

  private func now() -> [FaceLife.Now] {
    guard let model = model, model.picture.strips.count == GlowStage.tracks else { return [] }
    let live = model.live.now, time = CACurrentMediaTime(), r = model.picture.strips.first { $0.loop.state == .recording }?.track
    let laid = take.laid(records: r != nil, bar: r.map { $0 < live.bars.count ? live.bars[$0] : 0 } ?? 0, clock: time, tempo: dials.tempo)
    return model.picture.strips.map { s in
      let t = s.track
      var n = FaceLife.Now()
      if t < live.loud.count { n.amps = live.loud[t] }
      if t < live.peaks.count { n.peak = Double(live.peaks[t]) }
      n.loop = FaceLife.Loop(state: s.loop.state.face, bars: s.loop.bars, place: t < live.positions.count ? live.positions[t] : 0,
                             laid: t == r ? laid : 0, target: s.loop.closesAt)
      n.running = model.picture.playing
      n.muted = s.muted
      n.calm = UIAccessibility.isReduceMotionEnabled
      return n
    }
  }

  /// The notes of a player that sound, by how strongly their keys and pads shine.
  func sounding(_ t: Int) -> [Int: Double] {
    guard let live = model?.live.now, t < live.loud.count else { return [:] }
    return live.loud[t].mapValues { min(1, Double($0).squareRoot() * 1.3) }
  }

  /// Beats of count-in still to go, and how far into this one it is.
  func counting() -> (count: Int, beat: Double) {
    guard let live = model?.live.now else { return (0, 0) }
    let time = CACurrentMediaTime()
    if live.countIn != countAt.count { countAt = (live.countIn, time) }
    return (live.countIn, min(1, (time - countAt.at) * dials.tempo / 60))
  }

  /// A surface came onto the screen.
  func shows(_ v: LightSurface) {
    surfaces.removeAll { $0.it == nil || $0.it === v }
    surfaces.append(Weak(it: v))
  }
  /// A seat's own surface: "Show me" plays on it.
  func seat(_ t: Int, _ v: FingerSurface) {
    shows(v)
    seats[t] = Weak(it: v)
  }
  /// One that was under another is the seat's own again.
  func seatAgain(_ t: Int, _ v: FingerSurface) { if seats[t]?.it !== v { seats[t] = Weak(it: v) } }
  private func wake() { for s in surfaces { s.it?.wake() } }

  /// The keys on the glass go to where the notes are that somebody plays elsewhere.
  private func followKeys() {
    let t = keysTrack
    // (only for a hand that plays them now: a loop that goes round moves nothing under anybody's fingers)
    guard !(strip(t)?.instruments.isEmpty ?? true), CACurrentMediaTime() - playedAt[t] < 0.5 else { return }
    guard let live = model?.live.now, t < live.sounding.count, let v = seats[1]?.it as? KeySurface, v.fingers.isEmpty, !v.board.tiles.contains(where: { $0.isDrum }) else { return }
    guard let n = live.sounding[t].first, !live.sounding[t].contains(where: { $0 >= v.board.low && $0 <= v.board.high }) else { return }
    let to = Keys.follow(n, low: low, whites: v.board.whites)
    if to != low { low = to }
  }

  /// Nobody sits at the keys: the glass is played there, and it plays the extra one when that stands in front.
  var glassKeys: Bool { strip(1)?.instruments.isEmpty ?? true }
  /// The track the keys on the glass play. ("Show me" plays the extra one on them, whoever sits there.)
  var keysTrack: Int { front == 3 && (glassKeys || shows) ? 3 : 1 }

  // MARK: notes of the app's own

  /// A MIDI message for a player, from a finger on the glass (or the app's own).
  func send(_ status: Int, _ d1: Int, _ d2: Int, track: Int? = nil) {
    let t = track ?? front, from = GlowStage.Seat(rawValue: t).map { GlowStage.surface($0) } ?? GlowEngine.screenSource
    model?.engine?.midi(.screen, from: from, pad: true, status, d1, d2)
  }

  /// A pad on a synth's own face: it comes down with a strike, leans (how far the finger went up, -1 to 1, and how hard a Pencil
  /// presses, 0 to 1), and leaves. Each is on a channel of its own, as MPE has it.
  func facePad(_ note: Int, strike: Int) {
    facePad(up: note)
    guard let ch = (1...15).first(where: { c in !facePads.values.contains { $0.channel == c } }) else { return }
    facePads[note] = (track: front, channel: ch)
    send(0xB0 | ch, 74, 64, track: front)
    send(0xD0 | ch, 0, 0, track: front)
    send(0x90 | ch, note, max(1, min(127, strike)), track: front)
  }
  func facePad(_ note: Int, up lean: Double, press: Double?) {
    guard let h = facePads[note] else { return }
    send(0xB0 | h.channel, 74, 64 + Int((min(1, max(-1, lean)) * 63).rounded()), track: h.track)
    if let p = press { send(0xD0 | h.channel, Int((min(1, max(0, p)) * 127).rounded()), 0, track: h.track) }
  }
  func facePad(up note: Int) {
    guard let h = facePads.removeValue(forKey: note) else { return }
    send(0x80 | h.channel, note, 64, track: h.track)
  }
  func facePadsUp() { for n in Array(facePads.keys) { facePad(up: n) } }
  private var facePads: [Int: (track: Int, channel: Int)] = [:]

  /// Eight notes to try the sound in front with: the scale from the home note; a kit's first eight drums.
  func tryNotes() -> [TryNote] {
    guard let engine = model?.engine else { return [] }
    let look = NoteLook(engine: engine, track: front)
    if look.kit { return (0..<8).map { TryNote(note: NoteLook.drums + $0, home: $0 == 0, name: Said.name(engine.kitPadName(look.sound, pad: $0))) } }
    let from = 48 + look.key, bass = engine.soundCategory(look.sound) == 2 ? -12 : 0
    return look.scale.map { from + bass + $0 }.eight(from + bass).map {
      TryNote(note: $0, home: ($0 - from) % 12 == 0, name: Said.key(engine.keyName($0 % 12)))
    }
  }

  func tries(_ n: TryNote, finger: Int, on: Bool) {
    guard on else { return lift(finger) }
    player.stop()
    strike(finger, [n.note], press: 50, velocity: 92)
  }

  /// The scale that was picked, once up, while nothing else plays.
  func hearScale() {
    scaleRun += 1
    let run = scaleRun
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.08) { [weak self] in self?.climb(0, run) }
  }
  private func climb(_ i: Int, _ run: Int) {
    guard run == scaleRun, let p = model?.picture, !p.playing, p.recording < 0, !(strip(front)?.kit ?? true), !dials.tracks[front].arp else { return }
    let notes = tryNotes()
    guard i < notes.count else { return }
    tries(notes[i], finger: 300, on: true)
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.16) { [weak self] in
      self?.tries(notes[i], finger: 300, on: false)
      self?.climb(i + 1, run)
    }
  }

  /// Notes for the player in front, held until the finger lifts.
  private func strike(_ finger: Int, _ notes: [Int], press: Int, velocity: Int) {
    held.down(finger, notes, track: front, press: press, velocity: velocity) { send($0, $1, $2, track: $3) }
  }
  private func lift(_ finger: Int) {
    strum.stop(finger)
    held.up(finger) { send($0, $1, $2, track: $3) }
  }

  /// Nothing the app's own pads, wheel or finger started sounds on.
  private func letGo() {
    stopTrying()
    facePadsUp()
    pressed = []
    strings.silence()
    strum.stopAll()
    held.allUp { send($0, $1, $2, track: $3) }
  }

  /// A touch, played as its picture was measured.
  func play(_ hand: SoundPictures.Hand) {
    guard model?.picture.recording ?? 0 < 0, let note = tryNotes().first(where: { $0.home })?.note else { return }
    player.play(hand, note: note, kit: strip(front)?.kit ?? false)
    answer?.wake()
  }

  func stopTrying() {
    scaleRun += 1
    player.stop()
  }

  func wheel(_ engine: GlowEngine) -> ChordWheel {
    let look = NoteLook(engine: engine, track: front)
    return ChordWheel(key: look.key, scale: look.scale, shapes: book.tracks[front], hands: book.hands[front], inKey: book.inKey)
  }

  /// The chord touched last is changed, for this player alone. While a finger holds it, it changes as it sounds; else it is
  /// heard for a moment.
  func edit(_ e: ChordEdit) {
    guard let engine = model?.engine, let spot = tuned(wheel(engine)) else { return }
    strings.silence()
    guard book.edit(e, spot, track: front) else { return }
    chosen = spot.place
    book.keep(in: .standard)
    if let now = tuned(wheel(engine)) { hear(now) }
  }

  private func hear(_ spot: ChordWheel.Spot) {
    guard let model = model, let engine = model.engine, way(spot) != .cannot else { return }
    let t = front, d = dials.tracks[t], down = pressed.contains(spot.id), finger = down ? 100 + spot.id : 99
    // (nothing goes into a loop that nobody holds)
    if !down && model.picture.recording == t { return }
    strum.stop(finger)
    ChordWay.bare(on: engine, track: t, d) {
      held.change(finger, to: ChordWay.notes(spot, d), track: t, press: 45, velocity: 88) { send($0, $1, $2, track: $3) }
    }
    guard !down else { return }
    heard?.cancel()
    let w = DispatchWorkItem { [weak self] in self?.lift(99) }
    heard = w
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.8, execute: w)
  }

  /// The piano under the chords, or what else stands there.
  func turnPiano() {
    strings.silence()
    book.piano.toggle()
    book.keep(in: .standard)
  }

  /// The circle, or the chords of the key.
  func turnWheel() {
    letGo()
    chosen = nil
    book.inKey.toggle()
    book.keep(in: .standard)
    speak()
  }

  /// The chord the strings are tuned to: the one touched last, or the key's home.
  func tuned(_ wheel: ChordWheel) -> ChordWheel.Spot? { wheel.spots.first { $0.place == chosen } ?? wheel.spots.first { $0.home } ?? wheel.spots.first }

  /// Why the strings rest: a loop plays a note again through the player's chords, and an arp plays what is held in its own time.
  var stringsRest: String? {
    let laying = model?.picture.recording == front
    if dials.tracks[front].arp { return "Turn the arp off to strum" }
    return laying && dials.tracks[front].chords ? "Turn chords off to record the strings" : nil
  }

  /// A string is plucked, that hard, or the finger has left it (nil).
  func string(_ i: Int, _ velocity: Int?) {
    guard let hard = velocity else { return strings.up(i) }
    guard stringsRest == nil, let engine = model?.engine, let spot = tuned(wheel(engine)) else { return }
    let notes = ChordStrings.notes(spot)
    guard notes.indices.contains(i) else { return }
    strings.lift = { [weak self] in self?.lift(200 + $0) }
    strings.down(i, hard) {
      ChordStrings.play(notes[i], on: engine, track: front, dials.tracks[front]) { strike(200 + i, $0, press: 45, velocity: hard) }
    }
  }

  /// How a chord of the wheel is played by the player in front now.
  func way(_ spot: ChordWheel.Spot) -> ChordWay {
    guard let model = model, let engine = model.engine else { return .cannot }
    return ChordWay.of(spot, track: front, dials.tracks[front], laying: model.picture.recording == front, engine)
  }

  /// A chord of the wheel goes down or comes up.
  func chord(_ spot: ChordWheel.Spot, on: Bool) {
    let finger = 100 + spot.id
    guard on else {
      pressed.remove(spot.id)
      return lift(finger)
    }
    pressed.insert(spot.id)
    if chosen != spot.place {
      strings.silence()
      chosen = spot.place
    }
    guard let engine = model?.engine else { return }
    lift(99)
    let way = self.way(spot), t = front, d = dials.tracks[t]
    way.play(spot, on: engine, track: t, d) { notes in
      let now = way == .notes && !d.arp ? strum.start(finger, notes, strum: d.strum) { [weak self] n in
        ChordStrings.play(n, on: engine, track: t, d) { more in
          guard let self = self else { return }
          self.held.add(finger, more, press: 45, velocity: 88) { self.send($0, $1, $2, track: $3) }
        }
      } : notes
      held.down(finger, now, track: t, press: 45, velocity: 88, bare: way == .notes) { send($0, $1, $2, track: $3) }
    }
  }

  /// The steps the arp of the player in front is at.
  func arpAt() -> [Int] {
    guard let live = model?.live.now, front < live.arps.count else { return [] }
    return live.arps[front]
  }

  // MARK: "Show me"

  /// The app's own finger plays the player in front on its seat, a line for each touch.
  func show() {
    if shows { return stopShowing() }
    guard let model = model, model.picture.recording < 0 else { return }
    panel = nil
    page = .stage
    letGo()
    if model.turned.contains(front) { model.turnOver(front) }      // (it shows the sound on the pad's own pads)
    shows = true
    hit = -1
    showLine = nil
    showAt = CACurrentMediaTime() + 0.25             // (the stage may have to come up first)
    let link = CADisplayLink(target: ShowTicker(self), selector: #selector(ShowTicker.tick))
    link.add(to: .main, forMode: .common)
    showTimer = link
  }

  func stopShowing() {
    guard shows else { return }
    showTimer?.invalidate()
    showTimer = nil
    shows = false
    showLine = nil
    for s in seats.values { (s.it as? FingerSurface)?.show(point: nil, press: 0) }
    speak()
  }

  fileprivate func showStep() {
    let t = CACurrentMediaTime() - showAt, seat = front == 3 ? 1 : front
    guard t >= 0 else { return }
    guard let v = seats[seat]?.it as? FingerSurface, v.window != nil, !v.played else { return stopShowing() }
    func tell(_ big: String, _ small: String) {
      let l = Line(big: big, small: small, tone: .strong)
      if l != showLine {
        showLine = l
        speak()
      }
    }
    if strip(front)?.kit ?? false {
      let punches = strip(front)?.sound == GlowEngine.punchIns
      guard let k = punches ? ShowMe.punches(t) : ShowMe.kit(t) else { return stopShowing() }
      tell(k.big, k.small)
      if hit != k.hit {
        v.show(point: nil, press: 0)
        hit = k.hit
      }
      v.show(point: k.down ? v.drum(k.pad) : nil, press: punches ? 0.3 : 0.55)
      return
    }
    guard let home = v.home(), let s = ShowMe.note(t, right: true) else { return stopShowing() }
    tell(s.big, s.small)
    v.show(point: s.finger.map { CGPoint(x: home.at.x + CGFloat($0.right) * home.step.width, y: home.at.y - CGFloat($0.up) * home.step.height) }, press: CGFloat(s.finger?.press ?? 0))
  }

  // MARK: words

  private func moment() -> StageGuide.Moment {
    var m = StageGuide.Moment()
    m.page = page
    m.panel = panel
    m.front = front
    m.names = names
    m.key = keyWords()
    m.inKey = book.inKey
    m.locked = bench.locked
    if page == .loops, jam.mode != .loops { m.jams = (jam.mode, jam.jams, jam.song.blocks.count) }
    m.shown = shown
    if page == .effects, punching {
      m.punching = true
      if let now = model?.live.now.punches, let on = Punch.spoken(now) {
        let effect = on.pad - Punch.effects
        m.punch = (name: punchNames()[on.pad], does: effect < 0 ? Punch.pads[on.pad].steps[on.step] : Effects.says(dials.slots[effect].kind).lowercased(), all: on.step == 3)
      }
    }
    m.played = played >= LoopTalk.someNotes
    if let model = model {
      m.picture = model.picture
      m.live = model.live.now
      m.lays = band.shelf.lays
      if model.loading != nil { m.loading = model.loadingName }
      m.away = Set((0..<GlowStage.tracks).filter { isAway($0) })
      m.single = Set((0..<GlowStage.tracks).filter { isSingle($0) })
    }
    if !note.text.isEmpty, CACurrentMediaTime() - note.at < 7 { m.note = note.text }
    return m
  }

  func speak() {
    guard ready else { return }
    let m = moment(), l = showLine ?? StageGuide.line(m)
    if l != line { moves.line = l }
    let back = showLine == nil ? StageGuide.offer(m) : nil
    if back != offer { moves.offer = back }
    let s = (0..<GlowStage.tracks).map { StageGuide.state($0, m, chords: dials.tracks[$0].chords, arp: dials.tracks[$0].arp) }
    if s != states { moves.states = s }
  }

  private func left(_ old: StagePage) {
    quiet()
    panel = nil
    leaveEmpties()
    shown = ""
    speak()
  }

  /// Nothing that a page started plays on.
  private func quiet() {
    letGo()
    for card in touched { touch(card: card, nil) }
    speak()
  }

#if DEBUG
  /// A picture of a page was asked for (AtelierModel.shot plays the made-up instruments): "seated-sound-turned" is the sound's page,
  /// "seated-rows-turned" the loops' with more of them, one always on its way.
  private func pose() {
    guard let what = ProcessInfo.processInfo.environment["ATELIER_SHOT"] else { return }
    let words = what.split(separator: "-").map(String.init)
    func after(_ s: Double, _ work: @escaping () -> Void) { DispatchQueue.main.asyncAfter(deadline: .now() + s, execute: work) }
    for w in words {
      switch w {
      case "sound":
        after(3.6) {
          self.step(to: 2)
          self.page = .sound
        }
        after(4.6) { self.turnTrack { $0.knobs[0] = 0.88 } }
      case "chords":
        after(3.6) {
          self.step(to: 1)
          self.page = .chords
          self.turnTrack {
            $0.chords = true
            $0.arp = true
          }
        }
        // (a chord is held, and given another shape under the finger; "key": the same on the chords of the key)
        after(4.6) {
          if words.contains("key") {
            self.turnWheel()
            self.turnTrack { $0.arp = false }
          }
          guard let engine = self.model?.engine, let s = self.wheel(engine).spots.first(where: { $0.fits && !$0.home && $0.kind == .major }) else { return }
          self.chord(s, on: true)
          self.edit(words.contains("piano") ? .shape(.minorSeven) : .shape(.sus4))
          if words.contains("piano") {
            self.edit(.turn)
            if !self.book.piano { self.turnPiano() }
          } else if words.contains("key") { for i in 0..<5 { after(0.6 + 0.06 * Double(i)) { self.string(i, 96) } } }
        }
      case "press":
        // (a finger leans on each of the three surfaces)
        after(4.2) { for s in self.seats.values { if let v = s.it as? FingerSurface, let at = v.home()?.at ?? v.drum(5) { v.show(point: at, press: 0.75) } } }
      case "chordpad":
        // (it is on the left; a chord on the keys is altered, one string plucked, and HOLD is on)
        after(3.6) { self.model?.turnOver(0) }
        after(4.4) {
          guard let q = self.model?.quads else { return }
          self.send(0x91, 60, 100, track: 1)
          q.finger(.down, 1, x: 400, y: 400, z: 0.5)
          q.finger(.moved, 1, x: 400, y: 700, z: 0.5)
          q.finger(.down, 2, x: 1550, y: 1500, z: 0.5)
          q.finger(.down, 3, x: 1000, y: 1000, z: 0.5)
          q.turn = 1
        }
      case "effects":
        after(3.6) {
          self.page = .effects
          self.turn {
            $0.slots[3].stays = true
            $0.slots[2].stays = true
          }
        }
      case "punch":
        // (two of them are held: one that plays, and an effect on top of it)
        after(3.6) {
          self.page = .effects
          self.punching = true
        }
        after(4.6) {
          self.punch(9, 0.6)
          self.punch(13, 0.3)
        }
      case "punchpad":
        // (they are the right pad's; on the glass when nobody sits there)
        after(3.6) { self.givePunches(to: 2) }
        after(4.6) { self.punch(6, 0.6, track: 2) }
      case "loops": after(3.6) { self.page = .loops }
      case "bench", "benchchords", "benchloops", "benchshape", "benchfingers":
        after(3.6) {
          self.page = .bench
          if w != "bench" { self.setBench { $0.choose(String(w.dropFirst(5))) } }
          self.turnTrack {
            $0.chords = true
            $0.arp = true
          }
          self.turn { $0.slots[2].stays = true }
        }
        after(5) {
          guard let engine = self.model?.engine, let s = self.wheel(engine).spots.first(where: { $0.home }) else { return }
          self.chord(s, on: true)
        }
      case "drums", "loopbox", "effectbox":
        // (a module that no ready setup begins with, first on the bench; the drums need a kit in front)
        after(4.4) {
          if w == "drums" { self.step(to: 0) }
          self.setBench { $0.change { $0.put(w == "drums" ? .drums : w == "loopbox" ? .loops : .effects, at: 0) } }
        }
      case "fold": after(4.4) { self.fold(true) }
      case "rows":
        // (more loops, kept of what is played, and always one of them on its way)
        after(3.6) { self.page = .loops }
        for (i, one) in [(1, [60, 64, 67]), (2, [43, 46]), (1, [72, 67, 64]), (2, [36, 48])].enumerated() {
          after(4.6 + 1.2 * Double(i)) {
            for (k, n) in one.1.enumerated() {
              self.send(0x90 | (1 + k), n, 96, track: one.0)
              after(0.1 + 0.2 * Double(k)) { self.send(0x80 | (1 + k), n, 64, track: one.0) }
            }
            after(0.9) { self.model?.keep(track: one.0) }
          }
        }
        func round(_ row: Int) {
          bring(1, row)
          after(2.4) { round(1 - row) }
        }
        after(10) { round(1) }
      case "jams", "build", "blend", "openjam", "perform":
        // (three jams, one with nobody on the keys and one without the right pad, and a song of them)
        after(3.6) { self.page = .loops }
        after(9) { self.model?.stage?.newLetter(1) }
        after(11.8) {
          self.model?.clear(track: 1, slot: 1)
          self.model?.stage?.newLetter(2)
        }
        after(14.6) {
          self.model?.clear(track: 2, slot: 2)
          guard w != "jams" else { return }
          var ids: [Int] = []
          self.jam.change { s in
            for l in [0, 0, 1, 1, 2, 0, 1, 0] { if let id = s.add(l, self.jam.jams) { ids.append(id) } }
            guard ids.count == 8 else { return }
            s.set(ids[1], blend: .echo, beats: 4)
            s.set(ids[3], blend: .riser, beats: 8)
            s.set(ids[6], blend: .hand)
            s.set(ids[5], player: 2, from: 1)
            s.change(ids[2]) { $0.effect = .muffle }
            s.change(ids[4]) { ($0.effect, $0.slope) = (.gate, .rises) }
          }
          self.jam.mode = w == "perform" ? .perform : .build
          guard ids.count == 8 else { return }
          switch w {
          case "build": self.jam.pick(.block(ids[5]))
          case "blend": self.jam.pick(.joint(ids[3]))
          case "openjam": self.jam.opened = 1
          default: self.jam.tap(1, 0)
          }
          if w == "perform" { after(1) { self.jam.finger(CGPoint(x: 0.4, y: 0.5)) } } else { self.jam.play(from: 0) }
        }
      case "hub":
        // (a module on two of the players, and the page that lists them all)
        after(3.6) {
          if let s = GlowLibrary.instruments.last?.sounds.first { self.choose(s) }
          self.page = .hub
        }
      case "chains", "chained":
        // (effects in the chains of the player in front and of everything, one of them off)
        after(3.6) {
          let all = GlowLibrary.instruments.compactMap { $0.sounds.first }.filter { $0.isEffect }
          self.chains = EffectChains()
          for s in all.prefix(3) { self.add(effect: s.id, to: self.front) }
          if let s = all.last { self.add(effect: s.id, to: EffectChains.everything) }
          self.change { $0.pass(self.front * EffectChains.long + 1, true) }
          self.page = .hub
          if w == "chained" { self.open(place: self.front * EffectChains.long) }
        }
      case "cables":
        // (the back of a module that a player has, with two cables in it)
        after(3.6) {
          guard let s = GlowLibrary.instruments.lazy.compactMap({ $0.sounds.first }).first(where: { !$0.isEffect && $0.instrument?.of.face != nil }) else { return }
          self.choose(s)
          after(1.4) {
            guard let s = self.synth(self.front) else { return }
            let rows = s.of.rows.filter { !$0.steps }.prefix(2).map { $0.key }, all: [Cables.From] = [.wave(.sine, 4), .player(self.front, .press)]
            self.cable { c in for (f, r) in zip(all, rows) { c.put(Cables.One(from: f, to: .player(self.front), module: s.of.id, row: r, depth: 0.4)) } }
            self.page = .hub          // (a face opens over the Modules page or the Bench)
            self.synthFace = true
            self.faceBack = true
          }
        }
      case "steer", "steers":
        // (the left pad steers a module's knobs, and a finger has slid on it: held, so that it is seen; and where they are chosen)
        after(3.6) {
          let t = GlowStage.Seat.left.rawValue
          guard let model = self.model, let s = GlowLibrary.instruments.lazy.compactMap({ $0.sounds.first }).first(where: { !$0.isEffect && $0.instrument?.of.face != nil }) else { return }
          self.step(to: t)
          self.choose(s)
          self.puts(steer: true, behind: t)
          after(1.4) {
            guard let s = self.synth(t) else { return }
            let ways: [(Cables.Push, Double)] = [(.across, 0.45), (.across, -0.5), (.up, 0.5), (.up, 0.35), (.press, 0.6)]
            self.cable { c in for ((p, d), r) in zip(ways, s.of.rows.filter { !$0.steps }) { c.put(Cables.One(from: .steer(t, p), to: .player(t), module: s.of.id, row: r.key, depth: d)) } }
            model.steers[t].hold = true
            model.steers[t].finger(.down, 200, x: 800, y: 1200, z: 0.3)
            model.steers[t].finger(.moved, 200, x: 1500, y: 600, z: 0.3)
            if w == "steers" { self.panel = .steer(t) }
          }
        }
      case "sounds", "found": after(3.6) { self.panel = .sounds }
      case "module":
        // (a sound of a module that is built in: a debug build has the example)
        after(3.6) { if let s = GlowLibrary.instruments.first?.sounds.first { self.choose(s) } }
        after(5) { self.panel = .sounds }
      case "face": synthFace = true
      case "synth":
        // (its knobs on the bench)
        after(3.6) {
          self.page = .bench
          self.setBench { $0.change { $0.put(.synth, at: 1) } }
          if let s = GlowLibrary.instruments.first?.sounds.first { self.choose(s) }
        }
        after(5) { if let s = self.synth(self.front) { self.turn(s, 0, to: s.of.rows[0].max) } }
      case "layouts":
        after(3.6) {
          self.step(to: 2)
          self.panel = .layouts(.right)
        }
      case "song": after(3.6) { self.panel = .song }
      case "songs": after(3.6) { self.panel = .songs }
      case "instruments": after(3.6) { self.panel = .instruments }
      default: break
      }
    }
  }
#endif
}

extension StageDesk: SongHome {
  var songNow: SongBody? {
    guard ready, let stage = model?.stageNow else { return nil }
    var d = keptDials
    for t in model?.freshSoon ?? [] { d.tracks[t].knobs = [0.5, 0.5, 0.5] }
    return SongBody(stage: stage, dials: d, book: book, turned: synthKnobs, jams: model?.soon(jam.book) ?? jam.book, chains: chains, cables: cables, steers: model?.steering.sorted() ?? [])
  }
  func songNew() -> SongBody? {
    guard ready, let stage = model?.stageNew else { return nil }
    var d = new
    // (how loud this iPad is, and when the click sounds, are the player's, not the song's)
    (d.volume, d.click) = (dials.volume, dials.click)
    return SongBody(stage: stage, dials: d, book: ChordBook())
  }
  var recordsLoop: Bool { (model?.picture.recording ?? -1) >= 0 }
  func songLeaves() {
    stopShowing()
    quiet()
    if let takes = model?.takes, takes.going { takes.end() }
  }
  func keepLoops(_ done: @escaping (Data?) -> Void) { if let model = model { model.keepLoops(done) } else { done(nil) } }
  var loopsKept: Data? { model?.loopsKept }
  func wear(loops: Data, old: Data?, _ next: @escaping () -> SongBody, _ done: @escaping (Bool) -> Void) {
    guard let model = model else { return done(false) }
    var body: SongBody?
    model.wear(loops: loops, old: old, {
      let b = next()
      body = b
      return b.stage
    }) { [weak self] ok in
      if ok, let b = body { self?.wear(b) }
      done(ok)
    }
  }
  func say(_ words: String) { model?.note = words }
}

private extension Array where Element == Int {
  /// A scale's first notes up to its octave: eight of them, more of the next octave where the scale is short.
  func eight(_ home: Int) -> [Int] {
    guard !isEmpty else { return [home] }
    return (0..<8).map { self[$0 % count] + 12 * ($0 / count) }
  }
}

/// The display link holds its target strongly: this holds the desk weakly.
private final class ShowTicker: NSObject {
  weak var desk: StageDesk?
  init(_ desk: StageDesk) { self.desk = desk }
  @objc func tick(_ link: CADisplayLink) {
    if let desk = desk { desk.showStep() } else { link.invalidate() }
  }
}
