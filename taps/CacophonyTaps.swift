// The iPhone's app, tapped from the outside (Taps.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import XCTest

final class CacophonyTaps: Taps {
  override var variable: String { "AFTERGLOW_SHOT" }
  private static let states = #"^(No loop|Muted|Stopped|Get ready|Recording|Adding|Loading|\d+ bars?|Bar \d+ of \d+)$"#
  private let kit = 3

  /// The four instruments at the top, from the left; each one's value is what its loop does.
  private var tabs: [Seen] {
    look().filter { $0.type == .button && !$0.label.contains(", loop ") && $0.value.range(of: CacophonyTaps.states, options: .regularExpression) != nil }
      .sorted { $0.frame.minX < $1.frame.minX }
  }
  private var states: [String] { tabs.map { $0.value } }
  private func goes(_ s: String) -> Bool { s.range(of: #"^(\d+ bars?|Bar \d+ of \d+)$"#, options: .regularExpression) != nil }
  private func state(_ t: Int, within seconds: Double = 15, _ so: (String) -> Bool) -> Bool {
    until(seconds) {
      let s = states
      return s.count == 4 && so(s[t])
    }
  }

  private func front(_ t: Int) throws {
    let all = tabs
    XCTAssertEqual(all.count, 4, "the four instruments are not all there: \(all.map { $0.label })")
    spot(all[t].middle).tap()
  }

  private func pads() throws -> Seen { try XCTUnwrap(surfaces("Pads").first, "no pads on the screen") }

  /// A few pads, one after the other.
  private func play(_ n: Int = 4) throws {
    let p = try pads()
    for i in 0..<n { place(p, [0.3, 0.7, 0.3, 0.7][i % 4], [0.7, 0.7, 0.3, 0.3][i % 4]).press(forDuration: 0.1) }
  }

  /// A loop on an instrument, with Record, a few pads and Loop it.
  private func lay(_ t: Int, notes n: Int = 3) throws {
    try front(t)
    try tap("Record")
    try see("Recording, bar", within: 20)
    try play(n)
    try tap("Loop it now")
    XCTAssertTrue(state(t, within: 25, goes), "no loop goes round: \(states)")
  }

  // MARK: loops

  func testFirstLoop() throws {
    try open()
    picture("start")
    note("tabs: \(tabs.map { "\($0.label) = \($0.value)" })")
    try front(kit)
    try tap("Record")
    let counted = sees("Recording in", within: 4) || sees("Get ready")
    note("a count-in was seen: \(counted)")
    try see("Recording, bar", within: 20)
    picture("recording")
    try play()
    try tap("Loop it now")
    XCTAssertTrue(state(kit, within: 25, goes))
    picture("loop")
  }

  /// B2 of the first round: a long finger on Record took the loop off for good.
  func testHoldingRecordTakesNothingAway() throws {
    try open()
    try lay(kit)
    try tap("Record", for: 2)
    XCTAssertTrue(state(kit, within: 10) { $0 == "Adding" || $0 == "Get ready" }, "Record held for two seconds: \(states)")
    try play(2)
    try tap("Loop it now")
    XCTAssertTrue(state(kit, within: 25, goes), "the loop is gone: \(states)")
    try tap("Loops")
    note("after the layer: \(look().filter { $0.label.contains(", loop 1") }.map { "\($0.label) = \($0.value)" })")
  }

  func testUndoAndRedo() throws {
    try open()
    try lay(kit)
    try tap("Undo")
    XCTAssertTrue(state(kit) { $0 == "No loop" }, "Undo: \(states)")
    try tap("Redo", within: 5)                          // (beside the words that say what Undo did)
    XCTAssertTrue(state(kit, within: 15) { $0 != "No loop" }, "Redo beside the line: \(states)")
    try tap("Undo")
    XCTAssertTrue(state(kit) { $0 == "No loop" }, "Undo again: \(states)")
    wait(6)                                             // (those words have gone: the way back is under a long finger)
    note("the button that offers Redo after a while: \(sees("Redo"))")
    try tap("Undo", for: 1.2)
    try tap("Redo", within: 5)
    XCTAssertTrue(state(kit, within: 15) { $0 != "No loop" }, "Redo from the menu: \(states)")
  }

  /// U1, B3 and B7: a phrase at one's own speed.
  func testKeepThat() throws {
    try open()
    try front(0)
    let p = try pads(), began = Date()
    var at: [Double] = []
    for i in 0..<8 {
      _ = until(1.2 * Double(i) - Date().timeIntervalSince(began)) { false }
      at.append(Date().timeIntervalSince(began))
      place(p, 0.3 + 0.1 * Double(i % 4), 0.7).press(forDuration: 0.1)
    }
    note("taps sent at \(at.map { String(format: "%.2f", $0) })")
    try tap("Keep that")
    let said = try see("Kept: ", within: 6)
    note("it says: \(said.label)")
    picture("kept")
    XCTAssertTrue(state(0, within: 15, goes), "\(states)")
  }

  func testMuteAndClear() throws {
    try open()
    try lay(kit)
    spot(tabs[kit].middle).press(forDuration: 0.9)
    XCTAssertTrue(state(kit) { $0 == "Muted" }, "half a second on an instrument: \(states)")
    spot(tabs[kit].middle).press(forDuration: 0.9)
    XCTAssertTrue(state(kit, goes), "and again: \(states)")
    try tap("Loops")
    try tap("Clear all loops")
    wait(1)
    let ask = look().filter { $0.label == "Clear all loops" && $0.type == .button }
    note("buttons that say Clear all loops: \(ask.count)")
    spot(try XCTUnwrap(ask.last).middle).tap()
    XCTAssertTrue(state(kit) { $0 == "No loop" }, "cleared: \(states)")
    try tap("Undo")
    XCTAssertTrue(state(kit) { $0 != "No loop" }, "Undo after clearing all: \(states)")
  }

  // MARK: songs and the sound as a file

  private func song() throws {
    try tap("Key ")
    try see("Home note")
  }

  /// B12 of the third round: a new song kept what was played in the old one.
  func testKeepThatInANewSongHasNothingToKeep() throws {
    try open()
    try front(0)
    try play()
    try song()
    try tap("New song")
    XCTAssertTrue(until(15) { !sees("Home note") }, "the song's page stays up")
    wait(1.5)
    try tap("Keep that")
    XCTAssertTrue(sees("Nothing was played", within: 5), "it kept something: \(states)")
    XCTAssertEqual(states, ["No loop", "No loop", "No loop", "No loop"])
  }

  /// The open song's name, with its page up. (Songs of the tests before are still there: a new start forgets the settings
  /// and the loops, not the shelf.)
  private func called() throws -> String { try see("This song is called ").label.replacingOccurrences(of: "This song is called ", with: "") }

  private func away() { XCTAssertTrue(until(15) { !sees("Home note") }, "the song's page stays up") }

  func testTwoSongsKeepTheirLoops() throws {
    try open()
    try lay(kit)
    try song()
    let first = try called()
    try tap("New song")
    away()
    XCTAssertTrue(until(15) { states == ["No loop", "No loop", "No loop", "No loop"] }, "a new song has loops: \(states)")
    try lay(0)
    try song()
    let second = try called()
    note("the songs are \(first) and \(second)")
    XCTAssertNotEqual(first, second)
    try tap("Your songs (")
    try see("Open now")
    picture("songs")
    try tap(first + ", ")
    XCTAssertTrue(until(20) { states.count == 4 && states[kit] != "No loop" && states[0] == "No loop" }, "the first song: \(states)")
    note("first song: \(states)")
    try song()
    try tap("Your songs (")
    try tap(second + ", ")
    XCTAssertTrue(until(20) { states.count == 4 && states[0] != "No loop" && states[kit] == "No loop" }, "the second song: \(states)")
    wait(3)
    app.terminate()
    try open(fresh: false)
    XCTAssertTrue(until(20) { states.count == 4 && states[0] != "No loop" && states[kit] == "No loop" }, "the second song after the app was closed: \(states)")
    try song()
    XCTAssertEqual(try called(), second)
  }

  func testNamingCopyingAndDeletingASong() throws {
    try open()
    try lay(kit)
    try song()
    let old = try called()
    try tap("This song is called ")
    try see("Name this song")
    let field = app.textFields.firstMatch
    XCTAssertTrue(field.waitForExistence(timeout: 5))
    field.tap()
    field.typeText(String(repeating: XCUIKeyboardKey.delete.rawValue, count: old.count) + "Rain")
    try tap("Save")
    XCTAssertTrue(until(5) { (try? called()) == "Rain" }, "not renamed: \((try? called()) ?? "?")")
    try tap("Your songs")
    try tap("More for Rain")
    try tap("Make a copy")
    let copy = until(10) { look().contains { $0.type == .button && $0.label.hasPrefix("Rain ") } }
    let rows = look().filter { $0.type == .button && $0.label.contains(" bpm, ") }.map { $0.label }
    note("after a copy: \(rows)")
    picture("copied")
    XCTAssertTrue(copy, "no copy of it: \(rows)")
    let more = try XCTUnwrap(look().first { $0.label.hasPrefix("More for Rain ") })
    spot(more.middle).tap()
    try tap("Delete")
    try tap("Delete the song")
    XCTAssertTrue(until(10) { !look().contains { $0.type == .button && $0.label.hasPrefix("Rain ") } }, "the copy is still there")
    XCTAssertTrue(sees("Open now"))
    try tap("Close")
    try tap("Close")
    away()
    XCTAssertTrue(state(kit, goes), "the open song lost its loop: \(states)")
  }

  /// The app is closed while its sound goes into a file: what there is of it is kept.
  func testARecordingThatWasCutOffIsKept() throws {
    try open()
    try front(kit)
    try song()
    try tap("Record the sound to a file")
    away()
    try play(3)
    wait(4)
    app.terminate()
    try open(fresh: false)
    let told = sees("cut off", within: 5)
    note("it says so: \(told)")
    picture("cut-off")
    try song()
    try tap("Your songs")
    XCTAssertTrue(sees("Recordings", within: 5), "no recording under Your songs")
    picture("kept")
  }

  /// B13 of the third round: with the sound going into a file Record had no count-in. One drum, then nothing for bars while
  /// the click goes: taps/wav.py looks for the click in the file.
  func testRecordingTheSoundHasACountInAndNoClick() throws {
    try open()
    try front(kit)
    try song()
    try tap("Record the sound to a file")
    try see("Stop recording the sound")
    XCTAssertTrue(until(10) { !sees("Home note") })
    try tap("Record")
    XCTAssertTrue(sees("Recording in", within: 4) || sees("Get ready") || sees("Call the recording off"), "no count-in")
    try see("Recording, bar", within: 20)
    try play(1)
    try see("Recording, bar 3", within: 30)
    try tap("Loop it now")
    XCTAssertTrue(state(kit, within: 25, goes))
    wait(9)
    try tap("Stop recording the sound")
    let made = try see("Your recording", within: 15)
    picture("taken")
    note("the sheet: \(made.label), " + (look().first { $0.label.contains(", 0:") }?.label ?? "no length"))
    try tap("Done")
    XCTAssertTrue(state(kit, goes), "the loop goes on: \(states)")
  }

  // MARK: the beat

  /// The drummer starts and stops, is not put into a loop, and is silent in a new song.
  func testBeat() throws {
    try open()
    try front(kit)
    try tap("Beat")
    try see("How busy: Kick")
    try tap("Start beat")
    try see("Stop beat")
    try tap("Fill", for: 1)
    picture("beat")
    audit("beat")
    try tap("Stop beat")
    try see("Start beat")
    try tap("Start beat")
    try see("Stop beat")
    XCTAssertEqual(states[kit], "No loop")
    try song()
    try tap("New song")
    away()
    try front(kit)
    try tap("Beat")
    XCTAssertTrue(sees("Start beat", within: 5), "the drummer plays on in a new song")
  }

  // MARK: coming and going

  func testLoopsAreThereAfterTheAppWasClosed() throws {
    try open()
    try lay(kit)
    wait(4)
    app.terminate()
    try open(fresh: false)
    XCTAssertTrue(state(kit, within: 20) { $0 == "Stopped" }, "\(states)")
    try tap("Play")
    XCTAssertTrue(state(kit, goes), "Play: \(states)")
  }

  func testLeavingWhileRecording() throws {
    try open()
    try front(kit)
    try tap("Record")
    try see("Recording, bar", within: 20)
    try play(3)
    XCUIDevice.shared.press(.home)
    wait(4)
    app.activate()
    try see("Keep that", within: 20)
    wait(1)
    note("back after leaving in the middle of a take: \(states), the line: \(line)")
    picture("back")
    if sees("Loop it now") { try tap("Loop it now") }
    XCTAssertTrue(state(kit, within: 25) { goes($0) || $0 == "No loop" || $0 == "Stopped" }, "the take neither ended nor went on: \(states)")
  }

  func testEveryPageWhileLoopsGo() throws {
    try open()
    try lay(kit)
    for round in 0..<4 {
      try tap(". All sounds")
      try see("Surprise me")
      try tap("Close")
      try song()
      try tap("Close")
      XCTAssertTrue(until(10) { !sees("Home note") })
      try tap("nstrument")                              // (No instrument connected)
      try see("What this device reports")
      try tap("Done")
      XCTAssertTrue(until(10) { !sees("What this device reports") })
      XCTAssertTrue(state(kit, goes), "round \(round): \(states)")
    }
  }

  // MARK: sounds

  /// U4: closing the page keeps the sound that was chosen.
  func testClosingSoundsKeepsTheChoice() throws {
    try open()
    try front(0)
    let was = tabs[0].label
    try tap(". All sounds")
    try tap("Surprise me")
    let back = try see("Put back \(was)")
    note("offers: \(back.label)")
    picture("sounds")
    try tap("Close")
    try see("Keep that")
    let now = tabs[0].label
    note("was \(was), is \(now)")
    XCTAssertNotEqual(now, was, "closing put the old sound back")
    XCTAssertTrue(sees(now + ". All sounds"))
  }

  func testFindingASoundByAWord() throws {
    try open()
    try front(0)
    for word in ["bass", "warm", "drum"] {
      try tap(". All sounds")
      try tap("Find a sound")
      wait(0.5)
      app.typeText(word)
      wait(1)
      note("“\(word)” finds: \(tiles)")
      if word != "bass" { note("nothing found is said: \(sees("No sound of that name"))") }
      picture("found-\(word)")
      try tap("Close")
      try see("Keep that")
    }
  }
  private var tiles: [String] { look().filter { $0.type == .button && $0.frame.width > 90 && $0.frame.height > 100 && $0.frame.height < 190 }.map { $0.label } }

  /// S5, as the iPhone has it: both sounds a player stayed with are in Recent.
  func testRecentHasEverySoundOneStayedWith() throws {
    try open()
    var stayed: [String] = []
    for t in 0..<2 {
      try front(t)
      try tap(". All sounds")
      try tap("Surprise me")
      wait(1)
      try tap("Close")
      try see("Keep that")
      stayed.append(tabs[t].label)
    }
    try tap(". All sounds")
    try tap("Recent")
    wait(1)
    let all = tiles
    note("stayed with \(stayed), Recent has \(all)")
    for s in stayed { XCTAssertTrue(all.contains { $0.hasPrefix(s) }, "\(s) is not in Recent: \(all)") }
  }

  // MARK: hands

  private var line: String { look().last { $0.frame.height > 20 && $0.frame.height < 80 && $0.frame.width > 200 && !$0.label.isEmpty && $0.type != .button && $0.label.count > 25 }?.label ?? "" }

  /// Several fingers that land, move and leave in every way a simulator knows: none leaves its note behind.
  func testNoFingerLeavesANote() throws {
    try open()
    try front(0)
    let surface = app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Pads")).firstMatch
    XCTAssertTrue(surface.waitForExistence(timeout: 10))
    note("before: \(line)")
    for round in 0..<3 {
      surface.tap(withNumberOfTaps: 1, numberOfTouches: 3)
      surface.tap(withNumberOfTaps: 2, numberOfTouches: 5)
      surface.pinch(withScale: 0.4, velocity: -1.5)
      surface.rotate(0.8, withVelocity: 1.5)
      surface.swipeLeft()
      surface.swipeUp()
      let p = try pads()
      place(p, 0.5, 0.5).press(forDuration: 0.3, thenDragTo: place(p, 0.5, -0.4))
      // (a finger that is still down when the page changes)
      if round == 1 { try tap("Loops"); try tap("Pads") }
    }
    wait(1)
    note("after: \(line)")
    picture("after")
    // (a hand that holds something is shown: its note stands beside the line)
    let held = look().filter { $0.label.range(of: #"(^|, )[A-G][♭♯]?m?\d?$"#, options: .regularExpression) != nil && $0.frame.minY > 200 && $0.type != .button }
    XCTAssertTrue(held.isEmpty, "a note is still held: \(held.map { $0.label })")
  }

  /// S4: every chord can be read and hit.
  func testChordsCanBeHit() throws {
    try open()
    try front(0)
    try tap("Chords")
    wait(1)
    for way in ["first", "second"] {
      let all = look(), screen = app.frame
      let chords = all.filter { $0.type == .button && $0.label.range(of: #"^[A-G][♭♯]?(m|°|\+)?(, .*)?$"#, options: .regularExpression) != nil && $0.frame.minY > 200 }
      XCTAssertGreaterThan(chords.count, 6, "no chords to tap")
      let small = chords.filter { min($0.frame.width, $0.frame.height) < 40 }
      note("\(way) layout: \(chords.count) chords, sizes \(chords.map { "\($0.label) \(Int($0.frame.width))x\(Int($0.frame.height))" })")
      note("\(way) layout: \(small.count) under 40 points, the smallest \(Int(chords.map { min($0.frame.width, $0.frame.height) }.min() ?? 0))")
      picture("chords-\(way)")
      for c in chords { XCTAssertTrue(screen.contains(c.frame.insetBy(dx: 2, dy: 2)), "\(c.label) hangs over the edge") }
      if let c = chords.first { spot(c.middle).tap() }
      try tap("Chords as")
      wait(1)
    }
  }

  // MARK: reading it

  func testAuditOfEveryPage() throws {
    try open()
    audit("pads")
    try tap("Chords"); wait(1); audit("chords")
    try tap("Arp"); wait(1); audit("arp"); picture("arp")
    try tap("Pads"); try tap("Effects"); wait(1); audit("effects"); picture("effects")
    try tap("Loops"); wait(1); audit("loops"); picture("loops")
    try tap("Key "); wait(1); audit("song"); picture("song"); try tap("Close")
    XCTAssertTrue(until(10) { !sees("Home note") })
    try tap("Pads"); try tap(". All sounds"); wait(1); audit("sounds"); try tap("Close")
    try see("Keep that")
    try tap("nstrument"); wait(1); audit("instruments"); picture("instruments")
  }

  func testLargestText() throws {
    try open(["-UIPreferredContentSizeCategoryName", "UICTContentSizeCategoryAccessibilityXXXL"])
    picture("pads")
    let screen = app.frame
    let off = look().filter { $0.type == .button && $0.frame.minY > 0 && !screen.contains($0.frame.insetBy(dx: 3, dy: 3)) }
    note("buttons over the edge: \(off.map { $0.label })")
    try song()
    picture("song")
    try tap("Close")
    XCTAssertTrue(until(10) { !sees("Home note") })
    try tap(". All sounds")
    wait(1)
    picture("sounds")
  }

  func testTapsAnywhere() throws {
    try open()
    try anywhere(110, seed: 20261227)
  }
}
