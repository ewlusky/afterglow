// GlowKit's tests – what an app's life does to the sound: iOS resets its audio, a host asks for another rate, the app
// goes to the background, memory runs short, a zip is cut short under the app's feet, the app is ended in the middle.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// None of it needs a loudspeaker: the Audio Unit is asked for its sound directly (Rig), and the app's own way of
// holding it (GlowHost) is run with an AVAudioEngine that renders when asked. What iOS would say is said here: the
// notifications of a reset, of the background and of short memory are posted as iOS posts them.

import XCTest
import AVFoundation
import AudioToolbox
import UIKit
import GlowCore
import GlowKit
@testable import Afterglow

final class LifecycleTests: XCTestCase {
  private static let mb = 1_048_576

  /// The main thread's own work gets its turn (what is posted to it, its timers).
  private func spin(_ seconds: Double) {
    RunLoop.current.run(until: Date().addingTimeInterval(seconds))
  }

  /// Sound out of the app's own AVAudioEngine, which here makes it when asked: the loudest sample of `frames`.
  private func hear(_ host: GlowHost, frames: Int) throws -> Double {
    let av = host.audio
    guard av.isInManualRenderingMode, let buffer = AVAudioPCMBuffer(pcmFormat: av.manualRenderingFormat, frameCapacity: 512) else {
      throw NSError(domain: "LifecycleTests", code: 1, userInfo: [NSLocalizedDescriptionKey: "the host's engine does not render when asked"])
    }
    var peak = 0.0
    var left = frames
    while left > 0 {
      let n = min(512, left)
      let status = try av.renderOffline(AVAudioFrameCount(n), to: buffer)
      guard status == .success, Int(buffer.frameLength) == n, let data = buffer.floatChannelData else {
        throw NSError(domain: "LifecycleTests", code: 2, userInfo: [NSLocalizedDescriptionKey: "the engine rendered \(buffer.frameLength) of \(n) frames (status \(status.rawValue))"])
      }
      for i in 0..<n { peak = max(peak, Double(abs(data[0][i])), Double(abs(data[1][i]))) }
      left -= n
    }
    return peak
  }

  /// Silence or sound out of a unit, `frames` of it in blocks of 128.
  private func run(_ rig: Rig, _ frames: Int, at position: inout Int) {
    var left = frames
    while left > 0 {
      let n = min(128, left)
      XCTAssertEqual(rig.make(n, at: position), noErr)
      position += n
      left -= n
    }
  }

  // MARK: iOS resets its audio (the engine outlives everything of iOS's around it)

  func testTheEngineOutlivesItsUnit() throws {
    try autoreleasepool {
      let library = try self.library(["Test Pack.zip"])
      var first: Rig? = try Rig(quantum: 0)
      let engine = try XCTUnwrap(first?.unit.engine)
      let raw = engine.raw
      let slots = GlowSlots(engine: engine)
      let keys = try slots.hold(try GlowLibrary.prepare(try sound(library, "Test Pack", "Sine Keys")))
      engine.set(GS_SOUND, 0, Float(keys))
      engine.set(GS_SOUND, 1, 7)
      XCTAssertEqual(first?.make(256, at: 0), noErr)
      XCTAssertEqual(engine.slotState(0), .plays)
      let made = engine.stats.frames
      XCTAssertGreaterThan(made, 0)

      // the unit is dead and let go of; the engine is not, and the next unit is made around it
      first = nil
      GlowAudioUnit.adopt(engine)
      let rig = try Rig(quantum: 0)
      XCTAssertTrue(rig.unit.engine === engine, "the new unit plays the engine there was")
      XCTAssertEqual(engine.raw, raw, "which is where it was, for everyone who holds it")
      XCTAssertEqual(engine.sampleRate, 48_000)
      XCTAssertEqual(engine.stats.frames, made, "it did not start again")
      XCTAssertEqual(engine.get(GS_SOUND, 0), Float(keys), "its settings are as they were")
      XCTAssertEqual(engine.get(GS_SOUND, 1), 7)
      XCTAssertEqual(engine.slotState(0), .plays, "and a person's sound is in its slot")
      var position = 256
      let peak = loudest(rig, at: &position, sound: keys, note: 60)
      XCTAssertTrue(peak > 0.05 && peak < 0.9, "it plays through the new unit (\(peak))")

      // an engine is offered to one unit: the one after has its own again
      let other = try Rig(quantum: 0)
      XCTAssertFalse(other.unit.engine === engine)
      XCTAssertEqual(other.unit.engine.get(GS_SOUND, 1), 21, "as an engine starts")
      XCTAssertEqual(other.unit.engine.get(GS_VOICE_SPARE, 0), 0, "and no voice kept back: that is the app's to set")
      XCTAssertEqual(other.unit.engine.get(GS_PRESS, 0), 0, "and the built-in sounds answer to pressing as they were made")
      XCTAssertEqual(other.unit.engine.get(GS_HEADROOM, 0), 0, "and the output is the engine's own")
      XCTAssertEqual(other.unit.engine.get(GS_FX_LINE, 0), 0, "and its effects are as they were made")
      XCTAssertEqual(other.unit.engine.get(GS_LOOPS_FULL, 0), 0, "and its loops")
    }
  }

