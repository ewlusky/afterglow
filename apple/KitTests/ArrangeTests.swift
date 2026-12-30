// ATELIER's tests – the letters and the arrangement on the loops' page (Arrange/Arranging.swift), without a screen.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import XCTest
import GlowKit
@testable import Atelier

final class ArrangeTests: XCTestCase {
  private func sets(_ bars: [[Int]], at: Int = 0) -> [LoopSet] {
    bars.map { b in LoopSet(bars: b + [Int](repeating: 0, count: Parts.most - b.count), at: at) }
  }

  func testTheArrangementHasRoomOverRowsThatCanBeRead() {
    XCTAssertEqual(Arranging.room(266), 0, "none in a small module of the bench")
    for h in stride(from: 300.0, through: 1100, by: 7) {
      let over = Arranging.room(h)
      guard over > 0 else { continue }
      let l = LoopsLayout(width: 1000, height: h - over, parts: 4)
      XCTAssertGreaterThanOrEqual(l.row, 56, "\(h)")
      XCTAssertLessThanOrEqual(over + l.rows + LoopsLayout.over + LoopsLayout.foot, h + 0.01, "\(h)")
    }
    XCTAssertGreaterThan(Arranging.room(480), 0, "an iPad mini on its side has it")
  }

  func testAFootIsALetterOrBeginsOne() {
    var l = GlowLetters()
    let none = sets([[0], [0], [0], [0]])
    XCTAssertEqual(Arranging.foot(l, none, 0), .letter(plays: true, comes: false), "A is there from the start")
    XCTAssertEqual(Arranging.foot(l, none, 1), .begin(copy: false), "with nothing to copy")
    let two = sets([[4, 4], [0, 2], [2, 0], [0, 0]])
    l.bars = 4
    l.next = 1
    l.asked = .bar
    XCTAssertEqual(Arranging.foot(l, two, 1), .letter(plays: false, comes: true))
    XCTAssertEqual(Arranging.foot(l, two, 2), .begin(copy: true))
    XCTAssertEqual(Arranging.says(.letter(plays: false, comes: true), asked: .bar).hint, "Calls it off")
    XCTAssertEqual(Arranging.says(.letter(plays: false, comes: true), asked: .no).value, "Next in the arrangement")
    l.next = 2
    XCTAssertEqual(Arranging.foot(l, two, 2), .letter(plays: false, comes: true), "a new one on its way, with nothing in it yet")
  }

  func testATapCallsOffTheLetterThatWasAskedFor() {
    var l = GlowLetters()
    l.next = 1
    l.asked = .end
    XCTAssertTrue(Arranging.tap(l, 1) == (atEnd: true, off: true), "asked for the end: the same once more takes it back")
    XCTAssertTrue(Arranging.tap(l, 2) == (atEnd: false, off: false), "another one instead, on the bar")
    l.asked = .bar
    XCTAssertTrue(Arranging.tap(l, 1) == (atEnd: false, off: true))
    l.asked = .no
    XCTAssertTrue(Arranging.tap(l, 1) == (atEnd: false, off: false), "the arrangement's next one, asked for by hand")
  }

  func testTheStripShowsWhichPlaceComesNext() {
    var l = GlowLetters()
    l.order = [0, 0, 1, 0]
    l.next = 0
    XCTAssertNil(Arranging.comes(l), "it does not play")
    l.song = .on
    XCTAssertEqual(Arranging.comes(l), 0, "begun while another letter plays: its first")
    l.step = 0
    XCTAssertEqual(Arranging.comes(l), 1, "the second A, not the first")
    l.step = 1
    l.next = 1
    XCTAssertEqual(Arranging.comes(l), 2)
    l.step = 3
    l.next = 0
    XCTAssertEqual(Arranging.comes(l), 0, "round again")
    l.next = nil
    XCTAssertNil(Arranging.comes(l), "it stays")
    l.next = 1
    l.asked = .bar
    XCTAssertNil(Arranging.comes(l), "asked for by hand")
  }

  func testTheWords() {
    var l = GlowLetters()
    XCTAssertEqual(Arranging.play(l).words, "Play it")
    l.song = .on
    XCTAssertTrue(Arranging.play(l).on)
    l.song = .paused
    XCTAssertEqual(Arranging.play(l).words, "Back to it")
    for any in [false, true] {
      for writes in [false, true] {
        for parts in 1...4 { XCTAssertLessThan(Arranging.words(l, any: any, parts: parts, writes: writes).count, 46) }
      }
    }
  }
}
