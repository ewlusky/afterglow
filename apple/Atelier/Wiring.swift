// ATELIER for the iPad – the wiring table's rules, with nothing of a screen in them: what stands on the table, what a fiber
// between two things means, and what a song keeps of it.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
//
// A fiber stays between the two things it was pulled between, and there are no ports: what it means is read from what the
// two things are and what they already hang on. So the table keeps only things, rows of effects and fibers, and `read`
// says who plays what through which row. That is what a song keeps already: four players with up to two sounds each, a
// row of up to four effects for each player and one for everything (Chains.swift), and what moves which knob
// (Cables.swift).
//
// Whoever draws the table asks `verdict` what a fiber would mean and `connect` to make it; `fibers`, `sounding` and `flow`
// say what there is to draw. These are the rules of parked/wiring-table/rules.js, sentence for sentence: what one of the
// two is taught, the other has to learn.
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/WiringTests.swift).

import Foundation

struct Wiring: Codable, Equatable {
  /// An instrument plays so many sounds: a player's two places. (A row holds `EffectChains.long` effects.)
  static let places = 2
  /// Out's id. It always stands on the table.
  static let out = "out"

  enum Kind: String, Codable {
    case instrument, sound, effect, out
    /// A fiber is read from the instrument to the sound to the effect to Out.
    fileprivate var rank: Int { self == .instrument ? 0 : self == .sound ? 1 : self == .effect ? 2 : 3 }
  }

  /// What can come onto the table: its type (a seat of the stage, or a module by the last part of its id), its name,
  /// what it gives besides its sound (Chops its hits and its kick, Larynx its mouth), and a module's family, which says
  /// where an effect usually stands in a row.
  struct Def: Equatable {
    let kind: Kind
    let type: String
    let name: String
    var gives: [String] = []
    var family: String? = nil
  }
  struct Thing: Codable, Equatable {
    let id: String
    let kind: Kind
    let type: String
    /// The second of a type is "Chorus 2".
    let name: String
    /// What its module gives besides its sound. (A sound that gives nothing of its own still has how loud it plays.)
    let gives: [String]
    var family: String? = nil
  }
  /// Effects that stand together, from left to right: the left one comes first.
  struct Row: Codable, Equatable {
    let id: String
    fileprivate(set) var effects: [String]
  }
  struct Link: Codable, Equatable {
    /// `joins`: a fiber that holds two things together. `steers`: an instrument moves knobs of `b`. `gives`: `a` moves
    /// knobs of `b` with what it gives.
    enum Kind: String, Codable {
      case joins, steers, gives
      fileprivate var does: Does { self == .joins ? .joins : self == .steers ? .steers : .gives }
    }
    let id: String
    fileprivate(set) var a: String
    fileprivate(set) var b: String
    let kind: Kind
  }

  /// The things by their ids, and their ids as they came.
  private(set) var things: [String: Thing] = [:]
  private(set) var order: [String] = []
  /// An effect is always in a row, also when it stands alone.
  private(set) var rows: [Row] = []
  /// The fibers as they were made: the oldest speaks first.
  private(set) var links: [Link] = []
  /// The number in the next id.
  private var n = 1

  /// An empty table: only Out stands on it.
  init() {
    things[Wiring.out] = Thing(id: Wiring.out, kind: .out, type: "out", name: "Out", gives: [])
    order.append(Wiring.out)
  }

  private enum CodingKeys: String, CodingKey { case things, order, rows, links, n }
  init(from decoder: Decoder) throws {
    let c = try decoder.container(keyedBy: CodingKeys.self)
    things = try c.decode([String: Thing].self, forKey: .things)
    order = try c.decode([String].self, forKey: .order)
    rows = try c.decode([Row].self, forKey: .rows)
    links = try c.decode([Link].self, forKey: .links)
    n = try c.decode(Int.self, forKey: .n)
    guard whole else { throw DecodingError.dataCorrupted(.init(codingPath: c.codingPath, debugDescription: "a table that makes no sense")) }
  }
  /// What everything here counts on, and what every change keeps: Out is there, and only once; each thing is in `order`
  /// once; each effect is in one row, and a row has nothing else and is not empty; the two ends of a fiber are there,
  /// and one that moves knobs does not end on Out; no id is twice, nor will the next one be.
  private var whole: Bool {
    let effects = rows.flatMap { $0.effects }, ids = Array(things.keys) + rows.map { $0.id } + links.map { $0.id }
    func number(_ id: String) -> Int { Int(String(id.reversed().prefix { ("0"..."9").contains($0) }.reversed())) ?? 0 }
    return things.allSatisfy { $0.key == $0.value.id && ($0.key == Wiring.out) == ($0.value.kind == .out) } && things[Wiring.out] != nil
      && order.count == things.count && Set(order) == Set(things.keys)
      && effects.count == Set(effects).count && Set(effects) == Set(things.values.filter { $0.kind == .effect }.map { $0.id })
      && rows.allSatisfy { !$0.effects.isEmpty }
      && links.allSatisfy { things[$0.a] != nil && things[$0.b] != nil && ($0.kind == .joins || ($0.a != Wiring.out && $0.b != Wiring.out)) }
      && ids.count == Set(ids).count && ids.allSatisfy { number($0) < n }
  }

  private mutating func mint(_ word: String) -> String {
    n += 1
    return word + "\(n - 1)"
  }

  /// A thing onto the table; what comes back is its id. (Out is there already.)
  @discardableResult
  mutating func add(_ def: Def) -> String {
    guard def.kind != .out else { return Wiring.out }
    let id = mint(def.kind.rawValue)
    // (the second of a type is "Chorus 2"; a name that was put away is free again)
    let taken = Set(things.values.map { $0.name })
    var name = def.name, k = 2
    while taken.contains(name) {
      name = def.name + " \(k)"
      k += 1
    }
    things[id] = Thing(id: id, kind: def.kind, type: def.type, name: name, gives: def.gives, family: def.family)
    order.append(id)
    if def.kind == .effect { rows.append(Row(id: mint("row"), effects: [id])) }
    return id
  }