  /// What is heard, as a file: from the first sound on, at the level it had, through a reset of iOS's audio, to a faded end.
  func testWhatIsHeardGoesIntoAFile() throws {
    try autoreleasepool {
      let folder = FileManager.default.temporaryDirectory.appendingPathComponent("takes-\(UUID().uuidString)")
      defer { try? FileManager.default.removeItem(at: folder) }
      let file = folder.appendingPathComponent("One.wav"), host = GlowHost()
      let takes = folder.appendingPathComponent("Takes"), part = takes.appendingPathComponent("Part.wav")
      host.manualFrames = 512
      let started = expectation(description: "the sound starts")
      host.start { _ in started.fulfill() }
      wait(for: [started], timeout: 30)
      let engine = try XCTUnwrap(host.engine)
      var made: Result<GlowTake.Made, Error>?

      // nothing heard: no file
      XCTAssertTrue(host.record(to: file, by: part) { made = $0 })
      XCTAssertFalse(host.record(to: file, by: part) { _ in XCTFail("one at a time") })
      XCTAssertLessThan(try hear(host, frames: 24_000), 0.0001)
      XCTAssertEqual(host.take?.seconds, 0)
      host.endTake()
      _ = try hear(host, frames: 12_000)
      spin(1)
      XCTAssertThrowsError(try XCTUnwrap(made).get())
      XCTAssertNil(host.take)
      XCTAssertFalse(FileManager.default.fileExists(atPath: file.path))

      // silence, then a note
      made = nil
      XCTAssertTrue(host.record(to: file, by: part) { made = $0 })
      _ = try hear(host, frames: 48_000)
      engine.set(GS_SOUND, 0, 0)
      engine.midi(.screen, pad: true, 0x91, 60, 110)
      let peak = try hear(host, frames: 48_000)
      XCTAssertGreaterThan(peak, 0.02)
      spin(0.3)
      let before = host.take?.seconds ?? 0
      XCTAssertGreaterThan(before, 0.5)
      XCTAssertLessThan(before, 1.05, "the second of silence before it is not in the file")

      // the app is ended here: what the disk has by now is mended when it starts again
      let dead = folder.appendingPathComponent("Dead"), back = folder.appendingPathComponent("Back")
      try FileManager.default.createDirectory(at: dead, withIntermediateDirectories: true)
      try FileManager.default.copyItem(at: part, to: dead.appendingPathComponent("Cut.wav"))
      XCTAssertEqual(CutTake.rescue(from: dead, to: back), 1)
      let cut = try AVAudioFile(forReading: back.appendingPathComponent("Cut.wav"))
      XCTAssertEqual(Double(cut.length) / 48_000, before, accuracy: 0.2)
      let some = try XCTUnwrap(AVAudioPCMBuffer(pcmFormat: cut.processingFormat, frameCapacity: AVAudioFrameCount(cut.length)))
      try cut.read(into: some)
      let heard = try XCTUnwrap(some.floatChannelData)[0]
      XCTAssertGreaterThan((0..<Int(some.frameLength)).reduce(0.0) { max($0, Double(abs(heard[$1]))) }, peak * 0.5)

      host.rebuild()
      spin(1)
      XCTAssertNotNil(host.take, "a reset does not end it")
      engine.midi(.screen, pad: true, 0x91, 64, 110)
      _ = try hear(host, frames: 48_000)
      spin(0.3)
      XCTAssertGreaterThan(host.take?.seconds ?? 0, before + 0.5, "and it goes on through the new unit")
      host.endTake()                                     // (no more sound comes: it has to fade what it has)
      spin(1)
      let take = try XCTUnwrap(made).get()
      XCTAssertEqual(take.file, file)
      XCTAssertFalse(take.cut)
      XCTAssertEqual(try FileManager.default.contentsOfDirectory(atPath: takes.path), [], "nothing is left where it was made")

      let sound = try AVAudioFile(forReading: file)
      XCTAssertEqual(sound.fileFormat.sampleRate, 48_000)
      XCTAssertEqual(sound.fileFormat.channelCount, 2)
      XCTAssertEqual(sound.fileFormat.settings[AVLinearPCMBitDepthKey] as? Int, 24)
      XCTAssertEqual(Double(sound.length) / 48_000, take.seconds, accuracy: 0.001)
      let all = try XCTUnwrap(AVAudioPCMBuffer(pcmFormat: sound.processingFormat, frameCapacity: AVAudioFrameCount(sound.length)))
      try sound.read(into: all)
      let left = try XCTUnwrap(all.floatChannelData)[0], n = Int(all.frameLength)
      XCTAssertLessThan(abs(left[n - 1]), 0.0001, "it ends in nothing")
      XCTAssertGreaterThanOrEqual((0..<n).reduce(0.0) { max($0, Double(abs(left[$1]))) }, peak * 0.5, "as loud as it was heard")

      // it is finished and cannot go to its place (a file is there already): it stays where it was made, to be mended
      made = nil
      XCTAssertTrue(host.record(to: file, by: part) { made = $0 })
      engine.midi(.screen, pad: true, 0x91, 67, 110)
      _ = try hear(host, frames: 48_000)
      host.endTake()
      _ = try hear(host, frames: 12_000)
      spin(1)
      XCTAssertThrowsError(try XCTUnwrap(made).get())
      XCTAssertNil(host.take)
      let again = folder.appendingPathComponent("Again")
      XCTAssertEqual(CutTake.rescue(from: takes, to: again), 1, "a recording is lost")
      let mended = try AVAudioFile(forReading: again.appendingPathComponent(part.lastPathComponent))
      XCTAssertGreaterThan(mended.length, 24_000)
      // (this one was ended while the sound went on, as it is most of the time)
      let whole = try XCTUnwrap(AVAudioPCMBuffer(pcmFormat: mended.processingFormat, frameCapacity: AVAudioFrameCount(mended.length)))
      try mended.read(into: whole)
      let wave = try XCTUnwrap(whole.floatChannelData)[0], end = Int(whole.frameLength)
      XCTAssertLessThan(abs(wave[end - 1]), 0.0001, "it ends in nothing, with sound still coming too")
      XCTAssertGreaterThan((0..<end).reduce(0.0) { max($0, Double(abs(wave[$1]))) }, 0.02, "and is not empty")
    }
  }

