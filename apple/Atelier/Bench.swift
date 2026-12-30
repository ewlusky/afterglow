// ATELIER for the iPad – the bench: a page of modules that a person puts together. Which modules there are and how each can
// look, the setups that come ready and a person's own, and where they stand in a window of any size.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift). Another module: a case here, its view in
// BenchPage.swift (docs/bench.md).

import Foundation

extension Ink { static let worn = InkCase.glass }

enum BenchModule: String, Codable, CaseIterable {
  case sounds, shape, synth, chords, arp, drums, effects, loops, mixer, leftPad, rightPad

  var title: String {
    switch self {
    case .sounds: return "Sounds"
    case .shape: return "Shape"
    case .synth: return "Synth"
    case .chords: return "Chords"
    case .arp: return "Arp"
    case .drums: return "Drums"
    case .effects: return "Effects"
    case .loops: return "Loops"
    case .mixer: return "Mixer"
    case .leftPad: return "Left pad"
    case .rightPad: return "Right pad"
    }
  }
  /// What it is for, in the menu.
  var says: String {
    switch self {
    case .sounds: return "find one and put it on"
    case .shape: return "the sound’s three knobs"
    case .synth: return "every knob a synth has"
    case .chords: return "one finger plays them"
    case .arp: return "held notes, one by one"
    case .drums: return "a drummer on a kit"
    case .effects: return "four on the whole mix"
    case .loops: return "record, layer, bring in"
    case .mixer: return "how loud each player is"
    case .leftPad, .rightPad: return "to play on the glass"
    }
  }
  /// It is about the player in front.
  var isPlayers: Bool { [.sounds, .shape, .synth, .chords, .arp, .drums].contains(self) }
  /// How it can look and play; the first is how it comes.
  var faces: [BenchFace] {
    switch self {
    case .sounds: return [.pictures, .names]
    case .shape: return [.knobs, .field]
    case .chords: return [.settings, .large]
    case .arp: return [.steps, .rings]
    case .effects: return [.faders, .fields]
    case .synth, .drums, .loops, .mixer, .leftPad, .rightPad: return [.plain]
    }
  }
  /// How high it has to be at least, with its name and its edge.
  func least(_ face: BenchFace) -> Double {
    switch self {
    case .sounds: return 340
    case .shape: return face == .field ? 320 : 224
    case .synth: return 340
    case .chords: return face == .settings ? 420 : 300
    case .arp: return face == .rings ? 320 : 250
    case .drums: return 370
    case .effects: return face == .fields ? 470 : 250
    case .loops: return 330
    case .mixer: return 246
    case .leftPad, .rightPad: return 320
    }
  }
  /// The way it was asked to look, or where that is too high, the way that is lowest.
  func face(_ asked: BenchFace, in height: Double) -> BenchFace {
    least(asked) <= height ? asked : faces.min { least($0) < least($1) } ?? asked
  }
}

/// How a module looks and plays.
enum BenchFace: String, Codable {
  case plain, pictures, names, knobs, field, settings, large, steps, rings, faders, fields

  var title: String {
    switch self {
    case .plain: return "As it is"
    case .pictures: return "By their pictures"
    case .names: return "By their names"
    case .knobs: return "Three knobs"
    case .field: return "A field under your finger"
    case .settings: return "With their settings"
    case .large: return "Large, without settings"
    case .steps: return "Steps in rows"
    case .rings: return "Rings that turn"
    case .faders: return "Faders, all four"
    case .fields: return "Fields to touch"
    }
  }
}

/// A module's place in a setup.
struct BenchSlot: Equatable, Codable {
  var module: BenchModule
  var face: BenchFace
  /// It has its column to itself.
  var alone = false

  init(_ module: BenchModule, _ face: BenchFace? = nil, alone: Bool = false) {
    self.module = module
    self.face = face ?? module.faces[0]
    self.alone = alone
  }
}

/// Modules in their order. (Where they stand is found out for each window: BenchLayout.)
struct BenchSetup: Equatable, Codable {
  var id: String
  var name: String
  /// Each module is there once at most.
  private(set) var slots: [BenchSlot]
  /// What takes the place of the sounds while they are folded away, as it was picked.
  private var picked: BenchModule?
  private var pickedFace: BenchFace?
  /// Keys along the foot.
  var keys = false

  init(id: String, name: String, _ slots: [BenchSlot], behind: BenchModule? = nil, keys: Bool = false) {
    (self.id, self.name, self.slots, picked, self.keys) = (id, name, slots, behind, keys)
  }

  func has(_ m: BenchModule) -> Bool { slots.contains { $0.module == m } }

  /// What stands behind the sounds: the module that was picked, or the first of the others; nil: every one is on the bench.
  var behind: BenchSlot? {
    guard has(.sounds) else { return nil }
    let order = [picked].compactMap { $0 } + [.loops, .effects, .arp, .mixer, .chords, .shape]
    guard let m = order.first(where: { $0 != .sounds && !has($0) }) else { return nil }
    return BenchSlot(m, m == picked ? pickedFace.flatMap { m.faces.contains($0) ? $0 : nil } : nil)
  }
  mutating func setBehind(_ m: BenchModule, _ face: BenchFace? = nil) {
    guard m != .sounds, !has(m) else { return }
    (picked, pickedFace) = (m, face)
  }