  /// The row an effect stands in.
  func row(of effect: String) -> Row? { rows.first { $0.effects.contains(effect) } }
  private func row(_ id: String) -> Row? { rows.first { $0.id == id } }
  /// The two ends of a fiber: the instrument before the sound before the effect before Out.
  private func ends(_ l: Link) -> (Thing, Thing) {
    let A = things[l.a]!, B = things[l.b]!
    return A.kind.rank <= B.kind.rank ? (A, B) : (B, A)
  }
  private var holds: [Link] { links.filter { $0.kind == .joins } }
  /// A row that no fiber holds: it can be taken anywhere.
  private func loose(_ r: Row) -> Bool { !holds.contains { r.effects.contains($0.a) || r.effects.contains($0.b) } }

  // MARK: what it means

  /// What the table means (`read`).
  struct Meaning: Equatable {
    struct Play: Equatable { let instrument: String, sound: String, link: String }
    /// Who plays what, in the order of an instrument's two places.
    fileprivate(set) var plays: [Play] = []
    /// An instrument's row.
    fileprivate(set) var rowFor: [String: String] = [:]
    /// Whose a row is: an instrument, Out, or nobody's yet (not there).
    fileprivate(set) var owner: [String: String] = [:]
    /// What each fiber that holds does: `plays`, `through` or `everything`. One that waits is not there.
    fileprivate(set) var why: [String: Does] = [:]
  }

  /// The oldest fiber speaks first, and it goes round until nothing new is learned: an instrument plays the sounds it is
  /// linked to, and those linked to its row; a row is the instrument's that is linked to it, or the first one's that plays
  /// a sound it hangs on. No instrument has a third sound or a second row: what would be one waits.
  func read() -> Meaning {
    var m = Meaning()
    let all = holds
    func count(_ c: String) -> Int { m.plays.filter { $0.instrument == c }.count }
    func has(_ c: String, _ x: String) -> Bool { m.plays.contains { $0.instrument == c && $0.sound == x } }
    for l in all {
      let (x, y) = ends(l)
      guard y.kind == .out, x.kind == .effect, let r = row(of: x.id) else { continue }
      if m.owner[r.id] == nil {
        m.owner[r.id] = Wiring.out
        m.why[l.id] = .everything
      }
    }
    var grew = true
    while grew {
      grew = false
      for l in all where m.why[l.id] == nil {
        let (x, y) = ends(l)
        switch (x.kind, y.kind) {
        case (.instrument, .sound):
          if !has(x.id, y.id) && count(x.id) < Wiring.places {
            m.plays.append(Meaning.Play(instrument: x.id, sound: y.id, link: l.id))
            m.why[l.id] = .plays
            grew = true
          }
        case (.instrument, .effect):
          let r = row(of: y.id)!
          if m.owner[r.id] == nil && m.rowFor[x.id] == nil {
            m.owner[r.id] = x.id
            m.rowFor[x.id] = r.id
            m.why[l.id] = .through
            grew = true
          }
        case (.sound, .effect):
          let r = row(of: y.id)!
          if let o = m.owner[r.id] {
            if o != Wiring.out && !has(o, x.id) && count(o) < Wiring.places {
              m.plays.append(Meaning.Play(instrument: o, sound: x.id, link: l.id))
              m.why[l.id] = .plays
              grew = true
            }
          } else if let p = m.plays.first(where: { $0.sound == x.id && m.rowFor[$0.instrument] == nil }) {
            m.owner[r.id] = p.instrument
            m.rowFor[p.instrument] = r.id
            m.why[l.id] = .through
            grew = true
          }
        default: break
        }
      }
    }
    return m
  }

  /// An instrument's sounds, first and second. (`d`: what `read` said, when it was asked already.)
  func sounds(of instrument: String, _ d: Meaning? = nil) -> [String] { (d ?? read()).plays.filter { $0.instrument == instrument }.map { $0.sound } }
  /// The instruments that play a sound.
  func players(of sound: String, _ d: Meaning? = nil) -> [String] { (d ?? read()).plays.filter { $0.sound == sound }.map { $0.instrument } }
  /// An instrument's row.
  func row(on instrument: String, _ d: Meaning? = nil) -> Row? { (d ?? read()).rowFor[instrument].flatMap { row($0) } }
  /// The row for everything.
  var outRow: Row? { holds.first { $0.a == Wiring.out || $0.b == Wiring.out }.flatMap { row(of: $0.a == Wiring.out ? $0.b : $0.a) } }
  /// The fibers between a sound and the effects of a row.
  private func between(_ sound: String, _ r: Row) -> [Link] { holds.filter { ($0.a == sound && r.effects.contains($0.b)) || ($0.b == sound && r.effects.contains($0.a)) } }
  /// The sounds nobody plays that hang on a row.
  private func waiting(on r: Row, _ d: Meaning) -> [String] {
    var got: [String] = []
    for l in holds {
      let (x, y) = ends(l)
      if x.kind == .sound && y.kind == .effect && r.effects.contains(y.id) && !got.contains(x.id) && !d.plays.contains(where: { $0.sound == x.id }) { got.append(x.id) }
    }
    return got
  }
  /// The row that hangs on a sound and is nobody's yet.
  private func waitingRow(_ sound: String, _ d: Meaning) -> Row? {
    for l in holds {
      let (x, y) = ends(l)
      if x.id == sound && y.kind == .effect, let r = row(of: y.id), d.owner[r.id] == nil { return r }
    }
    return nil
  }
  /// What a row that is nobody's hangs on: the first sound nobody plays; or, when whoever plays its sound has a row
  /// already, what its oldest fiber comes from.
  private func holder(of r: Row, _ d: Meaning) -> String {
    if let sound = waiting(on: r, d).first { return sound }
    let l = holds.first { r.effects.contains($0.a) || r.effects.contains($0.b) }!
    return r.effects.contains(l.a) ? l.b : l.a
  }