  /// A loop recorded while the file is made: its count-in and its click are the player's.
  func testTheClickIsHeardAndNotInTheFile() throws {
    try autoreleasepool {
      let folder = FileManager.default.temporaryDirectory.appendingPathComponent("takes-\(UUID().uuidString)")
      defer { try? FileManager.default.removeItem(at: folder) }
      let host = GlowHost()
      host.manualFrames = 512
      let started = expectation(description: "the sound starts")
      host.start { _ in started.fulfill() }
      wait(for: [started], timeout: 30)
      let engine = try XCTUnwrap(host.engine)
      engine.set(GS_CLICK, 0, 0)
      engine.set(GS_TEMPO, 0, 120)
      XCTAssertTrue(host.record(to: folder.appendingPathComponent("One.wav"), by: folder.appendingPathComponent("Part.wav")) { _ in })
      engine.post(.screen, 10, 0, 0)                   // PE_REC: a bar of count-in, two seconds
      XCTAssertGreaterThan(try hear(host, frames: 48_000), 0.05, "the count-in is heard while the file is made")
      spin(0.3)
      XCTAssertEqual(host.take?.seconds, 0, "and is not in it")
      _ = try hear(host, frames: 72_000)
      engine.midi(.screen, pad: true, 0x91, 60, 110)
      _ = try hear(host, frames: 24_000)
      spin(0.3)
      XCTAssertEqual(host.take?.seconds ?? 0, 0.5, accuracy: 0.05, "the file begins with the note, not with the clicks before it")
      host.endTake()
      spin(0.5)
      XCTAssertNil(host.take)
    }
  }

  /// iOS refuses the sound at first, as in a call: it is tried again until it works, and a person is told once.
  func testTheSoundIsTriedAgainUntilItStarts() throws {
    try autoreleasepool {
      let host = GlowHost()
      host.manualFrames = 512
      host.triesEvery = 0.05
      var asked = 0, told = 0
      host.opens = {
        asked += 1
        if asked < 4 { throw NSError(domain: "a test", code: 2003329396) }
      }
      let started = expectation(description: "the sound starts")
      host.start { result in
        switch result {
        case .success: started.fulfill()
        case .failure: told += 1
        }
      }
      XCTAssertEqual(told, 0, "the first try fails without a word")
      host.resume()                                    // (what the app does when it comes to the front)
      host.rebuild()
      wait(for: [started], timeout: 30)
      XCTAssertEqual(asked, 4)
      XCTAssertEqual(told, 1)
      let engine = try XCTUnwrap(host.engine)
      XCTAssertEqual(engine.get(GS_VOICE_SPARE, 0), GlowHost.voicesKeptBack)
      engine.midi(.screen, pad: true, 0x91, 60, 110)
      XCTAssertGreaterThan(try hear(host, frames: 24_000), 0.01)
    }
  }

