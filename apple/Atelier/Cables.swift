// ATELIER for the iPad – which cable goes from where to which knob. A song has them (SongBody.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// A cable is plugged into a seat, not into a sound: into what a player plays, or into an effect wherever it stands in its
// chain. It names the module it was made for, and waits while another one is there. The engine follows them
// (Core/include/glow_agm.h).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift).

import Foundation
import GlowCore
import GlowKit

struct Cables: Codable, Equatable {
  /// One module takes so many.
  static let most = Int(GLOW_AGM_CABLES)

  /// A module where it stands: what a player plays, or an effect by its tag (EffectChains.One).
  enum End: Hashable {
    case player(Int), effect(Int)
    var word: String {
      switch self {
      case .player(let t): return "p\(t)"
      case .effect(let tag): return "e\(tag)"
      }
    }
    init?(_ word: String) {
      guard let n = Int(word.dropFirst()), n >= 0 else { return nil }
      switch word.prefix(1) {
      case "p" where n < GlowStage.tracks: self = .player(n)
      case "e": self = .effect(n)
      default: return nil
      }
    }
  }
  /// What a player does, in the engine's order (GLOW_LANE_PLAYER). The words are in songs.
  enum Does: String, CaseIterable {
    case loud, press, slide, height
    var title: String {
      switch self {
      case .loud: return "How loud it is"
      case .press: return "How hard it is pressed"
      case .slide: return "How far a finger slides"
      case .height: return "How high it plays"
      }
    }
  }
  /// A wave in time with the song, in the engine's order (GLOW_LANE_WAVE). The words are in songs.
  enum Wave: String, CaseIterable {
    case sine, ramp, chance
    var title: String {
      switch self {
      case .sine: return "Swing"
      case .ramp: return "Rise"
      case .chance: return "Chance"
      }
    }
  }
  static let beats = (0..<Int(GLOW_WAVES)).map { 1 << $0 }
  /// What a finger does on a pad that steers, in the engine's order (GLOW_LANE_HAND). The words are in songs.
  enum Push: String, CaseIterable {
    case across, up, press
    var title: String {
      switch self {
      case .across: return "Sideways"
      case .up: return "Up and down"
      case .press: return "Press"
      }
    }
  }

  enum From: Hashable {
    case player(Int, Does)
    /// So many beats long.
    case wave(Wave, Int)
    /// A pad that steers: a player's, or the last, the one of the pads that sit nowhere (GlowSteer.hands).
    case steer(Int, Push)
    /// What a module gives, by its port's key.
    case out(End, module: String, port: String)

    var word: String {
      switch self {
      case .player(let t, let d): return "player/\(t)/\(d.rawValue)"
      case .wave(let w, let b): return "wave/\(w.rawValue)/\(b)"
      case .steer(let h, let p): return "steer/\(h)/\(p.rawValue)"
      case .out(let e, let m, let p): return "out/\(e.word)/\(m)/\(p)"
      }
    }
    init?(_ word: String) {
      let w = word.split(separator: "/", omittingEmptySubsequences: false).map(String.init)
      switch (w[0], w.count) {
      case ("player", 3):
        guard let t = Int(w[1]), (0..<GlowStage.tracks).contains(t), let d = Does(rawValue: w[2]) else { return nil }
        self = .player(t, d)
      case ("wave", 3):
        guard let k = Wave(rawValue: w[1]), let b = Int(w[2]), Cables.beats.contains(b) else { return nil }
        self = .wave(k, b)
      case ("steer", 3):
        guard let h = Int(w[1]), (0..<GlowSteer.hands).contains(h), let p = Push(rawValue: w[2]) else { return nil }
        self = .steer(h, p)
      case ("out", 4):
        guard let e = End(w[1]) else { return nil }
        self = .out(e, module: w[2], port: w[3])
      default: return nil
      }
    }
  }

  struct One: Codable, Equatable {
    var from: From
    let to: End
    /// The module it was made for, and the knob, by its row's key.
    let module: String
    var row: String
    /// How far it moves the knob, -1 ... 1 of its travel.
    var depth: Double

    init(from: From, to: End, module: String, row: String, depth: Double) { (self.from, self.to, self.module, self.row, self.depth) = (from, to, module, row, One.held(depth)) }
    static func held(_ d: Double) -> Double { d >= -1 ? min(d, 1) : d < -1 ? -1 : 0 }
    /// A slider was moved: near the middle it is nothing.
    mutating func reach(_ d: Double) { depth = abs(d) < 0.03 ? 0 : d }
    /// How far, in words: "+40 %".
    var far: String { (depth > 0.004 ? "+" : "") + "\(Int((depth * 100).rounded())) %" }

