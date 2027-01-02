// ATELIER for the iPad – the sound's land on the glass (Look/LandLight.swift): it is played on as well as looked at, every place
// across it a pitch; and the cells that show what each of the five touches does.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import UIKit
import MetalKit
import GlowKit

final class LandSurface: HandSurface {
  /// The engine's newest picture of what plays, and the player that is in front.
  var now: (() -> (picture: [Float], track: Int))?
  let ear: LandEar
  /// The part of it that the keys under it have; which notes are in the scale; what a note is called.
  var keys: ClosedRange<Int>? { didSet { if keys != oldValue { wake() } } }
  var inScale: (Int) -> Bool = { _ in true }
  var name: (Int) -> String = { _ in "" }

  private var land = LandPicture()
  private var place = LandLayout(width: 1, height: 1)
  private var octaves: [UILabel] = []
  private var flags: [UILabel] = []
  private var chips: [UILabel] = []

  init(ear: LandEar) {
    self.ear = ear
    super.init(room: LandLight.room, rate: 60, ground: nil)
    accessibilityLabel = "The land of this sound, low notes at the left"
    accessibilityHint = "Play on it: sideways is pitch. Cool colours are what your touch adds."
    octaves = (0..<8).map { _ in word(13) }
    chips = (0..<8).map { _ in word(14, chip: true) }
    flags = zip(["Strike", "Press", "Glide", "Slide", "Lift"], LandColour.cool).map { says, colour -> UILabel in
      let l = word(14, chip: true)
      l.text = says
      l.backgroundColor = LandSurface.ui(colour)
      return l
    }
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  private static func ui(_ c: RGB) -> UIColor { UIColor(red: CGFloat(c.r), green: CGFloat(c.g), blue: CGFloat(c.b), alpha: 1) }
  private func word(_ size: CGFloat, chip: Bool = false) -> UILabel {
    let l = UILabel()
    l.font = UIFont(name: Letters.strong.name, size: size) ?? .boldSystemFont(ofSize: size)
    l.textColor = LandSurface.ui(chip ? LandColour.night : LandColour.cream)
    l.isUserInteractionEnabled = false
    l.isAccessibilityElement = false
    if chip {
      l.textAlignment = .center
      l.layer.cornerRadius = 4
      l.layer.masksToBounds = true
      l.isHidden = true
    }
    addSubview(l)
    return l
  }

  override func layoutSubviews() {
    place = LandLayout(width: Double(bounds.width), height: Double(bounds.height))
    semitone = CGFloat((place.right - place.left) / Double(12 * GlowLand.octaves))
    reach = 110
    for (i, l) in octaves.enumerated() {
      let n = 36 + 12 * i, x = place.x(note: Double(n))
      l.text = "C\(n / 12 - 1)"
      l.textColor = LandSurface.ui(LandColour.of(note: Double(n)).mix(.white, 0.4))
      l.frame = CGRect(x: x + 5, y: place.front + 1, width: 28, height: 17)
      l.isHidden = x > place.right - 20
    }
    super.layoutSubviews()
  }

  // MARK: played on

  override var glideDead: Double { 0.3 }
  override func spot(at p: CGPoint) -> (index: Int, note: Int)? {
    guard bounds.contains(p), Double(p.y) > place.back - 8 else { return nil }
    let n = Int(place.note(at: Double(p.x)).rounded())
    // (the nearest note of the scale; from there it glides to any pitch)
    let note = (0..<7).lazy.flatMap { [n + $0, n - $0] }.first { self.inScale($0) } ?? n
    let held = min(108, max(24, note))
    return (held, held)
  }
  override func home() -> (at: CGPoint, step: CGSize)? { (CGPoint(x: place.x(note: 60), y: place.front - 20), CGSize(width: semitone * 2, height: reach)) }

  // MARK: drawn

  /// What sounds moves it; so does a portrait that is on its way.
  private var awaits = 0.0, missed = 0.0
  func expect() {
    awaits = 1.5
    wake()
  }

#if DEBUG
  /// For the pictures of the screens: how long the last second's frames took to make, and how many there were.
  static var took = (seconds: 0.0, frames: 0, since: 0.0)
  static var said = ""
  override func draw(in view: MTKView) {
    let began = CACurrentMediaTime()
    super.draw(in: view)
    let end = CACurrentMediaTime()
    LandSurface.took.seconds += end - began
    LandSurface.took.frames += 1
    if end - LandSurface.took.since > 1 {
      let t = LandSurface.took
      LandSurface.said = String(format: "%.1f ms, %.0f a second", 1000 * t.seconds / Double(max(1, t.frames)), Double(t.frames) / (end - t.since))
      LandSurface.took = (0, 0, end)
    }
  }
#endif

  override func compose(now time: CFTimeInterval, dt: Double) -> Bool {
    guard let (picture, track) = now?() else { return true }
    let got = ear.frame(picture, track: track, dt: dt), held = GlowLand.held(in: picture, track: track)
    if let rows = got.laid, held.isEmpty {
      land.lay(rows)
      awaits = 0
    }
    // (who listens may be behind by a picture)
    missed = min(0.25, missed + dt)
    if let r = got.row {
      land.step(r.row, top: r.top, dt: missed)
      missed = 0
    }
    awaits = max(0, awaits - dt)

    LandLight.draw(land, place, in: &list)
    LandLight.ruler(place, keys: keys, in: &list)
    for h in held { LandLight.ray(place, pitch: h.pitch, in: &list) }
    for f in fingers.values { LandLight.finger(x: Double(f.x), y: Double(f.y), press: pressure(f), pitch: place.note(at: Double(f.x)), in: &list) }
    say(held)
    fly()
    return land.still && held.isEmpty && fingers.isEmpty && awaits == 0
  }

  /// The held notes' names on the ruler.
  private func say(_ held: [(note: Int, pitch: Double)]) {
    var seen: Set<Int> = [], i = 0
    for h in held where i < chips.count && seen.insert(Int(h.pitch.rounded())).inserted {
      let l = chips[i], n = Int(h.pitch.rounded())
      l.text = name(n)
      l.backgroundColor = LandSurface.ui(LandColour.of(note: h.pitch).mix(.white, 0.25))
      l.frame = CGRect(x: place.x(note: h.pitch) - 13, y: place.front, width: 26, height: 19)
      l.isHidden = false
      i += 1
    }
    for l in chips[i...] { l.isHidden = true }
    for (k, l) in octaves.enumerated() {
      let x = place.x(note: Double(36 + 12 * k))
      l.isHidden = x > place.right - 20 || held.contains { abs(place.x(note: $0.pitch) - x - 14) < 30 }
    }
  }

  /// A flag for each touch where it does the most just now.
  private func fly() {
    var done: [CGPoint] = []
    for (t, l) in flags.enumerated() {
      let f = land.flags[t]
      guard f.seen > 0.3 else {
        l.isHidden = true
        continue
      }
      let x = place.x(f.at), top = place.front - place.tall * f.high, wide = 22 + 8.4 * Double(l.text?.count ?? 5)
      var y = max(place.back + 14, top - 26)
      while done.contains(where: { abs(Double($0.x) - x) < 84 && abs(Double($0.y) - y) < 24 }) { y -= 26 }
      done.append(CGPoint(x: x, y: y))
      let seen = min(1, (f.seen - 0.3) / 0.4)
      list.box(x: x - 1, y: y, width: 2, height: max(0, top - y), corner: 1, LandColour.cool[t], alpha: seen)
      l.alpha = CGFloat(seen)
      l.isHidden = false
      l.frame = CGRect(x: x + wide > Double(bounds.width) ? x - wide : x, y: y - 12, width: wide, height: 23)
    }
  }
}

struct LandHost: UIViewRepresentable {
  @EnvironmentObject private var desk: StageDesk
  let ear: LandEar
  let track: Int
  let look: NoteLook
  let keys: ClosedRange<Int>?
  /// Another number: a new portrait comes soon.
  let worn: Int