  /// A person leaves the app while the sound is still being tried: nothing is tried until they are back, then at once.
  /// And one that starts after they left goes to sleep like any other.
  func testNothingIsTriedInTheBackground() throws {
    try autoreleasepool {
      let host = GlowHost()
      host.manualFrames = 512
      host.triesEvery = 0.05
      host.sleepAfter = 0
      var asked = 0, times = 0
      host.opens = {
        asked += 1
        if asked < 4 { throw NSError(domain: "a test", code: 2003329396) }
      }
      let app = UIApplication.shared, center = NotificationCenter.default
      host.start { if case .success = $0 { times += 1 } }
      center.post(name: UIApplication.didEnterBackgroundNotification, object: app)
      spin(1.5)
      XCTAssertEqual(asked, 1, "the app is away")
      center.post(name: UIApplication.didBecomeActiveNotification, object: app)
      XCTAssertEqual(asked, 2, "and is back")
      let end = Date().addingTimeInterval(30)
      while asked < 4 && Date() < end { spin(0.01) }
      center.post(name: UIApplication.didEnterBackgroundNotification, object: app)   // (the unit is being made)
      while (times == 0 || !host.asleep) && Date() < end { spin(0.1) }
      XCTAssertEqual(times, 1)
      XCTAssertTrue(host.asleep, "nobody is there to hear it")
      center.post(name: UIApplication.didBecomeActiveNotification, object: app)
      spin(0.2)
      XCTAssertTrue(host.report.running, "it wakes with the app")
      XCTAssertEqual(asked, 4, "and is not tried any more")
    }
  }

  func testAskedTwiceItStartsOnce() throws {
    try autoreleasepool {
      let host = GlowHost()
      host.manualFrames = 512
      host.triesEvery = 0.05
      var asked = 0, times = 0
      host.opens = {
        asked += 1
        if asked < 4 { throw NSError(domain: "a test", code: 2003329396) }
      }
      for _ in 0..<2 { host.start { if case .success = $0 { times += 1 } } }
      let end = Date().addingTimeInterval(30)
      while times == 0 && Date() < end { spin(0.05) }
      host.start { _ in times += 1 }
      spin(1)
      XCTAssertEqual(asked, 4)
      XCTAssertEqual(times, 1)
      XCTAssertGreaterThanOrEqual(try XCTUnwrap(host.engine).get(GS_VOICE_SPARE, 0), GlowHost.voicesKeptBack)
    }
  }

