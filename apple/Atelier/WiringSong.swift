// ATELIER for the iPad – a saved song on the wiring table, and the table written back into the song (Wiring.swift has the
// rules, SongBody.swift the song).
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
//
// The table is another face of what a song keeps already: each player's one or two sounds (the stage), a row of effects
// for each player and one for everything (Chains.swift), and what moves which knob (Cables.swift). So a song from before
// there was a table opens on it, and what the table does not show (levels, knobs, loops, which knob a cable turns and
// how far) stays as it was.
//
// On the table a thing's type is a word: a seat's for an instrument, a sound's id for a sound (or "own/12" for one of
// the engine's own), and for an effect the key its knobs are kept by ("fx/7/" and its sound's id), so that an effect
// that is moved is still the same one; an effect that is new on the table has its sound's id alone.
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/WiringSongTests.swift).

import Foundation
import GlowKit

extension Wiring {
  /// The word of a player's sound: a pack's or a module's by its id, one of the engine's own by its number.
  static func word(sound: Int, pack: String) -> String { pack.isEmpty ? "own/\(sound)" : pack }
  /// And back; nil: it is no sound's word.
  static func sound(of word: String) -> (sound: Int, pack: String)? {
    guard word.hasPrefix("own/") else { return word.isEmpty || word.hasPrefix("fx/") ? nil : (-1, word) }
    return Int(word.dropFirst(4)).flatMap { $0 >= 0 ? ($0, "") : nil }
  }
  /// An effect's word: the tag it has in the song (nil: it is new on the table), and its sound's id.
  static func effect(of word: String) -> (tag: Int?, sound: String) { EffectChains.One.read(key: word).map { ($0.tag, $0.sound) } ?? (nil, word) }
  /// The module a sound or an effect is of ("/module/<its id>/<the sound's name>", Kit/GlowLibrary.swift
  /// `GlowPackSound.ofModule`); nil: it is no module's.
  static func module(of word: String) -> String? {
    let id = effect(of: word).sound, before = "/module/"
    guard id.hasPrefix(before) else { return nil }
    let rest = id.dropFirst(before.count)
    return rest.firstIndex(of: "/").map { String(rest[..<$0]) }
  }
}

extension Wiring {
  /// What a song keeps of its wiring table besides what it says itself (who plays what, the rows, the cables): the table
  /// as the hands left it, with what waits on it and each fiber between the two things it was pulled between, and where
  /// each thing lies, by its id (its middle, in the table's own points). A place that is none, and the place of a thing
  /// that is not on the table, are not kept: what is kept can always be written.
  struct Kept: Codable, Equatable {
    let table: Wiring
    let lies: [String: Tabletop.Point]

    init(table: Wiring, lies: [String: Tabletop.Point]) {
      self.table = table
      self.lies = lies.filter { table.things[$0.key] != nil && $0.value.real }
    }
    private enum CodingKeys: String, CodingKey { case table, lies }
    init(from decoder: Decoder) throws {
      let c = try decoder.container(keyedBy: CodingKeys.self)
      self.init(table: try c.decode(Wiring.self, forKey: .table), lies: try c.decode([String: Tabletop.Point].self, forKey: .lies))
    }
  }
}

extension Wiring.Kept {
  private static let name = "desk.wiring.v1"
  /// What the open song keeps of its table, for the next start of the app (as the desk keeps its rows and its cables);
  /// nil: it keeps none.
  static func kept(in store: UserDefaults) -> Wiring.Kept? { store.data(forKey: name).flatMap { try? JSONDecoder().decode(Wiring.Kept.self, from: $0) } }
  static func keep(_ table: Wiring.Kept?, in store: UserDefaults) {
    guard let table = table, let data = try? JSONEncoder().encode(table) else { return store.removeObject(forKey: name) }
    store.set(data, forKey: name)
  }
}

extension Wiring.Song {
  /// What a saved song has for the table. `seats`: the type of the instrument at each player; nil: nobody sits there, and
  /// that player is not on the table (its sounds, its row and its cables stay in the song as they are).
  ///
  /// A cable is a move when both its ends are on the table: from a player or from the pad it steers with, it is that
  /// instrument's; from what a module gives, that module's. Several cables between the same two are one move. A cable
  /// from a wave, from the pads that sit nowhere, or into a module that is not there now (it waits) is none.
  init(_ body: SongBody, seats: [String?]) {
    var at: [Int: Int] = [:]
    for t in 0..<GlowStage.tracks where seats.indices.contains(t) && seats[t] != nil && body.stage.sounds.indices.contains(t) {
      var sounds = [Wiring.word(sound: body.stage.sounds[t], pack: body.stage.packs.indices.contains(t) ? body.stage.packs[t] : "")]
      if let all = body.stage.seconds, all.indices.contains(t), let second = all[t] {
        // (the same sound in both places is one thing on the table)
        let word = Wiring.word(sound: second.sound, pack: second.pack)
        if word != sounds[0] { sounds.append(word) }
      }
      at[t] = players.count
      players.append(Player(instrument: seats[t]!, sounds: sounds, effects: body.chains.inChain(t).compactMap { $0?.key }))
    }
    everything = body.chains.inChain(EffectChains.everything).compactMap { $0?.key }
    for c in body.cables.all {
      guard let move = move(of: c, at), !moves.contains(move) else { continue }
      moves.append(move)
    }
  }

