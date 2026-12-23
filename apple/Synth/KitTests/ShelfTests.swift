// SynthKit's tests - a person's own sounds: the files, and what the screen does with them.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import XCTest
import SynthCore
@testable import SynthKit

final class ShelfTests: XCTestCase {
  private var folder: URL!
  override func setUp() { folder = FileManager.default.temporaryDirectory.appendingPathComponent("synth-shelf-\(UUID().uuidString)") }
  override func tearDown() { try? FileManager.default.removeItem(at: folder) }

  private func sound(_ name: String, _ of: Int = 1) -> SynthPatch {
    var p = FaceSound.all[of].patch
    p.name = name
    p.tempo = 93
    p.like = FaceSound.all[of].name
    return p
  }
  private func file(_ name: String) -> URL { folder.appendingPathComponent(name) }

  // MARK: the files

  func testASoundIsAFile() throws {
    let shelf = SynthShelf(folder)
    XCTAssertEqual(shelf.sounds, [])
    let bass = sound("Été 2, low"), pad = sound("Pad 10", 0)
    try shelf.keep(pad)
    try shelf.keep(bass)
    try shelf.keep(sound("Pad 9"))
    XCTAssertEqual(shelf.sounds.map(\.name), ["Été 2, low", "Pad 9", "Pad 10"])
    XCTAssertEqual(shelf.named("été 2, LOW"), bass)
    // another look at the same folder, as on the next day
    let again = SynthShelf(folder)
    XCTAssertEqual(again.sounds, shelf.sounds)
    XCTAssertEqual(again.named("Pad 10"), pad)
    XCTAssertEqual(again.named("Pad 10")?.tempo, 93)
    XCTAssertEqual(again.named("Pad 10")?.like, "Slow Weather")

    // in the Files app one is given another name, one is copied, one is thrown away, and a picture comes among them
    let was = again.version
    again.look()
    XCTAssertEqual(again.version, was, "nothing has changed")
    try FileManager.default.moveItem(at: file("Pad 9.synthpatch"), to: file("Glass.synthpatch"))
    try FileManager.default.copyItem(at: file("Pad 10.synthpatch"), to: file("Pad 10 copy.synthpatch"))
    try FileManager.default.removeItem(at: file("Été 2, low.synthpatch"))
    try Data("no sound".utf8).write(to: file("photo.jpg"))
    again.look()
    XCTAssertNotEqual(again.version, was)
    XCTAssertEqual(again.sounds.map(\.name), ["Glass", "Pad 10", "Pad 10 copy"])

    try again.remove("GLASS")
    XCTAssertEqual(again.sounds.map(\.name), ["Pad 10", "Pad 10 copy"])
    XCTAssertTrue(FileManager.default.fileExists(atPath: file("photo.jpg").path))
  }

  func testOneNameIsOneSound() throws {
    let shelf = SynthShelf(folder)
    try shelf.keep(sound("Pad", 0))
    try shelf.keep(sound("Pad", 1))
    XCTAssertEqual(shelf.sounds, [sound("Pad", 1)])
    try shelf.keep(sound("PAD", 2))
    XCTAssertEqual(shelf.sounds, [sound("PAD", 2)], "the same name in other letters")
    // a later version's file, or a spoiled one, is not in the list and gives way to nobody
    try Data("{\"format\":\"synth-patch\",\"version\":99,\"name\":\"Later\",\"params\":{}}".utf8).write(to: file("Later.synthpatch"))
    shelf.look()
    XCTAssertEqual(shelf.sounds.count, 1)
    XCTAssertTrue(shelf.strange("later"))
    XCTAssertFalse(shelf.strange("PAD"))
  }

