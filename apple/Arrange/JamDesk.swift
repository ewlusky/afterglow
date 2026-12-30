// ATELIER – what stands between the jams' pages and the engine: the arrangement with its way back, what is picked, what a
// finger bends, and what is kept of it all.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

final class JamDesk: ObservableObject {
  /// What the look into one block, or into the joint after it, is about.
  enum Picked: Equatable {
    case block(Int), joint(Int)
    var id: Int {
      switch self {
      case .block(let id), .joint(let id): return id
      }
    }
  }

  @Published var mode = JamMode.loops {
    didSet {
      guard mode != oldValue else { return }
      if mode != .perform { letGo() }
      desk?.speak()
    }
  }
  @Published private(set) var song = Arrangement()
  @Published private(set) var canUndo = false
  @Published var picked: Picked?
  /// The jam whose mix is open.
  @Published var opened: Int?
  /// The players that stay where they are when the rest is mixed up.
  @Published var held: Set<Int> = []
  @Published var leaves = Perform.Leaves.springs { didSet { if leaves != oldValue { straighten() } } }
  /// Where the bend is, -1 ... 1 across and 0 ... 1 up; nil: nothing bends.
  @Published private(set) var bent: CGPoint?
  @Published private(set) var keeps = JamTake.State.off
  /// What came of something, for a few seconds.
  @Published private(set) var said = ""

  private weak var model: AtelierModel?
  private weak var desk: StageDesk?
  private var writer: GlowArrangement?
  private var past = ArrangePast()
  private var take = JamTake()
  private var loop = Perform.Loop()
  private var touched = false
  /// The place of the block that played last: what goes on when the hands give it back.
  private var last: Int?
  private var looked = 0.0
  private var stored = JamBook()
  private var saying: DispatchWorkItem?

  private var stage: GlowStage? { model?.stage }
  var jams: Jams { Jams(model?.picture.sets ?? []) }
  private var letters: GlowLetters { model?.live.now.letters ?? GlowLetters() }
  private var at: [Int] { (model?.picture.sets ?? []).map { $0.at } }

  // MARK: a song's

  func begin(_ model: AtelierModel, _ desk: StageDesk) {
    (self.model, self.desk) = (model, desk)
    guard let stage = model.stage else { return }
    writer = GlowArrangement(engine: stage.engine)
    wear(JamBook.kept(in: .standard))
  }

  /// What the open song has of its jams.
  var book: JamBook { JamBook(arrangement: song, sounds: stage.map { $0.jams.kept($0) }) }

  /// Another song's, after its loops, its players and their settings.
  func wear(_ book: JamBook?) {
    guard let stage = stage else { return }
    letGo()
    stage.jams.wear(book?.sounds, stage)
    past = ArrangePast()
    canUndo = false
    (picked, opened, last) = (nil, nil, nil)
    song = book?.arrangement ?? Arrangement()
    send()
    model?.fetchJams()
    keep()
  }

  func keep() {
    let now = book
    guard now != stored else { return }
    stored = now
    now.keep(in: .standard)
  }

  private func send() {
    writer?.write(song.blocks.map { $0.engine })
    stage?.round(song.round)
  }

  // MARK: with every picture

  func follow() {
    guard let model = model else { return }
    let l = letters
    if let i = song.place(l.block), l.song { last = i }
    if keeps != .off {
      // (the clock stands: what was kept until then is all of it)
      if model.picture.playing { take.follow(l, at: at, jams, song: l.song ? song.block(l.block) : nil) } else { endTake() }
      if take.state != keeps { keeps = take.state }
    }
    if let p = loop.at(l.clock), !touched { bend(to: p.x, p.y) }
    let time = CACurrentMediaTime()
    if time - looked > 2 {
      looked = time
      keep()
    }
  }

  private func say(_ words: String) {
    said = words
    saying?.cancel()
    let w = DispatchWorkItem { [weak self] in self?.said = "" }
    saying = w
    DispatchQueue.main.asyncAfter(deadline: .now() + 6, execute: w)
  }

  // MARK: building

