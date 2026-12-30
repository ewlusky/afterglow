// GlowKit – the hub's control rules (ADR-001 D7, Slice 2): pure values, tested on Linux (KitTests/HubControlTests.swift).
// A glass finger on a pad's XY: x across (0 left .. 1 right) and y up (0 bottom .. 1 top) are bipolar offsets around
// rest; z (pressure 0..1) is a unipolar offset above rest. The host posts the rule's events on GLOW_PORT_SCREEN as
// PE_MOD (HubPE.mod) or PE_MOD_REST (HubPE.modRest).

import Foundation

/// One event a control rule asks the host to post: a modulation value (0..65535, 32768 is rest) or a rest, for one
/// AGM_* destination (HubAGM).
public struct HubControlEvent: Equatable {
  public enum Kind: Equatable {
    case mod(Int)
    case rest
  }
  public let destination: Int
  public let kind: Kind

  public init(destination: Int, kind: Kind) {
    self.destination = destination
    self.kind = kind
  }

  /// The player's event (PE_MOD or PE_MOD_REST), its a and its b, for glow_post on GLOW_PORT_SCREEN.
  public var post: (event: Int, a: Int, b: Int) {
    switch kind {
    case .mod(let b): return (event: HubPE.mod, a: destination, b: b)
    case .rest: return (event: HubPE.modRest, a: destination, b: 0)
    }
  }
}

/// A finger on a 15 x 15 pad as a control (ADR-001 D7): up to three destinations among AGM_* (HubAGM), -1 for an
/// axis not used. Inputs outside 0..1 are clamped (a missing number rests x and y, and z at 0). Lifting emits a rest
/// for every destination configured.
public struct XYPadRule: Equatable {
  public var x: Int
  public var y: Int
  public var z: Int
  /// A finger is down (the last touch asked for values).
  public private(set) var down = false
  /// What the finger that is down has moved: it is put to rest even when the axes are given to others meanwhile.
  private var moved: [Int] = []

  public init(x: Int = -1, y: Int = -1, z: Int = -1) {
    self.x = x
    self.y = y
    self.z = z
  }

  /// The destinations this rule writes, in x, y, z order; at most three.
  public var destinations: [Int] { [x, y, z].filter { $0 >= 0 } }

  /// A touch moved (or landed): the values for the destinations configured. x across and y up are bipolar (-1..1
  /// around 32768); z is unipolar (0..1 above 32768).
  public mutating func touch(x nx: Double, y ny: Double, z nz: Double) -> [HubControlEvent] {
    down = true
    let now = destinations
    var out = moved.filter { !now.contains($0) }.map { HubControlEvent(destination: $0, kind: .rest) }
    moved = now
    if x >= 0 { out.append(HubControlEvent(destination: x, kind: .mod(XYPadRule.bipolar(nx)))) }
    if y >= 0 { out.append(HubControlEvent(destination: y, kind: .mod(XYPadRule.bipolar(ny)))) }
    if z >= 0 { out.append(HubControlEvent(destination: z, kind: .mod(XYPadRule.unipolar(nz)))) }
    return out
  }

  /// The finger lifted: a rest for every destination configured, and no finger down.
  public mutating func lift() -> [HubControlEvent] {
    down = false
    let all = destinations + moved.filter { !destinations.contains($0) }
    moved = []
    return all.map { HubControlEvent(destination: $0, kind: .rest) }
  }

  private static func unit(_ v: Double, _ fallback: Double) -> Double {
    guard v.isFinite else { return fallback }
    return v < 0 ? 0 : v > 1 ? 1 : v
  }

  static func bipolar(_ v: Double) -> Int {
    let b = (32768.0 + (unit(v, 0.5) * 2.0 - 1.0) * 32768.0).rounded()
    return max(0, min(65535, Int(b)))
  }

  static func unipolar(_ v: Double) -> Int {
    let b = (32768.0 + unit(v, 0) * 32767.0).rounded()
    return max(0, min(65535, Int(b)))
  }
}
