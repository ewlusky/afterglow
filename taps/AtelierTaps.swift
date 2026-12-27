// The iPad's app, tapped from the outside (Taps.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import XCTest

final class AtelierTaps: Taps {
  override var variable: String { "ATELIER_SHOT" }
  private static let seats = ["Left pad", "Keys", "Right pad", "Fourth"]

  /// The name under a player on the stage: "Left pad: Dust Kit. No loop. ...".
  private func player(_ t: Int) -> Seen? { look().last { $0.type == .button && $0.label.hasPrefix(AtelierTaps.seats[t] + ": ") && $0.label.contains(". ") } }
  private func parts(_ t: Int) -> (name: String, state: String) {
    let p = (player(t)?.label.dropFirst(AtelierTaps.seats[t].count + 2)).map(String.init)?.components(separatedBy: ". ") ?? []
    return (p.first ?? "", p.count > 1 ? p[1] : "")
  }
  private func goes(_ s: String) -> Bool { s.range(of: #"^(\d+ bars?|Bar \d+ of \d+)$"#, options: .regularExpression) != nil }
  private func state(_ t: Int, within seconds: Double = 15, _ so: (String) -> Bool) -> Bool { until(seconds) { so(parts(t).state) } }

  private func seat(_ t: Int) throws -> Seen {
    if t == 1 { return try XCTUnwrap(surfaces("Keys").first, "no keys on the glass") }
    let pads = surfaces("Pads")
    XCTAssertEqual(pads.count, 2, "two pads on the glass")
    return pads[t == 0 ? 0 : 1]
  }

  private func play(_ t: Int, _ n: Int = 4) throws {
    let s = try seat(t)
    for i in 0..<n { place(s, [0.3, 0.7, 0.35, 0.65][i % 4], [0.7, 0.7, 0.35, 0.35][i % 4]).press(forDuration: 0.1) }
  }

  private func lay(_ t: Int) throws {
    try play(t, 1)                                      // (Record is for whoever played last)
    try tap("Record the ")
    XCTAssertTrue(state(t, within: 20) { $0 == "Recording" }, "\(parts(t))")
    try play(t, 3)
    try tap("Loop it")
    XCTAssertTrue(state(t, within: 25, goes), "no loop goes round: \(parts(t))")
  }

  func testFirstLoop() throws {
    try open()
    picture("start")
    note("players: \((0..<4).map { parts($0) })")
    try lay(0)
    picture("loop")
    try lay(1)
    picture("two")
  }

  func testUndoAndRedo() throws {
    try open()
    try lay(0)
    try tap("Undo")
    XCTAssertTrue(state(0) { $0 == "No loop" }, "Undo: \(parts(0))")
    wait(6)
    try tap("Undo", for: 1.2)
    try tap("Redo", within: 5)
    XCTAssertTrue(state(0) { $0 != "No loop" }, "Redo: \(parts(0))")
  }

  func testKeepThat() throws {
    try open()
    let p = try seat(0), began = Date()
    for i in 0..<8 {
      _ = until(1.2 * Double(i) - Date().timeIntervalSince(began)) { false }
      place(p, 0.3 + 0.1 * Double(i % 4), 0.7).press(forDuration: 0.1)
    }
    try tap("Keep that")
    let said = try see("Kept: ", within: 6)
    note("it says: \(said.label)")
    XCTAssertTrue(state(0, within: 15, goes), "\(parts(0))")
  }

  func testLoopsAreThereAfterTheAppWasClosed() throws {
    try open()
    try lay(0)
    wait(4)
    app.terminate()
    try open(fresh: false)
    XCTAssertTrue(state(0, within: 20) { $0 == "Stopped" }, "\(parts(0))")
    try tap("Play")
    XCTAssertTrue(state(0, goes), "Play: \(parts(0))")
  }

  func testLeavingWhileRecording() throws {
    try open()
    try play(0, 1)
    try tap("Record the ")
    XCTAssertTrue(state(0, within: 20) { $0 == "Recording" })
    try play(0, 3)
    XCUIDevice.shared.press(.home)
    wait(4)
    app.activate()
    try see("Keep that", within: 20)
    wait(1)
    note("back after leaving in the middle of a take: \(parts(0))")
    picture("back")
    if sees("Loop it") { try tap("Loop it") }
    XCTAssertTrue(state(0, within: 25) { goes($0) || $0 == "No loop" || $0 == "Stopped" }, "the take neither ended nor went on: \(parts(0))")
  }

  func testTurningWhileRecording() throws {
    XCUIDevice.shared.orientation = .portrait
    defer { XCUIDevice.shared.orientation = .portrait }
    try open()
    try play(0, 1)
    try tap("Record the ")
    XCTAssertTrue(state(0, within: 20) { $0 == "Recording" })
    try play(0, 2)
    XCUIDevice.shared.orientation = .landscapeLeft
    wait(3)
    note("turned: \(Int(app.frame.width))x\(Int(app.frame.height)), \(parts(0))")
    picture("turned")
    XCTAssertEqual(parts(0).state, "Recording", "turning the iPad ended the take")
    try play(0, 2)
    try tap("Loop it")
    XCTAssertTrue(state(0, within: 25, goes), "\(parts(0))")
  }

  private var tiles: [String] { look().filter { $0.type == .button && $0.frame.width > 120 && $0.frame.height > 100 && $0.frame.height < 200 }.map { $0.label } }

  /// U4 on the iPad, too.
  func testClosingSoundsKeepsTheChoice() throws {
    try open()
    let was = parts(0).name
    spot(try XCTUnwrap(player(0)).middle).tap()
    try tap("Surprise me")
    wait(1)
    picture("sounds")
    try tap("Close")
    try see("Keep that")
    note("was \(was), is \(parts(0).name)")
    XCTAssertNotEqual(parts(0).name, was)
  }

  /// S5 of the third round: Recent takes only the sound of the player in front when the page closes.
  func testRecentHasEverySoundOneStayedWith() throws {
    try open()
    spot(try XCTUnwrap(player(0)).middle).tap()
    try tap("Surprise me")
    wait(1)
    try tap(", Keys, ")                                 // (the next player, with the sounds still open)
    wait(0.5)
    try tap("Surprise me")
    wait(1)
    try tap("Close")
    try see("Keep that")
    let stayed = [parts(0).name, parts(1).name]
    spot(try XCTUnwrap(player(0)).middle).tap()
    try tap("Recent")
    wait(1)
    // (the four players over the panel are as large as the sounds in it)
    let all = tiles.filter { t in !AtelierTaps.seats.contains { t.contains(", \($0), ") } }
    note("stayed with \(stayed), Recent has \(all)")
    picture("recent")
    XCTExpectFailure("S5: Recent takes only the sound of the player in front when the page closes") {
      for s in stayed { XCTAssertTrue(all.contains { $0.hasPrefix(s) }, "\(s) is not in Recent: \(all)") }
    }
  }

  func testNoFingerLeavesANote() throws {
    try open()
    let pads = app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Pads"))
    let keys = app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Keys")).allElementsBoundByIndex.first { $0.frame.height > 90 }
    for surface in [pads.element(boundBy: 0), pads.element(boundBy: 1), try XCTUnwrap(keys)] {
      surface.tap(withNumberOfTaps: 1, numberOfTouches: 3)
      surface.tap(withNumberOfTaps: 2, numberOfTouches: 5)
      surface.pinch(withScale: 0.4, velocity: -1.5)
      surface.rotate(0.8, withVelocity: 1.5)
      surface.swipeLeft()
      surface.swipeUp()
    }
    wait(2)
    picture("after")
  }

  func testAuditOfEveryPage() throws {
    try open()
    for page in ["Stage", "Sound", "Chords", "Effects", "Loops"] {
      try tap(page)
      wait(1.5)
      audit(page)
      picture(page)
    }
    try tap("Key and speed"); wait(1); audit("song"); picture("song")
    try tap("Close")
    try tap("Instruments"); wait(1); audit("instruments"); picture("instruments")
  }

  func testLargestText() throws {
    try open(["-UIPreferredContentSizeCategoryName", "UICTContentSizeCategoryAccessibilityXXXL"])
    picture("stage")
  }

  func testTapsAnywhere() throws {
    try open()
    try anywhere(110, seed: 20261227)
  }
}
