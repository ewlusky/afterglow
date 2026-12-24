// SynthKit - SynthCore for Swift: the parameters, the routes, and a synth's settings from any thread.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import Foundation
import SynthCore

/// A parameter as the core's table has it (apple/Core/synth/synth_params.json). Values are always the thing itself:
/// decibels, seconds, the place of a choice.
public struct SynthParam: Identifiable {
  public enum Kind { case number, whole, choice }

  /// Its number for good: its address in a host's project. Its place in `all` is `index`.
  public let id: UInt32
  public let index: Int
  /// Its name for good, in patches: "amp.attack". Its group's and its own part of that:
  public let key: String
  public var groupKey: String { String(key[..<key.lastIndex(of: ".")!]) }
  public var ownKey: String { String(key[key.index(after: key.lastIndex(of: ".")!)...]) }
  /// For people.
  public let name: String
  public let group: String
  /// Where it stands with no heading over it (a host's list of what can be automated): "Oscillator 2: Level".
  public var fullName: String { "\(group): \(name)" }
  public let unit: String
  public let kind: Kind
  /// A knob goes through the range by ratios, not by steps (times).
  public let byRatio: Bool
  public let range: ClosedRange<Float>
  public let start: Float
  public let choices: [String]

  /// Every parameter there is, in the order of their numbers.
  public static let all: [SynthParam] = (0..<Int(SYNTH_PARAMS)).map { SynthParam(index: $0) }
  public static func named(_ key: String) -> SynthParam? { all.first { $0.key == key } }
  public static func numbered(_ id: UInt32) -> SynthParam? {
    let i = Int(synth_param_index(id))
    return i < 0 ? nil : all[i]
  }

  private init(index: Int) {
    let p = synth_param_at(Int32(index))!.pointee
    self.index = index
    id = p.id
    key = String(cString: p.key)
    name = String(cString: p.name)
    group = String(cString: p.group)
    unit = String(cString: p.unit)
    kind = p.kind == Int32(SYNTH_KIND_ENUM) ? .choice : p.kind == Int32(SYNTH_KIND_INT) ? .whole : .number
    byRatio = p.curve == Int32(SYNTH_CURVE_EXP)
    range = p.min...p.max
    start = p.start
    choices = (0..<Int(p.choices)).map { String(cString: p.choice![$0]!) }
  }

  /// A value brought into the range; whole for whole numbers and choices.
  public func fit(_ value: Float) -> Float { synth_param_fit(Int32(index), value) }
  /// Where a knob stands (0 to 1) for a value, and the value for where it stands.
  public func knob(_ value: Float) -> Float { synth_param_knob(Int32(index), value) }
  public func turn(_ knob: Float) -> Float { synth_param_turn(Int32(index), knob) }
  /// "-6.0 dB", "250 ms", "Soft".
  public func text(_ value: Float) -> String {
    var room = [CChar](repeating: 0, count: 48)
    synth_param_text(Int32(index), value, &room, Int32(room.count))
    return String(cString: room)
  }
}

/// What can move a sound, from the same list: an LFO, an envelope, a finger's press.
public struct SynthSource: Identifiable, Hashable {
  /// Its place in the core's list (SYNTH_FROM_...), which may move with a version. Its name for good is `key`: "press".
  public let id: Int32
  public let key: String
  public let name: String

  public static let all: [SynthSource] = (1..<Int32(SYNTH_SOURCES)).map {
    let s = synth_source_at($0)!.pointee
    return SynthSource(id: $0, key: String(cString: s.key), name: String(cString: s.name))
  }
  public static func named(_ key: String) -> SynthSource? { all.first { $0.key == key } }
  static func at(_ id: Int32) -> SynthSource? { all.first { $0.id == id } }
}

/// What can be moved.
public struct SynthTarget: Identifiable, Hashable {
  /// Its place in the core's list (SYNTH_TO_...), which may move with a version. Its name for good is `key`.
  public let id: Int32
  public let key: String
  public let name: String
  public let group: String
  /// Where it stands with no heading over it: "Filter 1: Cutoff".
  public var fullName: String { "\(group): \(name)" }
  /// What a depth is in: "oct", "st", "ct", "%", "dB". It goes from -most to most.
  public let unit: String
  public let most: Float

