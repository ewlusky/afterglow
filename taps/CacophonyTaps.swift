// The iPhone's app, tapped from the outside (Taps.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Every page, and what taps it (apple/App; testAuditOfEveryPage reads most of them as well):
//   pads              testPads, testNoFingerLeavesANote, testFirstLoop
//   chords, arp       testChordsPage, testChordsCanBeHit; testArpPage
//   effects, beat     testEffectsPage; testBeat
//   a loop's length   testALoopOfSoManyBars
//   loops and mixer   testMixer, testMuteAndClear, testUndoAndRedo,
//                     testALoopIsClearedWhileItGoes
//   sounds            testASynthsKnobs, testEverySoundsKnobs, testLovedSounds, testClosingSoundsKeepsTheChoice, testFindingASoundByAWord, testRecentHasEverySoundOneStayedWith
//   packs             testPacks
//   touch             testTouchPage
//   the song          testSongPage; its songs testTwoSongsKeepTheirLoops, testNamingCopyingAndDeletingASong
//   a recording       testRecordingTheSoundHasACountInAndNoClick, testARecordingThatWasCutOffIsKept
//   instruments       testInstruments, testEveryPageWhileLoopsGo
// and all that a song keeps: testASongIsTheSameAfterARestart, testASongIsTheSameAfterAnother.