  /// A change to the arrangement: heard at once, also in the block that plays. `run`: a finger that goes on doing the same is one change.
  func change(run: String = "", _ how: (inout Arrangement) -> Void) {
    var new = song
    how(&new)
    guard new != song else { return }
    past.mark(song, run: run)
    song = new
    canUndo = past.any
    if let p = picked, song.place(p.id) == nil { picked = nil }
    send()
  }
  func undo() {
    guard let was = past.back() else { return }
    song = was
    canUndo = past.any
    if let p = picked, song.place(p.id) == nil { picked = nil }
    send()
  }
  func add(_ letter: Int, at place: Int? = nil) {
    if song.full { return say("A song has room for \(GlowLetters.blocks) blocks.") }
    change { $0.add(letter, jams, at: place) }
  }
  /// Something a finger carried was let go before a place.
  func drop(_ words: [String], at place: Int) -> Bool {
    guard let what = words.first.flatMap(Arranging.Carried.init) else { return false }
    switch what {
    case .jam(let l): add(l, at: place)
    case .block(let id): change { $0.move(id, to: place) }
    }
    return true
  }
  func throwOut(_ words: [String]) -> Bool {
    guard case .block(let id)? = words.first.flatMap(Arranging.Carried.init) else { return false }
    change { $0.remove(id) }
    return true
  }
  func pick(_ p: Picked) { picked = picked == p ? nil : p }

  /// The arrangement plays from a block.
  func play(from place: Int = 0) {
    guard song.blocks.indices.contains(place), quietHands() else { return }
    stage?.play(block: place)
  }
  /// The end of a block, and how it goes into the next.
  func hear(_ id: Int) {
    guard let i = song.place(id), quietHands() else { return }
    let b = song.blocks[i]
    stage?.play(block: i, before: min(b.beats, b.blendLength + 4))
  }
  /// A block comes next, or, when nothing plays, now.
  func jump(_ place: Int) { if quietHands() { stage?.jump(to: place) } }
  func stop() { model?.transport(play: false) }
  /// (nothing of it plays over a loop that is being recorded)
  private func quietHands() -> Bool {
    guard let model = model, model.picture.recording < 0 else {
      say("Close the loop you are recording first.")
      return false
    }
    straighten()
    return true
  }

  // MARK: playing by hand

  private var runs: Bool { model?.picture.playing ?? false }

  func line(_ beats: Int) { stage?.line(beats) }
  func whole(_ letter: Int) {
    guard let desk = desk else { return }
    desk.bring(letter: letter)
  }
  /// A player goes to a jam, or out when it plays that one; what was asked for is called off.
  func tap(_ t: Int, _ letter: Int) {
    guard let model = model, let stage = stage else { return }
    let sets = model.picture.sets, l = letters
    guard t < sets.count else { return }
    let clip = Perform.clip(l, jams, t, letter, at: sets[t].at, queued: sets[t].queued, runs: runs)
    guard runs else {
      guard model.picture.recording < 0, clip != .none else { return }
      stage.bring(track: t, letter: letter, alone: true)
      model.transport(play: true)
      return
    }
    switch clip {
    case .none: break
    case .plays: stage.out(track: t)
    case .rests: stage.bring(track: t, letter: letter)
    case .goes: stage.bring(track: t, letter: sets[t].at)
    case .comes: if l.out.contains(t) { stage.out(track: t) } else { stage.bring(track: t, letter: sets[t].at) }
    }
  }
  func shuffle() {
    guard let model = model, let stage = stage, model.picture.recording < 0 else { return }
    let to = Perform.shuffle(jams, at: runs ? at : [-1, -1, -1, -1], held: held) { Int.random(in: 0..<$0) }, stood = !runs
    var first = stood
    for (t, l) in to.enumerated() {
      guard let l = l else { continue }
      stage.bring(track: t, letter: l, alone: first)
      first = false
    }
    if stood, to.contains(where: { $0 != nil }) { model.transport(play: true) }
  }
  func hold(_ t: Int) { held.formSymmetricDifference([t]) }
  func loud(_ v: Double, _ t: Int) { stage?.loud(v, track: t) }
  /// Back to the arrangement, where it goes on from.
  func back() { if !song.blocks.isEmpty { stage?.back(to: ((last ?? -1) + 1) % song.blocks.count) } }

