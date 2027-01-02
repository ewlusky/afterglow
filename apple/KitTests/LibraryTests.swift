// GlowKit's tests – a person's own sounds: zips in a folder, read, made ready, held in the engine's slots, played.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// The packs are made up, and made before the build by the pages' own code, which also writes down what it reads in
// them (`node apple/Core/test/packgold.mjs apple/Made/Packs`; nothing of it is committed). First the reader's own C
// test runs here over all of it (Core/test/packtest.c): the reader as Xcode builds it for a device must answer as the
// pages do. Then the Swift on top: a library folder, a sound through iOS's own decoder, the slots, and a pack's
// sounds played through the Audio Unit.

import XCTest
import AVFoundation
import GlowCore
import GlowKit

/// What the tests of a person's sounds share: the made-up packs, a library folder of them, a sound of one, a note.
extension XCTestCase {
  /// The made-up packs in the test bundle.
  func madeUp() throws -> URL {
    guard let url = Bundle(for: LibraryTests.self).url(forResource: "Packs", withExtension: nil),
          FileManager.default.fileExists(atPath: url.appendingPathComponent("expect.txt").path) else {
      throw NSError(domain: "LibraryTests", code: 1, userInfo: [NSLocalizedDescriptionKey:
        "no made-up packs in the test bundle: run `node apple/Core/test/packgold.mjs apple/Made/Packs` before `xcodegen generate`"])
    }
    return url
  }

  /// A library folder of its own with some of the made-up zips in it, read.
  func library(_ names: [String]) throws -> GlowLibrary {
    let files = FileManager.default
    let folder = files.temporaryDirectory.appendingPathComponent("glow-library-" + UUID().uuidString)
    try files.createDirectory(at: folder, withIntermediateDirectories: true)
    addTeardownBlock { _ = try? FileManager.default.removeItem(at: folder) }
    let from = try madeUp()
    for name in names {
      try files.copyItem(at: from.appendingPathComponent(name), to: folder.appendingPathComponent(name))
    }
    let library = GlowLibrary(folder: folder)
    library.reload()
    return library
  }

  func sound(_ library: GlowLibrary, _ pack: String, _ name: String) throws -> GlowPackSound {
    guard let found = library.packs.first(where: { $0.name == pack })?.sounds.first(where: { $0.name == name }) else {
      throw NSError(domain: "LibraryTests", code: 2, userInfo: [NSLocalizedDescriptionKey: "no sound \(name) in a pack \(pack)"])
    }
    return found
  }

  /// A note of one of the engine's sounds on track 1, through the unit: the loudest sample it made.
  func loudest(_ rig: Rig, at position: inout Int, sound: Int, note: Int) -> Double {
    let engine = rig.unit.engine
    engine.select(track: 0)
    engine.set(GS_SOUND, 0, Float(sound))
    XCTAssertEqual(rig.make(128, at: position), noErr)
    position += 128
    rig.midi(Op(op: "p", a: 0x91, b: note, c: 110), at: position)
    var peak = 0.0
    for _ in 0..<75 {
      XCTAssertEqual(rig.make(128, at: position), noErr)
      position += 128
      for i in 0..<128 { peak = max(peak, Double(abs(rig.l[i])), Double(abs(rig.r[i]))) }
    }
    rig.midi(Op(op: "p", a: 0x81, b: note, c: 0), at: position)
    for _ in 0..<40 {
      XCTAssertEqual(rig.make(128, at: position), noErr)
      position += 128
    }
    return peak
  }
}

final class LibraryTests: XCTestCase {
  /// Every made-up zip and sound file, read by the reader this build holds: the pages' answers, line for line.
  func testTheReaderAnswersAsThePagesDo() throws {
    let folder = try madeUp()
    XCTAssertEqual(packtest_run(folder.path), 0, "the pack reader built for the device against the pages' own (the lines above say what differs)")
  }

