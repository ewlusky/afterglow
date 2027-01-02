// AFTERGLOW for the iPhone – how long the next loop gets, over the buttons that make one; and under that the bars of the
// loop in front, filling as they go by.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

struct LengthRow: View {
  @EnvironmentObject private var app: Afterglow
  static let high: CGFloat = 53
  /// The ground that is seen between the panel above and the choices. (A finger there means them too.)
  fileprivate static let air: CGFloat = 9

  var body: some View {
    let tp = app.transport, t = app.song.selected, ink = Ink.track(t), first = app.live.snap.firstBars
    let laid = tp.recState == .rec ? tp.bar : 0
    let asked = LoopLength.open(app.song.length, first: first, laid: 0) ? app.song.length : 0
    HStack(spacing: 5) {
      Text("Bars").font(.look(14)).foregroundColor(Ink.quiet.color).fixedSize().padding(.trailing, 3).padding(.top, LengthRow.air).padding(.bottom, LengthRow.meter).accessibilityHidden(true)
      ForEach(LoopLength.all, id: \.self) { n in
        let on = n == asked
        Button { app.setLength(n) } label: { Text(LoopLength.word(n)).monospacedDigit() }
          .buttonStyle(Length(on: on, lit: laid > 0 ? Ink.redWord : ink.high))
          .disabled(!LoopLength.open(n, first: first, laid: laid))
          .accessibilityLabel(LoopLength.says(n))
          .accessibilityHint(n == 0 ? "You close it with Loop it" : "It closes by itself")
          .accessibilityAddTraits(on ? .isSelected : [])
      }
    }
    .frame(height: LengthRow.high)
    .overlay(alignment: .bottom) { BarMeter(t: t, ink: ink, asked: asked).frame(height: 5).allowsHitTesting(false) }
  }
  /// What the bars under the choices take of the height.
  fileprivate static let meter: CGFloat = 9
}

/// One length: as high to the finger as any button, lower to the eye.
private struct Length: ButtonStyle {
  let on: Bool
  let lit: RGB
  @Environment(\.isEnabled) private var enabled
  func makeBody(configuration: Configuration) -> some View {
    configuration.label
      .font(.look(15.5))
      .lineLimit(1)
      .minimumScaleFactor(0.7)
      .foregroundColor((on ? Ink.onLight : Ink.cream).color)
      .frame(maxWidth: .infinity)
      .frame(height: LengthRow.high - LengthRow.air - LengthRow.meter)
      .background(RoundedRectangle(cornerRadius: 11, style: .continuous).fill((on ? lit : Ink.raised).color))
      .padding(.top, LengthRow.air)
      .padding(.bottom, LengthRow.meter)
      .opacity(!enabled ? 0.42 : configuration.isPressed ? 0.7 : 1)
      .contentShape(Rectangle())
  }
}

/// A piece for each bar: the loop's that the instrument in front plays, or the take's that is being recorded.
private struct BarMeter: View {
  @EnvironmentObject private var app: Afterglow
  let t: Int
  let ink: Ink
  let asked: Int

  var body: some View {
    let live = app.live, moves = app.transport.running
    TimelineView(.animation(minimumInterval: 1.0 / 30, paused: !moves)) { _ in
      let s = live.snap, m = LoopLength.meter(s.loops[t], s, lays: s.recording == t, asked: asked)
      Canvas { gc, size in
        guard m.bars > 0 else { return }
        let n = CGFloat(m.bars), gap: CGFloat = m.bars > 8 ? 3 : 5, w = (size.width - gap * (n - 1)) / n
        for i in 0..<m.bars {
          let r = CGRect(x: CGFloat(i) * (w + gap), y: 0, width: w, height: size.height), c = m.records ? Ink.red : ink.main
          let past = m.records && i < m.at
          gc.fill(Path(roundedRect: r, cornerRadius: size.height / 2), with: .color((past ? c : Ink.edge).color))
          if i == m.at {
            let on = CGRect(x: r.minX, y: 0, width: max(size.height, w * CGFloat(min(1, max(0, m.part)))), height: size.height)
            gc.fill(Path(roundedRect: on, cornerRadius: size.height / 2), with: .color((m.records ? Ink.redWord : ink.high).color))
          }
        }
      }
    }
    .accessibilityHidden(true)
  }
}
