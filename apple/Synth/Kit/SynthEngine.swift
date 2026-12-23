// SynthKit - SynthCore for Swift: the parameters, and a synth's settings from any thread.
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

/// One synth. Its settings may be read and changed from any thread; its sound is made by whoever holds `raw` on the
/// audio thread (AU/synth_au.m).
public final class SynthEngine {
  public let raw: OpaquePointer
  private let whole = NSLock()                       // (one patch at a time: synthcore.h)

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

  /// Every note stops.
  public func hush() { synth_hush(raw) }

  public var stats: synth_stats {
    var s = synth_stats()
    synth_stats_read(raw, &s)
    return s
  }
}