  // MARK: what a fiber would mean

  enum Side: String, Equatable { case left, right }
  /// What a fiber does. `joins`: only of one that is asked for (an effect comes to a row). `waits`: only of one that is
  /// there (it holds, and nobody plays there yet).
  enum Does: String, Equatable { case plays, through, everything, joins, steers, gives, waits }
  /// A fiber that is not made yet.
  struct Tie: Equatable { let a: String, b: String, kind: Link.Kind }
  /// A row that goes into another, at that place.
  struct Snap: Equatable { let from: String, to: String, at: Int }

  enum Verdict: Equatable {
    /// `already`: nothing is wrong with it, it is so already.
    enum Mood: String, Equatable { case no, already }
    struct No: Equatable {
      /// Why not, in a sentence.
      let why: String
      let mood: Mood
    }
    struct Yes: Equatable {
      var does: Does
      /// What it does, in a sentence.
      var say: String
      /// The fiber that stays; nil: the effect only snaps on to a row that is there.
      var link: Tie? = nil
      var snap: Snap? = nil
      /// Fibers that the new one stands for.
      var drop: [String] = []
      /// Who plays, or whose the row is; the sound that is played, and as which of the two (1, 2).
      var instrument: String? = nil
      var sound: String? = nil
      var slot: Int? = nil
      /// Nobody plays there yet.
      var idle = false
      /// Who moves whose knobs (`steers`, `gives`).
      var from: String? = nil
      var to: String? = nil
      /// Where the effect that comes stands, seen from the one that stays (`joins`).
      var side: Side? = nil
      /// Only `connect` says it: the id of the fiber that stays; nil: none does.
      var fiber: String? = nil
    }
    case refused(No), means(Yes)

    var ok: Bool { yes != nil }
    var yes: Yes? { if case .means(let y) = self { return y } else { return nil } }
    var no: No? { if case .refused(let n) = self { return n } else { return nil } }
  }

  private static func no(_ why: String, _ mood: Verdict.Mood = .no) -> Verdict { .refused(Verdict.No(why: why, mood: mood)) }
  private static let full = "A row holds four effects. Take one out first."

  /// Where an effect's kind usually stands in a row (a module's family): what works on the playing first, what makes
  /// room last. A family that is not here stands last.
  static let stands = ["dynamics", "tone", "dirt", "motion", "echo", "space"]
  private static func stands(_ t: Thing) -> Int { t.family.flatMap { stands.firstIndex(of: $0) } ?? stands.count }

  /// What one thing does to another's knobs, in words. An instrument steers: a sound or an effect, or what another
  /// instrument plays. A module moves with what it gives (Chops its hits); a sound that gives nothing of its own still
  /// has how loud it plays.
  private static func steersSay(_ from: Thing, _ to: Thing) -> String { from.name + " steers " + (to.kind == .instrument ? "what " + to.name + " plays" : to.name) }
  private static func movesSay(_ from: Thing, _ to: Thing) -> String { from.name + " moves " + to.name + (from.gives.isEmpty ? " with how loud it plays" : " with what it gives") }
  private static func controlSay(_ how: Link.Kind, _ from: Thing, _ to: Thing) -> String { how == .steers ? steersSay(from, to) : movesSay(from, to) }
  /// One thing moves the knobs of another: an instrument steers, a module gives.
  private func control(_ how: Link.Kind, _ from: Thing, _ to: Thing) -> Verdict {
    if links.contains(where: { $0.kind == how && $0.a == from.id && $0.b == to.id }) {
      return Wiring.no(from.name + " already " + (how == .steers ? "steers " : "moves ") + (to.kind == .instrument ? "what " + to.name + " plays" : to.name) + ".", .already)
    }
    return .means(Verdict.Yes(does: how.does, say: Wiring.controlSay(how, from, to), link: Tie(a: from.id, b: to.id, kind: how), from: from.id, to: to.id))
  }
  /// Who of two would move the other: the one the fiber came from, if it can; else the other; nil: neither can. A
  /// sound always can (how loud it plays), an effect only with what its module gives.
  private static func canGive(_ t: Thing) -> Bool { !t.gives.isEmpty || t.kind == .sound }
  private static func giver(_ A: Thing, _ B: Thing) -> (from: Thing, to: Thing)? { canGive(A) ? (A, B) : canGive(B) ? (B, A) : nil }
  private func give(_ A: Thing, _ B: Thing) -> Verdict? { Wiring.giver(A, B).map { control(.gives, $0.from, $0.to) } }