  final class Coordinator { var worn = -1 }
  func makeCoordinator() -> Coordinator { Coordinator() }

  func makeUIView(context: Context) -> LandSurface {
    let v = LandSurface(ear: ear)
    v.now = { [weak desk] in desk.map { ($0.model?.stage?.look() ?? [], $0.front) } ?? ([], 0) }
    desk.shows(v)
    return v
  }
  func updateUIView(_ v: LandSurface, context: Context) {
    let t = track, look = self.look
    v.emit = { [weak desk] s, a, b in desk?.send(s, a, b, track: t) }
    v.inScale = { look.scale.contains((($0 - look.key) % 12 + 12) % 12) }
    v.name = { Said.key(look.engine.keyName(($0 % 12 + 12) % 12)) }
    v.keys = keys
    if context.coordinator.worn != worn {
      context.coordinator.worn = worn
      v.expect()
    }
  }
}

/// The five cells' light: what each touch did in the last seconds, up to where it can go.
final class TouchesSurface: LightSurface {
  var now: (() -> (picture: [Float], track: Int))?
  /// The touches that are shown, by their places among the five, and where the bead of each stands, 0 ... 1.
  var touches: [(touch: Int, limit: Double)] = [] { didSet { wake() } }
  private var traces = TouchTraces()

  init() {
    super.init(room: TouchCell.room, rate: 60, ground: nil)
    isUserInteractionEnabled = false
  }
  required init(coder: NSCoder) { fatalError("made in code") }

  override func compose(now time: CFTimeInterval, dt: Double) -> Bool {
    if let (picture, track) = now?() {
      let h = GlowLand.hand(of: picture, track: track)
      traces.step(h.touches, held: h.held, dt: dt)
    }
    let cells = TouchCell.row(touches.count, width: Double(bounds.width), height: Double(bounds.height))
    for (c, t) in zip(cells, touches) { c.draw(traces, touch: t.touch, limit: t.limit, in: &list) }
    return traces.still
  }
}

struct TouchesHost: UIViewRepresentable {
  @EnvironmentObject private var desk: StageDesk
  let touches: [(touch: Int, limit: Double)]

  func makeUIView(context: Context) -> TouchesSurface {
    let v = TouchesSurface()
    v.now = { [weak desk] in desk.map { ($0.model?.stage?.look() ?? [], $0.front) } ?? ([], 0) }
    desk.shows(v)
    return v
  }
  func updateUIView(_ v: TouchesSurface, context: Context) { v.touches = touches }
}
