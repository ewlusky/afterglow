// GlowKit – what a pack of one's own says of itself: the glowpack.json at the top of its zip (tools/openpacks/README.md, "Packs of
// one's own"). It can be shown without reading the pack.
// Nothing of Apple's here: it is tested on Linux too (KitTests/PackFileTests.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation

public struct GlowPackFile: Equatable {
  /// The file's name in the zip, and the newest format this app reads.
  public static let name = "glowpack.json", format = 1

  public struct Sound: Equatable {
    /// "the pack's id/the sound's name": what a reader of the zip makes of it. It never changes.
    public let id: String
    public let name: String
    /// What it is, in the list's own word ("Bass", "Mallets"), and which engine plays it ("Equator2").
    public let category: String, engine: String
    public let tags: [String]
    /// How one note of it goes, for its picture: seven rows from low to high, 40 steps of 0 to 99 each over 2.4 seconds
    /// (struck at 0, let go at 1.5; a kit: kick, clap, hat and snare, 0.6 s apart). Nil where the pack does not say.
    public let shape: [[UInt8]]?
  }

  public let id: String
  public let name: String, line: String
  public let version: Int
  /// Only recordings that other packs play: it is not shown, and read with them.
  public let isSamples: Bool
  /// Only pictures of other packs, which came later than they did: a small file of its own, so that no pack has to be copied again for
  /// one. By the id of each pack it has one for. Empty in any other.
  public let covers: [String: Cover]
  public var isCovers: Bool { !covers.isEmpty }
  /// Two, 0xRRGGBB.
  public let colours: [UInt32]
  /// Its picture's name in the zip.
  public let cover: String?
  /// The ids of the packs of recordings it cannot do without.
  public let needs: [String]
  /// In the order they are shown.
  public let sounds: [Sound]

  /// A picture's name in the zip, and the two colours that go with it (nil: the pack keeps its own).
  public struct Cover: Equatable {
    public let file: String
    public let colours: [UInt32]?
    public init(file: String, colours: [UInt32]?) { (self.file, self.colours) = (file, colours) }
  }

  public struct Wrong: LocalizedError, Equatable {
    public let text: String
    public var errorDescription: String? { text }
  }

  private struct File: Decodable {
    struct Sound: Decodable { let id, name, category, engine: String?; let tags: [String]?; let shape: [[Int]]? }
    struct Cover: Decodable { let cover: String?; let colours: [String]? }
    let glowpack: Int
    let id, name, line, kind, cover: String?
    let version: Int?
    let colours, needs: [String]?
    let covers: [String: Cover]?
    let sounds: [Sound]?
  }

  /// The file's bytes read. Nothing it says is believed before it is checked: names are cut to what a page has room for, and a sound
  /// without a name or under another pack's id is left out.
  public init(_ data: Data) throws {
    guard let f = try? JSONDecoder().decode(File.self, from: data) else { throw Wrong(text: "Its glowpack.json does not read. Make or copy the pack again.") }
    guard f.glowpack <= GlowPackFile.format else { throw Wrong(text: "It is made for a newer version of the app.") }
    guard let id = f.id, GlowPackFile.isId(id) else { throw Wrong(text: "Its glowpack.json gives no id that can be used. Make the pack again.") }
    self.id = id
    name = GlowPackFile.short(f.name, 40) ?? id
    line = GlowPackFile.short(f.line, 90) ?? ""
    version = max(f.version ?? 1, 0)
    isSamples = f.kind == "samples"
    var pictures: [String: Cover] = [:]
    for (pack, c) in f.kind == "covers" ? f.covers ?? [:] : [:] {
      guard GlowPackFile.isId(pack), let file = c.cover, !file.isEmpty else { continue }
      let two = (c.colours ?? []).compactMap(GlowPackFile.colour)
      pictures[pack] = Cover(file: file, colours: two.count == 2 ? two : nil)
    }
    covers = pictures
    guard f.kind != "covers" || !covers.isEmpty else { throw Wrong(text: "It is a file of covers with none in it. Make it again.") }
    let two = (f.colours ?? []).compactMap(GlowPackFile.colour)
    colours = two.count >= 2 ? Array(two.prefix(2)) : [two.first ?? 0xF2E8D5, two.first ?? 0x8A7F70]
    cover = f.cover.flatMap { $0.isEmpty ? nil : $0 }
    needs = (f.needs ?? []).filter { GlowPackFile.isId($0) && $0 != id }
    var seen = Set<String>()
    sounds = isSamples || f.kind == "covers" ? [] : (f.sounds ?? []).compactMap { s -> Sound? in
      guard let i = s.id, i.hasPrefix(id + "/"), i.count > id.count + 1, seen.insert(i.lowercased()).inserted else { return nil }
      return Sound(id: i, name: GlowPackFile.short(s.name, 60) ?? String(i.dropFirst(id.count + 1)), category: s.category ?? "", engine: GlowPackFile.short(s.engine, 24) ?? "", tags: Array((s.tags ?? []).prefix(12)),
                   shape: GlowPackFile.shape(s.shape))
    }
  }

  /// Small letters, digits and -, at most 40.
  static func isId(_ s: String) -> Bool { !s.isEmpty && s.count <= 40 && s.utf8.allSatisfy { (97...122).contains($0) || (48...57).contains($0) || $0 == 45 } }
  private static func short(_ s: String?, _ most: Int) -> String? {
    guard let t = s?.trimmingCharacters(in: .whitespacesAndNewlines), !t.isEmpty else { return nil }
    return t.count <= most ? t : String(t.prefix(most - 1)) + "…"
  }
  private static func shape(_ rows: [[Int]]?) -> [[UInt8]]? {
    guard let rows = rows, rows.count == 7, rows.allSatisfy({ $0.count == 40 }) else { return nil }
    return rows.map { row in row.map { UInt8(min(max($0, 0), 99)) } }
  }
  private static func colour(_ s: String) -> UInt32? { s.count == 7 && s.hasPrefix("#") ? UInt32(s.dropFirst(), radix: 16) : nil }

  /// The id of one of its sounds as a song remembers it, whatever its zip is called. (No file's name has a slash in it.)
  public static let shelf = "/pack/"
  /// Which pack a sound is of, by that id: nil for one of a plain zip, a synth or the app itself.
  public static func pack(of sound: String) -> String? {
    guard sound.hasPrefix(shelf) else { return nil }
    return sound.dropFirst(shelf.count).split(separator: "/", maxSplits: 1).first.map(String.init)
  }
  /// The sound's name in such an id.
  public static func sound(in id: String) -> String {
    let base = id.prefix { $0 != "\u{1F}" }
    guard base.hasPrefix(shelf) else { return String(base.split(separator: "/").last ?? "") }
    return base.dropFirst(shelf.count).split(separator: "/", maxSplits: 1).dropFirst().first.map(String.init) ?? ""
  }

  /// Which of some packs are to be read: those that are wanted, and with them what they need.
  public static func read(_ wanted: Set<String>, of all: [GlowPackFile]) -> Set<String> {
    let by = Dictionary(all.map { ($0.id, $0) }, uniquingKeysWith: { a, _ in a })
    var out = Set<String>(), next = Array(wanted)
    while let id = next.popLast() { if let p = by[id], out.insert(id).inserted { next += p.needs } }
    return out
  }
}