  /// What a fiber from `a` to `b` would mean. Nothing is changed. `hint`: where an effect that comes to a row should
  /// stand (left is earlier); between two effects it is where `a` is, seen from `b`.
  func verdict(_ a: String, _ b: String, hint: Side? = nil) -> Verdict {
    guard let A = things[a], let B = things[b], a != b else { return Wiring.no("A fiber needs two things.") }
    var x = A, y = B
    if x.kind.rank > y.kind.rank { (x, y) = (B, A) }
    let d = read(), link = Tie(a: a, b: b, kind: .joins)
    func name(_ id: String) -> String { things[id]!.name }
    func names(_ r: Row) -> String { r.effects.map(name).joined(separator: ", then ") }
    func three(_ who: Thing, _ with: String, _ by: String) -> Verdict {
      Wiring.no(who.name + " would have three sounds: " + name(with) + " comes along with " + by + ". Pull one out first.")
    }
    // Where a row that comes by a fiber stands in the row it comes to: at the side it is told (`hint`), else where its
    // kind usually stands ("on whatever side you think it's best"), behind those of its own kind.
    func place(_ r: Row, in into: Row) -> (at: Int, say: String) {
      var at = hint == .left ? 0 : into.effects.count
      if hint == nil {
        let k = Wiring.stands(things[r.effects[0]]!)
        if let i = into.effects.firstIndex(where: { Wiring.stands(things[$0]!) > k }) { at = i }
      }
      return (at, at == 0 ? "first" : at == into.effects.count ? "last" : "before " + name(into.effects[at]))
    }
    func come(_ r: Row) -> String { names(r) + (r.effects.count > 1 ? " come to " : " comes to ") }

    switch (x.kind, y.kind) {
    case (.instrument, .instrument):
      // (one instrument as the wheels of another: the one the fiber came from steers what the other plays; pulled back
      // the other way, it turns round)
      if links.contains(where: { $0.kind == .steers && $0.a == a && $0.b == b }) { return Wiring.no(A.name + " already steers what " + B.name + " plays.", .already) }
      let back = links.filter { $0.kind == .steers && $0.a == b && $0.b == a }.map { $0.id }, idle = sounds(of: b, d).isEmpty
      return .means(Verdict.Yes(does: .steers, say: Wiring.steersSay(A, B) + (idle ? ". " + B.name + " plays nothing yet" : ""), link: Tie(a: a, b: b, kind: .steers), drop: back, idle: idle, from: a, to: b))

    case (.instrument, .sound):
      let mine = sounds(of: x.id, d)
      // (a second fiber between two that are together already: the instrument steers the sound's knobs)
      if mine.contains(y.id) { return control(.steers, x, y) }
      if mine.count >= Wiring.places { return Wiring.no(x.name + " already has two sounds. Pull one out first.") }
      let others = players(of: y.id, d), wait = waitingRow(y.id, d), own = row(on: x.id, d)
      let along = wait.map { w in others.isEmpty ? waiting(on: w, d).filter { $0 != y.id } : [] } ?? []
      if mine.count + 1 + along.count > Wiring.places { return three(x, along[0], y.name) }
      var v = Verdict.Yes(does: .plays, say: x.name + " plays " + y.name, link: link, instrument: x.id, sound: y.id, slot: mine.count + 1)
      if let wait = wait, let own = own {
        // (the sound brings a row, and the instrument has one: they become one, the instrument's first)
        if own.effects.count + wait.effects.count > EffectChains.long { return Wiring.no("Together they would have more than four effects. Take one out first.") }
        v.snap = Snap(from: wait.id, to: own.id, at: own.effects.count)
        v.drop = between(y.id, wait).map { $0.id }
      }
      if !mine.isEmpty { v.say += ", as its second sound" }
      if !others.isEmpty { v.say += " too" }
      if let wait = wait, own == nil { v.say += ", through " + names(wait) }
      if let theirs = others.compactMap({ row(on: $0, d) }).first(where: { !between(y.id, $0).isEmpty }) {
        v.say += ". " + names(theirs) + (theirs.effects.count > 1 ? " stay " : " stays ") + name(d.owner[theirs.id]!) + "'s"
      }
      return .means(v)

    case (.instrument, .effect):
      let r = row(of: y.id)!
      // (a row that is somebody's, the instrument's own too: a fiber to one of its effects steers that effect)
      if d.owner[r.id] != nil { return control(.steers, x, y) }
      let mine = sounds(of: x.id, d), along = waiting(on: r, d).filter { !mine.contains($0) }
      if mine.count + along.count > Wiring.places { return three(x, along[along.count - 1], y.name) }
      let idle = mine.count + along.count == 0
      if let own = row(on: x.id, d) {
        if own.effects.count + r.effects.count > EffectChains.long { return Wiring.no(Wiring.full) }
        let w = place(r, in: own)
        return .means(Verdict.Yes(does: .through, say: come(r) + x.name + "'s row, " + w.say, snap: Snap(from: r.id, to: own.id, at: w.at), instrument: x.id, idle: idle))
      }
      return .means(Verdict.Yes(does: .through, say: x.name + " goes through " + names(r) + (idle ? ". It still needs a sound" : ""), link: link, instrument: x.id, idle: idle))

    case (.instrument, .out):
      return Wiring.no(x.name + " needs a sound to play. Link it to one.")

    case (.sound, .sound):
      return give(A, B) ?? Wiring.no(A.name + " gives nothing that could move " + B.name + ".")

    case (.sound, .effect):
      let r = row(of: y.id)!, by = players(of: x.id, d)
      if let o = d.owner[r.id] {
        if o == Wiring.out { return Wiring.no(y.name + " works on everything already, " + x.name + " too.", .already) }
        // the row is an instrument's: that instrument plays the sound, through it
        let who = things[o]!, mine = sounds(of: o, d)
        if mine.contains(x.id) { return give(A, B) ?? Wiring.no(x.name + " already goes through " + y.name + ".", .already) }
        if mine.count >= Wiring.places { return Wiring.no(who.name + " already has two sounds. Pull one out first.") }
        let wait = by.isEmpty ? waitingRow(x.id, d) : nil, along = wait.map { w in waiting(on: w, d).filter { $0 != x.id } } ?? []
        if mine.count + 1 + along.count > Wiring.places { return three(who, along[0], x.name) }
        let say = who.name + " plays " + x.name + (mine.isEmpty ? "" : ", as its second sound") + ", through " + names(r)
        var v = Verdict.Yes(does: .plays, say: say, link: link, instrument: o, sound: x.id, slot: mine.count + 1)
        if let wait = wait {
          if r.effects.count + wait.effects.count > EffectChains.long { return Wiring.no("Together they would have more than four effects. Take one out first.") }
          v.snap = Snap(from: wait.id, to: r.id, at: r.effects.count)
          v.drop = between(x.id, wait).map { $0.id }
        }
        return .means(v)
      }
      // the row is nobody's yet
      if by.count > 1 { return Wiring.no("Two instruments play " + x.name + ". Link " + y.name + " to the one it is for.") }
      if let one = by.first {
        let who = things[one]!, mine = sounds(of: one, d), along = waiting(on: r, d).filter { !mine.contains($0) }
        if mine.count + along.count > Wiring.places { return three(who, along[along.count - 1], y.name) }
        if let own = row(on: one, d) {
          // ("that effect will just snap on to the one that's already there")
          if own.effects.count + r.effects.count > EffectChains.long { return Wiring.no(Wiring.full) }
          let w = place(r, in: own)
          return .means(Verdict.Yes(does: .through, say: come(r) + names(own) + ", " + w.say, snap: Snap(from: r.id, to: own.id, at: w.at), instrument: one))
        }
        return .means(Verdict.Yes(does: .through, say: x.name + " goes through " + names(r), link: link, instrument: one))
      }
      if let had = waitingRow(x.id, d) {
        if had.id == r.id { return give(A, B) ?? Wiring.no(x.name + " already goes through " + y.name + ".", .already) }
        if !loose(r) { return Wiring.no("Both have effects already. Lift one out to move it.") }
        if had.effects.count + r.effects.count > EffectChains.long { return Wiring.no(Wiring.full) }
        let w = place(r, in: had)
        return .means(Verdict.Yes(does: .through, say: come(r) + names(had) + ", " + w.say, snap: Snap(from: r.id, to: had.id, at: w.at), idle: true))
      }
      if waiting(on: r, d).count >= Wiring.places { return Wiring.no("Two sounds hang on that row already.") }
      return .means(Verdict.Yes(does: .through, say: x.name + " goes through " + names(r) + ". Nobody plays it yet", link: link, idle: true))

    case (.sound, .out):
      return players(of: x.id, d).isEmpty
        ? Wiring.no(x.name + " needs someone to play it. Link an instrument to it.")
        : Wiring.no(x.name + " already reaches Out.", .already)

    case (.effect, .effect):
      // (the one that no fiber holds comes to the other; of two that none holds, the one the fiber came from)
      let ra = row(of: a)!, rb = row(of: b)!
      if ra.id == rb.id { return give(A, B) ?? Wiring.no("They already stand in one row.", .already) }
      let la = loose(ra), lb = loose(rb)
      if !la && !lb { return give(A, B) ?? Wiring.no("Both stand in rows that are linked already. Lift one out to move it.") }
      let swap = !la && lb, go = swap ? B : A, stay = swap ? A : B, from = swap ? rb : ra, to = swap ? ra : rb
      if from.effects.count + to.effects.count > EffectChains.long { return Wiring.no(Wiring.full) }
      let idle = d.owner[to.id] == nil, stays = to.effects.firstIndex(of: stay.id)!
      guard let hint = hint else {
        // (nobody said on which side it stood: it goes where its kind usually stands)
        let at = place(from, in: to).at, side: Side = at <= stays ? .left : .right
        let say = go.name + " comes " + (side == .left ? "before " : "after ") + stay.name + ", where its kind usually stands"
        return .means(Verdict.Yes(does: .joins, say: say, snap: Snap(from: from.id, to: to.id, at: at), idle: idle, side: side))
      }
      let side: Side = (hint == .left) != swap ? .left : .right
      let say = go.name + " stands " + side.rawValue + " of " + stay.name + ", so it comes " + (side == .left ? "before" : "after") + " it"
      return .means(Verdict.Yes(does: .joins, say: say, snap: Snap(from: from.id, to: to.id, at: stays + (side == .left ? 0 : 1)), idle: idle, side: side))

    case (.effect, .out):
      let r = row(of: x.id)!
      if let o = d.owner[r.id] {
        if o == Wiring.out { return Wiring.no(x.name + " already works on everything.", .already) }
        return Wiring.no(x.name + " already reaches Out, with what " + name(o) + " plays. Lift it out of its row to put it on everything.", .already)
      }
      if !loose(r) { return Wiring.no(names(r) + (r.effects.count > 1 ? " hang" : " hangs") + " on " + name(holder(of: r, d)) + ". Pull that fiber out first.") }
      let say = names(r) + (r.effects.count > 1 ? " work" : " works") + " on everything, just before Out"
      guard let out = outRow else { return .means(Verdict.Yes(does: .everything, say: say, link: link)) }
      if out.effects.count + r.effects.count > EffectChains.long { return Wiring.no(Wiring.full) }
      return .means(Verdict.Yes(does: .everything, say: say, snap: Snap(from: r.id, to: out.id, at: place(r, in: out).at)))

    default:
      return Wiring.no("That does nothing.")
    }
  }

