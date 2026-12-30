// GlowKit's tests – the Drums generator's pure rules (HubDrums.swift, ADR-001 Slice 1b): the bars a written loop gets
// and the pads' roles.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import XCTest
import GlowKit

final class HubDrumsTests: XCTestCase {
  func testGenLengthFollowsTheLoopsRule() {
    XCTAssertEqual(GenLength.bars(firstBars: 0, phrase: HubDrums.phraseBars), 4, "no loop yet: 4 bars")
    XCTAssertEqual(GenLength.bars(firstBars: 1, phrase: 4), 4)
    XCTAssertEqual(GenLength.bars(firstBars: 2, phrase: 4), 4)
    XCTAssertEqual(GenLength.bars(firstBars: 3, phrase: 4), 6, "a first loop of 3 bars against the 4-bar vary phrase")
    XCTAssertEqual(GenLength.bars(firstBars: 4, phrase: 4), 4)
    XCTAssertEqual(GenLength.bars(firstBars: 5, phrase: 4), 5)
    XCTAssertEqual(GenLength.bars(firstBars: 8, phrase: 4), 8)
    XCTAssertEqual(GenLength.bars(firstBars: 2, phrase: 8), 8)
    XCTAssertEqual(GenLength.bars(firstBars: 3, phrase: 8), 12)
    XCTAssertEqual(GenLength.bars(firstBars: 4, phrase: 5), 8)
    XCTAssertEqual(GenLength.bars(firstBars: 1, phrase: 9), 8, "at most eight times a first loop")
    XCTAssertEqual(GenLength.bars(firstBars: 0, phrase: 1), 4)
  }

  func testDrumRolesFromPadNames() {
    // the built-in kits' sixteen, by pad (ag_engine.c DRUMS)
    let builtIn: [HubDrumRole] = [.kick, .snare, .snare, .clap, .snare, .tom, .hat, .tom, .hat, .tom, .open, .perc,
                                  .perc, .cymbal, .perc, .fx]
    let names = ["KICK", "RIM", "SNARE", "CLAP", "SNARE 2", "TOM LO", "HAT", "TOM MID", "HAT 2", "TOM HI", "OPEN HAT",
                 "CONGA", "COWBELL", "CRASH", "SHAKER", "ZAP"]
    for pad in 0..<names.count { XCTAssertEqual(HubDrums.role(forPadName: names[pad], pad: pad), builtIn[pad], names[pad]) }
    // names alone, as a person's own kits have them
    XCTAssertEqual(HubDrums.role(forPadName: "Bass Drum"), .kick)
    XCTAssertEqual(HubDrums.role(forPadName: "808"), .kick)
    XCTAssertEqual(HubDrums.role(forPadName: "OH"), .open)
    XCTAssertEqual(HubDrums.role(forPadName: "Closed Hat"), .hat)
    XCTAssertEqual(HubDrums.role(forPadName: "Hand Clap"), .clap)
    XCTAssertEqual(HubDrums.role(forPadName: "Rimshot"), .snare)
    XCTAssertEqual(HubDrums.role(forPadName: "Ride Cymbal"), .cymbal)
    XCTAssertEqual(HubDrums.role(forPadName: "Floor Tom"), .tom)
    XCTAssertEqual(HubDrums.role(forPadName: "Cowbell"), .perc)
    XCTAssertEqual(HubDrums.role(forPadName: "Laser Zap"), .fx)
    XCTAssertEqual(HubDrums.role(forPadName: "Voice 1"), .none)
  }

  func testDefaultsAreTheEnginesGroove() {
    let d = HubDrums()
    XCTAssertEqual(d.style, 0)
    XCTAssertEqual(d.density, [0.6, 0.6, 0.5, 0.2] as [Double])
    XCTAssertEqual(d.swing, 0)
    XCTAssertEqual(d.vary, 0.25)
    XCTAssertEqual(d.lanes, HubDrums.lanesAll)
    XCTAssertEqual(HubDrumRole.allCases.map { $0.rawValue }, Array(0...9))
  }
}
