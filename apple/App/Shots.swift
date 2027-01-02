// AFTERGLOW for the iPhone – the screens posed for a picture (.github/workflows/screens.yml): the app plays itself for a
// few seconds, so that loops, rings and lit pads are seen as they are. Not in a release build.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

#if DEBUG
import UIKit

enum Shots {
  /// What the app was asked to open in (AFTERGLOW_SHOT). Model.swift's own states are not here.
  static var asked: String? { ProcessInfo.processInfo.environment["AFTERGLOW_SHOT"] }

  /// `song` and `touch` open those pages. `band` lays three loops and plays over them; `loops` shows them on their
  /// page, `rows` with more of them under those, one always on its way; `chords`, `inkey`, `arp` and `effects` are those pages over
  /// the same three loops, with a finger down; `wobble`, `delay` and `room` show that effect, left on; `take` is in the middle of laying the third.
  /// `synths` is their list of sounds, `knobs` all the knobs of one. `packs` are two small packs of one's own, made here and
  /// added as one adds them, with a file of covers that has a picture for one of them.
  static func pose(_ app: Afterglow, _ desk: Desk, song: @escaping () -> Void, touch: @escaping () -> Void) {
    guard let what = asked else { return }
    switch what {
    case "song", "songs": after(0.6, song)             // (`songs`: its list over it, App/Songs.swift)
    case "touch":
      pick(app, 0, "BRASS SWELL")
      after(0.6, touch)
      after(4.9) { desk.play(.press) }
    case "synths", "knobs":
      guard let s = app.synths.last(where: { $0.sounds.count > 4 })?.sounds.first else { return }
      app.choose(mine: s, track: 0)
      app.select(0)
      if what == "knobs" { after(0.6, touch) } else { after(1.5) { app.sheet = .sounds } }
    case "packs":
      app.add(packs())
      once({ !app.adding && !app.cards.isEmpty }) { app.sheet = .sounds }
    case "band", "loops", "rows", "take", "chords", "inkey", "piano", "arp", "effects", "wobble", "delay", "room":
      band(app, desk, what)
    default: break
    }
  }

  /// Three zips: made-up sounds, nobody's recordings.
  private static func packs() -> [URL] {
    let folder = FileManager.default.temporaryDirectory.appendingPathComponent("packs-" + UUID().uuidString)
    try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
    func say(_ o: [String: Any]) -> Data { (try? JSONSerialization.data(withJSONObject: o.merging(["glowpack": 1]) { a, _ in a })) ?? Data() }
    func pack(_ id: String, _ name: String, _ line: String, _ colours: [String], _ sounds: [(String, String, Double)]) -> URL? {
      var files = [("glowpack.json", say(["id": id, "name": name, "line": line, "kind": "sounds", "colours": colours, "sounds": sounds.map { ["id": id + "/" + $0.0, "name": $0.0, "category": $0.1] }]))]
      for (s, _, pitch) in sounds {
        files.append(("Sounds/\(s)/\(s).sfz", Data("<region> sample=\(s).wav pitch_keycenter=69 lokey=0 hikey=127\n".utf8)))
        files.append(("Sounds/\(s)/\(s).wav", tone(pitch)))
      }
      return zipped(files, folder.appendingPathComponent(name + ".zip"))
    }
    let picture = UIGraphicsImageRenderer(size: CGSize(width: 256, height: 256)).jpegData(withCompressionQuality: 0.8) { c in
      UIColor(red: 0.10, green: 0.08, blue: 0.20, alpha: 1).setFill()
      c.fill(CGRect(x: 0, y: 0, width: 256, height: 256))
      UIColor(red: 1, green: 0.62, blue: 0.40, alpha: 1).setFill()
      c.cgContext.fillEllipse(in: CGRect(x: 68, y: 68, width: 120, height: 120))
    }
    return [pack("first-light", "First Light", "Bells and plucks for a quiet morning", ["#FFB36B", "#7FD6FF"], [("Glass Bell", "Keys", 440), ("Thin Pluck", "Plucks", 880)]),
            pack("low-tide", "Low Tide", "Round basses", ["#3FA7A0", "#F2E8D5"], [("Deep Sine", "Bass", 110)]),
            zipped([("glowpack.json", say(["id": "covers", "kind": "covers", "covers": ["first-light": ["cover": "first-light.jpg"]]])), ("first-light.jpg", picture)], folder.appendingPathComponent("Covers.zip"))].compactMap { $0 }
  }

