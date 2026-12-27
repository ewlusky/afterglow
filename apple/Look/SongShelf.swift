// The look of both apps – the songs a person has: each a file of its own, with everything that makes it that song.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// The song that is open is not read from here: it is kept as it is played (its settings in the app's own, its loops in
// Kit/GlowLoops.swift) and is put on the shelf when another one opens (SongKeeper.swift). What a song is but for its loops
// each app says itself: its `SongBody` (App/SongBody.swift, Atelier/SongBody.swift). Nothing of Apple's here: tested on Linux
// too (KitTests/LookTests.swift, KitTests/DeskTests.swift).

import Foundation
import GlowCore

/// In its file the body's parts stand beside the name and the loops, each under a word of its own. A part that a later build
/// adds (a module's settings) is one more word: a build that does not know it opens the song without it, and `SongBody` gives
/// a song from before it what a new song has. The words here are taken.
struct SavedSong: Codable, Equatable {
  /// What this build writes. A file with a larger number is a newer app's: it is left alone.
  static let format = 1

  let id: UUID
  var name: String
  var changed = Date()
  var body: SongBody
  /// Every loop of every slot (glowcore.h glow_song_*).
  var loops: Data

  init(id: UUID, name: String, body: SongBody, loops: Data) {
    self.id = id
    self.name = name
    self.body = body
    self.loops = loops
  }

  private enum Keys: String, CodingKey { case format, id, name, changed, loops }

  func encode(to encoder: Encoder) throws {
    try body.encode(to: encoder)
    var c = encoder.container(keyedBy: Keys.self)
    try c.encode(SavedSong.format, forKey: .format)
    try c.encode(id, forKey: .id)
    try c.encode(name, forKey: .name)
    try c.encode(changed, forKey: .changed)
    try c.encode(loops, forKey: .loops)
  }

  init(from decoder: Decoder) throws {
    let c = try decoder.container(keyedBy: Keys.self)
    guard try c.decode(Int.self, forKey: .format) <= SavedSong.format else {
      throw DecodingError.dataCorruptedError(forKey: .format, in: c, debugDescription: "a newer app's song")
    }
    id = try c.decode(UUID.self, forKey: .id)
    name = try c.decode(String.self, forKey: .name)
    changed = try c.decode(Date.self, forKey: .changed)
    loops = try c.decode(Data.self, forKey: .loops)
    body = try SongBody(from: decoder)
  }

  /// How many loops it has (their file's head says it).
  var count: Int { max(0, Int(glow_song_loops([UInt8](loops.prefix(16)), Int32(min(16, loops.count))))) }
}

struct SongShelf {
  let folder: URL

  /// Beside the loops' own file: iOS never empties it, and it goes into a backup.
  static func home() -> URL? {
    FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first?.appendingPathComponent("Songs", isDirectory: true)
  }

  private func file(_ id: UUID) -> URL { folder.appendingPathComponent(id.uuidString + ".json") }

  /// Every song that can be read, the last one played first.
  func all() -> [SavedSong] {
    let files = (try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil)) ?? []
    return files.filter { $0.pathExtension == "json" }.compactMap { UUID(uuidString: $0.deletingPathExtension().lastPathComponent) }
      .compactMap(read).sorted { $0.changed > $1.changed }
  }

  func read(_ id: UUID) -> SavedSong? {
    guard let data = try? Data(contentsOf: file(id)), let s = try? JSONDecoder().decode(SavedSong.self, from: data), s.id == id else { return nil }
    return s
  }

  /// Written whole or not at all: what was there before stays when it fails.
  func write(_ s: SavedSong) throws {
    try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
    try JSONEncoder().encode(s).write(to: file(s.id), options: .atomic)
  }

  func remove(_ id: UUID) throws { try FileManager.default.removeItem(at: file(id)) }

  // MARK: a song that was being opened when the app was ended

  /// What is still to do for the song that was `coming`.
  enum Rest: Equatable {
    /// All of it: the one before it was still open.
    case all
    /// Its settings are here, and may have been changed since; the loops here are still the other song's.
    case loops
    /// Nothing: its loops are here too, and may have been changed since; or a loop was made in the song before it after that
    /// was put away, and that one stays open.
    case nothing
  }
  /// `open`: whose the app's settings are. `kept`: the loops' file. `before`: the loops the other song was put away with.
  static func rest(open: UUID, coming: UUID, kept: Data, before: Data?) -> Rest {
    if open != coming { return before == nil || kept == before ? .all : .nothing }
    return kept == before ? .loops : .nothing
  }

  // MARK: names

  /// "Song 3": the first number nobody has.
  static func newName(beside names: [String]) -> String {
    var n = 1
    while names.contains("Song \(n)") { n += 1 }
    return "Song \(n)"
  }

  /// "Rain copy", then "Rain copy 2".
  static func copyName(of name: String, beside names: [String]) -> String {
    var n = 1, new = name + " copy"
    while names.contains(new) {
      n += 1
      new = "\(name) copy \(n)"
    }
    return new
  }

  /// What a person typed, as a name; nil: nothing is left of it.
  static func tidy(_ typed: String) -> String? {
    let s = typed.components(separatedBy: .newlines).joined(separator: " ").trimmingCharacters(in: .whitespaces)
    return s.isEmpty ? nil : String(s.prefix(60))
  }

  /// A recording's file: the song's name without what no file name may have, and the moment.
  static func soundFile(_ name: String, _ now: Date, zone: TimeZone = .current) -> String {
    let bad = CharacterSet(charactersIn: "/\\:*?\"<>|").union(.controlCharacters)
    let plain = name.components(separatedBy: bad).joined(separator: " ").trimmingCharacters(in: CharacterSet(charactersIn: ". "))
    let f = DateFormatter()
    f.locale = Locale(identifier: "en_US_POSIX")
    f.timeZone = zone
    f.dateFormat = "yyyy-MM-dd HH.mm.ss"
    return (plain.isEmpty ? "Song" : plain) + " " + f.string(from: now) + ".wav"
  }
}