  /// Another module at a place; one that is on the bench changes places with it.
  mutating func put(_ m: BenchModule, at i: Int) {
    guard slots.indices.contains(i), slots[i].module != m else { return }
    if let j = slots.firstIndex(where: { $0.module == m }) {
      (slots[i].module, slots[j].module) = (slots[j].module, slots[i].module)
      (slots[i].face, slots[j].face) = (slots[j].face, slots[i].face)
    } else {
      slots[i] = BenchSlot(m, alone: slots[i].alone)
    }
  }
  mutating func add(_ m: BenchModule) { if !has(m) { slots.append(BenchSlot(m)) } }
  /// The last one stays.
  mutating func remove(at i: Int) { if slots.count > 1, slots.indices.contains(i) { slots.remove(at: i) } }
  mutating func move(_ i: Int, by: Int) { if slots.indices.contains(i), slots.indices.contains(i + by) { slots.swapAt(i, i + by) } }
  mutating func look(_ face: BenchFace, at i: Int) { if slots.indices.contains(i), slots[i].module.faces.contains(face) { slots[i].face = face } }
  mutating func alone(_ on: Bool, at i: Int) { if slots.indices.contains(i) { slots[i].alone = on } }

  // MARK: kept

  private enum CodingKeys: String, CodingKey { case id, name, slots, picked, pickedFace, keys }
  private struct Raw: Decodable {
    var module: String
    var face: String?
    var alone: Bool?
  }
  /// What another version of the app kept is read as far as this one knows it.
  init(from decoder: Decoder) throws {
    let c = try decoder.container(keyedBy: CodingKeys.self)
    id = try c.decode(String.self, forKey: .id)
    name = try c.decode(String.self, forKey: .name)
    slots = []
    for r in try c.decode([Raw].self, forKey: .slots) {
      guard let m = BenchModule(rawValue: r.module), !slots.contains(where: { $0.module == m }) else { continue }
      slots.append(BenchSlot(m, r.face.flatMap { BenchFace(rawValue: $0) }.flatMap { m.faces.contains($0) ? $0 : nil }, alone: r.alone ?? false))
    }
    if slots.isEmpty { throw DecodingError.dataCorruptedError(forKey: .slots, in: c, debugDescription: "no module this version knows") }
    picked = (try c.decodeIfPresent(String.self, forKey: .picked)).flatMap { BenchModule(rawValue: $0) }
    pickedFace = (try c.decodeIfPresent(String.self, forKey: .pickedFace)).flatMap { BenchFace(rawValue: $0) }
    keys = try c.decodeIfPresent(Bool.self, forKey: .keys) ?? false
  }
}

/// All setups, and the one that is up. One that came ready keeps what was changed in it, and can be put back.
struct BenchBook: Equatable, Codable {
  static let ready: [BenchSetup] = [
    BenchSetup(id: "play", name: "Play", [BenchSlot(.sounds, alone: true), BenchSlot(.shape), BenchSlot(.effects), BenchSlot(.chords), BenchSlot(.arp), BenchSlot(.mixer)], behind: .loops),
    BenchSetup(id: "chords", name: "Chords", [BenchSlot(.chords, .large, alone: true), BenchSlot(.arp, .rings), BenchSlot(.shape), BenchSlot(.sounds, .names)], behind: .loops, keys: true),
    BenchSetup(id: "loops", name: "Loops", [BenchSlot(.loops, alone: true), BenchSlot(.mixer), BenchSlot(.effects), BenchSlot(.sounds, .names, alone: true)], behind: .chords),
    BenchSetup(id: "shape", name: "Shape", [BenchSlot(.sounds, .names, alone: true), BenchSlot(.shape, .field, alone: true), BenchSlot(.effects, .fields, alone: true)], behind: .arp),
    BenchSetup(id: "fingers", name: "Fingers", [BenchSlot(.leftPad, alone: true), BenchSlot(.shape), BenchSlot(.rightPad, alone: true), BenchSlot(.effects)], keys: true)
  ]

  /// The one that is up, by its id.
  private(set) var on = "play"
  private(set) var own: [BenchSetup] = []
  private var changed: [String: BenchSetup] = [:]
  /// One tap on a sound folds the sounds away; else a second tap on the same one does.
  var quick = false
  /// The modules' menus are put away: nothing is changed by a stray finger while somebody plays.
  var locked = false

  var all: [BenchSetup] { BenchBook.ready.map { changed[$0.id] ?? $0 } + own }
  var now: BenchSetup { all.first { $0.id == on } ?? BenchBook.ready[0] }
  var isOwn: Bool { own.contains { $0.id == on } }
  /// It came ready, and is not as it came.
  var isChanged: Bool { changed[on] != nil }

  mutating func choose(_ id: String) { if all.contains(where: { $0.id == id }) { on = id } }