  // MARK: what a hand does

  /// Make the link. What comes back is the verdict, with `fiber`.
  @discardableResult
  mutating func connect(_ a: String, _ b: String, hint: Side? = nil) -> Verdict {
    let asked = verdict(a, b, hint: hint)
    guard case .means(var v) = asked else { return asked }
    if let snap = v.snap, let from = rows.firstIndex(where: { $0.id == snap.from }), let to = rows.firstIndex(where: { $0.id == snap.to }) {
      rows[to].effects.insert(contentsOf: rows[from].effects, at: max(0, min(snap.at, rows[to].effects.count)))
      rows.remove(at: from)
    }
    links.removeAll { v.drop.contains($0.id) }
    if let l = v.link {
      let id = mint("link")
      links.append(Link(id: id, a: l.a, b: l.b, kind: l.kind))
      v.fiber = id
    }
    return .means(v)
  }

  /// An effect leaves its row and stands alone; what comes back is the row it is in then. The fibers that held the row
  /// stay with the row (with its neighbour); those that move the effect's knobs go with the effect. A row of one: the
  /// fibers that held it are gone.
  @discardableResult
  mutating func takeOut(_ effect: String) -> Row? {
    guard let from = rows.firstIndex(where: { $0.effects.contains(effect) }) else { return nil }
    if rows[from].effects.count < 2 {
      links.removeAll { $0.kind == .joins && ($0.a == effect || $0.b == effect) }
      return rows[from]
    }
    let i = rows[from].effects.firstIndex(of: effect)!
    rows[from].effects.remove(at: i)
    let next = rows[from].effects[min(i, rows[from].effects.count - 1)]
    for k in links.indices where links[k].kind == .joins {
      if links[k].a == effect { links[k].a = next }
      if links[k].b == effect { links[k].b = next }
    }
    let alone = Row(id: mint("row"), effects: [effect])
    rows.append(alone)
    return alone
  }

