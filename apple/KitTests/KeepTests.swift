// GlowKit's tests – the recorded loops outlive the app (GlowLoops over the real core and real files).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// An app's life here is an engine and its GlowLoops. It ends with both let go of, and nothing told beforehand: as iOS
// ends an app. How a file survives being ended in the middle of a write is judged in C (Core/test/keeptest.c), and that
// the copy disturbs no sound too (glowtest.c song); here it is that every loop gets there, comes back, and is never
// written over by an app that has not read it.

import XCTest
import GlowCore
import GlowKit

#if !canImport(ObjectiveC)
private func autoreleasepool<T>(_ work: () throws -> T) rethrows -> T { try work() }
#endif

final class KeepTests: XCTestCase {
  private var folder = URL(fileURLWithPath: "/")
  private var file: URL { folder.appendingPathComponent("Loops").appendingPathComponent("loops.song") }
  private var said: [String] = []

  override func setUp() {
    super.setUp()
    folder = FileManager.default.temporaryDirectory.appendingPathComponent("keep-\(UUID().uuidString)")
    try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
    said = []
  }

  override func tearDown() {
    try? FileManager.default.setAttributes([.posixPermissions: 0o700], ofItemAtPath: folder.appendingPathComponent("Loops").path)
    try? FileManager.default.removeItem(at: folder)
    super.tearDown()
  }

  /// An app's life: its engine, and what keeps its loops.
  private final class Life {
    let engine: GlowEngine
    var loops: GlowLoops?
    init(_ engine: GlowEngine) { self.engine = engine }

    /// So many frames made, a little at a time, as the audio thread does.
    func play(_ frames: Int) {
      var l = [Float](repeating: 0, count: 512), r = l
      var left = frames
      engine.pump()
      while left > 0 {
        let n = min(512, left)
        glow_render(engine.raw, &l, &r, Int32(n), 0)
        left -= n
      }
    }

    /// Time passes: the engine plays and the main thread has its turns, until `enough` (or ten seconds).
    @discardableResult
    func live(until enough: () -> Bool) -> Bool {
      let end = Date().addingTimeInterval(10)
      while !enough() {
        if Date() > end { return false }
        play(960)
        RunLoop.main.run(until: Date().addingTimeInterval(0.01))
      }
      return true
    }

    func live(seconds: Double) {
      let end = Date().addingTimeInterval(seconds)
      _ = live { Date() >= end }
    }

    /// A loop kept on a track, into its next empty slot ("keep that": what was just played becomes a loop).
    func lay(track: Int, note: Int) {
      engine.select(track: track)
      play(4800)
      for k in 0..<4 {
        engine.midi(.screen, pad: true, 0x91, note + k, 100)
        play(6000)
        engine.midi(.screen, pad: true, 0x81, note + k, 0)
        play(6000)
      }
      engine.post(.screen, 26, track, 1)               // PE_KEEP, one bar
      play(4800)
    }

    /// The engine's song, copied out as GlowLoops does it (and in its place: not to be asked again and again beside it).
    func song() -> Data {
      var n: Int32 = 0
      var change: UInt32 = 0
      for _ in 0..<2000 {
        if let b = glow_song_take(engine.raw, &n, &change), change == glow_song_changes(engine.raw) {
          return Data(bytesNoCopy: b, count: Int(n), deallocator: .free)
        }
        _ = glow_song_ask(engine.raw)
        play(32)
      }
      return Data()
    }

    var count: Int {
      let s = [UInt8](song())
      return s.isEmpty ? -1 : Int(glow_song_loops(s, Int32(s.count)))
    }
  }

  /// The app opened: `loops` as an app has it, or an engine alone.
  private func open(keeping: Bool = true) throws -> Life {
    for _ in 0..<40 {
      if let engine = GlowEngine(sampleRate: 48_000) {
        let life = Life(engine)
        if keeping { life.loops = GlowLoops(engine: engine, file: file) { [weak self] in self?.said.append($0) } }
        life.play(512)
        return life
      }
      RunLoop.main.run(until: Date().addingTimeInterval(0.05))   // (the engine of the life before may not be gone yet)
    }
    throw NSError(domain: "KeepTests", code: 1, userInfo: [NSLocalizedDescriptionKey: "no engine opened"])
  }

  private func written(_ life: Life, _ n: Int) -> Bool { life.live { (life.loops?.writes ?? 0) >= n } }

