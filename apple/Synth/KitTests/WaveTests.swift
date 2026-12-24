// SynthKit's tests - waves of a person's own: out of a file, inside a sound, and into the synth and out of it again.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import XCTest
import SynthCore
@testable import SynthKit

/// Sounds that nobody recorded.
enum MadeWave {
  /// A note with overtones that fade at their own pace, as a plucked string's do.
  static func note(_ hz: Double, seconds: Double = 1.5, rate: Double = 48_000, loud: Double = 0.5) -> [Float] {
    (0..<Int(seconds * rate)).map { i in
      let t = Double(i) / rate
      return Float(loud * (1...12).reduce(0.0) { $0 + sin(2 * .pi * hz * Double($1) * t + Double($1 * $1)) / Double($1) * exp(-t * Double($1)) } * min(1, t * 200))
    }
  }
  /// A wavetable: `forms` forms of 2,048, from a sine to one with overtones up to the highest that there is room for.
  static func table(_ forms: Int) -> [Float] {
    (0..<forms).flatMap { f in
      (0..<2048).map { i in
        let x = Double(i) / 2048, k = Double(f) / Double(max(forms - 1, 1))
        return Float(k * (x - 0.5) - 0.5 * (1 - k) * sin(2 * .pi * x))
      }
    }
  }
  /// A .wav of one channel, 32-bit floats. `mark`: with the piece that says how long a form is.
  static func wav(_ x: [Float], rate: Int = 48_000, mark: String? = nil) -> Data {
    func four(_ n: Int) -> [UInt8] { (0..<4).map { UInt8(truncatingIfNeeded: n >> (8 * $0)) } }
    func piece(_ name: String, _ body: [UInt8]) -> [UInt8] { Array(name.utf8) + four(body.count) + body + (body.count % 2 == 1 ? [0] : []) }
    let form = piece("fmt ", [3, 0, 1, 0] + four(rate) + four(rate * 4) + [4, 0, 32, 0])
    let all = Array("WAVE".utf8) + form + (mark.map { piece("clm ", Array($0.utf8)) } ?? []) + piece("data", x.flatMap { four(Int($0.bitPattern)) })
    return Data(Array("RIFF".utf8) + four(all.count) + all)
  }
  /// As large as one can be: 256 forms of 2,048.
  static let largest = try! SynthWave.read(wav(table(256), mark: "<!>2048 00000000"), name: "All 256")
  static let four = try! SynthWave.read(wav(table(4), mark: "<!>2048 00000000"), name: "Four")
}

final class WaveTests: XCTestCase {
  private let own = Float(FaceTable.ownPlace)
  private func sound(_ first: SynthWave?, _ second: SynthWave? = nil) -> SynthPatch {
    var p = SynthPatch(name: "With a wave")
    p.waves = [first, second]
    if first != nil { p.values[SynthParam.named("osc1.shape")!.index] = own }
    if second != nil {
      p.values[SynthParam.named("osc2.shape")!.index] = own
      p.values[SynthParam.named("osc2.level")!.index] = -6
    }
    return p
  }
  /// A second of two notes.
  private func heard(_ e: SynthEngine) -> [Float] {
    e.say(SynthEngine.screen, [0x90, 48, 100])
    e.say(SynthEngine.screen, [0x90, 55, 90])
    var l = [Float](repeating: 0, count: 480), r = l, all: [Float] = []
    for _ in 0..<100 {
      synth_render(e.raw, &l, &r, 480)
      all += l + r
    }
    return all
  }

  // MARK: out of a file

  func testARecordingBecomesAWave() throws {
    for hz in [82.4, 261.6, 660.0] {
      let f = try SynthWave.read(MadeWave.wav(MadeWave.note(hz)), name: "Plucked")
      XCTAssertEqual(try XCTUnwrap(f.note), hz, accuracy: hz * 0.005)
      XCTAssertGreaterThan(f.wave.forms, 8, "it changes, so it has many forms")
      XCTAssertEqual(f.wave.name, "Plucked")
      XCTAssertTrue(f.wave.table() === f.table, "worked out once")
      // the same samples from anywhere else
      XCTAssertEqual(try SynthWave.listen(MadeWave.note(hz), rate: 48_000, name: "Plucked").wave, f.wave)
    }
  }