  /// A file that was sent, or lies in another app, is one sound more.
  func testAFileFromSomebodyElse() throws {
    let shelf = SynthShelf(folder), away = folder.appendingPathComponent("Inbox")
    try FileManager.default.createDirectory(at: away, withIntermediateDirectories: true)
    let sent = away.appendingPathComponent("Pad.synthpatch")
    try sound("What it was called there").data().write(to: sent)
    XCTAssertEqual(shelf.take(sent), sound("Pad"))
    XCTAssertFalse(FileManager.default.fileExists(atPath: sent.path))
    XCTAssertEqual(shelf.take(file("Pad.synthpatch")), sound("Pad"), "opened where it lies, it is the one that is there")
    try sound("Pad", 2).data().write(to: sent)
    XCTAssertEqual(shelf.take(sent)?.name, "Pad 2", "another one of that name takes nothing from the first")
    XCTAssertEqual(shelf.sounds.map(\.name), ["Pad", "Pad 2"])
    try Data("no sound".utf8).write(to: sent)
    XCTAssertNil(shelf.take(sent))
    XCTAssertNil(shelf.take(away.appendingPathComponent("nothing.synthpatch")))
    XCTAssertEqual(shelf.sounds.count, 2)
  }

  /// A name of one of ours is not to be had, whichever way the file comes: two sounds of one name, and a host or the list
  /// would take the one for the other.
  func testAFileWithANameOfOurs() throws {
    let shelf = SynthShelf(folder), away = folder.appendingPathComponent("Inbox"), ours = FaceSound.all[0].name
    try FileManager.default.createDirectory(at: away, withIntermediateDirectories: true)
    let sent = away.appendingPathComponent("\(ours.lowercased()).synthpatch")
    try sound("Whatever", 1).data().write(to: sent)
    XCTAssertEqual(shelf.take(sent)?.name, "\(ours.lowercased()) 2")
    XCTAssertEqual(shelf.sounds.map(\.name), ["\(ours.lowercased()) 2"])
    // laid into the folder by hand: the file stays as it is, and the sound goes by the next name that is free
    let laid = file("\(ours).synthpatch")
    try sound("Whatever", 2).data().write(to: laid)
    shelf.look()
    XCTAssertEqual(Set(shelf.sounds.map(\.name)), ["\(ours.lowercased()) 2", "\(ours) 3"])
    XCTAssertNil(shelf.named(ours))
    XCTAssertEqual(shelf.named("\(ours) 3")?.values, sound("Whatever", 2).values)
    XCTAssertEqual(shelf.take(laid)?.name, "\(ours) 3", "opened where it lies, it is the one that is there")
    XCTAssertEqual(shelf.sounds.count, 2)
    let before = shelf.version
    shelf.look()
    XCTAssertEqual(shelf.version, before, "and looked at again it is still called that")
    // kept again it is a file of that name, and taken away it is gone
    try shelf.keep(sound("\(ours) 3", 4))
    XCTAssertFalse(FileManager.default.fileExists(atPath: laid.path))
    XCTAssertEqual(shelf.named("\(ours) 3"), sound("\(ours) 3", 4))
    try sound("Whatever", 2).data().write(to: laid)
    shelf.look()
    try shelf.remove("\(ours) 4")
    XCTAssertFalse(FileManager.default.fileExists(atPath: laid.path))
    XCTAssertEqual(shelf.sounds.count, 2)
  }

  func testNames() {
    XCTAssertEqual(SynthShelf.name("  AC/DC: live\n"), "AC-DC- live")
    XCTAssertEqual(SynthShelf.name("..hidden"), "hidden")
    XCTAssertEqual(SynthShelf.name(" \n "), "")
    XCTAssertEqual(SynthShelf.name("Ünïcode 夜 🎹"), "Ünïcode 夜 🎹")
    XCTAssertEqual(SynthShelf.name(String(repeating: "a", count: 90)).count, SynthShelf.longest)
    let there = ["Pad", "Pad 2", "Bass 9", "7"]
    XCTAssertEqual(SynthShelf.free("Pad", there.contains), "Pad 3")
    XCTAssertEqual(SynthShelf.free("Pad 2", there.contains), "Pad 3")
    XCTAssertEqual(SynthShelf.free("Bass 9", there.contains), "Bass 10")
    XCTAssertEqual(SynthShelf.free("7", there.contains), "7 2")
    XCTAssertEqual(SynthShelf.free("Lead", there.contains), "Lead")
  }

