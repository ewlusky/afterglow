// The look of both apps – Trace, drawn: thin coloured line on black, its name and its value in large figures beside it. At rest the line
// is how loud it has been just now. (Trace.swift says what the lines are.)
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

enum TraceInk {
  static let ground = RGB(0x07090E), edge = RGB(0x232B38), grid = RGB(0x171C26), mark = RGB(0x242C3A), before = RGB(0x4A5568), rest = RGB(0x2A3242)
  static let say = RGB(0xF3F1EA), quiet = RGB(0xC4CAD6), dim = RGB(0x8C93A3), warn = RGB(0xFF4D5E), beat = RGB(0xFF7A59)
  static func of(_ r: TraceReading) -> RGB {
    if r.choices > 0 { return RGB(0xB79BFF) }
    switch r.plot.kind {
    case .tone: return RGB(0xFF7A59)
    case .time: return RGB(0x5CC8FF)
    case .move: return RGB(0x6BE3A4)
    case .level: return RGB(0xF3F1EA)
    }
  }
}

extension EnvironmentValues {
  /// The readout at the top says a control's name and value: beside it there stands only a picture of what it does.
  @Entry var fewWords = false
  /// A finger came down on a control that is not turned yet: its name, where it stands, and its value in words of its own.
  @Entry var touchedControl: (String, Double, String?) -> Void = { _, _, _ in }
}

/// What a control does, as a small drawing: in the middle of its knob, or beside its fader.
struct TraceSign: View {
  let plot: TracePlot
  let at: Double
  var ink = TraceInk.say
  var body: some View {
    Canvas { gc, size in TraceDrawing.line(plot, at, in: CGRect(origin: .zero, size: size).insetBy(dx: 2, dy: 2), gc, ink, 2.2) }.accessibilityHidden(true)
  }
}

enum TraceDrawing {
  static func line(_ plot: TracePlot, _ p: Double, in r: CGRect, _ gc: GraphicsContext, _ c: RGB, _ thick: Double) {
    draw(in: r, gc, c, thick) { plot.line($0, p) }
  }
  static func draw(in r: CGRect, _ gc: GraphicsContext, _ c: RGB, _ thick: Double, _ f: (Double) -> Double) {
    var path = Path()
    for i in 0...96 {
      let u = Double(i) / 96, at = CGPoint(x: r.minX + r.width * u, y: y(f(u), r))
      if i == 0 { path.move(to: at) } else { path.addLine(to: at) }
    }
    gc.stroke(path, with: .color(c.color), style: StrokeStyle(lineWidth: thick, lineCap: .round, lineJoin: .round))
  }
  static func y(_ v: Double, _ r: CGRect) -> Double { r.minY + r.height * (1 - min(1, max(0, v))) }

  static func grid(in r: CGRect, _ gc: GraphicsContext) {
    for i in 0...8 {
      let x = r.minX + r.width * Double(i) / 8
      gc.stroke(Path { $0.move(to: CGPoint(x: x, y: r.minY)); $0.addLine(to: CGPoint(x: x, y: r.maxY)) }, with: .color((i % 4 == 0 ? TraceInk.mark : TraceInk.grid).color), lineWidth: 1)
    }
    gc.stroke(Path { $0.move(to: CGPoint(x: r.minX, y: r.maxY)); $0.addLine(to: CGPoint(x: r.maxX, y: r.maxY)) }, with: .color(TraceInk.mark.color), lineWidth: 1)
  }

  static func reading(_ t: TraceTold, in r: CGRect, _ gc: GraphicsContext) {
    let now = t.reading, c = TraceInk.of(now), d = r.height
    if now.choices > 0 {
      for i in 0..<now.choices {
        let x = r.minX + r.width * (Double(i) + 0.5) / Double(now.choices), q = min(d * 0.19, r.width / Double(now.choices) * 0.36), on = i == now.pick
        gc.stroke(Path(ellipseIn: CGRect(x: x - q, y: r.midY - q, width: 2 * q, height: 2 * q)), with: .color((on ? c : TraceInk.before).color), lineWidth: 1.6)
        if on { gc.fill(Path(ellipseIn: CGRect(x: x - q / 2, y: r.midY - q / 2, width: q, height: q)), with: .color(c.color)) }
      }
      return
    }
    if abs(now.at - t.was) > 0.004 { line(now.plot, t.was, in: r, gc, TraceInk.before, 1.6) }
    line(now.plot, now.at, in: r, gc, c, 2.3)
    let k = now.plot.ring(now.at), x = r.minX + r.width * min(1, max(0, k.u)), at = y(k.v, r), q = d * 0.085, ring = Path(ellipseIn: CGRect(x: x - q, y: at - q, width: 2 * q, height: 2 * q))
    gc.fill(ring, with: .color(TraceInk.ground.color))
    gc.stroke(ring, with: .color(TraceInk.say.color), lineWidth: 1.7)
  }
}

/// How loud it was in the last moments, newest at the right.
private final class TraceWave {
  private var kept = [Double](repeating: 0, count: 72)
  private var last = 0.0
  func step(_ v: Double, _ time: Double) {
    let n = last == 0 ? 1 : min(kept.count, Int((time - last) * 30))
    guard n > 0 else { return }
    last = last == 0 || time - last > 1 ? time : last + Double(n) / 30
    kept.removeFirst(n)
    kept += [Double](repeating: min(1, v), count: n)
  }
  /// u: 0 the oldest, 1 now.
  func at(_ u: Double) -> Double {
    let x = min(1, max(0, u)) * Double(kept.count - 1), i = min(kept.count - 2, Int(x)), f = x - Double(i)
    return kept[i] + (kept[i + 1] - kept[i]) * f
  }
}