  // MARK: the bend

  func finger(_ p: CGPoint?) {
    let l = letters
    guard let p = p else {
      guard touched else { return }
      touched = false
      switch leaves {
      case .springs: straighten()
      case .stays: break
      case .repeats: if !loop.up(l.clock) { straighten() }
      }
      return
    }
    let x = max(-1, min(1, Double(p.x))), y = max(0, min(1, Double(p.y)))
    if touched { loop.moved(l.clock, x, y) } else { loop.down(l.clock, x, y) }
    touched = true
    bend(to: x, y)
  }
  private func bend(to x: Double, _ y: Double) {
    let p = CGPoint(x: x, y: y)
    guard p != bent else { return }
    bent = p
    stage?.bend((x, y))
    take.bend((x, y))
  }
  /// Nothing bends any more.
  func straighten() {
    loop = Perform.Loop()
    touched = false
    guard bent != nil else { return }
    bent = nil
    stage?.bend(nil)
    take.bend(nil)
  }
  /// A finger on one of the punch-ins (StageDesk.punch).
  func padded(_ pad: Int, _ lean: Double?) { take.pad(pad, lean) }
  private func letGo() {
    straighten()
    if keeps != .off { endTake() }
  }

  // MARK: keeping what is played

  func keepWhatIPlay() {
    guard keeps == .off else { return endTake() }
    guard runs, letters.beats > 0 else { return say("Bring something in first, then keep it.") }
    take.begin(letters)
    keeps = take.state
  }
  private func endTake() {
    let new = take.end(jams)
    keeps = .off
    guard !new.isEmpty else { return say("Nothing was playing, so nothing was kept.") }
    var ids: [Int] = []
    change { ids = $0.add(new) }
    guard let first = ids.first else { return say("A song has room for \(GlowLetters.blocks) blocks.") }
    picked = .block(first)
    say(ids.count == 1 ? "Kept as a new block at the end of the song." : "Kept as \(ids.count) new blocks at the end of the song.")
  }

  // MARK: a jam's own mix

  /// What a player's loop in a jam looks like: how loud it is along the way. Empty: nobody has heard it since the app started.
  func ring(_ t: Int, _ letter: Int) -> [Double] {
    guard let desk = desk else { return [] }
    if at.indices.contains(t), at[t] == letter { return desk.band.faces[t].ear.levels }
    return desk.band.shelf.drawn[t][letter]?.map { $0.level } ?? []
  }
  func name(_ t: Int, _ letter: Int) -> String {
    guard let model = model, let stage = stage, let s = stage.jams.sound(t, in: letter, stage) else { return "" }
    if !s.pack.isEmpty, let mine = desk?.mine(s.pack) { return mine.name }
    return Said.name(stage.engine.soundName(s.number))
  }
  func level(_ t: Int, _ letter: Int) -> Double { stage.flatMap { $0.jams.level(t, in: letter, $0) } ?? 0.8 }
  func level(_ v: Double, _ t: Int, _ letter: Int) {
    guard let stage = stage else { return }
    stage.jams.set(level: v, t, in: letter, stage)
    objectWillChange.send()
  }
}

// MARK: what the page asks of the desk

extension AtelierModel {
  var letters: GlowLetters { picture.letters }
}

extension StageDesk {
  /// (a letter that is asked for is heard: the clock starts if it stood)
  private func heard() { if let model = model, !model.picture.playing, model.picture.recording < 0 { model.transport(play: true) } }

  func bring(letter: Int) {
    guard let model = model else { return }
    let tap = Arranging.tap(model.letters, letter)
    band.shelf.drop()
    model.stage?.bring(letter: letter, atEnd: tap.atEnd)
    if !tap.off { heard() }
  }
  func bringAtEnd(letter: Int) {
    band.shelf.drop()
    model?.stage?.bring(letter: letter, atEnd: true)
    heard()
  }
  func begin(letter: Int, empty: Bool) {
    band.shelf.drop()
    model?.stage?.newLetter(letter, empty: empty)
    if !empty { heard() }
  }
}