  /// Where a module stands that a cable names; nil: it is not on the table, or another module is there now.
  private func place(_ end: Cables.End, _ module: String, _ at: [Int: Int]) -> Place? {
    switch end {
    case .player(let t):
      guard let i = at[t], let word = players[i].sounds.first(where: { Wiring.module(of: $0) == module }) else { return nil }
      return .sound(player: i, word)
    case .effect(let tag):
      func has(_ word: String) -> Bool { Wiring.effect(of: word).tag == tag && Wiring.module(of: word) == module }
      if let n = everything.firstIndex(where: has) { return .everything(n) }
      for (i, p) in players.enumerated() { if let n = p.effects.firstIndex(where: has) { return .effect(player: i, n) } }
      return nil
    }
  }
  /// The move a cable is part of; nil: it is none.
  fileprivate func move(of c: Cables.One, _ at: [Int: Int]) -> Move? {
    guard let to = place(c.to, c.module, at) else { return nil }
    let from: Place?
    switch c.from {
    case .player(let t, _): from = at[t].map { .player($0) }
    case .steer(let hand, _): from = at[hand].map { .player($0) }
    case .wave: from = nil
    case .out(let end, let module, _): from = place(end, module, at)
    }
    guard let f = from, !Wiring.Song.same(f, to) else { return nil }
    return Move(from: f, to: to)
  }
  /// The players of a song by their places here.
  fileprivate static func tracks(_ body: SongBody, seats: [String?]) -> [Int: Int] {
    var at: [Int: Int] = [:]
    for t in 0..<GlowStage.tracks where seats.indices.contains(t) && seats[t] != nil && body.stage.sounds.indices.contains(t) { at[t] = at.count }
    return at
  }
  /// (a sound is one thing on the table, whoever of its players a place names)
  fileprivate static func same(_ a: Place, _ b: Place) -> Bool {
    if case .sound(_, let x) = a, case .sound(_, let y) = b { return x == y }
    return a == b
  }
  /// A place with its player by the number of its track, so that two songs with other players can be held together;
  /// nil: nobody sits there.
  fileprivate func tracked(_ p: Place, _ seats: [String?]) -> Place? {
    func track(_ i: Int) -> Int? { players.indices.contains(i) ? seats.firstIndex(of: players[i].instrument) : nil }
    switch p {
    case .player(let i): return track(i).map { .player($0) }
    case .sound(let i, let word): return track(i).map { .sound(player: $0, word) }
    case .effect(let i, let n): return track(i).map { .effect(player: $0, n) }
    case .everything: return p
    }
  }

  /// The cables of a song that each move stands for, by their places in `cables.all`: a thin fiber with a count, and what
  /// a thing shows of them when it is opened.
  static func bundles(_ body: SongBody, seats: [String?]) -> [(move: Move, cables: [Int])] {
    let song = Wiring.Song(body, seats: seats), at = tracks(body, seats: seats)
    var found: [(move: Move, cables: [Int])] = song.moves.map { ($0, []) }
    for (i, c) in body.cables.all.enumerated() {
      guard let m = song.move(of: c, at), let n = found.firstIndex(where: { $0.move == m }) else { continue }
      found[n].cables.append(i)
    }
    return found
  }

  /// What a table asks of the stage: it holds the notes and the loops, so who plays what is its to change.
  struct Asked: Equatable {
    /// The players whose sounds are others now, with their sounds' words, the first first. None: the engine has no
    /// player without a sound yet, so the song keeps what that player had, and whoever applies this lets it be silent.
    var sounds: [Int: [String]] = [:]
  }

  /// The saved song with what the table has now: the rows that are others than they were (an effect that was moved keeps
  /// its tag, its knobs and whether it is passed by; one that is gone takes its cables along), and without the cables
  /// whose fiber was pulled out. Players that are not on the table, and everything the table does not show, stay as they
  /// were. What comes back is what the stage has to be asked; nil, and nothing is changed: the table does not fit a song
  /// (a row of more than four, a player with more than two sounds, or an instrument nobody sits at).
  @discardableResult
  func write(into body: inout SongBody, seats: [String?]) -> Asked? {
    let was = Wiring.Song(body, seats: seats)
    var asked = Asked(), rows: [Int: [String]] = [:]
    for p in players {
      guard let t = seats.firstIndex(of: p.instrument), t < GlowStage.tracks, p.sounds.count <= Wiring.places, p.sounds.allSatisfy({ Wiring.sound(of: $0) != nil }) else { return nil }
      let old = was.players.first { $0.instrument == p.instrument }
      if p.sounds != old?.sounds { asked.sounds[t] = p.sounds }
      if p.effects != old?.effects { rows[t] = p.effects }
    }
    if everything != was.everything { rows[EffectChains.everything] = everything }
    var chains = body.chains
    guard chains.stand(rows) else { return nil }
    body.chains = chains
    body.cables.stay(with: chains)
    // A cable whose two ends are on the table and have no fiber between them: its fiber was pulled out.
    for c in cabled(body, seats: seats).reversed() where c.moves.isEmpty { body.cables.pull(c.cable) }
    return asked
  }