  /// The app's own way of holding the unit, through a reset of iOS's media services, asleep and awake.
  func testTheHostBuildsTheSoundAgainAroundTheSameEngine() throws {
    try autoreleasepool {
      let library = try self.library(["Test Pack.zip"])
      let host = GlowHost()
      host.manualFrames = 512
      let started = expectation(description: "the sound starts")
      var first: GlowEngine?
      var problem = ""
      host.start { result in
        switch result {
        case .success(let made): first = made
        case .failure(let error): problem = error.localizedDescription
        }
        started.fulfill()
      }
      wait(for: [started], timeout: 30)
      let engine = try XCTUnwrap(first, "the host starts with no hardware asked: \(problem)")
      defer { host.onChange = nil }
      XCTAssertTrue(host.engine === engine)
      XCTAssertTrue(host.report.running)
      XCTAssertEqual(engine.get(GS_VOICE_SPARE, 0), GlowHost.voicesKeptBack, "an app's own sound keeps voices back")
      XCTAssertEqual(engine.get(GS_PRESS, 0), GlowHost.leansIn, "and its built-in sounds answer to a finger that leans in")
      XCTAssertEqual(engine.get(GS_HEADROOM, 0), 1, "and a chord stays clean at the output")
      XCTAssertEqual(engine.get(GS_FX_LINE, 0), 1, "and Emulsion and Wobbler come on without a click")
      XCTAssertEqual(engine.get(GS_LOOPS_FULL, 0), 2, "and the key an app starts with moves no loop")
      host.loopsFollowKey()
      XCTAssertEqual(engine.get(GS_LOOPS_FULL, 0), 1, "but any after it")
      let raw = engine.raw
      let slots = GlowSlots(engine: engine)
      let keys = try slots.hold(try GlowLibrary.prepare(try sound(library, "Test Pack", "Sine Keys")))
      engine.set(GS_SOUND, 1, Float(keys))                 // (the second track plays a person's sound)
      engine.select(track: 0)
      engine.set(GS_SOUND, 0, 0)
      engine.midi(.screen, pad: true, 0x91, 60, 110)       // (and on the first a finger stays down)
      XCTAssertGreaterThan(try hear(host, frames: 24_000), 0.05, "the engine is heard through the app's AVAudioEngine")
      XCTAssertLessThan(engine.quietSeconds, 0.1)
      XCTAssertEqual(engine.slotState(0), .plays)
      let before = host.audio

      // iOS resets its media services: every audio object the app holds is dead
      let rebuilt = expectation(description: "the sound is built again")
      host.onChange = { [weak host] in
        if host?.rebuilds == 1 { rebuilt.fulfill() }
      }
      NotificationCenter.default.post(name: AVAudioSession.mediaServicesWereResetNotification, object: AVAudioSession.sharedInstance())
      wait(for: [rebuilt], timeout: 30)
      host.onChange = nil
      XCTAssertEqual(host.rebuilds, 1)
      XCTAssertFalse(host.audio === before, "a new AVAudioEngine")
      XCTAssertTrue(host.report.running)
      XCTAssertTrue(host.engine === engine, "around the engine there was")
      XCTAssertTrue(host.unit?.engine === engine)
      XCTAssertEqual(engine.raw, raw)
      XCTAssertEqual(engine.get(GS_SOUND, 0), 0, "its settings are as they were")
      XCTAssertEqual(engine.get(GS_SOUND, 1), Float(keys))
      XCTAssertEqual(engine.slotState(0), .plays, "and a person's sound is in its slot")
      _ = try hear(host, frames: 8 * 48_000)
      XCTAssertGreaterThan(engine.quietSeconds, 2, "the note held when the sound went was let go: nothing hangs")
      engine.select(track: 1)
      engine.midi(.screen, pad: true, 0x91, 60, 110)
      XCTAssertGreaterThan(try hear(host, frames: 9600), 0.05, "the person's sound plays through the new unit")
      engine.midi(.screen, pad: true, 0x81, 60, 0)
      _ = try hear(host, frames: 4800)

      // in the background, quiet and untouched, with an instrument connected: awake; with none: asleep
      host.sleepAfter = 0
      host.instrumentConnected = { true }
      NotificationCenter.default.post(name: UIApplication.didEnterBackgroundNotification, object: UIApplication.shared)
      spin(1.6)
      XCTAssertFalse(host.asleep, "somebody can still play: the sound stays awake")
      host.instrumentConnected = { false }
      spin(1.6)
      XCTAssertTrue(host.asleep, "nobody can: it sleeps")
      XCTAssertTrue(host.report.asleep)
      XCTAssertFalse(host.report.running)
      NotificationCenter.default.post(name: UIApplication.didBecomeActiveNotification, object: UIApplication.shared)
      spin(0.2)
      XCTAssertFalse(host.asleep, "and wakes with the app")
      XCTAssertTrue(host.report.running)
      XCTAssertEqual(host.rebuilds, 1, "waking builds nothing again")
      engine.midi(.screen, pad: true, 0x91, 64, 110)
      XCTAssertGreaterThan(try hear(host, frames: 9600), 0.05, "it plays as before")
      engine.midi(.screen, pad: true, 0x81, 64, 0)

      // a reset while asleep: what is dead is let go of, and the sound is built when the app comes back
      host.sleep()
      XCTAssertTrue(host.asleep)
      NotificationCenter.default.post(name: AVAudioSession.mediaServicesWereResetNotification, object: AVAudioSession.sharedInstance())
      spin(0.2)
      XCTAssertNil(host.unit, "asleep, nothing is built")
      XCTAssertEqual(host.rebuilds, 1)
      let woke = expectation(description: "built again on waking")
      host.onChange = { [weak host] in
        if host?.rebuilds == 2 { woke.fulfill() }
      }
      NotificationCenter.default.post(name: UIApplication.didBecomeActiveNotification, object: UIApplication.shared)
      wait(for: [woke], timeout: 30)
      host.onChange = nil
      XCTAssertFalse(host.asleep)
      XCTAssertTrue(host.report.running)
      XCTAssertTrue(host.engine === engine)
      XCTAssertEqual(engine.get(GS_SOUND, 1), Float(keys))
      engine.midi(.screen, pad: true, 0x91, 67, 110)
      XCTAssertGreaterThan(try hear(host, frames: 9600), 0.05, "and it plays")
      engine.midi(.screen, pad: true, 0x81, 67, 0)
    }
  }

  // MARK: a host at another rate (the engine is reopened where it is)