  private func flip(_ url: URL) throws {
    var bytes = try Data(contentsOf: url)
    bytes[bytes.count / 2] ^= 0x10
    try bytes.write(to: url)
  }

  func testLoopsOutliveTheApp() throws {
    var song = Data()
    try autoreleasepool {
      let life = try open()
      life.live(seconds: 0.6)
      XCTAssertFalse(FileManager.default.fileExists(atPath: file.path), "nothing was recorded: no file")
      life.lay(track: 0, note: 48)
      life.lay(track: 0, note: 60)
      life.lay(track: 2, note: 52)
      XCTAssertEqual(life.count, 3)
      XCTAssertTrue(written(life, 1), "kept by itself, with nobody told that the app closes")
      life.live(seconds: 1.5)
      song = life.song()
    }
    try autoreleasepool {
      let life = try open()
      XCTAssertEqual(life.song(), song, "every loop of every slot is back, byte for byte")
      life.live(seconds: 1.5)
      XCTAssertEqual(life.loops?.writes, 0, "and what came from the file is not written again")
      // it is playable, not only there: PLAY, and the track sounds
      life.engine.post(.screen, 14, 1, 0)              // PE_TRANSPORT
      life.live(seconds: 0.1)
      life.play(96_000)
      XCTAssertLessThan(life.engine.quietSeconds, 2, "PLAY plays them")
      life.engine.post(.screen, 13, 0, 0)              // PE_CLEAR_ALL
      XCTAssertTrue(written(life, 1), "all cleared: that is kept too")
    }
    let life = try open()
    XCTAssertEqual(life.count, 0, "what a person cleared does not come back")
    XCTAssertEqual(said, [])
  }

  func testNothingIsWrittenBeforeTheFileWasRead() throws {
    try autoreleasepool {
      let life = try open()
      life.lay(track: 1, note: 50)
      XCTAssertTrue(written(life, 1))
    }
    let was = try Data(contentsOf: file)
    try autoreleasepool {
      // an app that opens and is ended before its sound ever ran
      let engine = try open(keeping: false).engine
      let loops = GlowLoops(engine: engine, file: file) { _ in }
      let done = expectation(description: "it gives up")
      loops.flush(within: 0.5) { done.fulfill() }
      wait(for: [done], timeout: 5)
      XCTAssertEqual(loops.writes, 0)
    }
    XCTAssertEqual(try Data(contentsOf: file), was, "the file is as it was")
    XCTAssertEqual(try open().count, 1)
  }

  func testGoingAwayWritesWhatIsOwed() throws {
    try autoreleasepool {
      let life = try open()
      life.lay(track: 0, note: 48)
      XCTAssertTrue(written(life, 1))
      life.lay(track: 3, note: 40)                     // (within the second in which nothing else is written)
      var done = 0
      life.loops?.flush { done += 1 }
      life.loops?.flush { done += 1 }
      XCTAssertEqual(life.loops?.flushing, true)
      let from = Date()
      XCTAssertTrue(life.live { done == 2 })
      XCTAssertLessThan(Date().timeIntervalSince(from), 2.5)
      XCTAssertEqual(life.loops?.writes, 2)
      XCTAssertEqual(life.loops?.flushing, false)
    }
    XCTAssertEqual(try open().count, 2)
  }

  func testADamagedFileGivesTheLoopsBeforeIt() throws {
    try autoreleasepool {
      let life = try open()
      life.lay(track: 0, note: 48)
      XCTAssertTrue(written(life, 1))
      life.lay(track: 0, note: 60)
      XCTAssertTrue(written(life, 2))
    }
    try flip(file)
    try autoreleasepool {
      let life = try open()
      XCTAssertEqual(life.count, 1, "the song before the last change")
      XCTAssertEqual(said, ["Your last save was damaged: these are the loops from before it."])
      XCTAssertTrue(written(life, 1), "and the file is made whole with them")
    }
    said = []
    XCTAssertEqual(try open().count, 1)
    XCTAssertEqual(said, [], "so it is said once")
  }

  func testAMissingFileIsNotCalledDamaged() throws {
    try autoreleasepool {
      let life = try open()
      life.lay(track: 0, note: 48)
      XCTAssertTrue(written(life, 1))
      life.lay(track: 0, note: 60)
      XCTAssertTrue(written(life, 2))
    }
    try FileManager.default.removeItem(at: file)
    XCTAssertEqual(try open().count, 1, "the song before the last change")
    XCTAssertEqual(said, ["Your last save is not there: these are the loops from before it."])
  }

