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

  /// The punch-ins on the Effects page, given to a player, and laid into its loop without leaving the page.
  func testPunchIns() throws {
    try open()
    try lay(0)
    try tap("Effects")
    try tap("Punch-ins")
    XCTAssertTrue(until(10) { !surfaces("Punch-ins").isEmpty }, "no pads")
    let pads = try XCTUnwrap(surfaces("Punch-ins").first)
    place(pads, 0.12, 0.9).press(forDuration: 1.2)
    picture("punches")
    try tap("Give them to a player")
    try tap("Right pad, in place of")
    try see("Right pad has them")
    try tap("Record the ")
    try see("Recording Punch-ins, bar", within: 20)
    for x in [0.12, 0.37, 0.62] { place(pads, x, 0.6).press(forDuration: 0.4) }
    try tap("Loop it")
    XCTAssertFalse(surfaces("Punch-ins").isEmpty, "Record left the page")
    try tap("Stage")
    XCTAssertTrue(state(2, within: 25, goes), "no loop goes round: \(parts(2))")
    XCTAssertEqual(surfaces("Punch-ins").count, 1, "they are at the right pad's place too")
    picture("seat")
  }

  /// The left pad turned over to the chord pad: the keys play chords, it alters them, and its own pads come back.
  func testChordPad() throws {
    try open()
    try tap("Left pad: chord pad")
    XCTAssertTrue(until(10) { !surfaces("Chord pad").isEmpty }, "no chord pad")
    XCTAssertEqual(surfaces("Pads").count, 1, "it stands in place of the left pad's own")
    let pad = try XCTUnwrap(surfaces("Chord pad").first)
    place(pad, 0.5, 0.5).press(forDuration: 0.1)       // (HOLD: the chord rings on while the pad is played)
    try play(1, 1)
    place(pad, 0.25, 0.12).press(forDuration: 0.8)
    for x in [0.06, 0.2, 0.4] { place(pad, x, 0.75).press(forDuration: 0.1) }
    place(pad, 0.9, 0.6).press(forDuration: 0.8)
    picture("chordpad")
    place(pad, 0.5, 0.5).press(forDuration: 0.1)
    try tap("Left pad: its own pads")
    XCTAssertTrue(until(10) { surfaces("Chord pad").isEmpty }, "it is still there")
  }

  /// Two jams, a song built of them with a blend and an effect, a block dragged to another place, and the song played; then a
  /// part played by hand over it, and what was played kept.
  func testASongOfJams() throws {
    try open()
    try lay(0)
    try tap("Loops")
    try see("Tap + for a new jam")
    try tap("B")
    try see("Hold a letter or a loop for more.", within: 20)
    picture("jams")
    try tap("Build")
    for l in ["A", "A", "B"] { try tap("Add jam \(l)") }
    try see("Block 3, jam B")
    try tap("Blend after block 2")
    try tap("Echo out")
    XCTAssertTrue(until(5) { find("Blend after block 2", in: look())?.value == "Echo out" }, "no blend")
    try tap("Block 2, jam A")
    // (the effects are under the players: the look into a block scrolls)
    let title = try see("Block 2").middle
    for _ in 0..<5 where !(find("Muffle", in: look()).map { $0.frame.maxY < app.frame.height - 90 } ?? false) {
      spot(CGPoint(x: title.x, y: app.frame.height * 0.75)).press(forDuration: 0.05, thenDragTo: spot(CGPoint(x: title.x, y: app.frame.height * 0.45)))
      wait(1)
    }
    try tap("Muffle")
    XCTAssertTrue(until(5) { find("Block 2, jam A", in: look())?.value.contains("Muffle") ?? false }, "no effect")
    picture("build")
    let third = try see("Block 3, jam B"), first = try see("Block 1, jam A")
    // (as a hand does it: lifted, carried over and held there. iOS asks the place under a drag whether it takes it, and a drag let go
    // the moment it arrives was sometimes over before a busy simulator had asked)
    spot(third.middle).press(forDuration: 1.2, thenDragTo: spot(first.middle), withVelocity: 220, thenHoldForDuration: 1)
    XCTAssertTrue(sees("Block 1, jam B", within: 10), "the block was not moved")
    try tap("Undo in the song")
    try see("Block 1, jam A")
    try tap("Open jam B")
    try see("What you change here is heard wherever B plays.")
    picture("jam")
    try tap("Done")
    try tap("Play the song")
    XCTAssertTrue(until(10) { look().contains { $0.label.hasPrefix("Block ") && $0.value.contains("plays") } }, "the song does not play")
    try tap("Perform")
    // (the song is in A: the left pad goes to B by hand, and what is heard from then on is kept)
    try tap("Left pad from B")
    try see("Back to the song")
    try tap("Keep what I play")
    wait(6)
    picture("perform")
    try tap("Stop and keep it", within: 15)
    try tap("Build")
    try see("Block 4, ")
    // (closed, and opened again: the same song of blocks)
    wait(5)
    let blocks = look().filter { $0.label.hasPrefix("Block ") && $0.label.contains(", ") }.map { $0.label }.sorted()
    app.terminate()
    try open(fresh: false)
    try tap("Loops")
    try tap("Build")
    try see("Block 4, ")
    XCTAssertEqual(look().filter { $0.label.hasPrefix("Block ") && $0.label.contains(", ") }.map { $0.label }.sorted(), blocks)
    try tap("Play the song")
    XCTAssertTrue(until(10) { look().contains { $0.label.hasPrefix("Block ") && $0.value.contains("plays") } }, "it does not play again")
  }

  func testTrialTile() throws { try menus("tile", ["-touchLog"]) { "\($0), Left pad" } }
  func testTrialMore() throws { try menus("more", ["-touchLog"]) { "More for \($0)" } }
  func testTrialOldTile() throws { try menus("old tile", ["-touchLog", "-oldTile"]) { "\($0), Left pad" } }

  private func menus(_ kind: String, _ arguments: [String], _ way: (String) -> String) throws {
    executionTimeAllowance = 900
    continueAfterFailure = true
    try open(arguments)
    try lay(0)
    let name = parts(0).name, tile = "\(name), Left pad", trigger = way(name)
    try tap("Loops")
    wait(2)
    let there = { self.look().contains { $0.label == tile } }
    var never = 0, lost = 0, done = 0, i = 0
    let began = Date()
    while i < 24, Date().timeIntervalSince(began) < 420 {
      i += 1
      guard until(10, there) else { note("\(kind) \(i): no loop: \(look().filter { $0.type == .button }.map { $0.label })"); break }
      guard let t = look().last(where: { $0.label == trigger }) else { note("\(kind) \(i): no \(trigger)"); break }
      spot(t.middle).tap()
      guard sees("Clear this loop", within: 5) else {
        never += 1
        note("\(kind) \(i): the menu never came; tapped \(t.frame)")
        picture("\(kind) \(i) no menu")
        continue
      }
      wait(0.6)
      done += 1
      spot(try see("Clear this loop").middle).tap()
      if !until(4, { !there() && !self.sees("Clear this loop") }) {
        lost += 1
        note("\(kind) \(i): LOST, menu \(sees("Clear this loop") ? "open" : "closed")")
        if sees("Clear this loop") { spot(try see("Clear this loop").middle).tap(); _ = until(4) { !there() } }
      }
      if !there() { try tap("Undo") }
      wait(Double(i % 5) * 0.13)
    }
    note("\(kind): of \(i) menus \(never) never came, and of \(done) taps in them \(lost) were lost, in \(Int(Date().timeIntervalSince(began))) s")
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

  /// S5 of the third round: Recent took only the sound of the player in front when the page closed.
  func testRecentHasEverySoundOneStayedWith() throws {
    try open()
    spot(try XCTUnwrap(player(0)).middle).tap()
    try tap("Surprise me")
    wait(1)
    try tap(", Keys, ")                                 // (the next player, with the sounds still open)
    wait(0.5)
    try tap("Surprise me")
    wait(1)
    // (chance may give both the same sound, and one tile is then both of them)
    func given(_ seat: String) -> String? { look().last { $0.label.contains(", \(seat), ") }?.label.components(separatedBy: ", ").first }
    for _ in 0..<5 where given("Keys") == given("Left pad") {
      try tap("Surprise me")
      wait(1)
    }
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
    for s in stayed { XCTAssertTrue(all.contains { $0.hasPrefix(s) }, "\(s) is not in Recent: \(all)") }
  }

  // MARK: songs

  private func song() throws {
    try tap("Key and speed")
    try see("Home note")
  }

  /// The open song's name, with its panel up. (Songs of the tests before are still there: a new start forgets the settings
  /// and the loops, not the shelf.)
  private func called() throws -> String { try see("This song is called ").label.replacingOccurrences(of: "This song is called ", with: "") }

  /// Which of the first three players have a loop.
  private var loops: [Bool] { (0..<3).map { !["No loop", ""].contains(parts($0).state) } }

  func testTwoSongsKeepTheirLoopsAndSounds() throws {
    try open()
    try lay(0)
    try song()
    let first = try called()
    try tap("Slower")
    try tap("Close")
    let kit = parts(0).name
    try song()
    try tap("New song")
    XCTAssertTrue(until(20) { loops == [false, false, false] && !sees("Home note") }, "a new song has loops: \(loops)")
    try tap("Keep that")
    XCTAssertTrue(sees("Nothing was played", within: 5), "it kept something of the old song")
    spot(try XCTUnwrap(player(0)).middle).tap()          // (another sound on the left pad)
    try tap("Surprise me")
    wait(1)
    try tap("Close")
    try see("Keep that")
    let other = parts(0).name
    try lay(1)
    try song()
    let second = try called()
    note("the songs are \(first) (\(kit)) and \(second) (\(other))")
    XCTAssertNotEqual(first, second)
    picture("song")
    try tap("Your songs (")
    try see("Open now")
    picture("songs")
    let card = try see(first + ", ").label
    XCTAssertTrue(card.contains("99 bpm") && card.contains("1 loop"), card)
    try tap(first + ", ")
    XCTAssertTrue(until(20) { loops == [true, false, false] }, "the first song: \(loops)")
    XCTAssertEqual(parts(0).name, kit)
    XCTAssertTrue(sees("99 beats a minute"), "its speed")
    try song()
    try tap("Your songs (")
    try tap(second + ", ")
    XCTAssertTrue(until(20) { loops == [false, true, false] }, "the second song: \(loops)")
    XCTAssertEqual(parts(0).name, other)
    XCTAssertTrue(sees("100 beats a minute"), "its speed")
    wait(3)
    app.terminate()
    try open(fresh: false)
    XCTAssertTrue(until(20) { loops == [false, true, false] }, "the second song after the app was closed: \(loops)")
    XCTAssertEqual(parts(0).name, other)
    try song()
    XCTAssertEqual(try called(), second)
  }

  /// The app is ended while one song takes another's place, sooner or later: both are whole.
  func testEndedWhileASongOpens() throws {
    try open()
    try lay(0)
    try song()
    let first = try called()
    try tap("New song")
    XCTAssertTrue(until(20) { loops == [false, false, false] && !sees("Home note") })
    try lay(1)
    try song()
    let second = try called(), has = [first: [true, false, false], second: [false, true, false]]
    try tap("Close")
    wait(2)
    for seconds in [0.0, 0.3, 0.6, 1.0] {
      try song()
      let open = try called(), other = open == first ? second : first
      try tap("Your songs (")
      try tap(other + ", ")
      if seconds > 0 { wait(seconds) }
      app.terminate()
      try self.open(fresh: false)
      wait(2)
      try song()
      let now = try called()
      try tap("Your songs (")
      let card = try see((now == first ? second : first) + ", ").label
      try tap("Close")
      note("ended \(seconds) s after \(other) was tapped: \(now) is open with \(loops), and there is \(card)")
      XCTAssertEqual(loops, has[now], "\(now)")
      XCTAssertTrue(card.contains("1 loop"), card)
    }
  }

  func testNamingCopyingAndDeletingASong() throws {
    try open()
    try lay(0)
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
    try tap("Copy this one")
    XCTAssertTrue(sees("More for Rain copy", within: 10), "no copy of it")
    picture("copied")
    try tap("More for Rain copy")
    try tap("Delete")
    try tap("Delete the song")
    XCTAssertTrue(until(10) { !sees("More for Rain copy") }, "the copy is still there")
    XCTAssertTrue(sees("Open now"))
    try tap("Close")
    XCTAssertTrue(state(0, goes), "the open song lost its loop: \(parts(0))")
  }

  // MARK: the sound as a file

  /// A loop goes round, all that is heard goes into a file, and the file can be sent on. (taps/wav.py looks into it.)
  func testRecordingTheSound() throws {
    try open()
    try lay(0)
    try song()
    picture("song")
    try tap("Record the sound to a file")
    try see("Stop recording the sound")
    XCTAssertTrue(until(10) { !sees("Home note") }, "the panel stays up")
    wait(2)
    picture("taking")
    try play(1, 3)
    wait(6)
    try tap("Stop recording the sound")
    try see("Your recording", within: 15)
    picture("taken")
    let told = try XCTUnwrap(look().first { $0.label.contains(", 0:") }, "the sheet does not say how long it is").label
    note("the sheet: " + told)
    try tap("Done")
    XCTAssertTrue(state(0, goes), "the loop goes on: \(parts(0))")
    try song()
    try tap("Your songs")
    try see("Recordings")
    picture("recordings")
    let name = try XCTUnwrap(told.components(separatedBy: ", 0:").first)
    try tap("Share \(name)")
    XCTAssertTrue(app.otherElements["ActivityListView"].waitForExistence(timeout: 15), "no share sheet")
    picture("share")
  }

  /// The app is closed while its sound goes into a file: what there is of it is kept, and can be deleted.
  func testARecordingThatWasCutOffIsKept() throws {
    var shares: [String] { look().map { $0.label }.filter { $0.hasPrefix("Share ") } }
    try open()
    try song()
    try tap("Your songs")
    wait(1)
    let old = shares
    try tap("Close")
    try song()
    try tap("Record the sound to a file")
    XCTAssertTrue(until(10) { !sees("Home note") })
    try play(0)
    wait(4)
    try see("Stop recording the sound")
    app.terminate()
    try open(fresh: false)
    note("it says so: \(sees("cut off", within: 6))")
    try song()
    try tap("Your songs")
    try see("Recordings", within: 5)
    picture("kept")
    let one = try XCTUnwrap(shares.first { !old.contains($0) }, "it is not in the list: \(shares)")
    try tap("More for " + one.dropFirst("Share ".count))
    try tap("Delete")
    try tap("Delete the recording")
    XCTAssertTrue(until(10) { !shares.contains(one) }, "it is still there")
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
    try tap("Your songs"); wait(1); audit("songs")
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
