// Taps on both apps from the outside, as a finger does it and as VoiceOver reads it (XCUITest, in a simulator): what every
// tap test shares. The tests know the apps by the words on their screens, not by their code.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// A simulator has no pressure, no size of a finger and no instrument on Bluetooth, and its Mac is slow: nothing here
// depends on how hard a pad was hit, or on a tap that must fall within a beat (app/test and apple/Core/test do those).
// What a test saw goes to /tmp/taps on the Mac: notes.txt and a picture for each place it asked for (taps/run.sh).

import XCTest

/// Something on the screen, as it was at one moment.
struct Seen {
  let label: String
  let value: String
  let frame: CGRect
  let type: XCUIElement.ElementType
  let chosen: Bool
  let enabled: Bool
  var middle: CGPoint { CGPoint(x: frame.midX, y: frame.midY) }
}

@MainActor
class Taps: XCTestCase {
  lazy var app = XCUIApplication()
  static let folder = URL(fileURLWithPath: "/tmp/taps", isDirectory: true)
  /// The variable that has a debug build start as a new app does (apple/Look/Posed.swift).
  var variable: String { "" }

  override func setUp() async throws {
    continueAfterFailure = false
    try? FileManager.default.createDirectory(at: Taps.folder, withIntermediateDirectories: true)
  }

  override func tearDown() async throws {
    if (testRun?.failureCount ?? 0) > 0 {
      picture("failed")
      note("FAILED with on the screen: " + look().filter { !$0.label.isEmpty }.map { $0.value.isEmpty ? $0.label : "\($0.label) = \($0.value)" }.prefix(60).joined(separator: " | "))
    }
  }

  /// `fresh`: with nothing left of an earlier run.
  func open(fresh: Bool = true, _ arguments: [String] = []) throws {
    app.launchEnvironment = fresh ? [variable: "taps"] : [:]
    app.launchArguments = arguments
    app.launch()
    _ = try see("Record", within: 120)
    XCTAssertTrue(until(60) { !sees("Starting the sound") }, "the sound never started")
  }

  // MARK: what is on the screen

  func look() -> [Seen] {
    guard let root = try? app.snapshot() else { return [] }
    var all: [Seen] = []
    func walk(_ s: XCUIElementSnapshot) {
      all.append(Seen(label: s.label, value: s.value as? String ?? "", frame: s.frame, type: s.elementType, chosen: s.isSelected, enabled: s.isEnabled))
      for c in s.children { walk(c) }
    }
    walk(root)
    return all
  }

  /// The one with that label: a button before mere words, and the one in front (drawn last) before one behind it. Or the
  /// one whose label has those words in it.
  func find(_ words: String, in all: [Seen]) -> Seen? {
    let on = all.filter { !$0.frame.isEmpty && $0.type != .window && $0.type != .application }
    let same = on.filter { $0.label == words }, some = on.filter { $0.label.contains(words) }
    return same.last { $0.type == .button } ?? same.last ?? some.last { $0.type == .button } ?? some.last
  }

  func until(_ seconds: Double, _ so: () -> Bool) -> Bool {
    let end = Date() + seconds
    repeat {
      if so() { return true }
      RunLoop.current.run(until: Date() + 0.1)
    } while Date() < end
    return so()
  }

  func wait(_ seconds: Double) { RunLoop.current.run(until: Date() + seconds) }

  @discardableResult
  func see(_ words: String, within seconds: Double = 10, file: StaticString = #filePath, line: UInt = #line) throws -> Seen {
    var got: Seen?
    _ = until(seconds) {
      got = find(words, in: look())
      return got != nil
    }
    return try XCTUnwrap(got, "“\(words)” never came", file: file, line: line)
  }

  func sees(_ words: String, within seconds: Double = 0) -> Bool { until(seconds) { find(words, in: look()) != nil } }

  // MARK: the finger

  func spot(_ p: CGPoint) -> XCUICoordinate {
    app.coordinate(withNormalizedOffset: .zero).withOffset(CGVector(dx: p.x, dy: p.y))
  }

