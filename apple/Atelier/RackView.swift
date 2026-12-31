// ATELIER for the iPad – the rack on the Modules page, drawn: the parts it is made of, and the players' sounds as strands of light
// that run through their effects and down through everything's.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Where it all stands: Rack.swift. What an effect does to a strand: Look/Strand.swift. The parts (Assets.xcassets/Rack) were
// modelled and rendered for this page.

import SwiftUI
import GlowKit

// MARK: the parts

/// A rendered part, whose corners stay as they are at any size.
struct RackPart: View {
  let name: String
  let corner: CGFloat
  var body: some View {
    Image("rack-" + name).resizable(capInsets: EdgeInsets(top: corner, leading: corner, bottom: corner, trailing: corner), resizingMode: .stretch).accessibilityHidden(true).allowsHitTesting(false)
  }
}

/// A module as a thing one can hold: an enamelled frame in its colour round a window.
struct Cartridge<Window: View>: View {
  let colour: RGB
  /// At the window's foot stands a plate with its name.
  var name: String?
  /// It is passed by.
  var off = false
  @ViewBuilder let window: () -> Window

  var body: some View {
    let tint = off ? RGB(0x5A646C) : colour.mix(.white, 0.08)
    ZStack {
      ZStack(alignment: .bottom) {
        Ink.ground.color
        window().frame(maxWidth: .infinity, maxHeight: .infinity).padding(.bottom, name == nil ? 0 : 20).clipped()
          .opacity(off ? 0.4 : 1)
        LinearGradient(colors: [.white.opacity(0.17), .white.opacity(0.03), .clear], startPoint: .topLeading, endPoint: .center)
        if let n = name {
          Text(n).font(.look(12)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.72).padding(.horizontal, 2)
            .frame(maxWidth: .infinity).frame(height: 20).background(Ink.board.color)
        }
      }
      .clipShape(RoundedRectangle(cornerRadius: 7, style: .continuous))
      .padding(8)
      // (the part has room round it for its shadow)
      RackPart(name: "shell", corner: 20).colorMultiply(tint.color).padding(-4)
    }
    .compositingGroup()
    .shadow(color: .black.opacity(0.6), radius: 4, y: 4)
  }
}

/// A button of the rack: enamel, light when it is the one to press or the one that is chosen.
struct RackButton: ButtonStyle {
  var lit = false
  var height: CGFloat = 48
  var size: CGFloat = 16
  var wide = true
  var padding: CGFloat = 16
  @Environment(\.isEnabled) private var enabled
  func makeBody(configuration: Configuration) -> some View {
    configuration.label
      .font(.look(size)).lineLimit(1).minimumScaleFactor(0.75)
      .foregroundColor((lit ? Ink.onLight : Ink.cream).color)
      .padding(.horizontal, padding)
      .frame(maxWidth: wide ? .infinity : nil, minHeight: height, maxHeight: height)
      .background(RackPart(name: "knob", corner: 20).colorMultiply(lit ? .white : Ink.raised.mix(.white, 0.16).color).padding(-4))
      .opacity(!enabled ? 0.42 : configuration.isPressed ? 0.7 : 1)
      .contentShape(Rectangle())
      .modifier(Sinks(pressed: configuration.isPressed))
  }
}

// MARK: the light

/// The colours a strand is drawn in: the player's own, and a lighter one for what an effect adds.
private struct StrandInk {
  let main: RGB, high: RGB
  init(_ i: Ink) { (main, high) = (i.main, i.high) }
  init(_ main: RGB, _ high: RGB) { (self.main, self.high) = (main, high) }
}