  func testAWavetableIsTakenAsItIs() throws {
    let f = MadeWave.four
    XCTAssertNil(f.note)
    XCTAssertEqual([f.wave.forms, f.wave.size], [4, 2048])
    XCTAssertEqual([MadeWave.largest.wave.forms, MadeWave.largest.wave.size], [256, 2048])
  }

  func testWhatIsNoWave() {
    func why(_ d: Data) -> SynthWave.Unfit? {
      do { _ = try SynthWave.read(d, name: "It"); return nil } catch { return error as? SynthWave.Unfit }
    }
    var dice = SystemRandomNumberGenerator()
    XCTAssertEqual(why(Data()), .noFile)
    XCTAssertEqual(why(Data("Dear diary".utf8)), .noFile)
    XCTAssertEqual(why(MadeWave.wav([Float](repeating: 0, count: 48_000))), .silent)
    XCTAssertEqual(why(MadeWave.wav((0..<48_000).map { _ in Float.random(in: -0.5...0.5, using: &dice) })), .noNote)
  }

  func testANameThatNoFileCouldHave() throws {
    XCTAssertEqual(try SynthWave.read(MadeWave.wav(MadeWave.table(1)), name: "").wave.name, "A wave")
    let long = try SynthWave.read(MadeWave.wav(MadeWave.table(1)), name: String(repeating: "long ", count: 40)).wave.name
    XCTAssertLessThanOrEqual(long.count, SynthShelf.longest)
    // nor in a file that somebody has written by hand
    var file = try XCTUnwrap(JSONSerialization.jsonObject(with: sound(MadeWave.four.wave).data()) as? [String: Any]), waves = try XCTUnwrap(file["waves"] as? [String: [String: Any]])
    waves["osc1"]!["name"] = "Two\nlines, " + String(repeating: "and long ", count: 2000)
    file["waves"] = waves
    let name = try XCTUnwrap(SynthPatch(data: JSONSerialization.data(withJSONObject: file)).waves[0]).name
    XCTAssertLessThanOrEqual(name.count, SynthShelf.longest)
    XCTAssertFalse(name.contains("\n"))
  }

  // MARK: inside a sound

  func testAWaveTravelsInsideItsSound() throws {
    let cello = try SynthWave.read(MadeWave.wav(MadeWave.note(110)), name: "Cello").wave
    XCTAssertFalse(String(decoding: SynthPatch().data(), as: UTF8.self).contains("waves"), "no wave, no word of one")
    for p in [sound(cello), sound(nil, cello), sound(cello, MadeWave.four.wave), sound(cello, cello)] {
      let back = try SynthPatch(data: p.data())
      XCTAssertEqual(back, p)
      XCTAssertEqual(back.data(), p.data())
      // and it sounds as it did, to the last bit, where nobody has ever had the file
      let here = SynthEngine(sampleRate: 48_000)!, there = SynthEngine(sampleRate: 48_000)!
      here.play(p)
      there.play(back)
      let a = heard(here)
      XCTAssertEqual(a, heard(there))
      XCTAssertGreaterThan(a.map(abs).max()!, 0.02)
    }
    XCTAssertNotEqual(sound(cello), sound(MadeWave.four.wave))
  }

  func testASpoiledWaveCostsOnlyItself() throws {
    let whole = String(decoding: sound(MadeWave.four.wave, MadeWave.four.wave).data(), as: UTF8.self)
    var file = try XCTUnwrap(JSONSerialization.jsonObject(with: Data(whole.utf8)) as? [String: Any])
    var waves = try XCTUnwrap(file["waves"] as? [String: [String: Any]])
    let good = waves["osc1"]!
    let bad: [(String, Any)] = [("forms", 0), ("forms", 3), ("forms", 257), ("forms", -4), ("forms", "four"), ("forms", 1e300), ("size", 2047), ("size", 0), ("size", 1 << 40),
                                ("samples", ""), ("samples", "not base64 at all"), ("samples", 7), ("samples", "AAAA")]
    for (key, value) in bad {
      var one = good
      one[key] = value
      waves["osc1"] = one
      file["waves"] = waves
      let p = try SynthPatch(data: JSONSerialization.data(withJSONObject: file))
      XCTAssertNil(p.waves[0], "\(key): \(value)")
      XCTAssertEqual(p.waves[1], MadeWave.four.wave, "\(key): \(value)")
      XCTAssertEqual(p.values, sound(MadeWave.four.wave, MadeWave.four.wave).values, "the rest is read all the same")
      // (an oscillator that is to play what it has not sounds all the same: a sine)
      let e = SynthEngine(sampleRate: 48_000)!
      e.play(p)
      XCTAssertGreaterThan(heard(e).map(abs).max()!, 0.02)
    }
    for all: Any in [7, "waves", [1, 2], NSNull(), ["osc3": good], ["osc1": 7]] {
      file["waves"] = all
      XCTAssertEqual(try SynthPatch(data: JSONSerialization.data(withJSONObject: file)).waves, [nil, nil], "\(all)")
    }
  }

