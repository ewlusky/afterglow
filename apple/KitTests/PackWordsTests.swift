// GlowKit's tests – what a person is told of a zip that does not work (GlowPackWords.swift): that each says what to do about it,
// and which one is said of what. Needs nothing of Apple's: it runs on Linux too (linux.sh). The zips themselves: LibraryTests.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import XCTest
import GlowKit

final class PackWordsTests: XCTestCase {
  private func unread(_ why: String, _ head: String, _ size: Int = 4000) -> String { GlowPackWords.unread(why, head: [UInt8](head.utf8), size: size) }

  func testAFileThatDoesNotOpen() {
    XCTAssertTrue(unread("not a zip file", "PK\u{3}\u{4}").contains("Part of it is missing. Copy or download it again"), "its beginning is a zip's: the end did not come along")
    for why in ["a damaged central directory", "a zip cut short", "an entry cut short", "a damaged entry", "a ZIP64 file without its locator", "a damaged ZIP64 record"] {
      XCTAssertTrue(unread(why, "xxxx").contains("Part of it is missing"), why)
      XCTAssertTrue(unread(why, "PK\u{3}\u{4}").contains("put them together on a computer"), why)
    }
    XCTAssertTrue(unread("not a zip file", "xxxx").contains("If the pack came in several files"), "the second part of one")
    XCTAssertTrue(unread("not a zip file", "Rar!").contains("RAR"))
    XCTAssertTrue(unread("not a zip file", "7z\u{1}").contains("7z file"))
    XCTAssertTrue(unread("not a zip file", "<!DOCTYPE html>").contains("web page"))
    XCTAssertTrue(unread("not a zip file", "", 0).contains("still be downloading"))
    XCTAssertTrue(unread("an entry that does not unpack to its size", "PK").contains("password"))
    XCTAssertTrue(unread("no memory", "PK").contains("Try again"), "nothing is said against the file when the phone was the trouble")
  }

  func testAZipWithNothingToPlay() {
    XCTAssertTrue(GlowPackWords.nothing(in: ["Pack/Samples/a.roliaudio", "Pack/Pack.manifest"]).contains("only ROLI’s own apps open"))
    XCTAssertTrue(GlowPackWords.nothing(in: ["Pack.zip"]).contains("There is another zip in it"))
    XCTAssertTrue(GlowPackWords.nothing(in: ["a/One.ZIP", "a/Two.zip", "a/note.txt"]).contains("There are 2 zips in it"))
    XCTAssertTrue(GlowPackWords.nothing(in: ["a/1.wav", "a/2.FLAC"]).contains("There are 2 recordings in it"))
    XCTAssertTrue(GlowPackWords.nothing(in: ["a/1.wav"]).contains("all its parts have to be in one zip"))
    XCTAssertEqual(GlowPackWords.nothing(in: ["readme", ".hidden", "a.b/c"]), "There is no sound in it that can be played here.")
  }

  func testASoundThatDoesNotGetReady() {
    let locked = ["P/a.equatorpreset", "P/s.roliaudio"], open = ["P/a.equatorpreset", "P/s.flac"]
    XCTAssertTrue(GlowPackWords.cannotPlay("samples of it are in none of the zips", names: locked).contains("locked files"))
    XCTAssertTrue(GlowPackWords.cannotPlay("samples of it are in none of the zips", names: open).contains("another zip of the same library"))
    XCTAssertEqual(GlowPackWords.cannotPlay("it needs the zip \"Tropic Samples\"", names: open), "Its recordings are in \"Tropic Samples\". Add that zip too.")
    XCTAssertEqual(GlowPackWords.cannotPlay("it stopped by itself", names: open), "it stopped by itself", "what has no better words is said as it is")
    XCTAssertFalse(GlowPackWords.locked(["P/s.roliaudio", "P/s.wav"]), "beside open recordings the locked ones do no harm")
  }
}