  func testAFolderOfZipsIsTheLibrary() throws {
    let library = try self.library(["Test Pack.zip", "Test Kits.zip", "Loose Sfz.zip", "Odd.zip", "Not A Zip.zip", "Nothing.zip"])
    XCTAssertEqual(library.packs.map { $0.name }.sorted(), ["Loose Sfz", "Odd", "Odd & Ends", "Odd Kits", "Test Kits", "Test Pack"], "its packs")
    XCTAssertEqual(library.packs.first?.name, "Loose Sfz", "by name")
    XCTAssertEqual(library.packs.last?.name, "Test Pack")

    let pack = try XCTUnwrap(library.packs.first { $0.name == "Test Pack" })
    XCTAssertEqual(pack.file, "Test Pack.zip")
    XCTAssertEqual(pack.sounds.map { $0.name }, ["Sine Keys", "Missing Set", "Test Kit"], "a preset whose samples are not in its zip is listed: another zip may have them")
    XCTAssertEqual(pack.sounds.map { $0.isKit }, [false, false, true])
    XCTAssertEqual(pack.sounds[0].colours, [0x22AAFF, 0xFF2288], "a sound's own colours")
    XCTAssertEqual(pack.sounds[0].tags, "Synth Keys, Soft")
    XCTAssertEqual(pack.sounds[0].zones, 3)
    XCTAssertEqual(pack.sounds[0].id, "Test Pack.zip/Test Pack/Sine Keys")
    XCTAssertEqual(pack.skipped.count, 3, "what the pack lists that does not play here")
    XCTAssertTrue(pack.skipped.allSatisfy { !$0.name.isEmpty && !$0.why.isEmpty }, "each with its name and why")
    XCTAssertEqual(library.packs.filter { $0.file == "Odd.zip" }.count, 3, "one zip may hold several packs")

    XCTAssertEqual(library.unread.map { $0.id }.sorted(), ["Not A Zip.zip", "Nothing.zip"], "what is no zip, and a zip with nothing to play")
    XCTAssertEqual(library.unread.map { $0.why }, ["It is not a zip, or not the first part of one. If the pack came in several files, put them together on a computer first.", "There is no sound in it that can be played here."], "each says what to do")

    // a zip taken out of the folder: its packs go with it
    try library.remove(file: "Odd.zip")
    XCTAssertFalse(library.packs.contains { $0.file == "Odd.zip" })
    XCTAssertFalse(FileManager.default.fileExists(atPath: library.folder.appendingPathComponent("Odd.zip").path))
    library.reload()
    XCTAssertEqual(library.packs.map { $0.name }.sorted(), ["Loose Sfz", "Test Kits", "Test Pack"], "and the folder read again says the same")
  }

  func testAZipIsAddedFromAnywhere() throws {
    let library = try self.library([])
    XCTAssertTrue(library.packs.isEmpty)
    let from = try madeUp()

    try library.add(from.appendingPathComponent("Loose Sfz.zip"))
    XCTAssertEqual(library.packs.map { $0.name }, ["Loose Sfz"])
    XCTAssertTrue(FileManager.default.fileExists(atPath: library.folder.appendingPathComponent("Loose Sfz.zip").path), "the zip is copied into the folder")

    // the same one again takes its place; what is no zip of sounds does not stay
    try library.add(from.appendingPathComponent("Loose Sfz.zip"))
    XCTAssertEqual(library.packs.count, 1)
    XCTAssertThrowsError(try library.add(from.appendingPathComponent("Not A Zip.zip")), "what is no zip is refused")
    XCTAssertFalse(FileManager.default.fileExists(atPath: library.folder.appendingPathComponent("Not A Zip.zip").path), "and does not stay in the folder")
    XCTAssertTrue(library.unread.isEmpty)

    // several at once, off the main thread, as the app adds them
    let added = expectation(description: "the zips are in")
    var problems: [String] = []
    library.add([from.appendingPathComponent("Test Pack.zip"), from.appendingPathComponent("Cut Short.zip")]) { said in
      problems = said
      added.fulfill()
    }
    wait(for: [added], timeout: 30)
    XCTAssertEqual(library.packs.map { $0.name }.sorted(), ["Loose Sfz", "Test Pack"])
    XCTAssertEqual(problems.count, 1, "the zip that is cut short is said to be: \(problems)")
    XCTAssertEqual(problems.first, "Cut Short.zip: Part of it is missing. Copy or download it again. If the pack came in several files, put them together on a computer first.")
  }

