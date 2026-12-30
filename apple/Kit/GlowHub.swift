// ATELIER for the iPad – the module hub's values: a module type (its parameter rows and capabilities), an instance in a
// song, and a song's book of them. Foundation only, so it is tested on Linux (KitTests/HubTests.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// ADR-001 (module-factory/decisions/ADR-001-module-hub.md). A type is a description: what a thing is, its rows, its
// capabilities. An instance is one placed thing in a song: {id, type, home seat?, target, on, params diff from defaults}.
// Keys are permanent; disk stores keys (unknown ones kept verbatim), the engine sees row indices. Nothing here touches
// the engine, loops or the screen: it is the value layer the hub's slices build on.

import Foundation

/// What a module is for.
public enum HubKind: String, Codable, CaseIterable {
  case sound, effect, control, generator

  public var title: String {
    switch self {
    case .sound: return "Sound"
    case .effect: return "Effect"
    case .control: return "Control"
    case .generator: return "Generator"
    }
  }
}

/// One row of a module's parameter table. Keys never change; index is the row's place in the table.
public struct HubRow: Equatable {
  public let key: String
  public let index: Int
  public let def: Double
  public let min: Double
  public let max: Double
  public let rest: Double
  public let unit: String
  public let flags: UInt8

  public init(key: String, index: Int, def: Double = 0, min: Double = 0, max: Double = 1, rest: Double? = nil,
              unit: String = "", flags: UInt8 = 0) {
    self.key = key
    self.index = index
    self.def = def
    self.min = min
    self.max = max
    self.rest = rest ?? def
    self.unit = unit
    self.flags = flags
  }
}

/// What a module type can do: the mirror of glow_mod_caps on the C side (Slice 1).
public struct HubCaps: Codable, Equatable {
  /// Bit s: it can target seat s (0..3). Bit 4: everyone. Default: everyone.
  public var targets: UInt8
  /// Bits of the touch dimensions it answers (HubTouch).
  public var mpe: UInt8
  /// What it needs from the host (HubNeed).
  public var needs: UInt8
  /// Rows in its parameter table.
  public var rows: UInt16
  /// Declared load: 1/256 of one core (load_q8).
  public var loadQ8: UInt16
  /// The contract version it was built for.
  public var abi: UInt16

  public init(targets: UInt8 = 0x10, mpe: UInt8 = 0, needs: UInt8 = 0, rows: UInt16 = 0, loadQ8: UInt16 = 0, abi: UInt16 = 1) {
    self.targets = targets
    self.mpe = mpe
    self.needs = needs
    self.rows = rows
    self.loadQ8 = loadQ8
    self.abi = abi
  }
}

/// What a module needs from the host (HubCaps.needs).
public enum HubNeed {
  public static let transport: UInt8 = 1
  public static let key: UInt8 = 2
  public static let chord: UInt8 = 4
}

/// The five touch dimensions, as bits of HubCaps.mpe (the engine's strike, press, glide, slide, lift).
public enum HubTouch {
  public static let strike: UInt8 = 1
  public static let press: UInt8 = 2
  public static let glide: UInt8 = 4
  public static let slide: UInt8 = 8
  public static let lift: UInt8 = 16
}

/// A module type: a permanent id, its kind, its parameter rows and its capabilities.
public struct HubType: Equatable {
  public let id: String
  public let kind: HubKind
  public let rows: [HubRow]
  public let caps: HubCaps

  public init(id: String, kind: HubKind, rows: [HubRow] = [], caps: HubCaps? = nil) {
    self.id = id
    self.kind = kind
    self.rows = rows
    var c = caps ?? HubCaps()
    c.rows = UInt16(rows.count)
    self.caps = c
  }

  public func row(_ key: String) -> HubRow? { rows.first { $0.key == key } }
  public func row(at index: Int) -> HubRow? { rows.first { $0.index == index } }
}

/// Where an instance's values go: one seat, or everyone. On disk one string: "everyone" or "seat:2".
public enum HubTarget: Equatable, Codable {
  case seat(Int)
  case everyone