  /// A finger set an effect down in a row (or moved it along its own): false when the row is full.
  @discardableResult
  mutating func insert(_ effect: String, into row: String, at: Int) -> Bool {
    guard let to = rows.firstIndex(where: { $0.id == row }), let from = rows.firstIndex(where: { $0.effects.contains(effect) }) else { return false }
    if from == to {
      let was = rows[to].effects.firstIndex(of: effect)!
      rows[to].effects.remove(at: was)
      rows[to].effects.insert(effect, at: max(0, min(at > was ? at - 1 : at, rows[to].effects.count)))
      return true
    }
    if rows[to].effects.count >= EffectChains.long { return false }
    if let alone = takeOut(effect) { rows.removeAll { $0.id == alone.id } }
    // (the row may stand in another place among the rows now)
    guard let i = rows.firstIndex(where: { $0.id == row }) else { return false }
    rows[i].effects.insert(effect, at: max(0, min(at, rows[i].effects.count)))
    return true
  }

  /// A fiber is pulled out. Nothing else goes: a row stays together, and what hung on the fiber waits.
  @discardableResult
  mutating func cut(_ id: String) -> Link? {
    guard let i = links.firstIndex(where: { $0.id == id }) else { return nil }
    return links.remove(at: i)
  }

  /// A thing is put away, with its fibers. The row of an effect stays, and keeps the fibers that held it.
  mutating func remove(_ id: String) {
    guard id != Wiring.out, let thing = things[id] else { return }
    if thing.kind == .effect, let alone = takeOut(id) { rows.removeAll { $0.id == alone.id } }
    links.removeAll { $0.a == id || $0.b == id }
    things[id] = nil
    order.removeAll { $0 == id }
  }

  // MARK: what there is to draw

  /// A fiber to draw: light runs from `a` to `b`. `kind`: `plays` (with `instrument` and `slot`), `through`,
  /// `everything`, `waits`, `steers`, `gives`.
  struct Fiber: Equatable {
    let id: String
    var kind: Does
    var a: String
    var b: String
    var instrument: String? = nil
    var slot: Int? = nil
  }

  /// Every fiber there is to draw.
  func fibers() -> [Fiber] {
    let d = read()
    return links.map { l in
      guard l.kind == .joins else { return Fiber(id: l.id, kind: l.kind.does, a: l.a, b: l.b) }
      let (x, y) = ends(l)
      var f = Fiber(id: l.id, kind: d.why[l.id] ?? .waits, a: x.id, b: y.id)
      if f.kind == .plays, let p = d.plays.first(where: { $0.link == l.id }) {
        // (out of the instrument's row, into the sound)
        if x.kind == .sound { (f.a, f.b) = (y.id, x.id) }
        f.instrument = p.instrument
        f.slot = sounds(of: p.instrument, d).firstIndex(of: p.sound).map { $0 + 1 }
      }
      return f
    }
  }

  /// What is heard or works on something heard: an instrument with a sound, its sounds, its row, and then Out with its row.
  func sounding() -> Set<String> {
    let d = read()
    var lit = Set<String>()
    for p in d.plays {
      lit.insert(p.instrument)
      lit.insert(p.sound)
      if let r = row(on: p.instrument, d) { lit.formUnion(r.effects) }
    }
    if !lit.isEmpty {
      lit.insert(Wiring.out)
      if let o = outRow { lit.formUnion(o.effects) }
    }
    return lit
  }

  /// One fiber on the way of a note, and which way along it.
  struct Step: Equatable { let link: String, from: String, to: String }

  /// The way of a note from an instrument, fiber by fiber, nearest first. (What it plays reaches Out by itself, with no
  /// fiber.)
  func flow(_ instrument: String) -> [Step] {
    let d = read(), all = holds
    var steps: [Step] = [], seen: Set<String> = [instrument], edge = [instrument]
    func node(_ id: String) -> String { things[id]!.kind == .effect ? row(of: id)!.id : id }
    func mine(_ l: Link) -> Bool {
      switch d.why[l.id] {
      case .plays?: return d.plays.contains { $0.link == l.id && $0.instrument == instrument }
      case .through?: return d.owner[row(of: ends(l).1.id)!.id] == instrument
      default: return false
      }
    }
    while !edge.isEmpty {
      var next: [String] = []
      for l in all where mine(l) {
        for (from, to) in [(l.a, l.b), (l.b, l.a)] {
          if !edge.contains(node(from)) || seen.contains(node(to)) { continue }
          seen.insert(node(to))
          next.append(node(to))
          steps.append(Step(link: l.id, from: from, to: to))
        }
      }
      edge = next
    }
    return steps
  }

  // MARK: the other thing a fiber can mean

  struct Other: Equatable {
    let does: Does
    let say: String
    /// Who would move whose knobs (`steers`, `gives`).
    var from: String? = nil
    var to: String? = nil
  }