    private enum CodingKeys: String, CodingKey { case from, to, module, row, depth }
    init(from decoder: Decoder) throws {
      let c = try decoder.container(keyedBy: CodingKeys.self)
      guard let f = From(try c.decode(String.self, forKey: .from)), let t = End(try c.decode(String.self, forKey: .to)) else {
        throw DecodingError.dataCorrupted(.init(codingPath: c.codingPath, debugDescription: "no such end"))
      }
      self.init(from: f, to: t, module: try c.decode(String.self, forKey: .module), row: try c.decode(String.self, forKey: .row), depth: try c.decode(Double.self, forKey: .depth))
    }
    func encode(to encoder: Encoder) throws {
      var c = encoder.container(keyedBy: CodingKeys.self)
      try c.encode(from.word, forKey: .from)
      try c.encode(to.word, forKey: .to)
      try c.encode(module, forKey: .module)
      try c.encode(row, forKey: .row)
      try c.encode(depth, forKey: .depth)
    }
  }

  private(set) var all: [One] = []

  init() {}
  init(from decoder: Decoder) throws {
    // (one that makes no sense, or that a later version knows, is left out; the others stay)
    struct Maybe: Decodable {
      let one: One?
      init(from decoder: Decoder) throws { one = try? One(from: decoder) }
    }
    for o in try decoder.singleValueContainer().decode([Maybe].self) { if let o = o.one { put(o) } }
  }
  func encode(to encoder: Encoder) throws {
    var c = encoder.singleValueContainer()
    try c.encode(all)
  }

  var isEmpty: Bool { all.isEmpty }
  /// Those of a module where it stands, by their places in `all`.
  func into(_ end: End, _ module: String) -> [Int] { all.indices.filter { all[$0].to == end && all[$0].module == module } }
  /// False: that module has as many as it takes.
  @discardableResult
  mutating func put(_ one: One) -> Bool {
    guard into(one.to, one.module).count < Cables.most else { return false }
    all.append(one)
    return true
  }
  mutating func change(_ i: Int, _ how: (inout One) -> Void) {
    guard all.indices.contains(i) else { return }
    how(&all[i])
    all[i].depth = One.held(all[i].depth)
  }
  mutating func pull(_ i: Int) { if all.indices.contains(i) { all.remove(at: i) } }
  /// The effects that are left: a cable to or from one that was taken out goes with it. (Its tag may be another's later.)
  mutating func stay(with chains: EffectChains) {
    let tags = Set(chains.of.values.map { $0.tag })
    func gone(_ e: End) -> Bool { if case .effect(let t) = e { return !tags.contains(t) } else { return false } }
    all.removeAll { c in
      if case .out(let e, _, _) = c.from, gone(e) { return true }
      return gone(c.to)
    }
  }

  /// A module that stands somewhere: which it is, and its seat in the engine (GLOW_LANE_OF).
  typealias Stands = (of: GlowInstrument, seat: Int)

  /// The engine's number of what a cable comes from; nil: what it came from is not there now. `stands`: a module at an end, by
  /// its id (a player may have two).
  static func lane(_ from: From, _ stands: (End, String) -> Stands?) -> Int? {
    switch from {
    case .player(let t, let d): return Int(GLOW_LANE_PLAYER_AT) + 4 * t + Does.allCases.firstIndex(of: d)!
    case .wave(let w, let b): return beats.firstIndex(of: b).map { Int(GLOW_LANE_WAVE_AT) + beats.count * Wave.allCases.firstIndex(of: w)! + $0 }
    case .steer(let h, let p): return Int(GLOW_LANE_HAND_AT) + Push.allCases.count * h + Push.allCases.firstIndex(of: p)!
    case .out(let e, let module, let port):
      guard let s = stands(e, module), s.of.id == module, let n = s.of.gives.firstIndex(where: { $0.key == port }), n < Int(GLOW_SOCKETS) else { return nil }
      return Int(GLOW_SOCKETS) * s.seat + n
    }
  }
  /// What the engine is told for a module that stands at these ends (two players with one sound share a copy of it).
  func wires(into ends: [End], of module: GlowInstrument, _ stands: (End, String) -> Stands?) -> [GlowWire] {
    let mine = ends.flatMap { into($0, module.id) }.compactMap { i -> GlowWire? in
      let c = all[i]
      guard let row = module.rows.firstIndex(where: { $0.key == c.row }), !module.rows[row].steps, let lane = Cables.lane(c.from, stands) else { return nil }
      return GlowWire(lane: lane, row: row, depth: c.depth)
    }
    return Array(mine.prefix(Cables.most))
  }

  private static let name = "desk.cables.v1"
  static func kept(in store: UserDefaults) -> Cables? { store.data(forKey: name).flatMap { try? JSONDecoder().decode(Cables.self, from: $0) } }
  func keep(in store: UserDefaults) { if let data = try? JSONEncoder().encode(self) { store.set(data, forKey: Cables.name) } }
}