  public init(from decoder: Decoder) throws {
    let c = try decoder.singleValueContainer()
    let s = try c.decode(String.self)
    if s == "everyone" {
      self = .everyone
    } else if s.hasPrefix("seat:"), let n = Int(s.dropFirst(5)), n >= 0, n < 4 {
      self = .seat(n)
    } else {
      throw DecodingError.dataCorruptedError(in: c, debugDescription: "a hub target is everyone or seat:0..3")
    }
  }

  public func encode(to encoder: Encoder) throws {
    var c = encoder.singleValueContainer()
    switch self {
    case .everyone: try c.encode("everyone")
    case .seat(let n): try c.encode("seat:\(n)")
    }
  }
}

/// What a device does: play its seat as before, or drive a control instance. On disk: "plays:0" or "drives:<id>".
public enum HubBinding: Equatable, Codable {
  case plays(seat: Int)
  case drives(instance: String)

  public init(from decoder: Decoder) throws {
    let c = try decoder.singleValueContainer()
    let s = try c.decode(String.self)
    if s.hasPrefix("plays:"), let n = Int(s.dropFirst(6)), n >= 0, n < 4 {
      self = .plays(seat: n)
    } else if s.hasPrefix("drives:"), s.count > 7 {
      self = .drives(instance: String(s.dropFirst(7)))
    } else {
      throw DecodingError.dataCorruptedError(in: c, debugDescription: "a hub binding is plays:n or drives:<instance id>")
    }
  }

  public func encode(to encoder: Encoder) throws {
    var c = encoder.singleValueContainer()
    switch self {
    case .plays(let seat): try c.encode("plays:\(seat)")
    case .drives(let id): try c.encode("drives:\(id)")
    }
  }
}

/// One placed module in a song. `params` holds only the rows that differ from their defaults, by key; a key the type
/// does not know is kept verbatim (a newer build's row survives a round trip through an older one).
public struct HubInstance: Equatable, Codable {
  public var id: String
  public var type: String
  public var home: Int?
  public var target: HubTarget
  public var on: Bool
  public var params: [String: Double]

  public init(id: String, type: String, home: Int? = nil, target: HubTarget = .everyone, on: Bool = true,
              params: [String: Double] = [:]) {
    self.id = id
    self.type = type
    self.home = home
    self.target = target
    self.on = on
    self.params = params
  }

  private enum Keys: String, CodingKey { case id, type, home, target, on, params }

  public init(from decoder: Decoder) throws {
    let c = try decoder.container(keyedBy: Keys.self)
    id = try c.decode(String.self, forKey: .id)
    type = try c.decode(String.self, forKey: .type)
    home = try c.decodeIfPresent(Int.self, forKey: .home)
    // (what is not there is as it comes; what is there and makes no sense must not become "on, for everyone")
    target = try c.decodeIfPresent(HubTarget.self, forKey: .target) ?? .everyone
    on = try c.decodeIfPresent(Bool.self, forKey: .on) ?? true
    params = c.lossy(Double.self, forKey: .params)
  }

  public func encode(to encoder: Encoder) throws {
    var c = encoder.container(keyedBy: Keys.self)
    try c.encode(id, forKey: .id)
    try c.encode(type, forKey: .type)
    try c.encodeIfPresent(home, forKey: .home)
    try c.encode(target, forKey: .target)
    try c.encode(on, forKey: .on)
    if !params.isEmpty { try c.encode(params, forKey: .params) }
  }
}

/// A song's book of hub instances, device bindings and stashed parameters. Decoded one element at a time: one corrupt
/// instance does not take the others; an absent book is today's stage (empty).
public struct HubBook: Equatable, Codable {
  public static let format = 1

  public var format: Int
  public var instances: [HubInstance]
  /// A device's key (its serial, or "name:<name>") -> what it does. Absent: it plays its seat, as before.
  public var bindings: [String: HubBinding]
  /// What a seat's module of a kind had, kept when another type took its place: "seat.kind.typeId" -> params.
  public var stash: [String: [String: Double]]

  public init(format: Int = HubBook.format, instances: [HubInstance] = [], bindings: [String: HubBinding] = [:],
              stash: [String: [String: Double]] = [:]) {
    self.format = format
    self.instances = instances
    self.bindings = bindings
    self.stash = stash
  }

  public var isEmpty: Bool { instances.isEmpty && bindings.isEmpty }

  private enum Keys: String, CodingKey { case format, instances, bindings, stash }