  public static let all: [SynthTarget] = (1..<Int32(SYNTH_TARGETS)).map {
    let t = synth_target_at($0)!.pointee
    return SynthTarget(id: $0, key: String(cString: t.key), name: String(cString: t.name), group: String(cString: t.group),
                       unit: String(cString: t.unit), most: t.most)
  }
  public static func named(_ key: String) -> SynthTarget? { all.first { $0.key == key } }
  static func at(_ id: Int32) -> SynthTarget? { all.first { $0.id == id } }

  /// Where a knob stands (-1 to 1, finer near the middle) for a depth, and the depth for where it stands.
  public func knob(_ depth: Float) -> Float { synth_depth_knob(id, depth) }
  public func turn(_ knob: Float) -> Float { synth_depth_turn(id, knob) }
  /// "+2.50 oct".
  public func text(_ depth: Float) -> String {
    var room = [CChar](repeating: 0, count: 48)
    synth_depth_text(id, depth, &room, Int32(room.count))
    return String(cString: room)
  }
}

/// A source, what it moves, and how far.
public struct SynthRoute: Equatable {
  /// How many a synth has room for.
  public static let places = Int(SYNTH_ROUTES)
  /// Every place empty.
  public static let none = [SynthRoute?](repeating: nil, count: places)

  public var from: SynthSource
  /// The source is read from -1 to 1, not from 0 to 1.
  public var bothWays: Bool
  /// A second source that the first is multiplied with: an LFO on the pitch, by the press.
  public var by: SynthSource?
  public var byBothWays: Bool
  public var to: SynthTarget
  /// In the target's own unit.
  public var depth: Float

  public init(_ from: SynthSource, bothWays: Bool = false, by: SynthSource? = nil, byBothWays: Bool = false, to: SynthTarget, depth: Float) {
    self.from = from
    self.bothWays = bothWays
    self.by = by
    self.byBothWays = byBothWays
    self.to = to
    self.depth = depth
  }

  /// As a synth keeps it: no deeper than its target allows.
  public var fitted: SynthRoute { SynthRoute(synth_route_fit(raw)) ?? self }

  var raw: synth_route {
    synth_route(from: from.id, by: by?.id ?? 0, to: to.id, from_sides: bothWays ? 2 : 1,
                by_sides: by != nil && byBothWays ? 2 : 1, depth: depth)
  }
  init?(_ raw: synth_route) {
    guard let from = SynthSource.at(raw.from), let to = SynthTarget.at(raw.to) else { return nil }
    self.init(from, bothWays: raw.from_sides == 2, by: SynthSource.at(raw.by), byBothWays: raw.by_sides == 2, to: to, depth: raw.depth)
  }
}

/// What is played at this moment, by whomever: a finger on the screen, a host, an instrument that is plugged in.
public struct SynthPlayed: Equatable {
  /// A bit for each key that is held, by a finger or a pedal: 0 to 63, 64 to 127.
  private let low: UInt64, high: UInt64
  /// The one struck last of those; once all are let go, what it was. Nil before the first note.
  public let key: Int?
  /// Its finger's, 0 to 1; its bend in semitones.
  public let strike: Double, press: Double, slide: Double, bend: Double
  /// 0 to 1.
  public let wheel: Double

  public var any: Bool { low | high != 0 }
  public func holds(_ key: Int) -> Bool { (0...127).contains(key) && (key < 64 ? low >> UInt64(key) : high >> UInt64(key - 64)) & 1 == 1 }

  init(_ p: synth_played) {
    low = UInt64(p.keys.0) | UInt64(p.keys.1) << 32
    high = UInt64(p.keys.2) | UInt64(p.keys.3) << 32
    key = p.key < 0 ? nil : Int(p.key)
    (strike, press, slide, bend, wheel) = (Double(p.strike), Double(p.press), Double(p.slide), Double(p.bend), Double(p.wheel))
  }
}

/// One synth. Its settings may be read and changed from any thread; its sound is made by whoever holds `raw` on the
/// audio thread (AU/synth_au.m).
public final class SynthEngine {
  public let raw: OpaquePointer
  private let whole = NSLock()                       // (one patch at a time: synthcore.h)
  private var own: [SynthWave?] = [nil, nil]
  /// What it has been given and may still play from.
  private var lent: [SynthTable] = []

