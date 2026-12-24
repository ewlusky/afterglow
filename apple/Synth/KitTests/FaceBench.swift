// SynthKit's tests - the synth's face with a real synth behind it and no device: fingers that play it, and what it shows,
// written as a picture that a browser opens.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import XCTest
import SynthCore
@testable import SynthKit

/// The engine itself, in the place of the Audio Unit. Notes are heard when it plays on.
final class FaceBench: FaceSynth {
  let engine = SynthEngine(sampleRate: 48_000)!
  private(set) var name = SynthPatch().name
  private(set) var tempo = 120.0
  var alone = true
  var steady = false
  /// What a host would have been told: which parameter, and whether a finger came, moved or went.
  private(set) var told: [(key: String, touch: FaceTouch)] = []
  private(set) var sent: [[UInt8]] = []
  private(set) var peak: Float = 0

  var values: [Float] { engine.values }
  var routes: [SynthRoute?] { engine.routes }
  var waves: [SynthWave?] { engine.waves }
  var voices: Int { Int(engine.stats.voices) }
  var struck: UInt64 { engine.stats.notes }
  var played: SynthPlayed { engine.played }
  func set(_ p: SynthParam, _ value: Float, _ touch: FaceTouch) {
    engine.set(p.id, value)
    told.append((p.key, touch))
  }
  func set(_ route: SynthRoute?, at place: Int) { engine.set(route, at: place) }
  func set(_ wave: SynthWave?, of osc: Int) { engine.set(wave, of: osc) }
  func play(_ patch: SynthPatch) {
    name = patch.name
    engine.play(patch)
  }
  func midi(_ bytes: [UInt8]) {
    sent.append(bytes)
    XCTAssertTrue(engine.say(SynthEngine.screen, bytes))
  }
  func keep(tempo: Double) {
    guard alone else { return }
    self.tempo = tempo
    synth_tempo(engine.raw, tempo)
  }
  func call(_ name: String) { self.name = name }
  /// A folder of its own, empty to begin with, that goes with it.
  let shelf = SynthShelf(FileManager.default.temporaryDirectory.appendingPathComponent("synth-shelf-\(UUID().uuidString)"))
  deinit { try? FileManager.default.removeItem(at: shelf.folder) }
  func forget() {
    told = []
    sent = []
  }

  func play(seconds: Double) {
    var l = [Float](repeating: 0, count: 480), r = l
    peak = 0
    for _ in 0..<max(1, Int(seconds * 100)) {
      synth_render(engine.raw, &l, &r, 480)
      peak = max(peak, l.map(abs).max()!, r.map(abs).max()!)
    }
  }
}

/// A person at the screen: finds things by what they are, and drags or taps where they lie.
final class FacePerson {
  let bench = FaceBench()
  let scene: FaceScene
  private(set) var now = 10.0
  /// How often the button for instruments was tapped.
  private(set) var found = 0

  /// The plain sound: one saw, and nothing moves.
  static let plain = FaceSound.all.firstIndex { $0.name == "Start here" }!
  static let iPad = FaceScreen(w: 1194, h: 834, top: 24, bottom: 20), mini = FaceScreen(w: 1133, h: 744, top: 24, bottom: 20)
  static let upright = FaceScreen(w: 834, h: 1194, top: 24, bottom: 20), large = FaceScreen(w: 1376, h: 1032, top: 24, bottom: 20)
  static let phone = FaceScreen(w: 402, h: 874, top: 62, bottom: 34), small = FaceScreen(w: 375, h: 667, top: 20)
  static let side = FaceScreen(w: 874, h: 402, top: 0, left: 62, bottom: 21, right: 62)
  static let window = FaceScreen(w: 800, h: 560), flat = FaceScreen(w: 1000, h: 334), wide = FaceScreen(w: 1366, h: 420)
  static let strip = FaceScreen(w: 860, h: 240)
  static let screens: [(String, FaceScreen)] = [("ipad", iPad), ("mini", mini), ("upright", upright), ("large", large), ("phone", phone), ("small", small),
                                                ("side", side), ("window", window), ("flat", flat), ("wide", wide), ("strip", strip)]

  /// `finds`: the app, where instruments are connected and the tempo is set (a plug-in leaves both to its host).
  init(_ screen: FaceScreen = iPad, sound: Int? = nil, finds: Bool = true) {
    scene = FaceScene(bench)
    bench.alone = finds
    if finds { scene.find = { [unowned self] in found += 1 } }
    scene.screen = screen
    scene.tick(now)
    if let s = sound { scene.load(s) }
  }

  func wait(_ seconds: Double) {
    var left = seconds
    while left > 0.0001 {
      let step = min(left, 1.0 / 60)
      now += step
      left -= step
      scene.tick(now)
    }
  }
  func box(_ item: FaceItem) -> FaceBox {
    guard let t = scene.layout.things.last(where: { $0.item == item }) else { fatalError("\(item) is not on the screen") }
    return t.box.cut(t.clip)
  }
  func down(_ id: Int, _ x: Double, _ y: Double) { scene.began(id, x, y, now: now) }
  func move(_ id: Int, _ x: Double, _ y: Double) { scene.moved(id, x, y, now: now) }
  func up(_ id: Int) { scene.ended(id, now: now) }