  func testTheLargestSoundIsReadAtOnce() throws {
    let p = sound(MadeWave.largest.wave, MadeWave.largest.wave), data = p.data()
    XCTAssertLessThan(data.count, SynthShelf.most / 2)
    let began = Date()
    for _ in 0..<5 { XCTAssertEqual(try SynthPatch(data: data).waves, p.waves) }
    XCTAssertLessThan(Date().timeIntervalSince(began) / 5, 0.5)
    let folder = FileManager.default.temporaryDirectory.appendingPathComponent("synth-waves-\(UUID().uuidString)")
    defer { try? FileManager.default.removeItem(at: folder) }
    let sent = folder.appendingPathComponent("With a wave.synthpatch")
    try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
    try data.write(to: sent)
    XCTAssertEqual(SynthShelf(folder.appendingPathComponent("Sounds")).take(sent), p, "one that somebody sends is taken in whole")
  }

  /// What the program has of memory for itself, as iOS counts it before it ends a plug-in that has too much. Nil: not known here.
  private func memory() -> Int? {
    #if canImport(Darwin)
    var info = task_vm_info_data_t(), n = mach_msg_type_number_t(MemoryLayout<task_vm_info_data_t>.size / MemoryLayout<natural_t>.size)
    let told = withUnsafeMutablePointer(to: &info) { p in
      p.withMemoryRebound(to: integer_t.self, capacity: Int(n)) { task_info(mach_task_self_, task_flavor_t(TASK_VM_INFO), $0, &n) }
    }
    return told == KERN_SUCCESS ? Int(info.phys_footprint) : nil
    #else
    guard let all = try? String(contentsOfFile: "/proc/self/status", encoding: .utf8),
          let line = all.split(separator: "\n").first(where: { $0.hasPrefix("RssAnon:") }) else { return nil }
    return line.split(whereSeparator: { !$0.isNumber }).first.flatMap { Int($0) }.map { $0 * 1024 }
    #endif
  }