  /// The other thing a fiber between these two can mean, if there is one: plays or steers, goes through or moves.
  func other(_ id: String) -> Other? {
    guard let l = links.first(where: { $0.id == id }) else { return nil }
    let (x, y) = ends(l)
    switch l.kind {
    case .joins:
      if x.kind == .instrument { return Other(does: .steers, say: Wiring.steersSay(x, y), from: x.id, to: y.id) }
      if x.kind == .sound && y.kind == .effect, let g = Wiring.giver(things[l.a]!, things[l.b]!) {
        return Other(does: .gives, say: Wiring.movesSay(g.from, g.to), from: g.from.id, to: g.to.id)
      }
      return nil
    case .steers:
      // (what a plain fiber between them would mean: one that steers changes nothing of that)
      guard let v = verdict(l.a, l.b).yes, v.does == .plays || v.does == .through else { return nil }
      return Other(does: v.does, say: v.say)
    case .gives:
      return nil
    }
  }

  /// The fiber means the other thing from now on. What comes back is the id of the fiber there is then (nil: the effect
  /// snapped on to a row, and none is needed).
  @discardableResult
  mutating func alter(_ id: String) -> String? {
    guard let o = other(id), let l = cut(id) else { return nil }
    if o.does == .steers || o.does == .gives, let from = o.from, let to = o.to {
      let kind: Link.Kind = o.does == .steers ? .steers : .gives
      // (one that says so is there already: that one is it)
      if let same = links.first(where: { $0.kind == kind && $0.a == from && $0.b == to }) { return same.id }
      let made = mint("link")
      links.append(Link(id: made, a: from, b: to, kind: kind))
      return made
    }
    return connect(l.a, l.b).yes?.fiber
  }

  // MARK: a song

  /// What a song keeps of a table: the players with their sounds and effects by their types, the row for everything, and
  /// what moves whose knobs.
  struct Song: Equatable {
    struct Player: Equatable { var instrument: String, sounds: [String], effects: [String] }
    /// Where a thing is in a song: a player's instrument, one of its sounds by its type, an effect by its place in the
    /// player's row, or in the row for everything.
    enum Place: Equatable {
      case player(Int)
      case sound(player: Int, String)
      case effect(player: Int, Int)
      case everything(Int)
    }
    struct Move: Equatable { let from: Place, to: Place }
    var players: [Player] = []
    var everything: [String] = []
    var moves: [Move] = []
  }

  /// What Atelier's song says of the table: the players by their instruments' seats, and each row left to right. What
  /// waits on the table (a sound nobody plays, a row that is nobody's) is not in it: a song keeps the table itself
  /// beside what it says (`Wiring.Kept`, WiringSong.swift), and `carry` brings what waited onto a table laid again.
  func toSong(seats: [String]) -> Song { inSong(seats: seats).song }
  /// The fibers that steer or move a knob between two things a song has, in the order of `toSong(seats:).moves`.
  func movers(seats: [String]) -> [String] { inSong(seats: seats).movers }
  private func inSong(seats: [String]) -> (song: Song, movers: [String]) {
    let d = read()
    var song = Song(), movers: [String] = []
    func type(_ id: String) -> String { things[id]!.type }
    func seat(_ id: String) -> Int { seats.firstIndex(of: type(id)) ?? -1 }
    // (two of one seat, or of none: as they came)
    let ctls = order.filter { things[$0]!.kind == .instrument }.enumerated().sorted { (seat($0.element), $0.offset) < (seat($1.element), $1.offset) }.map { $0.element }
    for c in ctls {
      song.players.append(Song.Player(instrument: type(c), sounds: sounds(of: c, d).map(type), effects: row(on: c, d)?.effects.map(type) ?? []))
    }
    func place(_ id: String) -> Song.Place? {
      guard let t = things[id] else { return nil }
      switch t.kind {
      case .instrument:
        return ctls.firstIndex(of: id).map { .player($0) }
      case .sound:
        return players(of: id, d).first.flatMap { ctls.firstIndex(of: $0) }.map { .sound(player: $0, t.type) }
      case .effect:
        guard let r = row(of: id), let whose = d.owner[r.id], let at = r.effects.firstIndex(of: id) else { return nil }
        return whose == Wiring.out ? .everything(at) : ctls.firstIndex(of: whose).map { .effect(player: $0, at) }
      case .out:
        return nil
      }
    }
    song.everything = outRow?.effects.map(type) ?? []
    for l in links where l.kind != .joins {
      if let from = place(l.a), let to = place(l.b) {
        song.moves.append(Song.Move(from: from, to: to))
        movers.append(l.id)
      }
    }
    return (song, movers)
  }

  /// The table of a song: each player's instrument, its sounds, its row, and the row for everything. Two players with one
  /// sound play the same copy of it, so it stands there once; a player's row hangs on its first sound, or on the
  /// instrument when that sound is another player's too. `def`: what a type is.
  static func fromSong(_ song: Song, _ def: (String) -> Def) -> Wiring {
    var s = Wiring()
    var at: [(instrument: String, sounds: [String], effects: [String])] = [], sound: [String: String] = [:], shared: [String: Int] = [:]
    func link(_ a: String, _ b: String, _ kind: Link.Kind = .joins) {
      let id = s.mint("link")
      s.links.append(Link(id: id, a: a, b: b, kind: kind))
    }
    func rowUp(_ types: [String]) -> [String] {
      var fx: [String] = []
      for t in types { fx.append(s.add(def(t))) }
      for f in fx.dropFirst() {
        s.rows.removeAll { $0.effects == [f] }
        if let first = s.rows.firstIndex(where: { $0.effects.contains(fx[0]) }) { s.rows[first].effects.append(f) }
      }
      return fx
    }
    for p in song.players { for t in p.sounds { shared[t, default: 0] += 1 } }
    for p in song.players {
      let c = s.add(def(p.instrument))
      var snds: [String] = []
      for t in p.sounds {
        let id = sound[t] ?? s.add(def(t))
        sound[t] = id
        snds.append(id)
      }
      for x in snds { link(c, x) }
      let fx = rowUp(p.effects)
      if let first = fx.first { link(!snds.isEmpty && shared[p.sounds[0]] == 1 ? snds[0] : c, first) }
      at.append((c, snds, fx))
    }
    let ev = rowUp(song.everything)
    if let last = ev.last { link(last, Wiring.out) }
    func thing(_ w: Song.Place) -> String? {
      switch w {
      case .everything(let i): return ev.indices.contains(i) ? ev[i] : nil
      case .effect(let p, let i): return at.indices.contains(p) && at[p].effects.indices.contains(i) ? at[p].effects[i] : nil
      case .sound(let p, let type): return at.indices.contains(p) ? at[p].sounds.first { s.things[$0]!.type == type } : nil
      case .player(let p): return at.indices.contains(p) ? at[p].instrument : nil
      }
    }
    for m in song.moves {
      if let a = thing(m.from), let b = thing(m.to) { link(a, b, s.things[a]!.kind == .instrument ? .steers : .gives) }
    }
    return s
  }

