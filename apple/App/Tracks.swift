// AFTERGLOW for the iPhone – the four tracks side by side: each its sound, its loop square and what its loop is doing.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

struct TrackStrip: View {
  @EnvironmentObject private var app: Afterglow
  var square: CGFloat

  var body: some View {
    HStack(spacing: 6) {
      ForEach(0..<Afterglow.tracks, id: \.self) { t in
        TrackColumn(t: t, square: square)
      }
    }
  }
}

struct TrackColumn: View {
  @EnvironmentObject private var app: Afterglow
  let t: Int
  let square: CGFloat

  var body: some View {
    let look = app.looks[t]
    let tr = app.song.tracks[t]
    let selected = app.song.selected == t
    let col = look.colour
    VStack(spacing: 5) {
      Button { app.select(t) } label: {
        VStack(alignment: .leading, spacing: 3) {
          HStack(spacing: 4) {
            Text("\(t + 1)")
              .font(.system(size: 12, weight: .heavy))
              .foregroundColor(Color.ground)
              .frame(minWidth: 20, minHeight: 20)
              .background(RoundedRectangle(cornerRadius: 6).fill(col.color))
            Spacer(minLength: 0)
            Circle().fill(tr.chords ? Color.chordPink : Color.line).frame(width: 7, height: 7)
            Circle().fill(tr.arp ? Color.arpYellow : Color.line).frame(width: 7, height: 7)
          }
          Text(look.name)
            .font(.system(size: 11, weight: .semibold))
            .foregroundColor(.ink)
            .lineLimit(2)
            .minimumScaleFactor(0.75)
            .multilineTextAlignment(.leading)
            .frame(maxWidth: .infinity, minHeight: 28, alignment: .topLeading)
        }
        .padding(5)
        .background(RoundedRectangle(cornerRadius: 9).fill(selected ? col.color.opacity(0.22) : Color.clear))
        .contentShape(Rectangle())
      }
      .buttonStyle(.plain)
      .accessibilityLabel("Track \(t + 1), \(look.name)")

      LoopSquare(t: t)
        .frame(width: square, height: square)

      Text(app.transport.info(t, selected: selected))
        .font(.system(size: 9, weight: .bold))
        .foregroundColor(.faint)
        .lineLimit(2)
        .minimumScaleFactor(0.8)
        .multilineTextAlignment(.center)
        .frame(maxWidth: .infinity, minHeight: 22, alignment: .top)
    }
    .padding(5)
    .frame(maxWidth: .infinity)
    .background(RoundedRectangle(cornerRadius: 14).fill(Color.panel))
    .overlay(RoundedRectangle(cornerRadius: 14).stroke(selected ? col.color : Color.line, lineWidth: selected ? 2 : 1))
    .shadow(color: selected ? col.color.opacity(0.25) : .clear, radius: 9)
    .opacity(tr.mute ? 0.55 : 1)
  }
}

/// A track's loop square (NOISE's clip pad, as the iPad page draws it): none, a hollow square (a plus on the track on
/// view); the count-in, a red dot pulsing with the beats to go; the first take, a red ring; a loop, a pie in the
/// track's colour going round (filled when stopped); a layer being laid, the pie with a red ring. Tap: REC for this
/// track. Held a second: its last layer off (a white ring fills to that second).
struct LoopSquare: View {
  @EnvironmentObject private var app: Afterglow
  let t: Int
  @State private var downAt: Date?

  var body: some View {
    let loop = app.transport.loops[t]
    let moving = loop.state == .armed || loop.state == .rec || loop.state == .dub || (app.transport.running && loop.bars > 0)
    TimelineView(.animation(minimumInterval: 1.0 / 60, paused: !moving && downAt == nil)) { time in
      Canvas { gc, size in
        draw(gc, size, now: time.date)
      }
    }
    .contentShape(Rectangle())
    .gesture(
      DragGesture(minimumDistance: 0)
        .onChanged { _ in
          if downAt == nil {
            downAt = Date()
            app.rec(true, track: t)
          }
        }
        .onEnded { _ in
          if downAt != nil {
            downAt = nil
            app.rec(false, track: t)
          }
        }
    )
    .accessibilityElement()
    .accessibilityLabel("Track \(t + 1) loop")
    .accessibilityValue(app.transport.info(t, selected: app.song.selected == t))
    .accessibilityHint("Tap to record, tap again to close it, hold a second to take the last layer off")
    .accessibilityAddTraits(.isButton)
  }