/// What the readout shows now.
enum TraceShows: Equatable {
  /// A control that is being turned.
  case reads(TraceTold)
  /// Something a player has to know.
  case says(Line)
  /// Nothing happens: whose sound is in front, and where it sits.
  case rests(name: String, seat: String)
}

struct TraceBar: View {
  let shows: TraceShows
  /// The colour of the player in front.
  let ink: Ink
  /// How loud it is now, 0 ... 1, and the beat of the bar, 1 ... 4 (0: the song stands). Read as it draws.
  let loud: () -> Double
  let beat: () -> Int
  /// Nothing sounds and nothing counts: it need not be drawn again.
  let still: Bool
  @State private var wave = TraceWave()
  @Environment(\.accessibilityReduceMotion) private var calm

  var body: some View {
    GeometryReader { geo in
      let w = geo.size.width, h = geo.size.height
      HStack(spacing: h * 0.34) {
        drawing.frame(width: w * part, height: h * 0.72)
        words(h).frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .leading)
      }
      .padding(.horizontal, h * 0.3)
      .frame(width: w, height: h)
      .background(RoundedRectangle(cornerRadius: 6, style: .continuous).fill(TraceInk.ground.color))
      .overlay(RoundedRectangle(cornerRadius: 6, style: .continuous).strokeBorder(TraceInk.edge.color, lineWidth: 1.5))
    }
  }

  /// A sentence needs more of the room than a name does.
  private var part: CGFloat { if case .says = shows { return 0.16 } else { return 0.38 } }

  private var drawing: some View {
    TimelineView(.animation(minimumInterval: 1.0 / 30, paused: still)) { time in
      Canvas { gc, size in
        let r = CGRect(origin: .zero, size: size).insetBy(dx: 1, dy: 1)
        wave.step(loud(), time.date.timeIntervalSinceReferenceDate)
        TraceDrawing.grid(in: r, gc)
        switch shows {
        case .reads(let t): TraceDrawing.reading(t, in: r.insetBy(dx: 2, dy: 3), gc)
        case .says(let l): sound(in: r, gc, l.tone == .records ? TraceInk.warn : ink.main)
        case .rests: sound(in: r, gc, ink.main)
        }
      }
    }
  }

  private func sound(in r: CGRect, _ gc: GraphicsContext, _ c: RGB) {
    // (with less motion asked for it does not run along: it is as high as it is loud)
    for side in [-1.0, 1.0] { TraceDrawing.draw(in: r, gc, c, 1.9) { u in 0.5 + side * 0.46 * (calm ? loud() : wave.at(u)) } }
  }

  @ViewBuilder private func words(_ h: CGFloat) -> some View {
    switch shows {
    case .reads(let t):
      HStack(alignment: .firstTextBaseline, spacing: 5) {
        Text(t.reading.name).textCase(.uppercase).font(.trace(h * 0.45)).foregroundColor(TraceInk.quiet.color).minimumScaleFactor(0.7)
        Spacer(minLength: 6)
        Text(t.reading.value).textCase(.uppercase).font(.trace(h * (t.reading.value.count > 9 ? 0.5 : 0.8), .value)).foregroundColor(TraceInk.say.color).minimumScaleFactor(0.6).layoutPriority(1)
        if !t.reading.unit.isEmpty { Text(t.reading.unit).font(.trace(h * 0.36)).foregroundColor(TraceInk.of(t.reading).color).fixedSize() }
      }
      .lineLimit(1)
    case .says(let l):
      VStack(alignment: .leading, spacing: 1) {
        if let big = l.big { Text(big).textCase(.uppercase).font(.trace(h * 0.42)).foregroundColor((l.tone == .records ? TraceInk.warn : TraceInk.say).color).lineLimit(1).minimumScaleFactor(0.6) }
        Text(l.small).font(.trace(h * (l.big == nil ? 0.36 : 0.32))).foregroundColor((l.big == nil ? TraceInk.say : TraceInk.quiet).color).lineLimit(l.big == nil ? 2 : 1).minimumScaleFactor(0.65)
      }
    case .rests(let name, let seat):
      HStack(alignment: .bottom, spacing: 8) {
        VStack(alignment: .leading, spacing: 1) {
          Text(name).textCase(.uppercase).font(.trace(h * 0.48)).foregroundColor(TraceInk.say.color).minimumScaleFactor(0.6)
          Text(seat).textCase(.uppercase).font(.trace(h * 0.3)).foregroundColor(TraceInk.dim.color)
        }
        .lineLimit(1)
        Spacer(minLength: 0)
        beats.padding(.bottom, 3)
      }
    }
  }

  private var beats: some View {
    TimelineView(.animation(minimumInterval: 1.0 / 30, paused: still)) { _ in
      HStack(alignment: .bottom, spacing: 4) {
        ForEach(1...4, id: \.self) { i in Rectangle().fill((beat() == i ? TraceInk.beat : TraceInk.rest).color).frame(width: 8, height: i == 1 ? 8 : 5) }
      }
    }
  }
}