  func testAPacksSoundsPlayThroughTheUnit() throws {
    let library = try self.library(["Test Pack.zip"])
    let rig = try Rig(quantum: 0)
    let engine = rig.unit.engine
    let slots = GlowSlots(engine: engine)
    let base = engine.builtinCount
    XCTAssertEqual(slots.held.count, engine.slotCount)
    XCTAssertGreaterThanOrEqual(engine.slotCount, 24)

    let keys = try GlowLibrary.prepare(try sound(library, "Test Pack", "Sine Keys"))
    XCTAssertEqual(keys.zones, 3)
    XCTAssertGreaterThan(keys.bytes, 0)
    XCTAssertFalse(keys.mono || keys.firmOnly || keys.shortened, "a small sound is taken as it is")
    let kit = try GlowLibrary.prepare(try sound(library, "Test Pack", "Test Kit"))
    XCTAssertTrue(kit.isKit)

    let keysBytes = keys.bytes
    let first = try slots.hold(keys)
    let second = try slots.hold(kit)
    XCTAssertEqual([first, second], [base, base + 1], "they are the engine's next two sounds")
    XCTAssertEqual(engine.slotState(0), .coming, "until the audio thread has taken it, a sound is on its way")
    var position = 0
    XCTAssertEqual(rig.make(256, at: position), noErr)
    position += 256
    XCTAssertEqual(engine.slotState(0), .plays)
    XCTAssertEqual(engine.slotState(1), .plays)
    XCTAssertEqual(engine.slotState(2), .empty)
    XCTAssertEqual(engine.slotBytes(0), keysBytes)
    XCTAssertEqual(engine.soundName(first), "SINE KEYS")
    XCTAssertFalse(engine.soundIsKit(first))
    XCTAssertTrue(engine.soundIsKit(second))
    XCTAssertEqual(engine.soundColour(first, 0), 0x22AAFF, "the engine paints it in the sound's own colour")

    let low = loudest(rig, at: &position, sound: first, note: 48)
    let high = loudest(rig, at: &position, sound: first, note: 72)
    let kick = loudest(rig, at: &position, sound: second, note: 36)
    XCTAssertTrue(low > 0.05 && low < 0.9 && high > 0.05 && high < 0.9, "the keys play, low and high (\(low), \(high))")
    XCTAssertTrue(kick > 0.05 && kick < 0.99, "the kit plays (\(kick))")
    engine.select(track: 0)
    XCTAssertEqual(engine.grid().side, 4, "a kit of a pack has a kit's grid")

    // a sound asked for again is where it is: nothing is decoded and no other slot is taken
    let done = expectation(description: "the sound is found")
    var again = -1
    slots.load(try sound(library, "Test Pack", "Sine Keys")) { result in
      if case .success(let n) = result { again = n }
      done.fulfill()
    }
    wait(for: [done], timeout: 30)
    XCTAssertEqual(again, first)
    XCTAssertNil(slots.held[2])
  }