  func testAnotherRateReopensTheEngineWhereItIs() throws {
    try autoreleasepool {
      let library = try self.library(["Test Pack.zip"])
      GlowAudioUnit.register()
      let unit = try GlowAudioUnit(componentDescription: GlowAudioUnit.componentDescription, options: [])
      let engine = unit.engine
      let raw = engine.raw
      let slots = GlowSlots(engine: engine)
      let sine = try sound(library, "Test Pack", "Sine Keys")
      let keys = try slots.hold(try GlowLibrary.prepare(sine))
      let bytes = engine.slotBytes(0)
      XCTAssertGreaterThan(bytes, 0)
      engine.set(GS_SOUND, 1, 7)

      // a host sets its own rate, then allocates: whoever holds the engine (Core MIDI's sources, an instrument's
      // driver, the slots) holds it still
      let format = try XCTUnwrap(AVAudioFormat(standardFormatWithSampleRate: 44_100, channels: 2))
      try unit.outputBusses[0].setFormat(format)
      let rig = try Rig(unit: unit)
      XCTAssertTrue(rig.unit.engine === engine)
      XCTAssertEqual(engine.raw, raw, "the engine is where it was")
      XCTAssertEqual(engine.sampleRate, 44_100, "at the host's rate")
      XCTAssertEqual(engine.stats.frames, 0, "started again")
      XCTAssertEqual(engine.get(GS_SOUND, 1), 21, "with the settings an engine starts with")
      XCTAssertEqual(engine.slotState(0), .plays, "and a person's sound still in its slot")
      XCTAssertEqual(engine.slotBytes(0), bytes)
      XCTAssertEqual(slots.number(of: sine.id), keys)
      XCTAssertEqual(engine.soundBytes, slots.bytes)
      var position = 0
      let peak = loudest(rig, at: &position, sound: keys, note: 60)
      XCTAssertTrue(peak > 0.05 && peak < 0.9, "which plays at that rate (\(peak))")
    }
  }

  // MARK: the background (the sound sleeps when nobody can want it)

  func testASoundLetGoFallsQuietAndMaySleep() throws {
    XCTAssertFalse(GlowHost.sleeps(quiet: 2.9, untouched: 100, instrument: false, after: 3, afterWithInstrument: 600), "it still rings")
    XCTAssertFalse(GlowHost.sleeps(quiet: 100, untouched: 1, instrument: false, after: 3, afterWithInstrument: 600), "it was just touched")
    XCTAssertTrue(GlowHost.sleeps(quiet: 3, untouched: 3, instrument: false, after: 3, afterWithInstrument: 600))
    XCTAssertFalse(GlowHost.sleeps(quiet: 599, untouched: 5000, instrument: true, after: 3, afterWithInstrument: 600), "an instrument is connected")
    XCTAssertTrue(GlowHost.sleeps(quiet: 600, untouched: 600, instrument: true, after: 3, afterWithInstrument: 600), "ten minutes of nothing")

    try autoreleasepool {
      let rig = try Rig(quantum: 0)
      let engine = rig.unit.engine
      var position = 0
      engine.select(track: 0)
      run(rig, 4800, at: &position)
      XCTAssertEqual(engine.quietSeconds, 0.1, accuracy: 1e-9, "nothing has been heard yet")

      // a finger stays down: the sound is never quiet, however long
      engine.midi(.screen, pad: true, 0x91, 60, 110)
      run(rig, 5 * 48_000, at: &position)
      XCTAssertLessThan(engine.quietSeconds, 0.05, "a held note is heard")
      XCTAssertFalse(GlowHost.sleeps(quiet: engine.quietSeconds, untouched: 100, instrument: false, after: 3, afterWithInstrument: 600))
      let played = engine.stats.events

      // every note is let go (the sound is about to stop, or nobody can be holding one): it rings out and is quiet
      engine.letGo()
      run(rig, 10 * 48_000, at: &position)
      XCTAssertGreaterThan(engine.stats.events, played, "letting go is an event like a touch")
      XCTAssertGreaterThan(engine.quietSeconds, 3, "let go, the sound falls quiet")
      XCTAssertLessThan(engine.quietSeconds, 10)
      XCTAssertTrue(GlowHost.sleeps(quiet: engine.quietSeconds, untouched: 100, instrument: false, after: 3, afterWithInstrument: 600))

      // and a note after that is heard again at once
      engine.midi(.screen, pad: true, 0x91, 64, 110)
      run(rig, 4800, at: &position)
      XCTAssertLessThan(engine.quietSeconds, 0.05)
      engine.midi(.screen, pad: true, 0x81, 64, 0)
    }
  }

  // MARK: memory (room by the device, and given back when iOS asks)