  func tap(_ item: FaceItem, at place: (Double, Double) = (0.5, 0.5)) {
    let b = box(item)
    down(1, b.x + b.w * place.0, b.y + b.h * place.1)
    wait(0.05)
    up(1)
    wait(0.5)
  }
  /// From a place in it so many points on, in a third of a second. `stay`: the finger does not go.
  func drag(_ item: FaceItem, from place: (Double, Double) = (0.5, 0.5), _ dx: Double, _ dy: Double, id: Int = 1, stay: Bool = false) {
    let b = box(item), x = b.x + b.w * place.0, y = b.y + b.h * place.1
    down(id, x, y)
    // (first as far as a finger trembles, then the way that was asked for)
    let far = max(hypot(dx, dy), 0.001), ox = 7 * dx / far, oy = 7 * dy / far
    move(id, x + ox, y + oy)
    for i in 1...20 {
      wait(1.0 / 60)
      move(id, x + ox + dx * Double(i) / 20, y + oy + dy * Double(i) / 20)
    }
    if !stay {
      wait(0.12)
      up(id)
      wait(0.02)
    }
  }
  func value(_ key: String) -> Float { bench.values[FaceTable.at(key)] }
  func depth(_ from: String, _ to: String) -> Float? { bench.routes.compactMap { $0 }.first { $0.from.key == from && $0.to.key == to }?.depth }

  /// All layers as they are now.
  func drawn(_ layer: FaceLayer) -> FacePen {
    var pen = FacePen(room: 40_000)
    scene.draw(layer, &pen)
    return pen
  }

  /// The screen as an SVG picture. The system's symbols are not to be had here: a sign stands for each.
  func svg() -> String {
    let s = scene.screen
    func n(_ x: Double) -> String { String(format: "%.2f", x) }
    func colour(_ r: Double, _ g: Double, _ b: Double) -> String { "rgb(\(Int((r * 255).rounded())),\(Int((g * 255).rounded())),\(Int((b * 255).rounded())))" }
    var out = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"\(n(s.w))\" height=\"\(n(s.h))\" font-family=\"Instrument Sans\"><rect width=\"100%\" height=\"100%\" fill=\"#121016\"/><defs>"
    var body = "", glows = 0
    for layer in FaceLayer.allCases {
      let pen = drawn(layer)
      for q in pen.list.shapes {
        let (x, y, w, h) = (Double(q.centre.x), Double(q.centre.y), Double(q.extent.x), Double(q.extent.y))
        let c = colour(Double(q.colour.x), Double(q.colour.y), Double(q.colour.z)), a = n(Double(q.colour.w))
        switch q.kind {
        case LightShape.rectangle:
          body += "<rect x=\"\(n(x - w))\" y=\"\(n(y - h))\" width=\"\(n(2 * w))\" height=\"\(n(2 * h))\" rx=\"\(n(min(Double(q.radius), w, h)))\" fill=\"\(c)\" fill-opacity=\"\(a)\"/>\n"
        case LightShape.dot: body += "<circle cx=\"\(n(x))\" cy=\"\(n(y))\" r=\"\(n(w))\" fill=\"\(c)\" fill-opacity=\"\(a)\"/>\n"
        case LightShape.ring:
          body += "<circle cx=\"\(n(x))\" cy=\"\(n(y))\" r=\"\(n(w - Double(q.line) / 2))\" fill=\"none\" stroke=\"\(c)\" stroke-width=\"\(n(Double(q.line)))\" stroke-opacity=\"\(a)\"/>\n"
        default:
          glows += 1
          out += "<radialGradient id=\"g\(glows)\"><stop offset=\"0\" stop-color=\"\(c)\" stop-opacity=\"\(a)\"/><stop offset=\".5\" stop-color=\"\(c)\" stop-opacity=\"\(n(Double(q.colour.w) / 4))\"/><stop offset=\"1\" stop-color=\"\(c)\" stop-opacity=\"0\"/></radialGradient>"
          body += "<circle cx=\"\(n(x))\" cy=\"\(n(y))\" r=\"\(n(w))\" fill=\"url(#g\(glows))\"/>\n"
        }
      }
      let signs = ["chevron.left": "‹", "chevron.right": "›", "chevron.down": "⌄", "arrow.uturn.backward": "↶", "arrow.uturn.forward": "↷", "play.fill": "▶",
                   "stop.fill": "■", "xmark": "×", "pianokeys": "🎹", "folder": "▤"]
      for t in pen.texts {
        let lines = t.string.split(separator: "\n").flatMap { t.lines > 1 ? FaceFont.wrapped(String($0), t.size, t.weight, in: t.box.w) : [String($0)] }
        let c = colour(t.colour.r, t.colour.g, t.colour.b), high = FaceFont.line(t.size)
        let x = t.side == .left ? t.box.x : t.side == .middle ? t.box.midX : t.box.right, anchor = ["start", "middle", "end"][t.side == .left ? 0 : t.side == .middle ? 1 : 2]
        for (i, line) in lines.enumerated() {
          let y = t.box.midY + (Double(i) - Double(lines.count - 1) / 2) * high + t.size * 0.36
          let s = (t.symbol ? signs[t.string] ?? "?" : line).replacingOccurrences(of: "&", with: "&amp;").replacingOccurrences(of: "<", with: "&lt;")
          body += "<text x=\"\(n(x))\" y=\"\(n(y))\" font-size=\"\(n(t.size))\" font-weight=\"\([500, 600, 700][t.weight.rawValue])\" fill=\"\(c)\" fill-opacity=\"\(n(t.alpha))\" text-anchor=\"\(anchor)\">\(s)</text>\n"
        }
      }
    }
    return out + "</defs>\n" + body + "</svg>\n"
  }

  /// Makes the sound's picture now, as the view does on the side.
  func look() {
    if let made = scene.look()?.made() { scene.took((FaceLook.dots(made.plain), made.with.map { FaceLook.dots($0) })) }
  }
}