  /// A person's sounds stand in the list with their waves, however many there are, and take no memory for it.
  func testTheListOfSoundsIsLight() throws {
    let folder = FileManager.default.temporaryDirectory.appendingPathComponent("synth-waves-\(UUID().uuidString)"), rest = folder.appendingPathComponent("Rest")
    defer { try? FileManager.default.removeItem(at: folder) }
    let many = 24
    // (the largest there are, and no two the same)
    func wave(_ i: Int) -> SynthWave {
      var x: UInt64 = 0x9E37_79B9_7F4A_7C15 &* UInt64(i + 1), all = [UInt64](repeating: 0, count: 256 * 2048 / 4)
      for k in all.indices { x ^= x << 13; x ^= x >> 7; x ^= x << 17; all[k] = x }
      return SynthWave(name: "\(i)", forms: 256, size: 2048, samples: all.withUnsafeBytes { Data($0) })!
    }
    func named(_ i: Int) -> SynthPatch { var p = sound(wave(2 * i), wave(2 * i + 1)); p.name = "Sound \(i + 100)"; return p }
    try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
    for i in 0..<many { try named(i).data().write(to: folder.appendingPathComponent("Sound \(i + 100).synthpatch")) }

    let before = memory(), began = Date()
    var shelf = SynthShelf(folder, rest: rest)
    let took = Date().timeIntervalSince(began)
    XCTAssertEqual(shelf.sounds.count, many)
    if let was = before, let now = memory() {
      print("     \(many) sounds of 2 MB: \((now - was) >> 10) KB of memory, read in \(Int(took * 1000)) ms")
      XCTAssertLessThan(now - was, many * (2 << 20) / 3)
    }
    let files = { try FileManager.default.contentsOfDirectory(atPath: rest.path) }
    XCTAssertEqual(try files().count, 2 * many)
    for i in [0, 7, many - 1] { XCTAssertEqual(shelf.named("Sound \(i + 100)"), named(i), "each has its own") }

    // the next day they are there, and one that is spoiled or gone is written anew
    let all = try files().sorted()
    let spoiled = rest.appendingPathComponent(all[0]), whole = try Data(contentsOf: spoiled)
    try Data(count: whole.count).write(to: spoiled)
    try FileManager.default.removeItem(at: rest.appendingPathComponent(all[1]))
    shelf = SynthShelf(folder, rest: rest)
    XCTAssertEqual(try files().sorted(), all)
    XCTAssertTrue(try Data(contentsOf: spoiled) == whole)
    for i in 0..<many { XCTAssertEqual(shelf.named("Sound \(i + 100)"), named(i)) }

    // who holds a sound has it whole when it is taken off the shelf, and its waves go from the disk
    let held = try XCTUnwrap(shelf.named("Sound 103"))
    try shelf.remove("Sound 103")
    XCTAssertEqual(try files().count, 2 * many - 2)
    XCTAssertEqual(held, named(3))
    XCTAssertNotNil(held.waves[0]?.table())
    try shelf.keep(held)
    XCTAssertEqual(try files().count, 2 * many)
    XCTAssertEqual(shelf.named("Sound 103"), named(3))

    // nowhere to put them: they are as they were
    let file = folder.appendingPathComponent("a file")
    try Data().write(to: file)
    XCTAssertEqual(SynthShelf(folder, rest: file).named("Sound 105"), named(5))
  }

  // MARK: in the synth

  func testTheSynthLetsGoOfAWave() throws {
    let e = SynthEngine(sampleRate: 48_000)!
    func some(_ i: Int) throws -> SynthWave { try SynthWave.listen(MadeWave.note(200 + 40 * Double(i)), rate: 48_000, name: "\(i)").wave }
    weak var first: SynthTable?
    do {
      let w = try some(0)
      e.play(sound(w))
      first = w.table()
    }
    XCTAssertNotNil(first, "the synth holds on to what it plays")
    XCTAssertEqual(e.held, 1)
    e.say(SynthEngine.screen, [0x90, 60, 100])
    var l = [Float](repeating: 0, count: 480), r = l
    for i in 1...6 {
      e.set(try some(i), of: 0)
      for _ in 0..<5 { synth_render(e.raw, &l, &r, 480) }
      e.tidy()
      XCTAssertLessThanOrEqual(e.held, 2, "the one that sounds, and the one before it at most")
    }
    XCTAssertNil(first)
    e.set(nil, of: 0)
    e.say(SynthEngine.screen, [0x80, 60, 0])
    for _ in 0..<400 { synth_render(e.raw, &l, &r, 480) }
    e.tidy()
    XCTAssertEqual(e.held, 0)
    // one wave for both is there once
    let w = try some(9)
    e.play(sound(w, w))
    XCTAssertEqual(e.held, 1)
  }

  func testAnotherWaveUnderAHeldNote() throws {
    let e = SynthEngine(sampleRate: 48_000)!
    e.play(sound(MadeWave.four.wave))
    e.say(SynthEngine.screen, [0x90, 60, 100])
    var l = [Float](repeating: 0, count: 480), r = l
    func on(_ n: Int) -> [Float] { (0..<n).flatMap { _ in synth_render(e.raw, &l, &r, 480); return l } }
    let before = on(100).suffix(4800)
    e.set(MadeWave.largest.wave, of: 0)
    let after = on(10)
    func step(_ x: [Float]) -> Float { zip(x, x.dropFirst()).map { abs($1 - $0) }.max()! }
    XCTAssertLessThan(step(Array(before.suffix(1)) + after), 1.5 * max(step(Array(before)), step(Array(after.suffix(2400)))), "nothing clicks")
    XCTAssertEqual(e.waves, [MadeWave.largest.wave, nil])
  }
}