  func testAFileOfANewerVersionIsPutAside() throws {
    // whole, by its sums, and no song this engine knows
    try FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
    let strange = [UInt8]("AGLK".utf8) + [99] + [UInt8](repeating: 1, count: 60)
    XCTAssertEqual(glow_keep_write(file.path, strange, Int32(strange.count), 1), 0)
    let was = try Data(contentsOf: file)
    try autoreleasepool {
      let life = try open()
      XCTAssertEqual(life.count, 0)
      XCTAssertEqual(said.count, 1)
      life.lay(track: 0, note: 48)
      XCTAssertTrue(written(life, 1))
    }
    XCTAssertEqual(try Data(contentsOf: URL(fileURLWithPath: file.path + ".other1")), was, "nothing was written over it")
    XCTAssertEqual(try open().count, 1)
  }

  func testAFileThatIsShutIsNotWrittenOver() throws {
    try XCTSkipIf(getuid() == 0, "root reads everything")
    try autoreleasepool {
      let life = try open()
      life.lay(track: 0, note: 48)
      life.lay(track: 0, note: 60)
      XCTAssertTrue(written(life, 1))
      life.live(seconds: 1.5)
    }
    let old = try Data(contentsOf: file)
    // (as iOS keeps files shut until a device is first unlocked)
    try FileManager.default.setAttributes([.posixPermissions: 0], ofItemAtPath: file.path)
    try autoreleasepool {
      let life = try open()
      XCTAssertEqual(said, ["Your saved loops cannot be read just now."])
      life.lay(track: 1, note: 50)
      life.live(seconds: 1.5)
      XCTAssertEqual(life.loops?.writes, 0, "a new loop, and it waits")
      try FileManager.default.setAttributes([.posixPermissions: 0o600], ofItemAtPath: file.path)
      XCTAssertEqual(try Data(contentsOf: file), old)
      XCTAssertTrue(written(life, 1), "it can be read again: the new loop is kept")
      life.lay(track: 1, note: 60)
      XCTAssertTrue(written(life, 2), "and the next")
      XCTAssertEqual(life.count, 2)
      XCTAssertEqual(said.count, 2)
    }
    XCTAssertEqual(try Data(contentsOf: URL(fileURLWithPath: file.path + ".other1")), old, "and the old ones have a file that nothing is written over")
    // shut, and nothing recorded until it can be read: then they are simply back
    said = []
    try FileManager.default.setAttributes([.posixPermissions: 0], ofItemAtPath: file.path)
    let life = try open()
    life.engine.post(.screen, 24, 0, 3)                // PE_QUEUE: an empty slot looked at
    life.live(seconds: 0.5)
    try FileManager.default.setAttributes([.posixPermissions: 0o600], ofItemAtPath: file.path)
    // (counted only afterwards: `count` takes the copy that GlowLoops waits for here)
    let was = glow_song_changes(life.engine.raw)
    XCTAssertTrue(life.live { glow_song_changes(life.engine.raw) != was })
    XCTAssertEqual(life.count, 2, "back once the file can be read")
    XCTAssertEqual(said, ["Your saved loops cannot be read just now."])
  }