  func testAMemoryWarningFreesWhatNoTrackPlays() throws {
    try autoreleasepool {
      let room = GlowSlots.room()
      XCTAssertTrue(room >= 256 * LifecycleTests.mb && room <= 2048 * LifecycleTests.mb, "room for a person's sounds by the device (\(room / LifecycleTests.mb) MB)")

      let library = try self.library(["Test Pack.zip", "Loose Sfz.zip"])
      let rig = try Rig(quantum: 0)
      let engine = rig.unit.engine
      let slots = GlowSlots(engine: engine)
      slots.limit = 600 * LifecycleTests.mb
      let keys = try sound(library, "Test Pack", "Sine Keys")
      let kit = try sound(library, "Test Pack", "Test Kit")
      let bell = try sound(library, "Loose Sfz", "Bell")
      _ = try slots.hold(try GlowLibrary.prepare(keys))
      let b = try slots.hold(try GlowLibrary.prepare(kit))
      _ = try slots.hold(try GlowLibrary.prepare(bell))
      engine.set(GS_SOUND, 2, Float(b))                  // (the third track plays the kit)
      var position = 0
      run(rig, 256, at: &position)
      let all = slots.bytes
      XCTAssertEqual(engine.soundBytes, all, "the engine holds what the slots say")
      var told = 0
      slots.onChange = { told += 1 }

      // iOS says memory is short
      NotificationCenter.default.post(name: UIApplication.didReceiveMemoryWarningNotification, object: UIApplication.shared)
      spin(0.1)
      XCTAssertEqual(slots.held.compactMap { $0?.name }, ["Test Kit"], "every sound that no track plays has left")
      XCTAssertEqual(slots.number(of: kit.id), b, "the one a track plays stays where it is")
      XCTAssertEqual(told, 1, "and the screens are told")
      XCTAssertEqual(slots.limit, 300 * LifecycleTests.mb, "there is half the room from now on")
      XCTAssertEqual(engine.soundBytes, all, "the audio thread has not let go of them yet")
      run(rig, 256, at: &position)
      XCTAssertEqual(engine.soundBytes, slots.bytes, "once it has, their memory is given back")
      XCTAssertLessThan(slots.bytes, all)
      let kick = loudest(rig, at: &position, sound: b, note: 36)
      XCTAssertTrue(kick > 0.05 && kick < 0.99, "the kit plays on (\(kick))")

      // a second warning with nothing left to give: nobody is told, and the room does not go under 256 MB
      NotificationCenter.default.post(name: UIApplication.didReceiveMemoryWarningNotification, object: UIApplication.shared)
      spin(0.1)
      XCTAssertEqual(told, 1)
      XCTAssertEqual(slots.limit, 256 * LifecycleTests.mb)
      XCTAssertEqual(slots.number(of: kit.id), b)
    }
  }

  func testRoomIsMadeBeforeASoundIsDecoded() throws {
    try autoreleasepool {
      let library = try self.library(["Test Pack.zip", "Loose Sfz.zip", "Host.zip"])
      let rig = try Rig(quantum: 0)
      let engine = rig.unit.engine
      let slots = GlowSlots(engine: engine)
      let base = engine.builtinCount
      let keys = try sound(library, "Test Pack", "Sine Keys")
      let bell = try sound(library, "Loose Sfz", "Bell")

      // what a sound will take is known from its files' first bytes, to the byte for a file GlowCore reads itself
      let ready = try GlowLibrary.prepare(keys)
      XCTAssertEqual(GlowLibrary.plannedBytes(keys), ready.bytes)
      XCTAssertEqual(GlowLibrary.plannedBytes(bell), 76_800)
      XCTAssertGreaterThanOrEqual(GlowLibrary.plannedBytes(try sound(library, "Host", "Host Keys")), 8000, "and not under what it takes for one only iOS reads")
      XCTAssertEqual(GlowLibrary.plannedBytes(keys, budget: 1000), 0, "a sound that does not fit even cut down")

      XCTAssertEqual(try slots.hold(ready), base)
      var position = 0
      run(rig, 256, at: &position)
      slots.limit = 1                                    // (no room: a new sound needs the old one to make way)
      let loaded = expectation(description: "the bell is held")
      var number = -1
      slots.load(bell) { result in
        if case .success(let n) = result { number = n }
        loaded.fulfill()
      }
      XCTAssertNil(slots.number(of: keys.id), "the sound no track plays has made way before anything is decoded")
      run(rig, 256, at: &position)                       // (the audio thread lets go of it while the decoding goes on)
      wait(for: [loaded], timeout: 30)
      XCTAssertEqual(number, base, "and the new one has its slot")
      run(rig, 256, at: &position)
      XCTAssertEqual(engine.soundBytes, slots.bytes, "the engine holds the bell and nothing else")
      XCTAssertEqual(slots.bytes, 76_800)
    }
  }