  /// `for`: how long the finger stays, in seconds.
  func tap(_ words: String, for seconds: Double = 0, within: Double = 10, file: StaticString = #filePath, line: UInt = #line) throws {
    var s = try see(words, within: within, file: file, line: line)
    // (a menu that is still opening: its words are there before they stand where they stay)
    _ = until(1) {
      guard let now = find(words, in: look()) else { return false }
      defer { s = now }
      return now.frame == s.frame
    }
    XCTAssertTrue(s.enabled, "“\(words)” cannot be tapped", file: file, line: line)
    if seconds > 0 { spot(s.middle).press(forDuration: seconds) } else { spot(s.middle).tap() }
  }

  /// The playing surfaces of that name, from the left. (A button at the foot is called Pads too.)
  func surfaces(_ name: String) -> [Seen] { look().filter { $0.label == name && $0.frame.height > 90 && $0.type != .button }.sorted { $0.frame.minX < $1.frame.minX } }

  /// A place on a surface, 0 ... 1 from its top left.
  func place(_ s: Seen, _ x: Double, _ y: Double) -> XCUICoordinate {
    spot(CGPoint(x: s.frame.minX + s.frame.width * CGFloat(x), y: s.frame.minY + s.frame.height * CGFloat(y)))
  }

  // MARK: what is written down

  private var short: String { name.trimmingCharacters(in: CharacterSet(charactersIn: "-[]")).replacingOccurrences(of: " ", with: ".") }

  func note(_ words: String) {
    let text = "\(short): \(words)\n"
    print("@@NOTE " + text, terminator: "")
    let file = Taps.folder.appendingPathComponent("notes.txt")
    if let h = try? FileHandle(forWritingTo: file) {
      _ = try? h.seekToEnd()
      try? h.write(contentsOf: Data(text.utf8))
      try? h.close()
    } else { try? Data(text.utf8).write(to: file) }
  }

  func picture(_ what: String) {
    let wide = Int(app.frame.width)
    try? XCUIScreen.main.screenshot().pngRepresentation.write(to: Taps.folder.appendingPathComponent("\(short).\(what)-\(wide).png"))
  }

  /// Apple's own accessibility audit of what is on the screen: contrast, sizes of targets, words that are cut off, things
  /// without a name. It is written down, not judged: a person looks through it.
  func audit(_ page: String) {
    do {
      try app.performAccessibilityAudit { [weak self] issue in
        let e = issue.element
        self?.note("AUDIT \(page): \(issue.compactDescription) [\(e?.label ?? "?")] \(e.map { "\(Int($0.frame.width))x\(Int($0.frame.height))" } ?? "")")
        return true
      }
    } catch { note("AUDIT \(page): could not be done: \(error.localizedDescription)") }
  }

  /// Taps and pulls anywhere, the same ones for the same `seed`. The app must live through them, and open again after them.
  func anywhere(_ n: Int, seed: UInt64) throws {
    var x = seed
    func next() -> Double {
      x = x &* 6364136223846793005 &+ 1442695040888963407
      return Double(x >> 33) / Double(1 << 31)
    }
    let size = app.frame.size
    func point() -> CGPoint { CGPoint(x: size.width * CGFloat(0.02 + 0.96 * next()), y: size.height * CGFloat(0.07 + 0.88 * next())) }
    let began = Date()
    for i in 0..<n {
      let p = point(), kind = next()
      // (a test that hangs is ended from outside: how far it came, and how fast, is known then too)
      if i % 10 == 0 { note("tap \(i) after \(Int(-began.timeIntervalSinceNow)) seconds") }
      if kind < 0.75 { spot(p).tap() } else if kind < 0.87 { spot(p).press(forDuration: 0.7) } else { spot(p).press(forDuration: 0.05, thenDragTo: spot(point())) }
      // (a page of iOS's own, like the picker for files, belongs to nobody here)
      if app.state != .runningForeground {
        note("gone after tap \(i): state \(app.state.rawValue)")
        break
      }
    }
    picture("after")
    XCTAssertEqual(app.state, .runningForeground, "the app went away while it was tapped anywhere")
    app.terminate()
    try open(fresh: false)
    note("opens again after \(n) taps anywhere")
  }
}