private extension GraphicsContext {
  /// A stretch of a strand from `a` to `b` along its way, which begins at `from` and is `long`. `line`: where it lies across it.
  /// Down the page when `down`. `ends`: it comes to rest there.
  func draw(_ s: Strand, _ a: Double, _ b: Double, from: Double, long: Double, line: Double, high: Double, _ ink: StrandInk, _ t: Double, down: Bool = false, ends: Double? = nil) {
    let n = max(4, Int((b - a) / 3))
    for (k, one) in s.threads.enumerated() {
      var p = Path()
      var pen = false
      for i in 0...n {
        let x = a + (b - a) * Double(i) / Double(n), v = one.y((x - from) / long, t)
        guard v.isFinite else {
          pen = false
          continue
        }
        let y = line - max(-1.25, min(1.25, v)) * high * (ends.map { min(1, max(0, ($0 - x) / 34)) } ?? 1)
        let at = down ? CGPoint(x: y, y: x) : CGPoint(x: x, y: y)
        if pen { p.addLine(to: at) } else { p.move(to: at) }
        pen = true
      }
      let c = (k == 0 ? ink.main : ink.high).color
      func stroke(_ width: Double, _ alpha: Double, _ colour: Color) { self.stroke(p, with: .color(colour.opacity(min(1, alpha))), style: StrokeStyle(lineWidth: width, lineCap: .round, lineJoin: .round)) }
      if k == 0 {
        stroke(16 + 10 * s.halo, 0.05 + 0.05 * s.halo, c)
        stroke(7, 0.16 + 0.05 * s.halo, c)
      } else if s.halo > 0.2 { stroke(7, 0.1 * s.halo * one.alpha, c) }
      stroke(2.1 * one.width, one.alpha, c)
      if k == 0 { stroke(0.9, 0.75, .white) }
    }
  }
}

/// What an effect does to a strand, in its window. It lies still: many stand on the shelves.
struct TurnSign: View {
  let turns: [Strand.Turn]
  let main: RGB
  let high: RGB
  /// Seconds; nil: at rest.
  var now: Double?
  var body: some View {
    Canvas { gc, size in
      let w = Double(size.width), h = Double(size.height)
      var g = gc
      g.blendMode = .plusLighter
      g.draw(Strand.sound(0, loud: 1).through(turns), 2, w - 2, from: 0, long: w * 2.2, line: h / 2, high: h * 0.36, StrandInk(main, high), (now ?? 0) + 0.9)
    }
    .accessibilityHidden(true)
  }
}

/// How loud each player is drawn: up at once, and down slowly, as an eye likes it.
private final class StrandLoudness {
  private var at = [Double](repeating: 0, count: GlowStage.tracks)
  private var last = 0.0
  /// The light's own time, in seconds: it stands while the light rests, so that the strands go on where they were.
  private(set) var time = 0.0
  func follow(_ now: [Double], _ time: Double) -> [Double] {
    let gone = max(0, time - last), k = exp(-min(0.2, gone) * 3.2)
    last = time
    self.time = (self.time + (gone > 0.2 ? 0 : gone)).truncatingRemainder(dividingBy: 3600)
    for t in at.indices { at[t] = max(t < now.count ? now[t] : 0, at[t] * k) }
    return at
  }
}

/// All five strands over the rack.
struct RackLight: View {
  @EnvironmentObject private var desk: StageDesk
  @Environment(\.accessibilityReduceMotion) private var calm
  let plan: RackPlan
  /// By the place: what stands there and is on.
  let turns: [Int: Strand.Turn]
  @State private var loudness = StrandLoudness()

  var body: some View {
    // (under an open module nobody sees it, and drawing it all the same made the module's face late)
    TimelineView(.animation(minimumInterval: 1.0 / 30, paused: calm || desk.synthFace)) { time in
      let loud = calm ? [Double](repeating: 0.5, count: GlowStage.tracks) : loudness.follow((0..<GlowStage.tracks).map { desk.sounding($0).values.max() ?? 0 }, time.date.timeIntervalSinceReferenceDate)
      let t = calm ? 1.7 : loudness.time
      Canvas { gc, _ in draw(gc, loud, t) }
    }
    .allowsHitTesting(false)
    .accessibilityHidden(true)
  }