  /// What stands beside a sound in its file does no harm where it is nonsense, and is not there where nobody says it.
  func testTempoAndOriginInAFile() throws {
    func read(_ more: String) throws -> SynthPatch { try SynthPatch(data: Data("{\"format\":\"synth-patch\",\"version\":1,\"name\":\"A\",\"params\":{}\(more)}".utf8)) }
    XCTAssertEqual(try read(""), SynthPatch(name: "A"))
    XCTAssertEqual(try read(",\"tempo\":\"fast\",\"like\":7"), SynthPatch(name: "A"))
    XCTAssertEqual(try read(",\"tempo\":0"), SynthPatch(name: "A"))
    XCTAssertEqual(try read(",\"tempo\":88.5").tempo, 88.5)
    XCTAssertFalse(String(decoding: SynthPatch(name: "A").data(), as: UTF8.self).contains("tempo"))
  }

  // MARK: the screen

  /// Writes a name on the card that asks for one, as the device's own field does.
  private func write(_ name: String, _ p: FacePerson) {
    XCTAssertEqual(p.scene.card, .naming)
    p.scene.typing = true
    p.scene.typed = { name }
    p.scene.wrote(name)
  }

  func testKeepingASound() throws {
    let p = FacePerson(sound: 1), drive = FaceTable.at("filter1.drive")
    var asked = 0
    p.scene.type = { asked += 1 }
    XCTAssertFalse(p.scene.changed)
    p.scene.edit.once { p.scene.edit.set(drive, 20) }
    XCTAssertTrue(p.scene.changed)
    let made = p.bench.values
    p.tap(.button(.name))
    XCTAssertNil(p.scene.layout.box(.button(.remove)), "ours are there to stay")
    p.tap(.button(.keep))
    XCTAssertEqual(asked, 1, "the keys come by themselves")
    XCTAssertEqual(p.scene.naming, "Copper Bass 2")
    write("My Bass", p)
    XCTAssertFalse(p.scene.replaces)
    p.tap(.button(.set))
    XCTAssertNil(p.scene.card)
    XCTAssertEqual(p.bench.name, "My Bass")
    XCTAssertEqual(p.bench.values, made)
    XCTAssertEqual(p.scene.words, "My Bass is kept. It stands in the list of sounds.")
    XCTAssertFalse(p.scene.changed)
    XCTAssertEqual(p.scene.ink.ink, .sun, "it looks like the one it was made from")
    XCTAssertEqual(p.scene.sound?.key, 36)
    XCTAssertEqual(p.bench.shelf.named("My Bass")?.values, made)
    XCTAssertEqual(p.bench.shelf.named("My Bass")?.tempo, 104)

    // it stands before ours, and the arrows go through all
    XCTAssertEqual(p.scene.sounds.map(\.name), ["My Bass"] + FaceSound.all.map(\.name))
    p.tap(.button(.after))
    XCTAssertEqual(p.bench.name, "Slow Weather")
    p.tap(.button(.before))
    XCTAssertEqual(p.bench.name, "My Bass")
    XCTAssertEqual(p.bench.values, made)
    XCTAssertEqual(p.bench.tempo, 104)
    p.tap(.button(.before))
    XCTAssertEqual(p.bench.name, FaceSound.all.last!.name)

    // taken back, one step after the other, until it is not there any more; and done again
    for _ in 0..<3 { p.tap(.button(.undo)) }
    XCTAssertEqual(p.bench.name, "My Bass")
    XCTAssertNotNil(p.bench.shelf.named("My Bass"))
    p.tap(.button(.undo))
    XCTAssertEqual(p.bench.name, "Copper Bass")
    XCTAssertEqual(p.bench.values, made, "the sound itself is as it was")
    XCTAssertEqual(p.bench.shelf.sounds, [])
    p.tap(.button(.redo))
    XCTAssertEqual(p.bench.name, "My Bass")
    XCTAssertEqual(p.bench.shelf.sounds.map(\.name), ["My Bass"])
  }