  public init(from decoder: Decoder) throws {
    let c = try decoder.container(keyedBy: Keys.self)
    format = (try? c.decode(Int.self, forKey: .format)) ?? HubBook.format
    let boxed = (try? c.decode([LossyBox<HubInstance>].self, forKey: .instances)) ?? []
    instances = boxed.compactMap { $0.value }
    bindings = c.lossy(HubBinding.self, forKey: .bindings)
    stash = c.lossy([String: Double].self, forKey: .stash)
  }

  public func encode(to encoder: Encoder) throws {
    var c = encoder.container(keyedBy: Keys.self)
    try c.encode(format, forKey: .format)
    try c.encode(instances, forKey: .instances)
    if !bindings.isEmpty { try c.encode(bindings, forKey: .bindings) }
    if !stash.isEmpty { try c.encode(stash, forKey: .stash) }
  }

  /// The book as the running build can use it: active instances with their effective values (defaults filled in and
  /// differences clamped), unknown types kept as placeholders, off instances set aside, and ids refused for a clash.
  public func resolved(_ known: [String: HubType]) -> HubResolved {
    var out = HubResolved()
    var seen = Set<String>()
    for inst in instances {
      guard seen.insert(inst.id).inserted else { out.rejected.append(inst.id); continue }
      if let home = inst.home, !(0..<4).contains(home) { out.rejected.append(inst.id); continue }
      if case .seat(let n) = inst.target, !(0..<4).contains(n) { out.rejected.append(inst.id); continue }
      guard let type = known[inst.type] else { out.missing.append(inst); continue }
      var values: [String: Double] = [:]
      for row in type.rows {
        let want = inst.params[row.key] ?? row.def
        values[row.key] = Swift.max(row.min, Swift.min(row.max, want))
      }
      if !inst.on { out.off.append(inst); continue }
      out.active.append(HubResolved.Active(instance: inst, type: type, values: values))
    }
    return out
  }

  /// The module of a kind on a seat takes another type's place. Its parameters go into the stash; the new type's own
  /// stashed parameters (if it was there before) come back. Loops are never touched.
  @discardableResult
  public mutating func swap(seat: Int, kind: HubKind, to typeID: String, known: [String: HubType]) -> Bool {
    guard let i = instances.firstIndex(where: { $0.home == seat && known[$0.type]?.kind == kind }) else { return false }
    let old = instances[i]
    if old.type == typeID { return true }
    guard known[typeID]?.kind == kind else { return false }
    stash[HubBook.stashKey(seat: seat, kind: kind, type: old.type)] = old.params.isEmpty ? nil : old.params
    instances[i].type = typeID
    instances[i].params = stash[HubBook.stashKey(seat: seat, kind: kind, type: typeID)] ?? [:]
    return true
  }

  public static func stashKey(seat: Int, kind: HubKind, type: String) -> String {
    "\(seat).\(kind.rawValue).\(type)"
  }
}

/// The book after `resolved`: instances the build can play, with their values, and what it cannot.
public struct HubResolved: Equatable {
  public struct Active: Equatable {
    public let instance: HubInstance
    public let type: HubType
    public let values: [String: Double]
  }

  public var active: [Active] = []
  /// Unknown types: kept verbatim in the book, shown as a matte placeholder; their loops are untouched.
  public var missing: [HubInstance] = []
  /// Instances switched off (still in the book).
  public var off: [HubInstance] = []
  /// Ids refused: a duplicate id, or a home or target seat outside 0..3.
  public var rejected: [String] = []

  public init(active: [Active] = [], missing: [HubInstance] = [], off: [HubInstance] = [], rejected: [String] = []) {
    self.active = active
    self.missing = missing
    self.off = off
    self.rejected = rejected
  }
}

/// One element that may be corrupt: its own decoder fails, the array around it carries on.
private struct LossyBox<T: Decodable>: Decodable {
  let value: T?
  init(from decoder: Decoder) throws { value = try? T(from: decoder) }
}

private extension KeyedDecodingContainer {
  /// A dictionary whose bad members are left out, not the good ones beside them.
  func lossy<T: Decodable>(_ type: T.Type, forKey key: Key) -> [String: T] {
    ((try? decode([String: LossyBox<T>].self, forKey: key)) ?? [:]).compactMapValues { $0.value }
  }
}