  /// Half a second of a sine that dies away, as a WAV file (the key it is at: A4 is 440).
  private static func tone(_ pitch: Double) -> Data {
    var d = Data()
    for i in 0..<22_050 {
      let v = Int16(9000 * exp(-Double(i) / 6000) * sin(Double(i) * 2 * .pi * pitch / 44_100))
      d.append(contentsOf: bytes(UInt32(UInt16(bitPattern: v)), 2))
    }
    return joined([Data("RIFF".utf8), bytes(UInt32(36 + d.count), 4), Data("WAVEfmt ".utf8), bytes(16, 4), bytes(1, 2), bytes(1, 2), bytes(44_100, 4), bytes(88_200, 4), bytes(2, 2), bytes(16, 2),
                   Data("data".utf8), bytes(UInt32(d.count), 4), d])
  }

  private static func joined(_ parts: [Data]) -> Data {
    var all = Data()
    for p in parts { all.append(p) }
    return all
  }
  private static func bytes(_ v: UInt32, _ n: Int) -> Data { Data((0..<n).map { UInt8(truncatingIfNeeded: v >> (8 * UInt32($0))) }) }

  /// A zip of files as they are, nothing pressed together.
  private static func zipped(_ files: [(String, Data)], _ to: URL) -> URL? {
    var out = Data(), list = Data()
    for (name, data) in files {
      var crc: UInt32 = 0xFFFF_FFFF
      for b in data {
        crc ^= UInt32(b)
        for _ in 0..<8 { crc = crc & 1 == 1 ? crc >> 1 ^ 0xEDB8_8320 : crc >> 1 }
      }
      let size = UInt32(data.count), n = Data(name.utf8)
      let about = joined([bytes(20, 2), bytes(0, 6), bytes(0x21, 2), bytes(~crc, 4), bytes(size, 4), bytes(size, 4), bytes(UInt32(n.count), 2), bytes(0, 2)])
      list.append(joined([bytes(0x0201_4B50, 4), bytes(20, 2), about, bytes(0, 10), bytes(UInt32(out.count), 4), n]))
      out.append(joined([bytes(0x0403_4B50, 4), about, n, data]))
    }
    let end = joined([bytes(0x0605_4B50, 4), bytes(0, 4), bytes(UInt32(files.count), 2), bytes(UInt32(files.count), 2), bytes(UInt32(list.count), 4), bytes(UInt32(out.count), 4), bytes(0, 2)])
    return (try? joined([out, list, end]).write(to: to)) == nil ? nil : to
  }

  private static func after(_ s: Double, _ what: @escaping () -> Void) { DispatchQueue.main.asyncAfter(deadline: .now() + s, execute: what) }

  /// As soon as that is so.
  private static func once(_ so: @escaping () -> Bool, _ what: @escaping () -> Void) {
    if so() { what() } else { after(0.02) { once(so, what) } }
  }

  private static func pick(_ app: Afterglow, _ t: Int, _ name: String) {
    if let s = app.builtIns.first(where: { $0.name == name }) { app.choose(builtIn: s.id, track: t) }
  }

