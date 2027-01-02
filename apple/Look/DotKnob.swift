// The look of both apps – a knob of dots: they grow along its way, a cream one where it stands, its value in the middle.
// It is turned by dragging: up or to the right is more. Two quick taps put it back.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

struct DotKnob: View {
  let label: String
  /// What it does, in a few words.
  var note = ""
  let value: Double
  let ink: Ink
  var reset: Double?
  /// It is the one that is being turned: what it adds is white.
  var hot = false
  /// Its value in words of its own, and the colour of all its words.
  var says: String?
  var words = Ink.cream
  let set: (Double) -> Void
  /// The finger came or went.
  var held: (Bool) -> Void = { _ in }

  @State private var from: Double?
  @State private var lastDown = Date.distantPast
  @Environment(\.fewWords) private var few
  @Environment(\.touchedControl) private var touched
  @GestureState private var touching = false
  private static let steps = 17, travel = 220.0

  var body: some View {
    VStack(spacing: 1) {
      Canvas { gc, size in draw(gc, size) }
        .frame(width: 104, height: 92)
        .overlay {
          if few {
            TraceSign(plot: TracePlot.of(label), at: value, ink: hot ? .white : words).frame(width: 40, height: 26).offset(y: 2)
          } else { Text(says ?? "\(Int((value * 100).rounded()))").font(.look(says == nil ? 23 : 19, .title).monospacedDigit()).foregroundColor(hot ? .white : words.color)
            .lineLimit(1).minimumScaleFactor(0.55).frame(maxWidth: 58).offset(y: 2) }
        }
      // (a name goes where the drawing says it; the readout has it as soon as a finger comes)
      if !few || TracePlot.known(label) == nil { Text(label).font(.look(17, hot ? .title : .strong)).foregroundColor(hot ? .white : words.color).lineLimit(1).minimumScaleFactor(0.7) }
      if !note.isEmpty, !few { Text(note).font(.look(13.5, .medium)).foregroundColor(ink.say.color).lineLimit(1).minimumScaleFactor(0.8) }
    }
    .contentShape(Rectangle())
    .gesture(
      DragGesture(minimumDistance: 0)
        .updating($touching) { _, state, _ in state = true }
        .onChanged { v in turn(v) }
        .onEnded { _ in up() }
    )
    // (a touch that iOS takes away ends no gesture)
    .onChange(of: touching) { _, now in if !now { up() } }
    .accessibilityElement()
    .accessibilityLabel(note.isEmpty ? label : "\(label), \(note)")
    .accessibilityValue(says ?? "\(Int((value * 100).rounded())) percent")
    .accessibilityAdjustableAction { d in set(min(1, max(0, value + (d == .increment ? 0.05 : -0.05)))) }
  }

  private func up() {
    guard from != nil else { return }
    from = nil
    held(false)
  }

  private func turn(_ v: DragGesture.Value) {
    if from == nil {
      held(true)
      touched(label, value, says)
      let now = Date()
      if let reset = reset, now.timeIntervalSince(lastDown) < 0.3 {
        lastDown = .distantPast
        from = .nan                                    // (the second tap: it stays there until the finger lifts)
        set(reset)
        return
      }
      lastDown = now
      from = value
    }
    guard let start = from, !start.isNaN else { return }
    let way = Double(v.translation.width) - Double(v.translation.height)
    guard abs(way) > 2 else { return }
    set(min(1, max(0, start + way / DotKnob.travel)))
  }

  private func draw(_ gc: GraphicsContext, _ size: CGSize) {
    let n = DotKnob.steps, r = 38.0, cx = Double(size.width) / 2, cy = Double(size.height) / 2 + 2, k = Int((value * Double(n - 1)).rounded())
    func dot(_ i: Int, _ more: Double, _ c: RGB) {
      let u = Double(i) / Double(n - 1), a = (-140 + 280 * u) * .pi / 180, q = 1.6 + 3 * u + more
      gc.fill(Path(ellipseIn: CGRect(x: cx + r * sin(a) - q, y: cy - r * cos(a) - q, width: 2 * q, height: 2 * q)), with: .color(c.color))
    }
    for i in 0..<n { dot(i, 0, i > k ? ink.panel.mix(ink.rest, 0.5) : hot ? .white : ink.main) }
    dot(k, 2.6, words)
  }
}