  /// Silent, every parameter at its start. Nil at a rate there is not, or with no memory.
  public init?(sampleRate: Double) {
    guard let s = synth_new(sampleRate) else { return nil }
    raw = s
  }

  deinit { synth_free(raw) }

  public var sampleRate: Double { synth_rate(raw) }
  /// Only while nothing renders. The notes stop, every parameter stays.
  public func change(sampleRate: Double) -> Bool { synth_set_rate(raw, sampleRate) == 1 }

  public func value(_ id: UInt32) -> Float { synth_get(raw, id) }
  public func set(_ id: UInt32, _ value: Float) { synth_set(raw, id, value) }

  /// Every parameter's value, in the order of `SynthParam.all`. Set, they are heard all at once.
  public var values: [Float] {
    get { SynthParam.all.map { value($0.id) } }
    set {
      precondition(newValue.count == SynthParam.all.count)
      whole.lock()
      defer { whole.unlock() }
      synth_set_all(raw, newValue)
    }
  }

  /// The routes in their places. One that is set, changed or taken away while notes sound does so without a click.
  public var routes: [SynthRoute?] { (0..<Int32(SYNTH_ROUTES)).map { SynthRoute(synth_route_get(raw, $0)) } }
  public func set(_ route: SynthRoute?, at place: Int) { synth_route_set(raw, Int32(place), route?.raw ?? synth_route()) }

  /// What each oscillator has as its own wave ("Own"), whether it plays it or not.
  public var waves: [SynthWave?] { whole.withLock { own } }
  /// Oscillator 0 or 1 has another, or none. Under a held note the two pass into each other.
  public func set(_ wave: SynthWave?, of osc: Int) { whole.withLock { give(wave, osc) } }
  private func give(_ wave: SynthWave?, _ osc: Int) {
    guard own[osc] != wave else { return }
    let table = wave?.table()
    synth_table_give(raw, Int32(osc + 1), table?.raw)
    own[osc] = wave
    if let t = table, !lent.contains(where: { $0 === t }) { lent.append(t) }
    free()
  }
  private func free() { lent.removeAll { synth_table_used(raw, $0.raw) == 0 } }
  /// Lets go of the waves that no note sounds from any more. A screen does it now and then: a wave takes room.
  public func tidy() { whole.withLock { free() } }
  /// How many it still holds.
  var held: Int { whole.withLock { lent.count } }

  /// A whole patch, heard all at once: values, routes, and the waves of its own.
  public func play(_ patch: SynthPatch) {
    precondition(patch.values.count == SynthParam.all.count && patch.routes.count == SynthRoute.places && patch.waves.count == 2)
    // (worked out before anything changes: a large one takes a tenth of a second, and the sound before would play it so long)
    withExtendedLifetime(patch.waves.map { $0?.table() }) {
      whole.withLock {
        for osc in own.indices { give(patch.waves[osc], osc) }
        synth_set_patch(raw, patch.values, patch.routes.map { $0?.raw ?? synth_route() })
      }
    }
  }

  /// How long it rings on after the last note is let go, in seconds; `SYNTH_TAIL_MOST` for echoes without an end.
  public var tail: Double { synth_tail(raw) }

  /// Whose notes they are, so that no two bend each other's (synthcore.h: hands): a host's, the instruments', the screen's.
  public static let host = 0, instruments = 1..<(Int(SYNTH_HANDS) - 1), screen = Int(SYNTH_HANDS) - 1
  /// A MIDI message from any thread, heard from the next sound that is made. `[0xFF]`: the hand lets go of everything, and is
  /// somebody else's from now on. False: too many were said that nothing has made a sound of yet.
  @discardableResult public func say(_ hand: Int, _ bytes: [UInt8]) -> Bool {
    synth_say(raw, Int32(hand), Int32(bytes[0]), bytes.count > 1 ? Int32(bytes[1]) : 0, bytes.count > 2 ? Int32(bytes[2]) : 0) == 1
  }
  /// How many wait to be heard.
  public var unheard: Int { Int(synth_unheard(raw)) }
  public var played: SynthPlayed {
    var p = synth_played()
    synth_played_read(raw, &p)
    return SynthPlayed(p)
  }

  /// Every note stops, and every echo.
  public func hush() { synth_hush(raw) }

  public var stats: synth_stats {
    var s = synth_stats()
    synth_stats_read(raw, &s)
    return s
  }
}