  /// A NOISE pack's sounds without samples: a page leaves them out, here each is a voice of the engine's own.
  func testAPacksSynthSoundsAreVoicesOfTheEngine() throws {
    let library = try self.library(["Synth Pack.zip"])
    let pack = try XCTUnwrap(library.packs.first { $0.name == "Synth Pack" })
    XCTAssertEqual(pack.sounds.map { $0.name }, ["Glass Sine", "Deep Saw", "Keys", "Bell FM", "keys 2", "Hiss", "Slow Swell", "Glass Sine 2"],
                   "in the pack's own order, the sampled sound among them; a name taken already gets a 2")
    XCTAssertEqual(pack.sounds.map { $0.isSynth }, [true, true, false, true, true, true, true, true])
    XCTAssertEqual(pack.skipped.map { $0.name }, ["Nothing", "Torn"], "what is still left out: a preset of which nothing is heard, one that does not read")

    let saw = try sound(library, "Synth Pack", "Deep Saw")
    XCTAssertEqual(saw.zones, 0, "a voice has no zones")
    XCTAssertEqual(saw.category, Int(GLOW_CAT_BASS), "its kind is its first tag's, as a sampled sound's is")
    XCTAssertEqual(saw.id, "Synth Pack.zip/Synth Pack/Deep Saw")
    XCTAssertEqual(GlowLibrary.plannedBytes(saw), 0, "and asks for no memory")

    let rig = try Rig(quantum: 0)
    let engine = rig.unit.engine
    let slots = GlowSlots(engine: engine)
    let base = engine.builtinCount

    // made ready: nothing is decoded; its level is measured on the engine this build has to spare
    let ready = try GlowLibrary.prepare(saw)
    XCTAssertTrue(ready.isSynth)
    XCTAssertTrue(ready.measured, "the second engine was free to play it for its level")
    XCTAssertEqual([ready.bytes, ready.zones, ready.samples], [0, 0, 0])
    XCTAssertTrue(ready.gain > 0.05 && ready.gain < 4, "a gain that is a gain (\(ready.gain))")
    let keys = try GlowLibrary.prepare(try sound(library, "Synth Pack", "Keys"))
    XCTAssertFalse(keys.isSynth)
    XCTAssertGreaterThan(keys.bytes, 0)

    let first = try slots.hold(ready)
    let second = try slots.hold(keys)
    XCTAssertEqual([first, second], [base, base + 1], "a voice takes a slot as any sound does")
    var position = 0
    XCTAssertEqual(rig.make(256, at: position), noErr)
    position += 256
    XCTAssertEqual(engine.slotState(0), .plays)
    XCTAssertEqual(engine.slotBytes(0), 0)
    XCTAssertEqual(engine.soundName(first), "DEEP SAW")
    XCTAssertFalse(engine.soundIsKit(first))
    let low = loudest(rig, at: &position, sound: first, note: 48)
    let sampled = loudest(rig, at: &position, sound: second, note: 60)
    XCTAssertTrue(low > 0.05 && low < 0.95, "the voice plays (\(low))")
    XCTAssertTrue(sampled > 0.05 && sampled < 0.95, "beside the sampled sound of its pack (\(sampled))")

    // off the main thread, as the app asks for a sound
    let done = expectation(description: "the voice is held")
    var number = -1
    slots.load(try sound(library, "Synth Pack", "Bell FM")) { result in
      if case .success(let n) = result { number = n }
      done.fulfill()
    }
    wait(for: [done], timeout: 30)
    XCTAssertEqual(number, base + 2)
    XCTAssertEqual(slots.bytes, keys.bytes, "the voices add nothing to what the slots hold")
    let bell = loudest(rig, at: &position, sound: number, note: 72)
    XCTAssertTrue(bell > 0.05 && bell < 0.95, "and it plays (\(bell))")

    // a slow one comes up in its own time: after a fifth of a second it is still on its way
    let swell = try slots.hold(try GlowLibrary.prepare(try sound(library, "Synth Pack", "Slow Swell")))
    let early = loudest(rig, at: &position, sound: swell, note: 60)
    XCTAssertTrue(early > 0.001 && early < low, "four seconds of attack are not over in a fifth of one (\(early))")
  }

  func testPacksThatShareTheirSampleSetsLieInOneZip() throws {
    let library = try self.library(["Open Packs.zip"])
    XCTAssertEqual(library.packs.map { $0.name }, ["First Pack", "Second Pack"])
    XCTAssertEqual(library.packs.map { $0.sounds.filter { $0.zones > 0 }.count }, [5, 3])
    let own = try GlowLibrary.prepare(try sound(library, "First Pack", "Plain"))
    let next = try GlowLibrary.prepare(try sound(library, "Second Pack", "From Next Door"))
    XCTAssertEqual(next.bytes, own.bytes, "a set of the first pack, played by a preset of the second")
    XCTAssertEqual(next.samples, 4)
    XCTAssertTrue(try sound(library, "First Pack", "Grain").isTropic, "what is not only samples is a sound for TROPIC")
  }

