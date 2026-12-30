// GlowKit's tests – the hub's pure control rule (HubControl.swift, ADR-001 D7): the XY pad's values, unused axes,
// rest on lift and what the host posts for each event.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import XCTest
import GlowKit

final class HubControlTests: XCTestCase {
  func testTouchMapsCoordinatesToOffsets() {
    var rule = XYPadRule(x: HubAGM.macro, y: HubAGM.level, z: HubAGM.pan)
    XCTAssertEqual(rule.destinations, [HubAGM.macro, HubAGM.level, HubAGM.pan])
    XCTAssertFalse(rule.down)
    var e = rule.touch(x: 0.5, y: 0.5, z: 0)
    XCTAssertTrue(rule.down)
    XCTAssertEqual(e.count, 3)
    XCTAssertEqual(e[0], HubControlEvent(destination: HubAGM.macro, kind: .mod(32768)))
    XCTAssertEqual(e[1], HubControlEvent(destination: HubAGM.level, kind: .mod(32768)))
    XCTAssertEqual(e[2], HubControlEvent(destination: HubAGM.pan, kind: .mod(32768)))
    e = rule.touch(x: 1, y: 0, z: 1)
    XCTAssertEqual(e[0].kind, .mod(65535))
    XCTAssertEqual(e[1].kind, .mod(0))
    XCTAssertEqual(e[2].kind, .mod(65535))
    e = rule.touch(x: -3, y: 9, z: 2)
    XCTAssertEqual(e[0].kind, .mod(0), "x below 0 is clamped to the bottom")
    XCTAssertEqual(e[1].kind, .mod(65535), "y above 1 is clamped to the top")
    XCTAssertEqual(e[2].kind, .mod(65535), "z above 1 is clamped to the top")
    e = rule.touch(x: .nan, y: .nan, z: .nan)
    XCTAssertEqual(e[0].kind, .mod(32768), "a missing x rests")
    XCTAssertEqual(e[1].kind, .mod(32768), "a missing y rests")
    XCTAssertEqual(e[2].kind, .mod(32768), "a missing z rests at 0")
  }

  func testUnusedAxesAndWhatTheHostPosts() {
    var rule = XYPadRule(x: HubAGM.macro + 6, y: -1, z: HubAGM.pan + 2)
    XCTAssertEqual(rule.destinations, [HubAGM.macro + 6, HubAGM.pan + 2])
    let e = rule.touch(x: 1, y: 0.5, z: 1)
    XCTAssertEqual(e.count, 2, "an axis with no destination writes nothing")
    XCTAssertLessThanOrEqual(e.count, 4)
    XCTAssertEqual(e[0].destination, HubAGM.macro + 6)
    XCTAssertEqual(e[0].post.event, HubPE.mod)
    XCTAssertEqual(e[0].post.a, HubAGM.macro + 6)
    XCTAssertEqual(e[0].post.b, 65535)
    XCTAssertEqual(e[1].post.event, HubPE.mod)
    XCTAssertEqual(e[1].post.a, HubAGM.pan + 2)
    XCTAssertEqual(e[1].post.b, 65535)
    let none = XYPadRule()
    XCTAssertTrue(none.destinations.isEmpty)
    var quiet = none
    XCTAssertTrue(quiet.touch(x: 0.3, y: 0.7, z: 0.5).isEmpty)
    XCTAssertTrue(quiet.lift().isEmpty)
  }

  func testAnAxisGivenAwayUnderAFingerIsPutToRest() {
    var rule = XYPadRule(x: HubAGM.macro, y: HubAGM.level)
    _ = rule.touch(x: 1, y: 1, z: 0)
    rule.x = -1
    XCTAssertEqual(rule.lift().map(\.destination), [HubAGM.level, HubAGM.macro])
    rule.x = HubAGM.macro
    _ = rule.touch(x: 1, y: 1, z: 0)
    rule.x = HubAGM.pan
    let e = rule.touch(x: 1, y: 1, z: 0)
    XCTAssertEqual(e.map(\.destination), [HubAGM.macro, HubAGM.pan, HubAGM.level])
    XCTAssertEqual(e[0].kind, .rest)
    XCTAssertEqual(rule.lift().map(\.destination), [HubAGM.pan, HubAGM.level])
  }

  func testLiftRestsEveryDestination() {
    var rule = XYPadRule(x: HubAGM.macro, y: HubAGM.level, z: HubAGM.pan)
    _ = rule.touch(x: 0.9, y: 0.1, z: 0.8)
    let e = rule.lift()
    XCTAssertFalse(rule.down)
    XCTAssertEqual(e.map(\.destination), [HubAGM.macro, HubAGM.level, HubAGM.pan])
    for event in e {
      XCTAssertEqual(event.kind, .rest)
      XCTAssertEqual(event.post.event, HubPE.modRest)
      XCTAssertEqual(event.post.a, event.destination)
      XCTAssertEqual(event.post.b, 0)
    }
  }
}