  /// A bar is a second and a half: each loop is two of them, and starts at once (no clicks, no count-in).
  private static func band(_ app: Afterglow, _ desk: Desk, _ what: String) {
    app.setTempo(160)
    app.setClick(3)
    for (t, name) in ["DUST KIT", "AFTERGLOW", "REESE", "STRINGS"].enumerated() { pick(app, t, name) }
    let sixteenth = 60.0 / 160 / 4
    // (sixteenth, pad or note, how long, how hard)
    let kit: [(Int, Int, Int, Int)] = (0..<32).flatMap { i -> [(Int, Int, Int, Int)] in
      var n: [(Int, Int, Int, Int)] = []
      if [0, 6, 8, 16, 22, 26].contains(i) { n.append((i, 36, 1, 112)) }
      if i % 8 == 4 { n.append((i, 38, 1, 104)) }
      if i % 2 == 0 { n.append((i, 42, 1, i % 4 == 0 ? 90 : 58)) }
      return n
    }
    let keys = [(0, 60, 6, 92), (0, 63, 6, 80), (0, 67, 6, 80), (8, 58, 6, 84), (8, 62, 6, 78), (8, 65, 6, 78),
                (16, 56, 6, 92), (16, 60, 6, 80), (16, 63, 6, 80), (26, 67, 3, 90), (29, 70, 3, 86)]
    let bass = [(0, 36, 5, 100), (6, 36, 2, 80), (8, 34, 7, 96), (16, 32, 7, 100), (24, 34, 4, 90), (28, 35, 3, 86)]
    /// Notes from now on; their channels are fingers of their own.
    func play(_ notes: [(Int, Int, Int, Int)]) {
      for (k, n) in notes.enumerated() {
        let ch = 1 + k % 14, on = 0.03 + Double(n.0) * sixteenth
        after(on) {
          app.screen(0xE0 | ch, 0, 64)
          app.screen(0xB0 | ch, 74, 64)
          app.screen(0x90 | ch, n.1, n.3)
          app.screen(0xD0 | ch, 70, 0)
        }
        after(on + Double(n.2) * sixteenth * 0.9) { app.screen(0x80 | ch, n.1, 64) }
      }
    }
    func press(_ t: Int) {
      app.rec(track: t)
    }
    // (each step waits for the engine to say that the one before is done: a simulator is not always in time)
    func lay(_ t: Int, _ notes: [(Int, Int, Int, Int)], then: @escaping () -> Void) {
      app.select(t)
      press(t)
      once({ app.transport.loops[t].state == .rec }) {
        play(notes)
        once({ app.transport.bar >= 2 }) {
          after(0.7) { press(t) }
          once({ app.transport.loops[t].state == .play }, then)
        }
      }
    }
    after(0.8) {
      lay(0, kit) {
        lay(1, keys) {
          if what == "take" {
            app.select(2)
            press(2)
            once({ app.transport.loops[2].state == .rec }) { play(bass) }
          } else { lay(2, bass, then: done) }
        }
      }
    }
    func done() {
      switch what {
      case "loops": app.showMixer = true
      case "rows":
        // (two more, kept of what is played over the three, a step at a time, and then always one on its way)
        app.showMixer = true
        func more(_ rest: [(Int, [(Int, Int, Int, Int)])]) {
          guard let one = rest.first else { return round() }
          app.select(one.0)
          after(0.3) { play(one.1) }
          after(2.1) {
            app.keep(one.0)
            let last = Date() + 2
            once({ app.live.snap.sets[one.0].bars[1] > 0 || Date() > last }) { more(Array(rest.dropFirst())) }
          }
        }
        /// (the engine's next picture has what was asked for: only then is there something to wait for)
        func round() {
          guard app.live.snap.sets[1].bars[1] > 0 else { return }
          desk.bring(1, app.live.snap.slot[1] == 0 ? 1 : 0)
          after(0.3) { once({ !app.live.snap.queued.contains { $0 >= 0 } }, round) }
        }
        more([(1, [(0, 67, 5, 90), (6, 65, 3, 84), (10, 63, 6, 88)]), (2, [(0, 44, 7, 100), (8, 43, 7, 96)])])
      case "chords", "inkey", "piano":
        app.select(3)
        app.toggleChords()
        desk.page = .chords
        after(0.8) {
          if what != "chords" { desk.turnWheel() }
          guard let s = desk.wheel(app).spots.first(where: { $0.fits && !$0.home && $0.kind == .major }) else { return }
          desk.chord(s, on: true)
          desk.edit(what == "piano" ? .shape(.minorSeven) : .shape(.sus4))
          if what == "piano" {
            desk.edit(.turn)
            if !desk.book.piano { desk.turnPiano() }
          }
          if what == "inkey" { for i in 0..<5 { after(0.6 + 0.06 * Double(i)) { desk.string(i, 96) } } }
        }
      case "arp":
        app.select(3)
        app.toggleArp()
        desk.page = .arp
        after(0.8) { desk.ring(on: true) }
      case "beat":
        app.select(0)
        desk.page = .beat
        after(0.8) { desk.startBeat(true) }
      case "effects":
        app.select(1)
        desk.page = .effects
        desk.leave(card: 3, on: true)
        after(0.8) { desk.touch(card: desk.card, (x: 0.22, y: 0.74)) }
      case "wobble", "delay", "room":
        app.select(1)
        desk.page = .effects
        desk.card = ["wobble": 1, "delay": 2][what] ?? 3
        desk.leave(card: desk.card, on: true)
      default:
        app.select(1)
        desk.show()
      }
    }
  }
}
#endif