  mutating func change(_ how: (inout BenchSetup) -> Void) {
    var s = now
    how(&s)
    if let i = own.firstIndex(where: { $0.id == s.id }) { own[i] = s } else { changed[s.id] = BenchBook.ready.contains(s) ? nil : s }
  }
  mutating func reset() { changed[on] = nil }

  private static func tidy(_ name: String) -> String { String(name.trimmingCharacters(in: .whitespacesAndNewlines).prefix(24)) }

  /// The one that is up as one of the person's own; what it was copied from goes back to how it came.
  mutating func copy(as name: String, id: String = UUID().uuidString) {
    var s = now
    s.id = id
    let n = BenchBook.tidy(name)
    s.name = n.isEmpty ? "Mine \(own.count + 1)" : n
    changed[on] = nil
    own.append(s)
    on = id
  }
  mutating func rename(_ name: String) {
    let n = BenchBook.tidy(name)
    if let i = own.firstIndex(where: { $0.id == on }), !n.isEmpty { own[i].name = n }
  }
  mutating func delete() {
    guard isOwn else { return }
    own.removeAll { $0.id == on }
    on = BenchBook.ready[0].id
  }

  // MARK: kept

  init() {}
  private struct Try<T: Decodable>: Decodable {
    let it: T?
    init(from decoder: Decoder) throws { it = try? T(from: decoder) }
  }
  private enum CodingKeys: String, CodingKey { case on, own, changed, quick, locked }
  /// (one setup that cannot be read takes no other with it)
  init(from decoder: Decoder) throws {
    let c = try decoder.container(keyedBy: CodingKeys.self)
    own = (try c.decodeIfPresent([Try<BenchSetup>].self, forKey: .own) ?? []).compactMap { $0.it }
    changed = (try c.decodeIfPresent([String: Try<BenchSetup>].self, forKey: .changed) ?? [:]).compactMapValues { $0.it }
    quick = try c.decodeIfPresent(Bool.self, forKey: .quick) ?? false
    locked = try c.decodeIfPresent(Bool.self, forKey: .locked) ?? false
    on = try c.decodeIfPresent(String.self, forKey: .on) ?? "play"
  }

  private static let name = "desk.bench.v1"
  static func kept(in store: UserDefaults) -> BenchBook? { store.data(forKey: name).flatMap { try? JSONDecoder().decode(BenchBook.self, from: $0) } }
  func keep(in store: UserDefaults) { if let data = try? JSONEncoder().encode(self) { store.set(data, forKey: BenchBook.name) } }
}

/// Where a setup's modules stand: columns filled in their order, as many in one as fit; the columns that do not fit in the
/// width are on the next screen.
struct BenchLayout: Equatable {
  /// The bar over the modules, the gaps, a column's least width, and what a module's name takes.
  static let bar = 44.0, gap = 12.0, under = 4.0, column = 340.0, name = 44.0

  struct Cell: Equatable {
    /// Its place in the setup.
    let index: Int
    /// The sounds' place, while something else stands there.
    let behind: Bool
    let module: BenchModule
    let face: BenchFace
    let height: Double
  }
  /// Screens of columns of modules.
  let screens: [[[Cell]]]
  let keysHeight: Double

  init(_ setup: BenchSetup, folded: Bool, width: Double, height: Double) {
    let g = BenchLayout.gap
    keysHeight = setup.keys ? max(150, min(200, height * 0.26)).rounded() : 0
    let room = height - BenchLayout.bar - 8 - BenchLayout.under - (setup.keys ? keysHeight + g : 0), behind = setup.behind
    let many = max(1, min(4, Int((width + g) / (BenchLayout.column + g))))
    // (the sounds and what is behind them count as the higher of the two: folding moves nothing else)
    func least(_ s: BenchSlot) -> Double {
      let own = s.module.least(s.module.face(s.face, in: room))
      guard s.module == .sounds, let b = behind else { return own }
      return max(own, b.module.least(b.module.face(b.face, in: room)))
    }
    var columns: [[Int]] = [], used = 0.0
    for (i, s) in setup.slots.enumerated() {
      let h = least(s)
      if let last = columns.last?.last, !s.alone, !setup.slots[last].alone, used + g + h <= room {
        columns[columns.count - 1].append(i)
        used += g + h
      } else {
        columns.append([i])
        used = h
      }
    }
    let stood = columns.map { c -> [Cell] in
      let free = room - g * Double(c.count - 1), all = c.reduce(0) { $0 + least(setup.slots[$1]) }
      return c.map { i in
        let s = setup.slots[i], h = free * least(s) / all, away = folded && s.module == .sounds && behind != nil, it = away ? behind ?? s : s
        return Cell(index: i, behind: away, module: it.module, face: it.module.face(it.face, in: room), height: h)
      }
    }
    screens = stride(from: 0, to: stood.count, by: many).map { Array(stood[$0..<min(stood.count, $0 + many)]) }
  }

  func screen(of m: BenchModule) -> Int? { screens.firstIndex { $0.contains { $0.contains { $0.module == m } } } }
  func modules(on screen: Int) -> [BenchModule] { screens.indices.contains(screen) ? screens[screen].flatMap { $0.map { $0.module } } : [] }
}