  private func draw(_ gc: GraphicsContext, _ loud: [Double], _ t: Double) {
    var g = gc
    g.blendMode = .plusLighter
    let long = (plan.turn - plan.start) * 1.08, top = plan.all.y + 22, n = EffectChains.long
    for c in 0..<GlowStage.tracks {
      let ink = StrandInk(Ink.track(c)), y = plan.line(c)
      var s = Strand.sound(c, loud: loud[c]), x = plan.start
      for i in 0..<n {
        let place = c * n + i, middle = plan.places[place].midX
        g.draw(s, x, middle, from: plan.start, long: long, line: y, high: plan.players[c].h * 0.21, ink, t, ends: plan.turn)
        if let turn = turns[place] { s = s.through(turn) }
        x = middle
      }
      g.draw(s, x, plan.turn, from: plan.start, long: long, line: y, high: plan.players[c].h * 0.21, ink, t, ends: plan.turn)
      climb(g, c, y, top + 3 * Double(c), ink, loud[c], t)
    }
    // the whole: the four wound into one, downwards
    var y = plan.all.foot - 6
    var through: [Strand.Turn] = []
    func wind(to end: Double) {
      for c in 0..<GlowStage.tracks {
        let own = Strand.sound(c, loud: loud[c]).threads[0].y, a = Double(c) * .pi / 2
        var s = Strand(halo: 0.2, threads: [Strand.Thread(alpha: 0.95, width: 1) { x, t in 0.62 * sin(x * 16 + a - t * 1.6) + 0.35 * own(x, t) }]).through(through)
        s.threads = Array(s.threads.prefix(3))
        g.draw(s, y, end, from: plan.all.y, long: 300, line: plan.all.midX, high: min(15, plan.all.w * 0.13), StrandInk(Ink.track(c)), t, down: true)
      }
      y = end
    }
    for i in 0..<n {
      let p = plan.places[EffectChains.everything * n + i]
      wind(to: p.y + p.h * 0.42)
      if let turn = turns[EffectChains.everything * n + i] { through.append(turn) }
    }
    wind(to: plan.height - 6)
  }

  /// From the end of a row up to the whole, side by side.
  private func climb(_ g: GraphicsContext, _ c: Int, _ y: Double, _ top: Double, _ ink: StrandInk, _ loud: Double, _ t: Double) {
    let x = plan.turn + 9 + 5 * Double(c), up = y - top
    var p = Path()
    p.move(to: CGPoint(x: plan.turn, y: y))
    if up > 24 {
      p.addQuadCurve(to: CGPoint(x: x, y: y - 12), control: CGPoint(x: x, y: y))
      p.addLine(to: CGPoint(x: x, y: top + 10))
      p.addQuadCurve(to: CGPoint(x: x + 10, y: top), control: CGPoint(x: x, y: top))
    } else { p.addCurve(to: CGPoint(x: x + 10, y: top), control1: CGPoint(x: x, y: y), control2: CGPoint(x: x, y: top)) }
    p.addLine(to: CGPoint(x: plan.all.x + 6, y: top))
    for (w, a) in [(9.0, 0.12), (4.0, 0.28), (1.8, 1.0)] { g.stroke(p, with: .color(ink.main.color.opacity(a)), style: StrokeStyle(lineWidth: w, lineCap: .round, lineJoin: .round)) }
    // (sparks go up while it sounds)
    guard up > 24, loud > 0.02 else { return }
    for i in 0..<3 {
      let v = t * 0.5 + Double(i) / 3 + Double(c) * 0.21, u = v - floor(v), r = 1.8
      g.fill(Path(ellipseIn: CGRect(x: x - r, y: y - 12 - (up - 22) * u - r, width: 2 * r, height: 2 * r)), with: .color(.white.opacity(0.9 * sin(.pi * u) * min(1, loud * 2))))
    }
  }
}