import XCTest
import QuartzCore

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

  /// A length chosen first: the take closes by itself. A longer one chosen while it is recorded counts too, a bar of drums goes
  /// under eight bars of something else, and Auto is as it was.
  func testALoopOfSoManyBars() throws {
    try open()
    XCTAssertTrue(try see("Loop length, as long as you play").chosen, "Auto is not what a new song has")
    try tap("Loop length, 4 bars")
    try front(0)
    try tap("Record")
    try see("Recording, 4 bars left", within: 20)
    picture("four bars")
    try tap("Loop length, 8 bars")
    try see("8 bars long", within: 5)
    try play(3)
    XCTAssertTrue(state(0, within: 40) { $0.hasSuffix(" of 8") }, "it did not close on its eighth bar: \(states)")
    picture("eight bars")
    try tap("Loop length, 1 bar")
    try front(kit)
    try tap("Record")
    try play(1)
    XCTAssertTrue(state(kit, within: 15) { $0 == "1 bar" }, "no loop of one bar beside eight: \(states)")
    XCTAssertTrue(states[0].hasSuffix(" of 8"), "the first loop is another: \(states)")
    try tap("Loop length, as long as you play")
    try front(1)
    try tap("Record")
    try see("Recording, bar 2", within: 20)
    try tap("Loop it now")
    XCTAssertTrue(state(1, within: 35, goes), "Auto does not close with Loop it: \(states)")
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

  /// A menu holds its choices while a loop goes round and the page behind it moves. (Its rows were made anew a few times a
  /// second, and a tap that met that did nothing: about one in four.)
  func testALoopIsClearedWhileItGoes() throws {
    executionTimeAllowance = 1700
    try open(["-touchLog"])
    try lay(kit)
    let name = tabs[kit].label
    try tap("Loops")
    var lost = 0
    let rounds = 100
    for i in 0..<rounds {
      if states[kit] == "Stopped" { try tap("Play") }
      XCTAssertTrue(state(kit, goes), "round \(i): it does not go round: \(states)")
      try tap(name + ", loop 1")
      try? Data("== round \(i)\n".utf8).write(to: URL(fileURLWithPath: "/tmp/taps/round.txt"))
      try tap("Clear this loop")
      if !state(kit, within: 4, { $0 == "No loop" }) {
        lost += 1
        note("\(CACurrentMediaTime()) round \(i): nothing was cleared, and the menu is \(sees("Clear this loop") ? "still open" : "closed")")
        if sees("Clear this loop") { try tap("Clear this loop") }
        XCTAssertTrue(state(kit) { $0 == "No loop" }, "round \(i): nor by a second tap: \(states)")
      }
      try tap("Undo")
      XCTAssertTrue(state(kit) { $0 != "No loop" }, "round \(i): Undo does not bring it back: \(states)")
    }
    note("cleared by the first tap: \(rounds - lost) times of \(rounds)")
    XCTAssertEqual(lost, 0, "a tap on “Clear this loop” did nothing")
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

  // MARK: every page

  /// Something on a page that can be longer than the screen: the page is pushed until it is there. (By its edge, where nothing
  /// else is under the finger. What is far below may not have been made yet.)
  private func reach(_ name: String, file: StaticString = #filePath, line: UInt = #line) throws -> Seen {
    let high = app.frame.height
    for _ in 0..<8 {
      let s = find(name, in: look()), y = s?.middle.y ?? high
      if let s = s, y > 74, y < high * 0.93 { return s }
      let from: CGFloat = y > 74 ? 0.8 : 0.35, to: CGFloat = y > 74 ? 0.4 : 0.75
      spot(CGPoint(x: 8, y: high * from)).press(forDuration: 0.05, thenDragTo: spot(CGPoint(x: 8, y: high * to)))
      wait(0.8)
    }
    return try see(name, within: 1, file: file, line: line)
  }

  /// What it says and whether it is chosen, for a message.
  private func seen(_ name: String) -> String { find(name, in: look()).map { "\($0.label) = \($0.value)" } ?? "\(name) is not there" }

  /// The song's page closes. (Its head goes up with the rest.)
  private func leaveSong() throws {
    spot(try reach("Close").middle).tap()
    away()
  }

  /// (its name can stand beside it once more, as a word)
  private func fader(_ name: String) -> Seen? { look().first { $0.label == name && $0.value.hasSuffix(" percent") } }

  /// A fader put to a place along it, 0 ... 1. -> what it says then, in percent.
  @discardableResult
  private func slide(_ name: String, to x: Double, upright: Bool = false, file: StaticString = #filePath, line: UInt = #line) throws -> Int {
    _ = try reach(name, file: file, line: line)
    let f = try XCTUnwrap(fader(name), "“\(name)” is no fader", file: file, line: line)
    place(f, upright ? 0.5 : x, upright ? 1 - x : 0.5).press(forDuration: 0.25)
    wait(0.4)                                           // (two quick taps put it back)
    let says = fader(name)?.value ?? "", percent = Int(says.replacingOccurrences(of: " percent", with: ""))
    let got = try XCTUnwrap(percent, "“\(name)” says “\(says)”", file: file, line: line)
    XCTAssertEqual(Double(got), x * 100, accuracy: 6, "“\(name)” was put to \(x)", file: file, line: line)
    return got
  }

  /// Something with that name is chosen, or says so.
  private func chosen(_ name: String) -> Bool { until(5) { find(name, in: look())?.chosen ?? false } }
  private func says(_ name: String, _ value: String) -> Bool { until(5) { find(name, in: look())?.value == value } }

  /// The chords on the wheel or in their tiles.
  private var chords: [Seen] {
    let name = #"^[A-G][♭♯]?(m|°|\+|sus[24]|(m|maj|add)?[679]|7sus4|m7♭5|°7)?(/[A-G][♭♯]?)?(, (home|outside the key))?(, changed)?$"#
    let low = look().filter { $0.type == .button && $0.frame.minY > 200 }
    return low.filter { $0.label.range(of: name, options: .regularExpression) != nil }
  }

  func testPads() throws {
    try open()
    try front(0)
    let was = tabs[0].label
    try tap("Octave up")
    XCTAssertTrue(sees("+1", within: 5))
    try tap("Octave up")
    XCTAssertTrue(sees("+2", within: 5))
    XCTAssertFalse(try see("Octave up").enabled, "a third octave up")
    for _ in 0..<2 { try tap("Octave down") }
    XCTAssertTrue(until(5) { !sees("+1") })
    try tap("Hold")
    XCTAssertTrue(chosen("Hold"))
    try play(2)
    try tap("Hold")
    XCTAssertTrue(until(5) { !(find("Hold", in: look())?.chosen ?? true) }, "Hold stays on")
    try tap("Show me")
    XCTAssertTrue(until(5) { look().contains { $0.label == "Stop" } }, "the app's finger does not play")
    wait(2)
    picture("shows")
    // (what comes next is the sound's own phrase: heard once, then the light waits for the person)
    XCTAssertTrue(until(40) { sees("Learn") }, "the app's finger never ends")
    try tap("Learn")
    XCTAssertTrue(sees("Its own phrase", within: 5), "no phrase to learn")
    wait(2)
    picture("learn-listens")
    XCTAssertTrue(sees("Your turn", within: 40), "the phrase never ends")
    wait(0.5)
    picture("learn-turn")
    try tap("Stop")
    try see("Show me")
    try tap("The next sound")
    XCTAssertTrue(until(5) { tabs[0].label != was })
    try tap("The sound before")
    XCTAssertTrue(until(5) { tabs[0].label == was }, "\(tabs[0].label), not \(was)")
    try front(kit)
    XCTAssertFalse(try see("Octave up").enabled, "a kit has no octaves")
  }

  /// The chord in front gets another shape, from the list of them all.
  private func reshape(_ shape: String) throws {
    try tap("The chord ")
    try tap(shape)
    XCTAssertTrue(chosen(shape))
    spot(CGPoint(x: 12, y: app.frame.height * 0.85)).tap()  // (beside the list: it goes)
    XCTAssertTrue(until(5) { find("The chord ", in: look())?.value == shape && !sees("Augmented") }, "\(seen("The chord "))")
  }

  func testChordsPage() throws {
    try open()
    try front(0)
    try tap("Chords")
    XCTAssertTrue(says("Chords", "on"), "opening the page turns them on")
    let home = try XCTUnwrap(chords.first { $0.label.contains(", home") }, "no home chord")
    spot(home.middle).press(forDuration: 0.5)
    try reshape("Suspended second")
    XCTAssertTrue(chords.contains { $0.label.contains(", changed") }, "no chord has another shape: \(chords.map { $0.label })")
    try tap("Inversion")
    XCTAssertTrue(says("Inversion", "1st"))
    picture("shape")
    try tap("Show the piano")
    try see("Hide the piano")
    let keys = look().filter { $0.type == .button && $0.label.range(of: #"^[A-G][♭♯]? \d$"#, options: .regularExpression) != nil }
    XCTAssertEqual(keys.filter { $0.chosen }.count, 3, "the piano shows \(keys.filter { $0.chosen }.map { $0.label })")
    let other = try XCTUnwrap(keys.last { !$0.chosen && !$0.label.contains("♭") && !$0.label.contains("♯") }, "no other key")
    place(other, 0.5, 0.85).tap()
    XCTAssertTrue(until(5) { look().first { $0.label == other.label }?.chosen ?? false }, "\(other.label) does not come into the chord")
    picture("piano")
    try tap("Hide the piano")
    try tap("Low note under each chord")
    XCTAssertTrue(says("Low note under each chord", "on"))
    try tap("Chords as")
    XCTAssertTrue(says("Chords as", "the seven of the key"))
    XCTAssertEqual(chords.count, 7, "\(chords.map { $0.label })")
    try tap("Strings of the chord")
    picture("strings")
    try tap("Chords")
    XCTAssertTrue(says("Chords", "off"))
    // (a bass plays one note at a time)
    try front(2)
    try see("plays one note at a time")
    try tap("Turn the arp on")
    XCTAssertTrue(until(5) { chords.count > 6 }, "no chords with the arp on")
    try tap("Pads")
    XCTAssertTrue(chosen("Arp") && chosen("Chords"))
  }

  func testArpPage() throws {
    try open()
    try front(0)
    try tap("Arp")
    XCTAssertTrue(says("Arp", "on"), "opening the page turns it on")
    try slide("How busy the arp is", to: 0.85)
    try tap("Notes stay when you let go")
    XCTAssertTrue(says("Notes stay when you let go", "on"))
    try tap("The arp’s three rings", for: 1.5)
    picture("arp")
    try tap("Notes stay when you let go")
    XCTAssertTrue(says("Notes stay when you let go", "off"))
    try front(kit)
    try see("Drums play no chords")
    try tap("Choose a sound")
    try see("Surprise me")
    try tap("Close")
    try see("Keep that")
    try front(0)
    try tap("Arp")
    XCTAssertTrue(says("Arp", "off"))
    try tap("Pads")
    XCTAssertFalse(try see("Arp").chosen)
  }

  /// The four effects over their page, from the left.
  private var cards: [Seen] {
    let all = look().filter { $0.type == .button && $0.label.range(of: #"[, \n]+(Off|On|Left on)$"#, options: .regularExpression) != nil }
    return all.sorted { $0.frame.minX < $1.frame.minX }
  }

  func testEffectsPage() throws {
    try open()
    let bass = tabs[2].label
    try tap("Effects")
    XCTAssertTrue(until(10) { cards.count == 4 }, "\(cards.map { $0.label })")
    for i in 0..<4 {
      spot(cards[i].middle).tap()
      XCTAssertTrue(until(5) { cards[i].chosen })
      let field = try see(": touch to hear it")
      place(field, 0.25, 0.3).press(forDuration: 0.6)
      XCTAssertTrue(until(5) { find(": touch to hear it", in: look())?.value != field.value }, "a finger on it turns nothing: \(seen(": touch to hear it"))")
      XCTAssertTrue(cards[i].label.hasSuffix("Off"), "it stays on without being left on: \(cards[i].label)")
    }
    note("the effects: \(cards.map { $0.label })")
    // on one instrument, and on everything again
    try tap("Change what it works on")
    try tap(bass)
    XCTAssertTrue(sees("Works on " + bass, within: 5))
    picture("effect-on-one")
    try tap("Change what it works on")
    try tap("The whole mix")
    XCTAssertTrue(sees("Works on the whole mix", within: 5))
    try tap("Leave on")
    XCTAssertTrue(until(5) { cards[3].label.hasSuffix("Left on") })
    picture("left on")
    spot(cards[3].middle).press(forDuration: 0.9)
    XCTAssertTrue(until(5) { cards[3].label.hasSuffix("Off") }, "half a second on it: \(cards[3].label)")
    let was = cards[3].label
    try tap("The next effect")
    XCTAssertTrue(until(5) { cards[3].label != was })
    try tap("The effect before")
    XCTAssertTrue(until(5) { cards[3].label == was }, "\(cards[3].label), not \(was)")
    try tap("Pads")
    _ = try pads()
  }

  /// Levels, mutes, and a second row of loops.
  func testMixer() throws {
    try open()
    try lay(kit)
    let name = tabs[kit].label
    try tap("Loops")
    try slide(name + ", how loud", to: 0.3, upright: true)
    try slide("The whole mix", to: 0.6, upright: true)
    try tap("Mute " + name)
    XCTAssertTrue(sees("Unmute " + name, within: 5) && state(kit) { $0 == "Muted" }, "\(states)")
    try tap("Unmute " + name)
    XCTAssertTrue(state(kit, goes), "\(states)")
    try tap(name + ", loop 2")
    try see("Recording, bar", within: 20)
    try play(2)
    try tap("Loop it now")
    XCTAssertTrue(state(kit, within: 25, goes), "no second loop: \(states)")
    try tap("Loops")
    XCTAssertTrue(says("Row 2", "Plays"), "\(seen("Row 2"))")
    picture("rows")
    try tap("Row 1")
    XCTAssertTrue(until(15) { find("Row 1", in: look())?.value == "Plays" }, "the first row does not come in: \(seen("Row 1"))")
    try tap(name + ", loop 1")
    try tap("Clear this loop")
    XCTAssertTrue(state(kit) { $0 == "No loop" }, "\(states)")
    let second = try see(name + ", loop 2")
    XCTAssertTrue(second.value.contains("bar"), "the second loop went too: \(second.value)")
  }

  func testSongPage() throws {
    try open()
    try song()
    try tap("F♯")
    spot(try reach("Dorian").middle).tap()
    XCTAssertTrue(chosen("F♯") && chosen("Dorian"))
    for _ in 0..<3 { spot(try reach("Faster").middle).tap() }
    XCTAssertTrue(until(5) { speed == 103 }, "\(speed)")
    try tap("Slower")
    XCTAssertTrue(until(5) { speed == 102 }, "\(speed)")
    try slide("The whole mix", to: 0.6)
    try flip("Only the scale’s notes on the pads")
    try flip("Smoother room")
    picture("song")
    let beat = spot(try reach("Tap the beat").middle)
    for _ in 0..<4 { beat.tap() }
    note("tapping gives \(speed)")
    try leaveSong()
    XCTAssertTrue(sees("Key F♯ dorian, speed ", within: 5))
    picture("pads")
  }

  /// The speed on the song's page.
  private var speed: Int { look().filter { $0.label.hasSuffix("bpm") }.compactMap { Int($0.label.prefix { $0.isNumber }) }.first ?? 0 }

  /// A switch with words beside it (which are there once more, as words): what it says, and the finger goes to the switch.
  private func flips(_ words: String) -> Seen? { look().first { $0.label == words && !$0.value.isEmpty } }
  private func flip(_ words: String) throws {
    _ = try reach(words)
    let was = try XCTUnwrap(flips(words), "“\(words)” is no switch")
    place(was, 0.94, 0.5).tap()
    XCTAssertTrue(until(5) { flips(words)?.value != was.value }, "“\(words)” stays \(was.value)")
  }

  func testTouchPage() throws {
    try open()
    try front(0)
    try tap("Touch")
    try see("Back to the pads")
    let rows = look().filter { $0.type == .button && $0.frame.height > 60 && $0.frame.height < 78 && $0.frame.width > 300 }
    note("what the hands do: \(rows.map { $0.label })")
    XCTAssertEqual(rows.count, 5)
    for r in rows {
      place(r, 0.5, 0.2).tap()                         // (under its name is how much of it)
      XCTAssertTrue(until(5) { look().contains { $0.type == .button && $0.chosen && abs($0.frame.minY - r.frame.minY) < 2 } }, "\(r.label) is not chosen")
      wait(1)
    }
    // (the sound's own three, and how much each of the touches does)
    let faders = look().filter { $0.value.hasSuffix(" percent") }, much = faders.filter { $0.label.hasPrefix("How much ") }
    let knobs = faders.filter { !$0.label.hasPrefix("How much ") }.map { $0.label }
    XCTAssertEqual(knobs.count, 3, "\(knobs)")
    XCTAssertEqual(much.count, 5, "\(faders.map { $0.label })")
    for (i, k) in knobs.enumerated() { try slide(k, to: [0.2, 0.7, 0.9][i]) }
    for a in much {
      let more = a.value != "90 percent" && a.value != "100 percent"
      try slide(a.label, to: more ? 0.9 : 0.2)
      XCTAssertTrue(sees(more ? "does more now" : "does less now", within: 5), a.label)
    }
    picture("turned")
    spot(try reach("Back to how it was made").middle).tap()
    XCTAssertTrue(until(5) { look().filter { l in knobs.contains(l.label) && l.value == "50 percent" }.count == 3 })
    for a in much { XCTAssertTrue(says(a.label, a.value), "\(a.label) was \(a.value) and is \(fader(a.label)?.value ?? "gone")") }
    try tap("Back to the pads")
    try see("Keep that")
    try front(kit)
    try tap("Touch")
    try see("Back to the pads")
    wait(1)
    picture("kit")
    try tap("Back to the pads")
    try see("Keep that")
  }

  func testLovedSounds() throws {
    try open()
    try front(0)
    let name = tabs[0].label
    try tap(". All sounds")
    try tap("Hear it")
    XCTAssertTrue(until(5) { look().contains { $0.label == "Stop" } }, "no phrase")
    try tap("Stop")
    try see("Hear it")
    let was = try see("Love " + name).chosen          // (a new start keeps no loved ones)
    XCTAssertFalse(was)
    try tap("Love " + name)
    XCTAssertTrue(chosen("Love " + name))
    try tap("Loved")
    XCTAssertTrue(until(5) { tiles.contains { $0.hasPrefix(name) } }, "\(tiles)")
    picture("loved")
    try tap("Love " + name)
    XCTAssertTrue(sees("Tap the heart beside a sound’s name", within: 5))
    try tap("Mine")
    XCTAssertTrue(sees("Your own sounds go here", within: 5))
    picture("mine")
    try tap("Close")
    try see("Keep that")
  }

  /// Two packs and a file of covers, added as one adds them (App/Shots.swift makes them): on the shelf, looked into, played, turned
  /// off and on, and taken away for good.
  func testPacks() throws {
    app.launchEnvironment = [variable: "packs"]
    app.launch()
    try see("First Light", within: 120)
    try see("Low Tide")
    XCTAssertFalse(sees("Covers"), "the file of covers is shown as if it were a pack")
    XCTAssertTrue(until(10) { look().contains { $0.label.contains("First Light") && $0.label.contains("2 sounds") } }, "it is not on: \(look().map { $0.label }.filter { $0.contains("Light") })")
    XCTAssertTrue(sees("Bells and plucks for a quiet morning"))
    picture("packs")
    try tap("First Light")
    try see("Turn off")
    picture("pack")
    try tap("Glass Bell")
    XCTAssertTrue(until(20) { look().contains { $0.chosen && $0.label.hasPrefix("Glass Bell,") } }, "the sound is not on the instrument")
    try see("From First Light")
    try tap("Turn off")
    try see("Turn on")
    try tap("All packs")
    try see("Off, one sound plays")
    try tap("First Light")
    try tap("Turn on")
    try see("Turn off", within: 20)
    // (it lies at the end of the page, under the strip that plays the sound)
    let size = app.frame.size
    spot(CGPoint(x: size.width * 0.6, y: size.height * 0.62)).press(forDuration: 0.05, thenDragTo: spot(CGPoint(x: size.width * 0.6, y: size.height * 0.28)))
    wait(1)
    picture("pack-end")
    try tap("Remove First Light.zip")
    try see("Remove this pack?")
    try tap("Remove")
    XCTAssertTrue(until(10) { !sees("First Light") }, "it is still there")
    try see("Low Tide")
    try tap("Close")
    XCTAssertFalse(tabs[0].label.contains("Glass Bell"), "its sound plays on")
  }

  /// Apple's own page for Bluetooth comes and goes. (A simulator has no Bluetooth: iOS may say so.)
  func testInstruments() throws {
    try open()
    try tap("nstrument")
    try see("What this device reports")
    try see("Nothing is connected yet")
    try tap("Look again")
    try tap("Find over Bluetooth")
    wait(3)
    let ios = XCUIApplication(bundleIdentifier: "com.apple.springboard")
    if ios.alerts.firstMatch.exists {
      note("iOS asks: \(ios.alerts.firstMatch.label), \(ios.alerts.firstMatch.buttons.allElementsBoundByIndex.map { $0.label })")
      ios.alerts.firstMatch.buttons.element(boundBy: ios.alerts.firstMatch.buttons.count - 1).tap()
      wait(1)
    }
    picture("bluetooth")
    note("Apple's page: \(look().filter { !$0.label.isEmpty }.map { $0.label }.prefix(20))")
    XCTAssertEqual(app.state, .runningForeground)
    // (its sheet is pulled down by its top)
    spot(CGPoint(x: app.frame.midX, y: app.frame.height * 0.09)).press(forDuration: 0.1, thenDragTo: spot(CGPoint(x: app.frame.midX, y: app.frame.height * 0.95)))
    try see("What this device reports", within: 10)
    try tap("Done")
    try see("Keep that")
  }

  // MARK: a song is the same when it comes back

  /// Every setting a song keeps, each put to something a new song does not have: key, scale, speed, volume; sounds, knobs,
  /// octaves, levels, a mute; chords and a chord's own shape; the arp; the beat; the effects; and three loops in two rows.
  private func fill() throws {
    try song()
    try tap("F♯")
    spot(try reach("Dorian").middle).tap()
    for _ in 0..<3 { spot(try reach("Faster").middle).tap() }
    try slide("The whole mix", to: 0.6)
    try flip("Only the scale’s notes on the pads")
    try leaveSong()

    try front(0)
    for _ in 0..<2 { try tap("The next sound") }
    try tap("Octave up")
    try tap("Chords")
    try tap("Chords as")
    XCTAssertTrue(until(5) { chords.count == 7 })
    spot(try XCTUnwrap(chords.first { $0.label.contains(", home") }).middle).press(forDuration: 0.4)
    try reshape("Suspended second")
    try tap("Inversion")
    try tap("Show the piano")
    try tap("Low note under each chord")
    for _ in 0..<2 { try tap("Chords as") }             // (which chord was touched last is not kept: none is, now)
    try tap("Arp")
    try slide("How busy the arp is", to: 0.85)
    try tap("Pads")
    try tap("Touch")
    try see("Back to the pads")
    for (i, k) in look().filter({ $0.value.hasSuffix(" percent") }).map({ $0.label }).prefix(3).enumerated() { try slide(k, to: [0.2, 0.7, 0.9][i]) }
    try tap("Back to the pads")

    try front(1)
    try tap("Arp")
    try tap("Notes stay when you let go")
    try tap("Pads")

    try front(2)
    try tap("The sound before")
    try tap("Octave down")

    try front(kit)
    try tap("The next sound")
    try tap("Beat")
    try tap("The beat: Break")
    try tap("Funk")
    XCTAssertTrue(sees("The beat: Funk", within: 5))
    for (g, x) in [("Kick", 0.9), ("Snare", 0.4), ("Hats", 0.75), ("Perc", 0.5)] { try slide("How busy: " + g, to: x, upright: true) }
    try slide("Swing", to: 0.4)
    try slide("Vary", to: 0.7)
    try tap("Start beat")
    try see("Stop beat")
    try tap("Stop beat")
    try see("Start beat")

    try tap("Pads")
    try tap("Effects")
    XCTAssertTrue(until(10) { cards.count == 4 })
    for (i, at) in [(0, (0.25, 0.3)), (3, (0.7, 0.6))] {
      spot(cards[i].middle).tap()
      XCTAssertTrue(until(5) { cards[i].chosen })
      if i == 3 { try tap("The next effect") }
      place(try see(": touch to hear it"), at.0, at.1).press(forDuration: 0.5)
      if i == 0 { try tap("Leave on") }
      let third = try XCTUnwrap(look().last { $0.value.range(of: #"^\d+ percent$"#, options: .regularExpression) != nil }, "no third knob")
      try slide(third.label, to: 0.8)
    }
    try tap("Pads")

    try lay(0)
    try lay(kit)
    try tap("Loops")
    try tap(tabs[kit].label + ", loop 2")
    try see("Recording, bar", within: 20)
    try play(2)
    try tap("Loop it now")
    XCTAssertTrue(state(kit, within: 25, goes), "no second loop: \(states)")
    try tap("Loops")
    try slide(tabs[1].label + ", how loud", to: 0.3, upright: true)
    try tap("Mute " + tabs[2].label)
    try tap("Pads")
    try tap("Loop length, 8 bars")
  }

  /// All that the app says of the song that is open, page by page, with its loops stopped.
  private func reading() throws -> [String] {
    if look().contains(where: { $0.label == "Stop" && $0.type == .button }) { try tap("Stop") }
    XCTAssertTrue(until(10) { states.count == 4 && !states.contains(where: goes) }, "\(states)")
    var all: [String] = []
    /// What can be tapped, has a value or is chosen. `only`: what says that.
    func add(_ page: String, only: String? = nil) {
      wait(0.6)
      for s in look() where !s.frame.isEmpty && !s.label.isEmpty {
        // (what the app did last, and how many other songs there are, are not the song's)
        if ["Undo", "Redo"].contains(s.label) || s.label.hasPrefix("Your songs") || s.label.contains("scroll bar") { continue }
        let octave = s.label.range(of: #"^[+−]\d$"#, options: .regularExpression) != nil
        guard octave || s.chosen || !s.value.isEmpty || s.type == .button else { continue }
        if let o = only, !s.value.contains(o) { continue }
        var words = "\(page): \(s.label)"
        if !s.value.isEmpty { words += " = \(s.value)" }
        if s.chosen { words += ", chosen" }
        all.append(words)
      }
    }
    for t in 0..<4 {
      try front(t)
      add("pads \(t)")
      try tap("Touch")
      try see("Back to the pads")
      add("touch \(t)", only: "percent")
      try tap("Back to the pads")
      try see("Keep that")
      // (for the bass, which has neither, opening them would turn them on)
      if t == 0 {
        try tap("Chords")
        try see("The chord ")                           // (it comes when the line has nothing else to say)
        add("chords \(t)")
        try tap("Arp")
      }
      if t == 1 { try tap("Arp") }
      if t < 2 { add("arp \(t)") }
      if t == kit {
        try tap("Beat")
        add("beat")
      }
      if t != 2 { try tap("Pads") }
    }
    try tap("Effects")
    XCTAssertTrue(until(10) { cards.count == 4 })
    for i in 0..<4 {
      spot(cards[i].middle).tap()
      XCTAssertTrue(until(5) { cards[i].chosen })
      add("effect \(i)")
    }
    try tap("Loops")
    add("loops")
    try tap("Pads")
    try song()
    for name in ["This song is called", "Only the scale’s notes on the pads", "The whole mix"] {
      let s = try reach(name)
      all.append("song: \(s.label) = \(flips(name)?.value ?? s.value)")
    }
    all.append("song: \(speed) bpm")
    try leaveSong()
    return all
  }

  private func compare(_ was: [String], _ now: [String], _ when: String) {
    let gone = was.filter { !now.contains($0) }, came = now.filter { !was.contains($0) }
    note("\(when): \(now.count) things read, \(gone.count) of them others than before")
    XCTAssertTrue(gone.isEmpty && came.isEmpty, "\(when) the song is another. Before: \(gone). Now: \(came)")
    XCTAssertEqual(was.count, now.count, when)
  }

  func testASongIsTheSameAfterARestart() throws {
    try open()
    try fill()
    let was = try reading()
    for line in was { note(line) }
    for what in ["Key F♯ dorian, speed 103", "Chords as = the seven of the key", ", changed", "Inversion = 1st", "Loop length, 8 bars, chosen", "Show the strings", "beat: The beat: Funk", ", Left on", "loop 2 = Plays", "= Muted"] {
      XCTAssertTrue(was.contains { $0.contains(what) }, "“\(what)” is nowhere: the test sets it, or does not read it")
    }
    wait(3)
    app.terminate()
    try open(fresh: false)
    picture("again")
    compare(was, try reading(), "after a restart")
  }

  /// The same for a song that was put away for another one, with a restart in between; and the other one is not touched by it.
  func testASongIsTheSameAfterAnother() throws {
    try open()
    try fill()
    let was = try reading()
    try song()
    let first = try called()
    try tap("New song")
    away()
    XCTAssertTrue(until(15) { states == ["No loop", "No loop", "No loop", "No loop"] }, "a new song has loops: \(states)")
    XCTAssertTrue(sees("Key C minor, speed 100, ", within: 5), "\(seen("Key "))")
    try song()
    let second = try called()
    for _ in 0..<2 { spot(try reach("Slower").middle).tap() }
    try leaveSong()
    wait(3)
    app.terminate()
    try open(fresh: false)
    XCTAssertTrue(sees("Key C minor, speed 98, " + second, within: 10), "\(seen("Key "))")
    try song()
    try tap("Your songs (")
    try tap(first + ", ")
    XCTAssertTrue(until(20) { sees("Key F♯ dorian, speed 103, " + first) && states.contains("Stopped") }, "\(states)")
    wait(1)
    compare(was, try reading(), "after another song")
    try song()
    try tap("Your songs (")
    try tap(second + ", ")
    XCTAssertTrue(until(20) { sees("Key C minor, speed 98, " + second) }, "\(seen("Key "))")
    XCTAssertEqual(states, ["No loop", "No loop", "No loop", "No loop"])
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

  /// A synth's sound from their own list, and its knobs: turned, kept when the page is closed, and put back.
  func testASynthsKnobs() throws {
    try open()
    try front(0)
    try tap(". All sounds")
    try tap("Synths")
    wait(2)
    picture("synths")
    let all = tiles
    note("the synths' sounds on view: \(all)")
    XCTAssertFalse(all.isEmpty, "no synth's sound")
    guard !all.isEmpty else { return }
    try tap(all[all.count / 2])
    wait(1.5)
    try tap("Close")
    try see("Keep that")
    try tap("Touch")
    try see("Back to the pads")
    spot(try reach("All ").middle).tap()
    try see("Close the knobs")
    wait(1)
    picture("knobs")
    XCTAssertFalse(try see("Back to how it was made").enabled, "nothing was turned yet")
    let knobs = look().filter { $0.frame.width > 90 && $0.frame.height > 100 && $0.frame.height < 150 && !$0.value.isEmpty }
    note("knobs: \(knobs.map { $0.label + " " + $0.value })")
    let one = try XCTUnwrap(knobs.first)
    spot(one.middle).press(forDuration: 0.05, thenDragTo: spot(CGPoint(x: one.middle.x, y: one.middle.y + 70)))
    wait(0.6)                                          // (two quick touches would put it back)
    spot(one.middle).press(forDuration: 0.05, thenDragTo: spot(CGPoint(x: one.middle.x, y: one.middle.y - 35)))
    let now = try XCTUnwrap(look().first { $0.label == one.label && !$0.value.isEmpty }).value
    note("\(one.label): \(one.value), then \(now)")
    XCTAssertNotEqual(now, one.value, "the knob did not turn")
    picture("knobs-turned")
    try tap("Close the knobs")
    spot(try reach("All ").middle).tap()
    try see("Close the knobs")
    XCTAssertEqual(look().first { $0.label == one.label && !$0.value.isEmpty }?.value, now, "it was not kept")
    try tap("Back to how it was made")
    XCTAssertTrue(until(5) { look().first { $0.label == one.label && !$0.value.isEmpty }?.value == one.value })
    try tap("Close the knobs")
    try tap("Back to the pads")
    try see("Keep that")
  }

  /// Every built-in sound has knobs too: one is turned, kept, and put back; and the chosen touch has its own on the page before.
  func testEverySoundsKnobs() throws {
    try open()
    try front(0)
    try tap("Touch")
    try see("Back to the pads")
    XCTAssertTrue(look().contains { $0.label.hasPrefix("How much ") }, "the touch has no knob of its own")
    spot(try reach("All ").middle).tap()
    try see("Close the knobs")
    wait(1)
    picture("every-knob")
    for page in ["Shape", "Space", "Hand", "Sound"] {
      try tap(page)
      wait(0.5)
      note("\(page): \(look().filter { $0.frame.width > 90 && $0.frame.height > 100 && $0.frame.height < 150 && !$0.value.isEmpty }.map { $0.label + " " + $0.value })")
    }
    let one = try XCTUnwrap(look().first { $0.label == "Brightness" && !$0.value.isEmpty })
    spot(one.middle).press(forDuration: 0.05, thenDragTo: spot(CGPoint(x: one.middle.x, y: one.middle.y + 60)))
    let now = try XCTUnwrap(look().first { $0.label == "Brightness" && !$0.value.isEmpty }).value
    note("Brightness: \(one.value), then \(now)")
    XCTAssertNotEqual(now, one.value, "the knob did not turn")
    picture("every-knob-turned")
    try tap("Close the knobs")
    spot(try reach("All ").middle).tap()
    try see("Close the knobs")
    XCTAssertEqual(look().first { $0.label == "Brightness" && !$0.value.isEmpty }?.value, now, "it was not kept")
    try tap("Back to how it was made")
    XCTAssertTrue(until(5) { look().first { $0.label == "Brightness" && !$0.value.isEmpty }?.value == one.value })
    try tap("Close the knobs")
    try tap("Back to the pads")
    try see("Keep that")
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