  /// A pack of one's own is shown by what it says of itself and read when it is turned on, with the recordings it needs.
  func testPacksOfOnesOwnAreReadWhenTheyAreTurnedOn() throws {
    let library = try self.library(["Test Pack.zip"])
    library.wanted = []
    let deep = library.folder.appendingPathComponent("My packs"), from = try madeUp()
    try FileManager.default.createDirectory(at: deep, withIntermediateDirectories: true)
    for name in ["Own Pack.zip", "Own Samples.zip"] { try FileManager.default.copyItem(at: from.appendingPathComponent(name), to: deep.appendingPathComponent(name)) }
    library.reload()
    XCTAssertEqual(library.cards.map { $0.pack.id }, ["mine", "shared"], "a folder in the folder is looked into")
    XCTAssertEqual(library.cards.map { $0.isOpen }, [false, false])
    XCTAssertEqual(library.cards[0].pack.sounds.map { $0.name }, ["Far Away", "Wave", "Gone"])
    XCTAssertEqual(library.packs.map { $0.name }, ["Test Pack"], "a plain zip is always read")
    XCTAssertTrue(library.unread.isEmpty)
    let far = GlowPackFile.shelf + "mine/Far"
    XCTAssertNil(library.sound(far))

    // its picture, and one of its sounds, while it is off
    let seen = expectation(description: "the picture"), lent = expectation(description: "a sound of it"), none = expectation(description: "no such pack")
    library.cover("mine") { data in
      XCTAssertEqual(data.map { String(decoding: $0, as: UTF8.self) }, "a picture")
      seen.fulfill()
    }
    library.lend("mine") { why in
      XCTAssertNil(why)
      lent.fulfill()
    }
    library.lend("nobody's") { why in
      XCTAssertNotNil(why)
      none.fulfill()
    }
    wait(for: [seen, lent, none], timeout: 30)
    XCTAssertGreaterThan(try GlowLibrary.prepare(try XCTUnwrap(library.sound(far))).bytes, 80_000, "with the recordings of the pack it needs")
    XCTAssertEqual(library.packs.count, 1, "it is not turned on by that")
    library.reload()
    XCTAssertNotNil(library.sound(far), "and stays, as long as its file does")

    library.wanted = ["mine"]
    library.reload()
    XCTAssertEqual(library.cards.map { $0.isOpen }, [true, true], "what it needs is read with it")
    let pack = try XCTUnwrap(library.packs.first { $0.name == "My Own" })
    XCTAssertEqual(library.packs.count, 2, "recordings are no pack to look at")
    XCTAssertEqual(pack.sounds.map { $0.id }, [far, GlowPackFile.shelf + "mine/Wave"], "in the pack's own order, whatever its file is called")
    XCTAssertEqual(pack.sounds[0].name, "Far Away")
    XCTAssertEqual(pack.skipped.map { $0.name }, ["Gone"])
    XCTAssertGreaterThan(try GlowLibrary.prepare(pack.sounds[0]).bytes, 80_000)

    library.wanted = []
    library.reload()
    XCTAssertEqual(library.packs.map { $0.name }, ["Test Pack"])
    XCTAssertTrue(FileManager.default.fileExists(atPath: deep.appendingPathComponent("Own Pack.zip").path), "turned off is not taken away")
    try library.remove(file: "Own Pack.zip")
    XCTAssertFalse(FileManager.default.fileExists(atPath: deep.appendingPathComponent("Own Pack.zip").path))
    XCTAssertEqual(library.cards.map { $0.pack.id }, ["shared"])

    // added from anywhere: turned on
    let added = expectation(description: "it is in")
    library.add([from.appendingPathComponent("Own Pack.zip")]) { said in
      XCTAssertEqual(said, [])
      added.fulfill()
    }
    wait(for: [added], timeout: 30)
    XCTAssertEqual(library.wanted, ["mine"])
    XCTAssertNotNil(library.packs.first { $0.name == "My Own" })

    // a file of covers that comes later gives the pack another picture, and is no pack itself
    let before = try XCTUnwrap(library.cards.first { $0.pack.id == "mine" }?.picture)
    XCTAssertNil(library.cards.first { $0.pack.id == "shared" }?.picture)
    let covered = expectation(description: "the covers are in"), newer = expectation(description: "the newer picture")
    var steps: [String] = []
    library.add(["Own Covers.zip", "Own Pack.zip"].map { from.appendingPathComponent($0) }, each: { n, file in steps.append("\(n) \(file)") }) { said in
      XCTAssertEqual(said, [])
      covered.fulfill()
    }
    wait(for: [covered], timeout: 30)
    XCTAssertEqual(steps, ["0 Own Covers.zip", "1 Own Pack.zip"])
    XCTAssertEqual(library.cards.map { $0.pack.id }, ["mine", "shared"])
    XCTAssertEqual(library.wanted, ["mine"])
    XCTAssertNotEqual(library.cards.first { $0.pack.id == "mine" }?.picture, before)
    XCTAssertEqual(library.cards.first { $0.pack.id == "mine" }?.colours, [0x0A0B0C, 0xF0E0D0])
    XCTAssertEqual(library.cards.first { $0.pack.id == "shared" }?.colours, [0x112233, 0xAABBCC])
    library.cover("mine") { data in
      XCTAssertEqual(data.map { String(decoding: $0, as: UTF8.self) }, "a newer picture")
      newer.fulfill()
    }
    wait(for: [newer], timeout: 30)
    // the same pack once more under another name: the one that is here stays, though the other's name comes first
    let twin = library.folder.deletingLastPathComponent().appendingPathComponent(UUID().uuidString), again = expectation(description: "said")
    try FileManager.default.createDirectory(at: twin, withIntermediateDirectories: true)
    addTeardownBlock { try? FileManager.default.removeItem(at: twin) }
    try FileManager.default.copyItem(at: from.appendingPathComponent("Own Pack.zip"), to: twin.appendingPathComponent("A Copy.zip"))
    library.add([twin.appendingPathComponent("A Copy.zip")]) { said in
      XCTAssertEqual(said.count, 1)
      again.fulfill()
    }
    wait(for: [again], timeout: 30)
    XCTAssertEqual(library.cards.first { $0.pack.id == "mine" }?.file, "Own Pack.zip")
    XCTAssertTrue(library.unread.isEmpty, "the copy did not stay")
    try library.remove(file: "Own Covers.zip")
    library.reload()
    XCTAssertEqual(library.cards.first { $0.pack.id == "mine" }?.picture, before, "without it the pack's own again")

    library.wanted = nil
    library.reload()
    XCTAssertEqual(library.cards.map { $0.isOpen }, [true, true], "an app that has no page for it reads every one")
  }