  /// The cables of a song that go between two things of this table, by their places in `cables.all`, each with the
  /// moves of the table it is part of (their places in `moves`; none: the table has no fiber for it). (Places by
  /// their tracks: the song has every player somebody sits at, the table may have fewer.)
  fileprivate func cabled(_ body: SongBody, seats: [String?]) -> [(cable: Int, moves: [Int])] {
    let now = Wiring.Song(body, seats: seats), at = Wiring.Song.tracks(body, seats: seats)
    let mine = moves.map { m in tracked(m.from, seats).flatMap { f in tracked(m.to, seats).map { (from: f, to: $0) } } }
    let here = Set(players.compactMap { seats.firstIndex(of: $0.instrument) })
    func sounds(_ track: Int) -> [String] { players.first { seats.firstIndex(of: $0.instrument) == track }?.sounds ?? [] }
    func onTable(_ p: Place) -> Bool {
      switch p {
      case .player(let t), .effect(let t, _): return here.contains(t)
      case .sound(_, let word): return players.contains { $0.sounds.contains(word) }
      case .everything: return true
      }
    }
    return body.cables.all.indices.compactMap { i in
      guard let m = now.move(of: body.cables.all[i], at), let from = now.tracked(m.from, seats), let to = now.tracked(m.to, seats), onTable(from), onTable(to) else { return nil }
      return (cable: i, moves: mine.indices.filter { k in
        guard let n = mine[k], Wiring.Song.same(n.from, from) else { return false }
        if Wiring.Song.same(n.to, to) { return true }
        // (an instrument that steers what another plays: all of that player's sounds)
        if case .player(let t) = n.to, case .sound(_, let word) = to { return sounds(t).contains(word) }
        return false
      })
    }
  }
}

extension Wiring.Song.Asked {
  /// One thing the stage does for a player, so that it has the sounds the table asked for.
  enum Step: Equatable {
    /// This sound in its first place. `fromSecond`: it is the one that was in its second place, and comes with how
    /// loud it was there, where it stood between the speakers and what its knobs were turned to.
    case first(Int, String, fromSecond: Bool)
    /// This sound in its second place.
    case second(Int, String)
    /// Its second place is empty.
    case noSecond(Int)
  }

  /// What is to be done, in this order, for a song that has the stage as `body` has it: player by player, the first
  /// place before the second. A sound that stays in its place is not touched. A player that was asked to have no
  /// sound is left as it is (the engine has no player without a sound yet, and the wiring page asks no such thing).
  func steps(from body: SongBody) -> [Step] {
    var steps: [Step] = []
    for (t, want) in sounds.sorted(by: { $0.key < $1.key }) {
      guard let first = want.first, want.count <= Wiring.places, t >= 0, t < body.stage.sounds.count else { continue }
      let had = Wiring.word(sound: body.stage.sounds[t], pack: body.stage.packs.indices.contains(t) ? body.stage.packs[t] : "")
      let second = body.stage.seconds.flatMap { $0.indices.contains(t) ? $0[t] : nil }.map { Wiring.word(sound: $0.sound, pack: $0.pack) }
      // (the one that comes up from the second place leaves that place to the next, or empty: the table has a sound
      // once, so what it asks for the second place is another than the one that came up)
      if first != had { steps.append(.first(t, first, fromSecond: first == second)) }
      if want.count > 1 {
        if want[1] != second { steps.append(.second(t, want[1])) }
      } else if second != nil {
        steps.append(.noSecond(t))
      }
    }
    return steps
  }
}

extension Wiring {
  /// A saved song on the table. `seats`: the instrument at each player; nil: nobody sits there. `says`: what a sound or
  /// an effect is, by its word (its name, what its module gives, its family).
  init(song body: SongBody, seats: [Def?], says: (String) -> Def) {
    let song = Song(body, seats: seats.map { $0?.type })
    self = Wiring.fromSong(song) { type in seats.compactMap { $0 }.first { $0.type == type } ?? says(type) }
  }
  /// The table into a saved song (`Song.write`).
  @discardableResult
  func write(into body: inout SongBody, seats: [Def?]) -> Song.Asked? {
    let types = seats.map { $0?.type }
    return toSong(seats: types.compactMap { $0 }).write(into: &body, seats: types)
  }
  /// The fibers that steer or move a knob with no cable of the song behind them: one whose thing is in no row or has
  /// no player now (a cable goes with its effect when that leaves the song), and one whose cables were pulled out
  /// elsewhere. A table that shows what is so has none.
  func bare(in body: SongBody, seats: [Def?]) -> [String] {
    let types = seats.map { $0?.type }, here = types.compactMap { $0 }
    let movers = movers(seats: here), backed = Set(toSong(seats: here).cabled(body, seats: types).flatMap { $0.moves })
    return links.filter { $0.kind != .joins }.map { $0.id }.filter { id in movers.firstIndex(of: id).map { !backed.contains($0) } ?? true }
  }
}