  func testIOSDecodesAPieceAtATime() throws {
    let library = try self.library(["Host.zip"])
    let keys = try sound(library, "Host", "Host Keys")
    let whole = try GlowLibrary.prepare(keys)
    XCTAssertEqual(whole.bytes, 8000)
    GlowLibrary.decodeChunk = 333                        // (4000 frames in thirteen pieces)
    defer { GlowLibrary.decodeChunk = 32_768 }
    let pieces = try GlowLibrary.prepare(keys)
    XCTAssertEqual(pieces.bytes, whole.bytes, "as many frames as in one piece")
    XCTAssertEqual(pieces.lufs, whole.lufs, "and the same ones: as loud")
    XCTAssertEqual(pieces.gain, whole.gain)
  }

  // MARK: files that change under the app

  func testAZipCutShortUnderTheAppStillReads() throws {
    let library = try self.library(["Test Pack.zip"])
    let keys = try sound(library, "Test Pack", "Sine Keys")
    let kit = try sound(library, "Test Pack", "Test Kit")
    let before = try GlowLibrary.prepare(keys)

    // the file in the folder is cut short where it lies, as the Files app, a cable or another app may at any time
    let url = library.folder.appendingPathComponent("Test Pack.zip")
    let handle = try FileHandle(forWritingTo: url)
    try handle.truncate(atOffset: 64)
    try handle.close()

    // what the app reads is a copy of its own: every sound of the zip is still made, also one never read before
    let after = try GlowLibrary.prepare(keys)
    XCTAssertEqual(after.bytes, before.bytes)
    XCTAssertEqual(after.lufs, before.lufs, "the same sound")
    XCTAssertGreaterThan(try GlowLibrary.prepare(kit).bytes, 0)

    // the folder read again: the file is what it has become, and is said to be
    library.reload()
    XCTAssertTrue(library.packs.isEmpty)
    XCTAssertEqual(library.unread.map { $0.id }, ["Test Pack.zip"])
    XCTAssertEqual(try GlowLibrary.prepare(keys).bytes, before.bytes, "a sound still held keeps its zip's copy")

    // nothing of the copies is left lying in the app's caches: each one's name goes as soon as it is open
    let shadows = FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask)[0].appendingPathComponent("GlowZips")
    let lying = (try? FileManager.default.contentsOfDirectory(atPath: shadows.path)) ?? []
    XCTAssertEqual(lying, [])
  }

  func testWhatAnEarlierRunLeftBehindIsSwept() throws {
    let files = FileManager.default
    let folder = files.temporaryDirectory.appendingPathComponent("glow-library-" + UUID().uuidString)
    try files.createDirectory(at: folder, withIntermediateDirectories: true)
    addTeardownBlock { _ = try? FileManager.default.removeItem(at: folder) }
    let shadows = files.urls(for: .cachesDirectory, in: .userDomainMask)[0].appendingPathComponent("GlowZips")
    try files.createDirectory(at: shadows, withIntermediateDirectories: true)
    let mine = "\(ProcessInfo.processInfo.processIdentifier)-"

    // an earlier run (no run has the number 0) was ended half way through a copy, and before a zip's copy was opened
    let half = folder.appendingPathComponent(".0-left-behind.part")
    let shadow = shadows.appendingPathComponent("0-left-behind.zip")
    // this run's own, and files that are a person's
    let own = folder.appendingPathComponent("." + mine + "in-progress.part")
    let ownShadow = shadows.appendingPathComponent(mine + "in-progress.zip")
    let visible = folder.appendingPathComponent("notes.part")
    let hidden = folder.appendingPathComponent(".keep")
    for url in [half, shadow, own, ownShadow, visible, hidden] { try Data([1, 2, 3]).write(to: url) }
    addTeardownBlock { _ = try? FileManager.default.removeItem(at: ownShadow) }

    let library = GlowLibrary(folder: folder)
    func there(_ url: URL) -> Bool { files.fileExists(atPath: url.path) }
    XCTAssertFalse(there(half), "half a copy of an earlier run is gone")
    XCTAssertFalse(there(shadow), "and a zip's copy that an earlier run did not get to map")
    XCTAssertTrue(there(own), "this run's own are left alone")
    XCTAssertTrue(there(ownShadow))
    XCTAssertTrue(there(visible), "and so is every file that is a person's")
    XCTAssertTrue(there(hidden))

    // a zip added leaves nothing behind but itself
    try files.removeItem(at: own)
    try library.add(try madeUp().appendingPathComponent("Loose Sfz.zip"))
    XCTAssertEqual(library.packs.map { $0.name }, ["Loose Sfz"])
    let inFolder = try files.contentsOfDirectory(atPath: folder.path).sorted()
    XCTAssertEqual(inFolder, [".keep", "Loose Sfz.zip", "notes.part"])
  }
}
