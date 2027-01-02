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

  /// A menu keeps still while a loop goes round. (The pages were made again with every bar and whenever a sound had died away, an open
  /// menu with them, and a tap that met that did nothing.)
  func testALoopIsClearedWhileItGoes() throws {
    try open()
    try lay(0)
    let tile = "\(parts(0).name), \(AtelierTaps.seats[0])"
    try tap("Loops")
    wait(2)
    let menu = { self.look().contains { $0.label == tile } }
    let rounds = 12
    var lost = 0
    for i in 0..<rounds {
      XCTAssertTrue(until(10, menu), "round \(i): there is no loop")
      try tap(tile)
      XCTAssertTrue(sees("Clear this loop", within: 10), "round \(i): a tap on the loop opens no menu")
      try tap("Clear this loop")
      if !until(4, { !menu() && !sees("Clear this loop") }) {
        lost += 1
        note("round \(i): nothing was cleared, and the menu is \(sees("Clear this loop") ? "still open" : "closed")")
        if sees("Clear this loop") { try tap("Clear this loop") }
      }
      try tap("Undo")
    }
    note("cleared by the first tap: \(rounds - lost) times of \(rounds)")
    XCTAssertEqual(lost, 0, "a tap on “Clear this loop” did nothing")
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

  // MARK: the wiring table

  /// The wiring table in its own words, as a person hears it who does not see it (the page Wires is open).
  private var wired: String { find("Wiring table", in: look())?.value ?? "" }

  /// The table's words once nothing on it moves: the same twice, a moment apart.
  private func settled(file: StaticString = #filePath, line: UInt = #line) -> String {
    var says = ""
    let rests = until(25) {
      let first = wired
      wait(1.5)
      says = wired
      return !first.isEmpty && first == says
    }
    XCTAssertTrue(rests, "the table never came to rest: “\(says)”", file: file, line: line)
    return says
  }

  /// The table says that this player plays that sound, as its first or as its second.
  private func table(_ words: String, has sound: String, at t: Int) -> Bool {
    let seat = AtelierTaps.seats[t] + " plays "
    if sound.isEmpty { return false }
    if words.contains(seat + sound + ".") || words.contains(seat + sound + ", and ") { return true }
    let second = NSRegularExpression.escapedPattern(for: seat) + "[^.]*, and " + NSRegularExpression.escapedPattern(for: sound) + " as its second sound\\."
    return words.range(of: second, options: .regularExpression) != nil
  }

  /// The names of what the stage has under its four players.
  private var staged: [String] { (0..<4).map { parts($0).name } }

  /// A finger goes from one place to another and rests there before it leaves: what it carried stands where it was let
  /// go, and is not thrown.
  private func carry(from: CGPoint, to: CGPoint) {
    spot(from).press(forDuration: 0.25, thenDragTo: spot(to), withVelocity: .default, thenHoldForDuration: 0.3)
  }

  /// The list's module of that number, from 0: the list is at the page's left, 176 points wide, with a module every 52
  /// points, those that play before the effects (apple/Atelier/WiringList.swift, WiringShelf.swift).
  private func entry(_ row: Int, on page: CGRect) -> CGPoint { CGPoint(x: page.minX + 88, y: page.minY + 6 + 52 * CGFloat(row) + 23) }

  /// The module of the list that a finger carries to that place of the table: one of the first twelve, as level with
  /// the place as there is, because a finger that goes more down than across moves the list and carries nothing.
  private func module(for place: CGPoint, on page: CGRect) -> CGPoint { entry(min(11, max(0, Int((place.y - page.minY - 6) / 52))), on: page) }

  /// The corner of a sound or of an effect that lies there, as big as they are drawn now and seen no smaller than by
  /// half: near enough to it for a fiber, and further from the middle than a finger is that takes the thing itself.
  private func corner(of lies: CGPoint, _ across: CGFloat = -1, _ down: CGFloat = -1) -> CGPoint { CGPoint(x: lies.x + 36 * across, y: lies.y + 36 * down) }

  /// A module that waits on the wiring table, linked to nothing, is in no song's own words: the table keeps it. It is
  /// there after the app was closed, it is not on a new song's table, it is back when its song is, and it lies where it
  /// was left: taken there and carried on to the list, it is put away.
  func testTheWiringTableIsAsItWasLeft() throws {
    try open()
    try tap("Wires")
    XCTAssertTrue(until(15) { wired.contains(" plays ") }, "the table says nothing: “\(wired)”")
    let bare = settled()
    XCTAssertFalse(bare.contains("nothing yet"), "something waits on a table nobody touched: \(bare)")
    let page = try see("Wiring table").frame            // (once the page has arrived: it is where it stays)
    // (under all that stands on a new table, and between its sides: what is seen of the table stays what it is)
    let lies = CGPoint(x: page.minX + 176 + (page.width - 176) * 0.42, y: page.minY + page.height * 0.72)
    let from = module(for: lies, on: page)
    carry(from: from, to: lies)
    let said = try see(" is on the table. Pull a fiber from one of its corners.").label
    let name = said.components(separatedBy: " is on the table.")[0]
    XCTAssertTrue(until(10) { wired.hasSuffix(name + " stands on the table and does nothing yet.") }, "“\(name)” does not wait: “\(wired)”")
    let with = settled()
    note("a table with \(name) on it: \(with)")
    picture("waits")
    wait(4)                                             // (the page tells the desk once nothing moves, and the desk keeps it a moment later)
    app.terminate()
    try open(fresh: false)
    try tap("Wires")
    XCTAssertTrue(until(15) { wired == with }, "after the app was closed the table says “\(wired)”, not “\(with)”")
    picture("again")
    // another song has a table of its own
    try song()
    let first = try called()
    try tap("New song")
    XCTAssertTrue(until(20) { !sees("Home note") }, "no new song came")
    try tap("Wires")
    XCTAssertTrue(until(20) { wired.contains(" plays ") && !wired.contains("nothing yet") }, "a new song's table: “\(wired)”")
    picture("new")
    // and the first one's is there when it is back
    try song()
    try tap("Your songs (")
    try tap(first + ", ")
    XCTAssertTrue(until(20) { !sees("Open now") }, "the songs did not close")
    try tap("Wires")
    XCTAssertTrue(until(25) { wired == with }, "when its song was back the table says “\(wired)”, not “\(with)”")
    picture("back")
    // where it was left: the finger finds it there
    wait(1)
    carry(from: lies, to: from)
    XCTAssertTrue(until(10) { wired == bare }, "“\(name)” was not where it was left, or could not be put away: “\(wired)”")
    picture("away")
  }

  /// What the table is for. A module that plays is carried on to it, and a fiber is pulled from its corner up to the
  /// instruments: the one the fiber finds plays the module from then on. The table says so, the stage names it under
  /// that player and leaves the others as they were, and both still hold after the app was closed. Carried back to the
  /// list the module is put away, and the player has what it had.
  /// (Where an instrument stands is not known out here. The fiber is let go across the top of the table, at another
  /// place each time, until the table says that somebody plays the module.)
  func testAFiberGivesAPlayerTheModule() throws {
    try open()
    XCTAssertTrue(until(15) { !staged.contains("") }, "not every player is on the stage: \(staged)")
    let had = staged
    try tap("Wires")
    XCTAssertTrue(until(15) { wired.contains(" plays ") }, "the table says nothing: “\(wired)”")
    let bare = settled()
    let page = try see("Wiring table").frame
    let left = page.minX + 176, wide = page.width - 176
    // one that plays (the list has those first), set down low on the table where nothing stands: to the right, as far
    // down as a finger gets that has to go more across than down. (One that a player has already is on the table.)
    var name = "", lies = CGPoint.zero, from = CGPoint.zero
    for row in [4, 5, 6, 3] where name.isEmpty {
      from = entry(row, on: page)
      let x = left + wide * 0.62
      lies = CGPoint(x: x, y: min(page.minY + page.height * 0.72, from.y + 0.6 * (x - from.x)))
      let before = wired
      carry(from: from, to: lies)
      guard until(6, { wired != before }) else {
        note("the list's module \(row) brought nothing new: \(wired)")
        continue
      }
      name = try see(" is on the table. Pull a fiber from one of its corners.").label.components(separatedBy: " is on the table.")[0]
    }
    XCTAssertFalse(name.isEmpty, "no module of the list came to the table")
    XCTAssertTrue(until(10) { wired.hasSuffix(name + " stands on the table and does nothing yet.") }, "“\(name)” does not wait: “\(wired)”")
    picture("waits")
    // the fiber
    var seat: Int?, fibers = 0
    let began = Date()
    // (the instruments stand along the top, lower the smaller the table is seen: each place across is tried at every height)
    search: for across in [0.5, 0.3, 0.7, 0.15, 0.85, 0.4, 0.6] {
      for down in [0.08, 0.05, 0.12, 0.17, 0.23] {
        fibers += 1
        carry(from: corner(of: lies), to: CGPoint(x: left + wide * CGFloat(across), y: page.minY + page.height * CGFloat(down)))
        wait(0.8)
        let now = wired
        seat = (0..<4).first { table(now, has: name, at: $0) }
        if seat != nil || -began.timeIntervalSinceNow > 150 { break search }
      }
    }
    let t = try XCTUnwrap(seat, "after \(fibers) fibers to the top of the table nobody plays \(name): “\(wired)”")
    let who = AtelierTaps.seats[t], linked = settled()
    note("fiber \(fibers) found \(who): \(linked)")
    picture("linked")
    XCTAssertTrue(table(linked, has: name, at: t) && table(linked, has: had[t], at: t), "\(who) had \(had[t]) and was given \(name): \(linked)")
    XCTAssertFalse(linked.contains("nothing yet"), "something still waits: \(linked)")
    // the stage: the player went to the sound it was given, and nobody else was touched
    try tap("Stage")
    _ = until(15) { parts(t).name == name }
    note("the stage had \(had) and has \(staged)")
    picture("stage")
    XCTAssertEqual(parts(t).name, name, "the table says that \(who) plays \(name), and the stage does not show it")
    for other in 0..<4 where other != t { XCTAssertEqual(parts(other).name, had[other], "\(AtelierTaps.seats[other]) was given nothing") }
    try tap("Wires")
    XCTAssertTrue(until(15) { wired == linked }, "back from the stage the table says “\(wired)”, not “\(linked)”")
    wait(4)
    app.terminate()
    try open(fresh: false)
    XCTAssertTrue(until(15) { !staged.contains("") }, "not every player is on the stage: \(staged)")
    note("after the app was closed the stage has \(staged)")
    XCTAssertTrue(table(linked, has: parts(t).name, at: t), "after the app was closed \(who) has \(parts(t).name), and the table said: \(linked)")
    try tap("Wires")
    XCTAssertTrue(until(20) { wired == linked }, "after the app was closed the table says “\(wired)”, not “\(linked)”")
    picture("again")
    // put away, and the player has what it had
    wait(1)
    carry(from: lies, to: from)
    XCTAssertTrue(until(10) { wired == bare }, "\(name) was not where it was left, or could not be put away: “\(wired)”")
    try tap("Stage")
    XCTAssertTrue(until(15) { parts(t).name == had[t] }, "\(name) is put away, and \(who) has \(parts(t).name), not \(had[t]) as before")
    picture("away")
  }

  /// Fingers on the wiring table, the same ones every time. Modules are carried on to it from the list, those that play
  /// and effects; fibers are pulled from their corners to each other and up to where the instruments stand; they are
  /// carried about, held, tapped and carried back to the list; and at the end come fingers that know nothing, three at
  /// once, a pinch, a turn. The app lives through it, every player still has a sound, the stage plays what the table
  /// says, and the table says the same after the app was closed.
  /// (Where the instruments stand is not known out here, only where a module was let go: a fiber that is let go among
  /// the instruments finds one often enough. A hand that misses moves the table under all the others, and a module that
  /// was linked may have gone to its row: nothing is claimed of a single hand, only of what is left after all of them.)
  func testManyHandsOnTheWiringTable() throws {
    try open()
    try tap("Wires")
    XCTAssertTrue(until(15) { wired.contains(" plays ") }, "the table says nothing: “\(wired)”")
    note("the table before the hands: \(settled())")
    let page = try see("Wiring table").frame
    var x: UInt64 = 20270102
    func next() -> Double {
      x = x &* 6364136223846793005 &+ 1442695040888963407
      return Double(x >> 33) / Double(1 << 31)
    }
    let left = page.minX + 176, wide = page.width - 176
    /// A module of the list from its fifth on (some that play, then effects), and a place for it low on the table, right
    /// of its middle and left of Out: as far down as a finger gets that has to go more across than down.
    func ground() -> (from: CGPoint, to: CGPoint) {
      let from = entry(4 + min(7, Int(next() * 8)), on: page)
      let at = CGPoint(x: left + wide * CGFloat(0.5 + 0.26 * next()), y: page.minY + page.height * CGFloat(0.5 + 0.34 * next()))
      let reach = 0.7 * (at.x - from.x)
      return (from, CGPoint(x: at.x, y: min(max(at.y, from.y - reach), from.y + reach)))
    }
    /// A place among the instruments.
    func above() -> CGPoint { CGPoint(x: left + wide * CGFloat(0.06 + 0.8 * next()), y: page.minY + page.height * CGFloat(0.05 + 0.1 * next())) }
    var lie: [CGPoint] = []                             // (where a module was let go: it lies there until something moves it)
    let began = Date()
    for i in 0..<30 {
      if i % 8 == 0 { note("hand \(i) after \(Int(-began.timeIntervalSinceNow)) seconds, \(lie.count) modules lie where they were let go") }
      let kind = next()
      if kind < 0.3 || lie.isEmpty {
        // (a sound that is on the table already stays where it is: only what the table says is new lies there)
        let (from, to) = ground(), before = wired
        carry(from: from, to: to)
        if until(3, { wired != before }) { lie.append(to) }
      } else {
        let k = min(lie.count - 1, Int(next() * Double(lie.count))), at = lie[k]
        let from = corner(of: at, next() < 0.5 ? -1 : 1, next() < 0.5 ? -1 : 1)
        if kind < 0.52 {
          carry(from: from, to: above())
        } else if kind < 0.7 {
          carry(from: from, to: lie[min(lie.count - 1, Int(next() * Double(lie.count)))])
        } else if kind < 0.8 {
          let to = ground().to
          carry(from: at, to: to)
          lie[k] = to
        } else if kind < 0.87 {
          carry(from: at, to: module(for: at, on: page))
          lie.remove(at: k)
        } else if kind < 0.94 {
          spot(at).tap()
        } else {
          spot(at).press(forDuration: 0.8)
        }
      }
      XCTAssertEqual(app.state, .runningForeground, "the app went away at hand \(i)")
    }
    picture("hands")
    let surface = app.descendants(matching: .any).matching(NSPredicate(format: "label == %@", "Wiring table")).firstMatch
    XCTAssertTrue(surface.waitForExistence(timeout: 5), "no wiring table to lay fingers on")
    surface.tap(withNumberOfTaps: 1, numberOfTouches: 3)
    surface.pinch(withScale: 0.6, velocity: -1.5)
    surface.rotate(0.8, withVelocity: 1.5)
    surface.pinch(withScale: 1.5, velocity: 1.5)
    XCTAssertEqual(app.state, .runningForeground, "the app went away under many fingers")
    let says = settled()
    note("the table after the hands: \(says)")
    picture("after")
    for t in 0..<4 {
      let seat = AtelierTaps.seats[t]
      XCTAssertTrue(says.contains(seat + " plays ") && !says.contains(seat + " plays nothing yet"), "\(seat) has no sound: \(says)")
    }
    try tap("Stage")
    XCTAssertTrue(until(15) { !staged.contains("") }, "not every player is on the stage: \(staged)")
    note("the stage after the hands: \(staged)")
    for t in 0..<4 {
      XCTAssertTrue(until(10) { table(says, has: parts(t).name, at: t) }, "the stage has \(parts(t).name) at \(AtelierTaps.seats[t]), and the table says: \(says)")
    }
    picture("stage")
    wait(4)
    app.terminate()
    try open(fresh: false)
    try tap("Wires")
    XCTAssertTrue(until(20) { wired == says }, "after the app was closed the table says “\(wired)”, not “\(says)”")
    picture("again")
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
    for page in ["Stage", "Sound", "Chords", "Effects", "Loops", "Wires"] {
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