  private func draw(_ gc: GraphicsContext, _ size: CGSize, now: Date) {
    let snap = app.live.snap
    let x = t < snap.loops.count ? snap.loops[t] : Snap.Loop()
    let running = snap.running
    let col = app.looks[t].colour
    let w = size.width, h = size.height, cx = w / 2, cy = h / 2
    let R = min(w, h) / 2 - 5
    let pulse = 0.5 + 0.5 * sin(now.timeIntervalSinceReferenceDate * 1000 / 130)
    let box = Path(roundedRect: CGRect(x: 2, y: 2, width: w - 4, height: h - 4), cornerRadius: min(14, R * 0.25))
    let rec = Palette.rec.color

    func circle(_ r: CGFloat) -> Path {
      Path(ellipseIn: CGRect(x: cx - r, y: cy - r, width: 2 * r, height: 2 * r))
    }
    func arc(_ r: CGFloat, _ k: Double) -> Path {
      var p = Path()
      p.addArc(center: CGPoint(x: cx, y: cy), radius: r, startAngle: .degrees(-90), endAngle: .degrees(-90 + 360 * k), clockwise: false)
      return p
    }
    func label(_ s: String, _ y: CGFloat, _ size: CGFloat, _ colour: Color, heavy: Bool = true) {
      gc.draw(Text(s).font(.system(size: max(6, size), weight: heavy ? .heavy : .semibold)).foregroundColor(colour),
              at: CGPoint(x: cx, y: y), anchor: .center)
    }

    switch x.state {
    case .empty:
      gc.stroke(box, with: .color(col.darker(0.7).color), lineWidth: 2)
      if t == app.song.selected {
        let k = R * 0.28
        var plus = Path()
        plus.move(to: CGPoint(x: cx - k, y: cy))
        plus.addLine(to: CGPoint(x: cx + k, y: cy))
        plus.move(to: CGPoint(x: cx, y: cy - k))
        plus.addLine(to: CGPoint(x: cx, y: cy + k))
        gc.stroke(plus, with: .color(col.color), style: StrokeStyle(lineWidth: 3, lineCap: .round))
      }
    case .armed:
      gc.stroke(box, with: .color(rec), lineWidth: 2)
      gc.fill(circle(R * (0.42 + 0.08 * pulse)), with: .color(rec.opacity(0.55 + 0.45 * pulse)))
      label(snap.count > 0 ? "\(snap.count)" : "", cy, R * 0.55, .white)
    case .rec:
      gc.fill(box, with: .color(rec.opacity(0.12)))
      gc.stroke(box, with: .color(rec), lineWidth: 2)
      gc.stroke(circle(R * 0.72), with: .color(rec), lineWidth: 3 + 2 * pulse)
      let beat = Double(max(0, snap.beat - 1)) / 4
      gc.stroke(arc(R * 0.72, beat + 0.25), with: .color(rec), style: StrokeStyle(lineWidth: 5, lineCap: .round))
      label("\(snap.target > 0 ? snap.target : snap.bar)", cy - R * 0.06, R * 0.5, .white)
      label(snap.target > 0 ? "CLOSES" : "REC", cy + R * 0.34, R * 0.2, Palette.recSoft.color)
    case .play, .dub:
      let dub = x.state == .dub
      gc.fill(box, with: .color(running ? Color.white.opacity(0.04) : col.color.opacity(0.55)))
      gc.stroke(box, with: .color(dub ? rec : col.color), lineWidth: dub ? 3 + 2 * pulse : 2)
      if running {                                       // the pie: how far round
        let r = R * 0.74
        gc.fill(circle(r), with: .color(col.darker(0.35).color))
        var pie = arc(r, x.pos)
        pie.addLine(to: CGPoint(x: cx, y: cy))
        pie.closeSubpath()
        gc.fill(pie, with: .color(col.color))
      }
      let ink = running ? Color.white : Palette.ground.color
      label("\(x.bars)", cy - R * 0.05, R * 0.5, ink)
      let n = min(8, x.layers + (dub ? 1 : 0)), gap = R * 0.16
      for i in 0..<n {                                   // a dot a layer
        let dx = cx + (CGFloat(i) - CGFloat(n - 1) / 2) * gap, rr = R * 0.045
        let dot = Path(ellipseIn: CGRect(x: dx - rr, y: cy + R * 0.42 - rr, width: 2 * rr, height: 2 * rr))
        gc.fill(dot, with: .color(dub && i == n - 1 ? rec : ink))
      }
    }
    // REC held on a loop (nothing being laid): a white ring fills to the second it takes to take the last layer off
    if let d = downAt, x.bars > 0, snap.recording < 0 || snap.recording == t {
      let k = min(1, now.timeIntervalSince(d))
      if k > 0.2 && k < 1 {
        gc.stroke(arc(R * 0.9, k), with: .color(.white), style: StrokeStyle(lineWidth: 4, lineCap: .round))
      }
    }
  }
}
