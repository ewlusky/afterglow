// SynthKit - a wave of a person's own: the forms that Morph goes through, out of a wavetable's file or any sound with a note.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// What is kept of it is small (at most 1 MB) and travels inside the sound that uses it (SynthPatch.swift), so that a host's
// project and a sound that is sent to somebody are whole. What is played is worked out from that, up to 30 MB of it: it is
// there only while a synth or a picture has it.

import Foundation
import SynthCore

/// What is played of a wave (synth_table.h). Whoever plays or draws it holds on to it.
public final class SynthTable {
  let raw: OpaquePointer
  init(_ raw: OpaquePointer) { self.raw = raw }
  deinit { synth_table_free(raw) }
}

/// It never changes: another one is another object. Any thread.
public final class SynthWave: Equatable {
  /// Its file's, without the ending.
  public let name: String
  public let forms: Int
  /// How many samples each form has.
  public let size: Int
  /// Form after form, 16 bits each, the low byte first.
  let samples: Data
  private let lock = NSLock()
  private weak var made: SynthTable?

  /// Nil for what never was one.
  init?(name: String, forms: Int, size: Int, samples: Data) {
    guard (1...Int(SYNTH_TABLE_FORMS)).contains(forms), (64...Int(SYNTH_TABLE_SIZE)).contains(size), size & (size - 1) == 0,
          samples.count == 2 * forms * size else { return nil }
    self.name = name
    self.forms = forms
    self.size = size
    self.samples = samples
  }

  init(name: String, _ table: SynthTable) {
    self.name = name
    forms = Int(synth_table_forms(table.raw))
    size = Int(synth_table_size(table.raw))
    samples = Data(bytes: synth_table_kept(table.raw), count: 2 * forms * size)
    made = table
  }

  /// A name as one can stand on the screen, whoever wrote it.
  static func fit(_ name: String) -> String {
    let n = SynthShelf.name(name)
    return n.isEmpty ? "A wave" : n
  }

  public static func == (a: SynthWave, b: SynthWave) -> Bool {
    a === b || a.name == b.name && a.forms == b.forms && a.size == b.size && a.samples == b.samples
  }

  /// It is worked out when nobody has it: up to a tenth of a second for the largest. Nil: there is no memory for it, or its
  /// samples are spoiled.
  public func table() -> SynthTable? {
    lock.withLock {
      if let t = made { return t }
      var x = [Int16](repeating: 0, count: forms * size)
      _ = x.withUnsafeMutableBytes { samples.copyBytes(to: $0) }
      let t = synth_table_again(x, Int32(forms), Int32(size)).map(SynthTable.init)
      made = t
      return t
    }
  }

  // MARK: out of a file

  public struct Found {
    public let wave: SynthWave
    /// (held, so that it need not be worked out a second time)
    public let table: SynthTable
    /// The note it was found in, in Hz; nil: it was a wavetable, or one turn of a wave.
    public let note: Double?
  }
  public enum Unfit: Error {
    /// Nothing that can be read here.
    case noFile
    case silent
    case noNote
    case noMemory
  }

  /// A .wav or a .wt as it lies on the disk; its name without the ending. Up to half a second: never on the main thread.
  public static func read(_ file: Data, name: String) throws -> Found {
    var what: Int32 = 0
    return try found(file.withUnsafeBytes { b in b.baseAddress.flatMap { synth_table_open($0, b.count, &what) } }, what, name)
  }
  /// The samples of one channel.
  public static func listen(_ x: [Float], rate: Double, name: String) throws -> Found {
    var what: Int32 = 0
    return try found(synth_table_make(x, Int64(x.count), rate, 0, &what), what, name)
  }
  private static func found(_ raw: OpaquePointer?, _ what: Int32, _ name: String) throws -> Found {
    guard let raw = raw else {
      switch Int(what) {
      case SYNTH_TABLE_SILENT: throw Unfit.silent
      case SYNTH_TABLE_NO_NOTE: throw Unfit.noNote
      case SYNTH_TABLE_NO_MEMORY: throw Unfit.noMemory
      default: throw Unfit.noFile
      }
    }
    let table = SynthTable(raw), hz = synth_table_note(raw)
    return Found(wave: SynthWave(name: fit(name), table), table: table, note: hz > 0 ? hz : nil)
  }
}