  func testKeepingItAgainAndUnderANameThatIsTaken() throws {
    let p = FacePerson(sound: 1), drive = FaceTable.at("filter1.drive"), shelf = p.bench.shelf
    try shelf.keep(sound("My Bass"))
    p.scene.load(0)
    XCTAssertEqual(p.bench.name, "My Bass")
    XCTAssertEqual(p.bench.tempo, 93)
    p.scene.edit.once { p.scene.edit.set(drive, 3) }
    p.tap(.button(.name))
    XCTAssertNotNil(p.scene.layout.box(.button(.remove)))
    p.tap(.button(.keep))
    XCTAssertEqual(p.scene.naming, "My Bass", "its own name, to be replaced")
    XCTAssertTrue(p.scene.replaces)
    p.scene.entered("My Bass")
    XCTAssertEqual(shelf.sounds.map { $0.values[drive] }, [3])
    XCTAssertEqual(shelf.sounds[0].like, "Copper Bass")
    p.tap(.button(.undo))
    XCTAssertEqual(shelf.sounds, [sound("My Bass")], "what stood there is back")
    p.tap(.button(.redo))

    // none of ours gives way, and no file we cannot read
    p.scene.tap(.button(.keep))
    p.scene.entered("night tram")
    XCTAssertEqual(p.bench.name, "night tram 2")
    try Data("spoiled".utf8).write(to: shelf.folder.appendingPathComponent("Old.synthpatch"))
    shelf.look()
    p.scene.tap(.button(.keep))
    p.scene.entered("Old")
    XCTAssertEqual(p.bench.name, "Old 2")
    XCTAssertEqual(shelf.sounds.map(\.name), ["My Bass", "night tram 2", "Old 2"])
    // no name is no name, and a tap beside the card leaves all as it was
    p.scene.tap(.button(.keep))
    p.scene.entered("  ")
    XCTAssertEqual(p.scene.card, .naming)
    p.scene.wrote("Another")
    p.tap(.keys, at: (0.5, 0.9))
    XCTAssertNil(p.scene.card)
    XCTAssertEqual(shelf.sounds.count, 3)
  }

  func testOneIsTakenAway() throws {
    let p = FacePerson(sound: 1), shelf = p.bench.shelf
    for n in ["A", "B"] { try shelf.keep(sound(n)) }
    p.scene.load(1)
    p.tap(.button(.name))
    p.tap(.button(.remove))
    XCTAssertEqual(shelf.sounds.map(\.name), ["A"])
    XCTAssertEqual(p.bench.name, "Slow Weather", "the next in the list")
    XCTAssertEqual(p.scene.card, .sounds)
    p.scene.tap(.button(.undo))
    XCTAssertEqual(shelf.sounds.map(\.name), ["A", "B"])
    XCTAssertEqual(p.bench.name, "B")
    XCTAssertFalse(p.scene.changed)
  }

  /// An instrument that is plugged in sets how far notes bend: that is no change of the person's.
  func testABendRangeIsNoChange() {
    let p = FacePerson(sound: 0)
    p.bench.engine.set(SynthParam.named("play.bend_note")!.id, 24)
    p.scene.refresh()
    XCTAssertFalse(p.scene.changed)
  }

  /// A long list scrolls, opens where the sound is that plays, and every sound in it can be reached.
  func testALongList() throws {
    for (name, screen) in FacePerson.screens {
      let p = FacePerson(screen)
      for i in 1...30 { try p.bench.shelf.keep(sound("Sound \(i)")) }
      p.scene.load(20)
      p.scene.open(FaceCard.sounds)
      let room = try XCTUnwrap(p.scene.layout.rooms[.sounds], name), at = p.box(.offer(20))
      XCTAssertGreaterThan(room.most, 0, name)
      XCTAssertGreaterThan(at.h, 60, "\(name): the one that plays is to be seen")
      XCTAssertEqual(p.scene.number, 20, name)
      p.scene.glide(.sounds, to: room.most)
      p.wait(2)
      p.tap(.offer(29 + FaceSound.all.count))
      XCTAssertEqual(p.bench.name, FaceSound.all.last!.name, "\(name): the last of them")
    }
  }
}