/// Recordings of the sound (Kit/GlowTake.swift) that were still being made when the app was ended.
enum CutTake {
  /// A frame: two channels of 24 bits.
  static let frame: UInt64 = 6

  /// Each is made a whole file and goes where the finished ones are. How many.
  static func rescue(from: URL, to: URL) -> Int {
    let files = FileManager.default
    let left = ((try? files.contentsOfDirectory(at: from, includingPropertiesForKeys: nil)) ?? []).filter { $0.pathExtension == "wav" }
    var n = 0
    for f in left {
      guard let whole = try? mend(f) else { continue }                    // (it cannot be read just now: next time)
      guard whole else {
        try? files.removeItem(at: f)                                      // (nothing was heard yet)
        continue
      }
      try? files.createDirectory(at: to, withIntermediateDirectories: true)
      if (try? files.moveItem(at: f, to: to.appendingPathComponent(f.lastPathComponent))) != nil { n += 1 }
    }
    return n
  }

  /// A WAV says at its head how long it is, and one that was never closed says it wrong: it gets the length it has.
  /// False: there is no sound in it.
  static func mend(_ file: URL) throws -> Bool {
    let h = try FileHandle(forUpdating: file)
    defer { try? h.close() }
    let size = try h.seekToEnd()
    try h.seek(toOffset: 0)
    let head = [UInt8](try h.read(upToCount: 65_536) ?? Data())
    func word(_ at: Int) -> String { String(decoding: head[at..<at + 4], as: UTF8.self) }
    guard head.count >= 12, word(0) == "RIFF", word(8) == "WAVE" else { return false }
    var at = 12
    while at + 8 <= head.count, word(at) != "data" {
      var n = 0
      for i in 0..<4 { n |= Int(head[at + 4 + i]) << (8 * i) }
      at += 8 + n + n % 2
    }
    guard at + 8 <= head.count else { return false }
    let start = UInt64(at + 8), sound = (max(size, start) - start) / frame * frame
    guard sound > 0, start + sound - 8 <= UInt64(UInt32.max) else { return false }
    func put(_ n: UInt64, _ to: Int) throws {
      try h.seek(toOffset: UInt64(to))
      let four: [UInt8] = (0..<4).map { UInt8(truncatingIfNeeded: n >> (8 * $0)) }
      try h.write(contentsOf: Data(four))
    }
    try put(sound, at + 4)
    try put(start + sound - 8, 4)
    try h.truncate(atOffset: start + sound)
    return true
  }
}
/// Recordings of the sound (Kit/GlowTake.swift) that were still being made when the app was ended.
enum CutTake {
  /// A frame: two channels of 24 bits.
  static let frame: UInt64 = 6

  /// Each is made a whole file and goes where the finished ones are. How many.
  static func rescue(from: URL, to: URL) -> Int {
    let files = FileManager.default
    let left = ((try? files.contentsOfDirectory(at: from, includingPropertiesForKeys: nil)) ?? []).filter { $0.pathExtension == "wav" }
    var n = 0
    for f in left {
      guard let whole = try? mend(f) else { continue }                    // (it cannot be read just now: next time)
      guard whole else {
        try? files.removeItem(at: f)                                      // (nothing was heard yet)
        continue
      }
      try? files.createDirectory(at: to, withIntermediateDirectories: true)
      if (try? files.moveItem(at: f, to: to.appendingPathComponent(f.lastPathComponent))) != nil { n += 1 }
    }
    return n
  }

  /// A WAV says at its head how long it is, and one that was never closed says it wrong: it gets the length it has.
  /// False: there is no sound in it.
  static func mend(_ file: URL) throws -> Bool {
    let h = try FileHandle(forUpdating: file)
    defer { try? h.close() }
    let size = try h.seekToEnd()
    try h.seek(toOffset: 0)
    let head = [UInt8](try h.read(upToCount: 65_536) ?? Data())
    func word(_ at: Int) -> String { String(decoding: head[at..<at + 4], as: UTF8.self) }
    guard head.count >= 12, word(0) == "RIFF", word(8) == "WAVE" else { return false }
    var at = 12
    while at + 8 <= head.count, word(at) != "data" {
      var n = 0
      for i in 0..<4 { n |= Int(head[at + 4 + i]) << (8 * i) }
      at += 8 + n + n % 2
    }
    guard at + 8 <= head.count else { return false }
    let start = UInt64(at + 8), sound = (max(size, start) - start) / frame * frame
    guard sound > 0, start + sound - 8 <= UInt64(UInt32.max) else { return false }
    func put(_ n: UInt64, _ to: Int) throws {
      try h.seek(toOffset: UInt64(to))
      let four: [UInt8] = (0..<4).map { UInt8(truncatingIfNeeded: n >> (8 * $0)) }
      try h.write(contentsOf: Data(four))
    }
    try put(sound, at + 4)
    try put(start + sound - 8, 4)
    try h.truncate(atOffset: start + sound)
    return true
  }
}
