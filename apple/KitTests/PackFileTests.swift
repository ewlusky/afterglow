// GlowKit's tests – what a pack of one's own says of itself (GlowPackFile.swift): that it is read, that nothing in it is believed
// unchecked, and which packs are read for those that are wanted. Needs nothing of Apple's: it runs on Linux too (linux.sh). The
// zips themselves: LibraryTests.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import XCTest
import GlowKit

final class PackFileTests: XCTestCase {
  private func file(_ json: String) throws -> GlowPackFile { try GlowPackFile(Data(json.utf8)) }

  func testWhatItSays() throws {
    let row = "[" + Array(repeating: "50", count: 39).joined(separator: ",") + ",120]", seven = "[" + Array(repeating: row, count: 7).joined(separator: ",") + "]"
    let p = try file("""
      {"glowpack": 1, "id": "low-end", "name": " Low End ", "line": "Basses", "version": 3, "kind": "sounds", "colours": ["#FF8800", "#102030"], "cover": "cover.jpg",
       "needs": ["shared-1", "low-end", "../x"], "more": {"later": true}, "sounds": [
        {"id": "low-end/Sub One", "name": "Sub One", "category": "Bass", "engine": "Equator2", "tags": ["warm"], "memory_mb": 12.5, "load": 0.2, "shape": \(seven)},
        {"id": "low-end/Two", "shape": [[1, 2]]}, {"id": "low-end/two"}, {"id": "another/Three"}, {"id": "low-end/"}, {"name": "Four"}]}
      """)
    XCTAssertEqual([p.id, p.name, p.line, p.cover ?? ""], ["low-end", "Low End", "Basses", "cover.jpg"])
    XCTAssertEqual(p.version, 3)
    XCTAssertFalse(p.isSamples)
    XCTAssertEqual(p.colours, [0xFF8800, 0x102030])
    XCTAssertEqual(p.needs, ["shared-1"], "itself, and what is no id, are left out")
    XCTAssertEqual(p.sounds.map { $0.id }, ["low-end/Sub One", "low-end/Two"], "one of each, and only its own")
    XCTAssertEqual(p.sounds.map { $0.name }, ["Sub One", "Two"], "a sound without a name has its id's")
    XCTAssertEqual(p.sounds[0].shape?.count, 7)
    XCTAssertEqual(p.sounds[0].shape?[0].suffix(2), [50, 99])
    XCTAssertNil(p.sounds[1].shape, "a picture that is not whole is none")
  }

  func testWhatItLeavesOut() throws {
    let p = try file(#"{"glowpack": 1, "id": "a1", "colours": ["red"]}"#)
    XCTAssertEqual([p.name, p.line], ["a1", ""])
    XCTAssertEqual(p.colours.count, 2)
    XCTAssertNil(p.cover)
    XCTAssertTrue(p.sounds.isEmpty)
    XCTAssertLessThanOrEqual(try file(#"{"glowpack": 1, "id": "a", "name": "\#(String(repeating: "long ", count: 30))"}"#).name.count, 40)
    XCTAssertTrue(try file(#"{"glowpack": 1, "id": "s", "kind": "samples", "sounds": [{"id": "s/x"}]}"#).sounds.isEmpty, "recordings are nothing to choose from")
  }

  /// Pictures that came after the packs did: a small file with only those.
  func testAFileOfCovers() throws {
    let c = try file(##"{"glowpack": 1, "id": "covers", "kind": "covers", "version": 4, "covers": {"low-end": {"cover": "low-end.jpg", "colours": ["#102030", "#FF8800"]}, "../up": {"cover": "x.jpg"}, "air": {}, "odd": {"cover": "odd.jpg", "colours": ["red"]}}, "sounds": [{"id": "covers/x"}]}"##)
    XCTAssertTrue(c.isCovers)
    XCTAssertEqual(c.covers, ["low-end": .init(file: "low-end.jpg", colours: [0x102030, 0xFF8800]), "odd": .init(file: "odd.jpg", colours: nil)], "only for what can be a pack, and a picture that has a name")
    XCTAssertTrue(c.sounds.isEmpty)
    XCTAssertFalse(c.isSamples)
    let pack = try file(#"{"glowpack": 1, "id": "a", "covers": {"b": {"cover": "b.jpg"}}}"#)
    XCTAssertFalse(pack.isCovers, "a pack has a picture of itself alone")
  }

  func testWhatIsNone() {
    for (json, said) in [("not json", "does not read"), (#"{"id": "a"}"#, "does not read"), (#"{"glowpack": 2, "id": "a"}"#, "newer version"), (#"{"glowpack": 1}"#, "no id"), (#"{"glowpack": 1, "id": "A b"}"#, "no id"), (#"{"glowpack": 1, "id": "../up"}"#, "no id"), (#"{"glowpack": 1, "id": "c", "kind": "covers"}"#, "none in it")] {
      XCTAssertThrowsError(try file(json), json) { XCTAssertTrue($0.localizedDescription.contains(said), "\(json): \($0.localizedDescription)") }
    }
  }

  func testWhatIsReadWithIt() throws {
    func pack(_ id: String, _ needs: [String]) throws -> GlowPackFile {
      try GlowPackFile(try JSONSerialization.data(withJSONObject: ["glowpack": 1, "id": id, "needs": needs] as [String: Any]))
    }
    let all = [try pack("a", ["s1"]), try pack("b", ["s1", "s2"]), try pack("s1", ["s2"]), try pack("s2", ["s1"]), try pack("c", ["gone"])]
    XCTAssertEqual(GlowPackFile.read(["a"], of: all), ["a", "s1", "s2"], "and what that needs, though they need each other")
    XCTAssertEqual(GlowPackFile.read(["c", "nobody"], of: all), ["c"], "only what is there")
    XCTAssertEqual(GlowPackFile.read([], of: all), [])
  }

  /// A sound heard by itself, before its pack is turned on: off to the side, on an engine of its own.
  func testATasteOfASound() throws {
    GlowEngine.spare.lock()
    defer { GlowEngine.spare.unlock() }
    let engine = try XCTUnwrap(GlowEngine(sampleRate: 48_000)), kit = try XCTUnwrap((0..<engine.builtinCount).first { engine.soundIsKit($0) })
    for sound in [0, kit] {
      let heard = engine.taste(of: sound), peak = heard.map { abs($0) }.max() ?? 0
      XCTAssertEqual(Double(heard.count), 2 * 2.4 * 48_000, accuracy: 256)
      XCTAssertGreaterThan(peak, 0.02, "sound \(sound)")
      XCTAssertLessThanOrEqual(peak, 1)
      let wav = GlowEngine.wav(heard, sampleRate: 48_000)
      XCTAssertEqual(wav.count, 44 + heard.count * 2)
      XCTAssertEqual(Array(wav.prefix(4)), Array("RIFF".utf8))
    }
  }

  func testASoundsPackByItsId() {
    let id = GlowPackFile.shelf + "low-end/Sub / One"
    XCTAssertEqual(GlowPackFile.pack(of: id + "\u{1F}module"), "low-end")
    XCTAssertEqual(GlowPackFile.sound(in: id + "\u{1F}module"), "Sub / One")
    XCTAssertNil(GlowPackFile.pack(of: "Plain.zip/Pack/Sound"))
    XCTAssertEqual(GlowPackFile.sound(in: "Plain.zip/Pack/Sound"), "Sound")
  }
}