  /// What waited on another table comes onto this one, which was laid of a song: the sounds nobody played there and the
  /// effects of rows that were nobody's, in their rows as they stood, and the fibers that held and said nothing of the
  /// song, each between the two things it was pulled between. Nothing this table says of its song changes by it: a thing
  /// whose word is here already is the one here, and a fiber that would make somebody play or have something more is left
  /// out. What the other table's song had and this one has not did not wait, and stays away. `waited`: sounds and effects
  /// of the other table that count as having waited whatever it says of them now (a hand linked them, and no song ever
  /// had that): they come too, and a fiber between two of them comes with them. `def`: what a type is (one that is
  /// another kind of thing now comes as the thing it was). What comes back: the id here of each thing of the other table
  /// that is here.
  @discardableResult
  mutating func carry(from old: Wiring, waited also: Set<String> = [], _ def: (String) -> Def) -> [String: String] {
    // (what the song says, with the players as they came: only whether a fiber changes it is asked)
    let says = toSong(seats: []), was = old.read()
    func waited(_ t: Thing) -> Bool {
      guard t.kind == .sound || t.kind == .effect else { return false }
      if also.contains(t.id) { return true }
      return t.kind == .sound ? !was.plays.contains { $0.sound == t.id } : old.row(of: t.id).map { was.owner[$0.id] == nil } ?? false
    }
    var here: [String: String] = [:], taken = Set<String>(), came = Set<String>()
    // (what the other song had first: of two things of one word the song's is the song's)
    for waits in [false, true] {
      for t in old.order.compactMap({ old.things[$0] }) where waited(t) == waits {
        var mine = order.first { !taken.contains($0) && things[$0]?.type == t.type }
        if mine == nil && waits {
          let d = def(t.type)
          let id = add(d.kind == t.kind ? d : Def(kind: t.kind, type: t.type, name: t.name, gives: t.gives, family: t.family))
          came.insert(id)
          mine = id
        }
        if let mine = mine {
          here[t.id] = mine
          taken.insert(mine)
        }
      }
    }
    for r in old.rows {
      let mine = r.effects.compactMap { here[$0] }.filter { came.contains($0) }
      guard let to = mine.first.flatMap({ row(of: $0) })?.id else { continue }
      for (k, effect) in mine.enumerated().dropFirst() { insert(effect, into: to, at: k) }
    }
    for l in old.links where l.kind == .joins {
      // (a fiber that said something of the other song is this song's to lay, unless neither of its ends is the song's)
      guard let a = here[l.a], let b = here[l.b], was.why[l.id] == nil || (came.contains(a) && came.contains(b)) else { continue }
      guard !holds.contains(where: { ($0.a == a && $0.b == b) || ($0.a == b && $0.b == a) }) else { continue }
      links.append(Link(id: mint("link"), a: a, b: b, kind: .joins))
      if toSong(seats: []) != says { links.removeLast() }
    }
    return here
  }

  // MARK: in words

  /// The table in plain sentences: what VoiceOver would read, and what a list would show.
  func inWords() -> [String] {
    let d = read(), lit = sounding()
    var lines: [String] = []
    func name(_ id: String) -> String { things[id]!.name }
    func list(_ a: [String]) -> String { a.count < 2 ? a.joined() : a.dropLast().joined(separator: ", ") + " and " + a[a.count - 1] }
    func then(_ r: Row) -> String { r.effects.map(name).joined(separator: ", then ") }
    let ctls = order.filter { things[$0]!.kind == .instrument }
    for c in ctls {
      let snds = sounds(of: c, d).map(name)
      if snds.isEmpty { lines.append(name(c) + " plays nothing yet.") }
      else if snds.count == 1 { lines.append(name(c) + " plays " + snds[0] + ".") }
      else { lines.append(name(c) + " plays " + snds[0] + ", and " + snds[1] + " as its second sound.") }
    }
    for c in ctls {
      guard let r = row(on: c, d) else { continue }
      let snds = sounds(of: c, d)
      if snds.isEmpty {
        lines.append(name(c) + " goes through " + then(r) + ", and still needs a sound.")
      } else {
        let with = snds.contains { players(of: $0, d).count > 1 } ? "With " + name(c) + ", " : ""
        lines.append(with + list(snds.map(name)) + (snds.count > 1 ? " go" : " goes") + " through " + then(r) + ".")
      }
    }
    if let o = outRow { lines.append("Everything goes through " + then(o) + ", just before Out.") }
    for l in links where l.kind != .joins { lines.append(Wiring.controlSay(l.kind, things[l.a]!, things[l.b]!) + ".") }
    let idle = order.filter { $0 != Wiring.out && things[$0]!.kind != .instrument && !lit.contains($0) }.map(name)
    if !idle.isEmpty { lines.append(list(idle) + (idle.count > 1 ? " stand" : " stands") + " on the table and " + (idle.count > 1 ? "do" : "does") + " nothing yet.") }
    return lines
  }
}