  /// A module that is built in (modules/; a debug build has the example): its files read, each of its sounds in a slot and played.
  func testAModulesSoundsPlayInTheSlots() throws {
    let folder = URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("modules")
    let all = GlowLibrary.instruments(in: folder)
    let example = try XCTUnwrap(all.first { $0.id == "/module/atelier.syn.example" })
    XCTAssertEqual(example.sounds.count, 4)
    let engine = try XCTUnwrap(GlowEngine(sampleRate: 48_000))
    var left = [Float](repeating: 0, count: 64), right = left
    for (n, s) in all.flatMap({ $0.sounds }).enumerated() {
      XCTAssertTrue(GlowPackSound.isInstrument(s.id))
      XCTAssertEqual(GlowLibrary.plannedBytes(s), 0)
      let ready = try GlowLibrary.prepare(s)
      XCTAssertEqual(ready.name, s.name)
      XCTAssertTrue(ready.measured, s.name)
      XCTAssertTrue(engine.put(ready, slot: n % engine.slotCount), s.name)
      glow_render(engine.raw, &left, &right, 64, 0)   // the engine takes it with its next block; 64 at most may wait for one
    }
    // what a person turned is on it as it goes into its slot, and can be taken back
    let slots = GlowSlots(engine: engine), bell = example.sounds[1]
    slots.turned = { $0 == bell.id ? ["ratio": 2.5, "level": 99, "gone": 1] : [:] }
    let number = try slots.hold(try GlowLibrary.prepare(bell))
    let hand = try XCTUnwrap(slots.held.compactMap { $0 }.first { $0.sound == number }?.hand)
    XCTAssertEqual(hand.value(1), 2.5)
    XCTAssertEqual(hand.value(5), 1, "never past its range")
    XCTAssertEqual(hand.value(2), Double(Float(hand.of.sounds[1].knobs[2])))
    hand.turn(0, 3)
    XCTAssertEqual(hand.value(0), 3)
    hand.wear([:])
    XCTAssertEqual(hand.value(1), 3.5)
    XCTAssertEqual(hand.value(0), Double(Float(hand.of.sounds[1].knobs[0])))
    // it sits where it says: what it gives is on its slot's own lane while it plays, and a cable from there turns its Level down
    func play(_ status: Int32) -> Float {
      glow_midi(engine.raw, Int32(GLOW_PORT_SCREEN), 0, 1, status, 60, 100)
      var loud: Float = 0
      for i in 0..<300 {
        glow_render(engine.raw, &left, &right, 64, 0)
        if i > 100 { loud = max(loud, left.map { abs($0) }.max() ?? 0) }
      }
      return loud
    }
    let slot = number - engine.builtinCount
    engine.set(GS_SOUND, 0, Float(number))
    engine.set(GS_CH_ON, 0, 0)
    _ = play(0x80)
    let plain = play(0x94)
    XCTAssertGreaterThan(plain, 0.001)
    XCTAssertGreaterThan(glow_lane_at(engine.raw, GLOW_SOCKETS * Int32(slot)), 0.001)
    _ = play(0x84)
    _ = play(0x80)
    hand.wire([GlowWire(lane: Int(GLOW_LANE_PLAYER_AT) + 3, row: 5, depth: -1)])
    let less = play(0x94)
    XCTAssertLessThan(less, plain * 0.8, "how high it plays turns it down")
    hand.wire([])
    _ = play(0x84)
  }

