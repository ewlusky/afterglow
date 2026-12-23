// SynthKit - a patch: a sound's settings with a name, as a small JSON file a person can read.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
//   { "format": "synth-patch", "version": 1, "name": "Glass", "params": { "amp.attack": 0.005, "play.strike_curve": "Soft" } }
//
// Values are the things themselves (seconds, decibels, a choice by its name), so a patch still means the same when a
// range has grown or a list has another choice. A parameter the patch does not name is at its start: that is how a patch
// from before the parameter was there sounded. One this version does not know is passed over.

import Foundation

public struct SynthPatch: Equatable {
  public enum Unreadable: Error, Equatable {
    case notAPatch
    /// Written by a later version whose patches read another way.
    case newer(Int)
  }

  public static let format = "synth-patch"
  /// Goes up only when a patch written before has to be read another way, and then the old way stays here too.
  public static let version = 1

  public var name: String
  /// In the order of `SynthParam.all`.
  public var values: [Float]

  /// The sound a new synth has.
  public init(name: String = "Init", values: [Float] = SynthParam.all.map { $0.start }) {
    self.name = name
    self.values = values
  }

  public init(data: Data) throws {
    guard let file = try? JSONDecoder().decode(File.self, from: data), file.format == SynthPatch.format else { throw Unreadable.notAPatch }
    guard file.version <= SynthPatch.version else { throw Unreadable.newer(file.version) }
    name = file.name
    values = SynthParam.all.map { p in
      switch file.params[p.key] {
      case .number(let v)? where p.kind != .choice: return p.fit(v)
      case .choice(let c)?: return p.choices.firstIndex(of: c).map(Float.init) ?? p.start
      default: return p.start
      }
    }
  }

  public func data() -> Data {
    var params: [String: Value] = [:]
    for (p, v) in zip(SynthParam.all, values) { params[p.key] = p.kind == .choice ? .choice(p.choices[Int(p.fit(v))]) : .number(p.fit(v)) }
    let coder = JSONEncoder()
    coder.outputFormatting = [.prettyPrinted, .sortedKeys]
    // (numbers and names: there is nothing in it that could not be written)
    return try! coder.encode(File(format: SynthPatch.format, version: SynthPatch.version, name: name, params: params))
  }

  private struct File: Codable {
    let format: String
    let version: Int
    let name: String
    let params: [String: Value]
  }

  private enum Value: Codable {
    case number(Float)
    case choice(String)
    case neither                                     // (something else stands there: as if it were not there)

    init(from decoder: Decoder) throws {
      let box = try decoder.singleValueContainer()
      if let v = try? box.decode(Float.self) { self = .number(v) }
      else if let c = try? box.decode(String.self) { self = .choice(c) }
      else { self = .neither }
    }

    func encode(to encoder: Encoder) throws {
      var box = encoder.singleValueContainer()
      switch self {
      case .number(let v): try box.encode(v)
      case .choice(let c): try box.encode(c)
      case .neither: try box.encodeNil()
      }
    }
  }
}