  /// Another song opened in place of one: its loops play, nothing of the old one comes back by Undo, and the file has it.
  func testAnotherSongTakesTheOldOnesPlace() throws {
    var one = Data(), two = Data()
    try autoreleasepool {
      let life = try open()
      XCTAssertEqual(life.loops?.whole, GlowLoops.empty, "nothing was recorded yet")
      life.lay(track: 0, note: 48)
      life.lay(track: 2, note: 52)
      XCTAssertNil(life.loops?.whole, "it is not in the file yet")
      func swap(_ song: Data, old: Data? = nil) -> Bool? {
        var ok: Bool?
        life.loops?.replace(with: song, old: old) { ok = $0 }
        XCTAssertTrue(life.live { ok != nil })
        return ok
      }
      XCTAssertEqual(swap(GlowLoops.empty, old: GlowLoops.empty), false, "there are loops nobody put away")
      one = try XCTUnwrap(life.loops?.whole)
      XCTAssertEqual(glow_song_loops([UInt8](one), Int32(one.count)), 2)
      XCTAssertEqual(swap(Data([1, 2, 3])), false, "what is no song changes nothing")
      XCTAssertEqual(life.loops?.whole, one)
      // (played and not kept, before the new song)
      life.engine.midi(.screen, pad: true, 0x91, 67, 100)
      life.play(6000)
      life.engine.midi(.screen, pad: true, 0x81, 67, 0)
      life.play(6000)
      XCTAssertEqual(swap(GlowLoops.empty, old: one), true)
      XCTAssertNil(life.loops?.whole, "the new song is owed to the file at once")
      XCTAssertTrue(life.live { life.loops?.whole != nil })
      XCTAssertEqual(life.loops?.whole.map { glow_song_loops([UInt8]($0), Int32($0.count)) }, 0)
      life.engine.post(.screen, 28, 0, 0)              // PE_STEP: Undo
      life.live(seconds: 0.3)
      XCTAssertEqual(life.loops?.whole.map { glow_song_loops([UInt8]($0), Int32($0.count)) }, 0, "the old song does not come into the new one")
      life.engine.post(.screen, 26, 2, 0)              // PE_KEEP on the track that was played
      life.live(seconds: 0.3)
      XCTAssertEqual(life.loops?.whole.map { glow_song_loops([UInt8]($0), Int32($0.count)) }, 0, "nor does what was played in it")
      life.lay(track: 1, note: 60)
      XCTAssertTrue(life.live { (life.loops?.whole.map { glow_song_loops([UInt8]($0), Int32($0.count)) } ?? 0) == 1 })
      two = try XCTUnwrap(life.loops?.whole)
      XCTAssertEqual(swap(one, old: two), true)
      XCTAssertTrue(life.live { life.loops?.whole != nil })
      XCTAssertEqual(life.loops?.whole, one, "the first song is back, byte for byte")
    }
    let life = try open()
    XCTAssertTrue(life.live { life.loops?.whole != nil })
    XCTAssertEqual(life.loops?.whole, one, "and it is the one the app opens with")
    XCTAssertEqual(said, [])
  }

  /// The loops go with the key, but not when the key that comes is the one of the song that was just opened.
  func testTheKeyOfASongThatOpensMovesNothing() throws {
    let life = try open()
    life.engine.set(GS_LOOPS_FULL, 0, 1)
    life.engine.set(GS_KEY, 0, 2)
    life.lay(track: 0, note: 48)
    XCTAssertTrue(life.live { (life.loops?.whole.map { glow_song_loops([UInt8]($0), Int32($0.count)) } ?? 0) == 1 })
    let one = try XCTUnwrap(life.loops?.whole)
    XCTAssertEqual(one[20], 3, "the file says that it is in D")
    var older = one                                    // (as the apps wrote it before the loops went with the key)
    older[20] = 0
    for song in [one, older] {
      life.engine.set(GS_KEY, 0, 7)
      XCTAssertTrue(life.live { life.song() != one }, "it moves with the key")
      XCTAssertTrue(life.live { life.loops?.whole != nil })
      var ok: Bool?
      life.loops?.replace(with: song) {
        life.engine.set(GS_KEY, 0, 2)
        ok = $0
      }
      XCTAssertTrue(life.live { ok != nil })
      XCTAssertEqual(ok, true)
      XCTAssertEqual(life.engine.get(GS_LOOPS_FULL, 0), 1, "from then on a key moves them again")
      life.play(4800)
      XCTAssertEqual(life.song(), one, "a song in D opened over one in G is as it was")
    }
  }

  func testAFileThatCannotBeWritten() throws {
    try XCTSkipIf(getuid() == 0, "root writes everywhere")
    let life = try open()
    let place = file.deletingLastPathComponent().path
    try FileManager.default.setAttributes([.posixPermissions: 0o500], ofItemAtPath: place)
    life.lay(track: 0, note: 48)
    XCTAssertTrue(life.live { !said.isEmpty }, "it is said")
    life.live(seconds: 0.5)
    XCTAssertEqual(said.count, 1, "once")
    XCTAssertEqual(life.loops?.writes, 0)
    try FileManager.default.setAttributes([.posixPermissions: 0o700], ofItemAtPath: place)
    XCTAssertTrue(written(life, 1), "tried again a few seconds later: the loop is kept after all")
    XCTAssertEqual(said.last, "Your loops are saved again.")
  }
}