  /// An Equator2 preset on its own engine in a slot, its samples in another zip of the folder.
  func testAnEquator2PresetPlaysWithTheSamplesOfAnotherZip() throws {
    let library = try self.library(["Tropic.zip"])
    let alone = try sound(library, "Tropic", "Far")
    XCTAssertTrue(alone.isTropic)
    XCTAssertTrue(alone.takesModules)
    XCTAssertEqual(alone.zones, 0)
    XCTAssertThrowsError(try GlowLibrary.prepare(alone)) { error in
      XCTAssertEqual(error.localizedDescription, "it needs the zip \"Tropic Samples\"")
    }
    try library.add(try madeUp().appendingPathComponent("Tropic Samples.zip"))
    let far = try GlowLibrary.prepare(try sound(library, "Tropic", "Far"))
    XCTAssertGreaterThan(far.bytes, 80_000)
    XCTAssertTrue(far.measured)
    XCTAssertGreaterThan(far.load, 0)
    let rig = try Rig(quantum: 0)
    let slots = GlowSlots(engine: rig.unit.engine)
    let plain = try sound(library, "Tropic", "Wave"), asItWas = try GlowLibrary.prepare(plain), lufs = asItWas.lufs
    let wave = try slots.hold(asItWas)
    // what the zip has to put into it: each makes it another sound, which its id finds again
    let quiet = try XCTUnwrap(library.modules.first { $0.name == "Quiet" }), chain = try XCTUnwrap(library.modules.first { $0.kind == .chain })
    XCTAssertEqual(library.modules.map { $0.group }, ["Utility Gain", "Effect chains", "Modulators"])
    let one = plain.with(quiet)
    XCTAssertLessThan(try GlowLibrary.prepare(one).lufs, lufs - 1)
    XCTAssertEqual(one.base, plain.id)
    XCTAssertNotEqual(one.id, plain.id)
    XCTAssertEqual(library.sound(one.id)?.modules.map { $0.id }, [quiet.id])
    XCTAssertEqual(one.without(quiet).id, plain.id)
    XCTAssertEqual(one.with(chain).modules.map { $0.id }, [chain.id], "a chain takes the place of the effects")
    XCTAssertEqual(one.with(chain).with(quiet).modules.count, 2)
    XCTAssertThrowsError(try GlowLibrary.prepare(plain.with(try XCTUnwrap(library.modules.first { $0.kind == .modulator })))) { XCTAssertTrue($0.localizedDescription.hasPrefix("Steps: ")) }
    let there = try slots.hold(far)
    try library.remove(file: "Tropic Samples.zip")
    var position = 0
    XCTAssertGreaterThan(loudest(rig, at: &position, sound: there, note: 69), 0.01)
    XCTAssertGreaterThan(loudest(rig, at: &position, sound: wave, note: 60), 0.01)
  }

  func testASoundTheReaderDoesNotDecodeGoesThroughIOS() throws {
    let library = try self.library(["Host.zip", "Odd.zip"])
    let rig = try Rig(quantum: 0)
    let slots = GlowSlots(engine: rig.unit.engine)

    // a .caf of 4000 frames, mono: neither the pages nor GlowCore read it, AVAudioFile does
    let ready = try GlowLibrary.prepare(try sound(library, "Host", "Host Keys"))
    XCTAssertEqual(ready.samples, 1)
    XCTAssertEqual(ready.bytes, 8000, "4000 frames of one channel, 16 bits each")
    let loading = expectation(description: "the sound is held")
    var number = -1
    slots.load(try sound(library, "Host", "Host Keys")) { result in
      if case .success(let n) = result { number = n }
      loading.fulfill()
    }
    wait(for: [loading], timeout: 30)
    XCTAssertEqual(number, rig.unit.engine.builtinCount, "decoded off the main thread and put in the first slot")
    var position = 0
    let peak = loudest(rig, at: &position, sound: number, note: 60)
    XCTAssertTrue(peak > 0.05 && peak < 0.99, "and it plays (\(peak))")

    // a file that only says it is sound: iOS does not read it either, and the sound is not made
    XCTAssertThrowsError(try GlowLibrary.prepare(try sound(library, "Odd", "Deaf"))) { error in
      XCTAssertFalse(error.localizedDescription.isEmpty)
    }
  }

  func testSlotsMakeWayForNewSoundsButNotUnderATrack() throws {
    let library = try self.library(["Test Pack.zip", "Test Kits.zip", "Loose Sfz.zip"])
    let rig = try Rig(quantum: 0)
    let engine = rig.unit.engine
    let slots = GlowSlots(engine: engine)
    let base = engine.builtinCount
    let keys = try sound(library, "Test Pack", "Sine Keys")
    let kit = try sound(library, "Test Pack", "Test Kit")
    let bell = try sound(library, "Loose Sfz", "Bell")
    let rendered = try sound(library, "Test Kits", "Test Rendered")

    let a = try slots.hold(try GlowLibrary.prepare(keys))
    XCTAssertEqual(a, base)
    slots.limit = 1                                    // (no room at all from here on: every new sound needs a slot to make way)

    // a track plays the keys: they stay, and the kit is held beside them
    engine.set(GS_SOUND, 0, Float(a))
    let b = try slots.hold(try GlowLibrary.prepare(kit))
    XCTAssertEqual(b, base + 1)
    XCTAssertEqual(slots.number(of: keys.id), a, "a sound a track plays is never taken away")

    // the track moves to the kit: the keys make way for the bell, and the kit stays
    engine.set(GS_SOUND, 0, Float(b))
    let c = try slots.hold(try GlowLibrary.prepare(bell))
    XCTAssertNil(slots.number(of: keys.id), "the sound no track plays has made way")
    XCTAssertEqual(slots.number(of: kit.id), b)
    XCTAssertEqual(c, base, "and the new one has its slot")
    XCTAssertEqual(engine.soundName(c), "BELL")

    // of two that no track plays, the one asked for longest ago goes: the bell was just asked for again
    engine.set(GS_SOUND, 0, 0)
    XCTAssertEqual(try slots.hold(try GlowLibrary.prepare(bell)), c)
    slots.limit = 512 * 1_048_576
    let d = try slots.hold(try GlowLibrary.prepare(rendered))
    XCTAssertEqual(d, base + 2, "with room again, a free slot is taken and nothing makes way")
    XCTAssertEqual(slots.held.compactMap { $0?.name }, ["Bell", "Test Kit", "Test Rendered"])
    let again = try GlowLibrary.prepare(keys)
    slots.limit = slots.held.compactMap { $0?.bytes }.reduce(0, +) + again.bytes - 1     // (room for it once one has gone)
    XCTAssertEqual(try slots.hold(again), base + 1)
    XCTAssertNil(slots.number(of: kit.id), "the kit was asked for longest ago, so it is the one that made way")
    XCTAssertNotNil(slots.number(of: bell.id))
    XCTAssertNotNil(slots.number(of: rendered.id))

    var position = 0
    XCTAssertEqual(rig.make(256, at: position), noErr)
    position += 256
    let peak = loudest(rig, at: &position, sound: c, note: 67)                             // (the bell's one key)
    XCTAssertTrue(peak > 0.02, "what is held still plays (\(peak))")
  }
}
