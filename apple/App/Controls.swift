// AFTERGLOW for the iPhone – the buttons every screen uses: a switch that lights, a button that is held, one that
// repeats while held.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

/// A button in AFTERGLOW's way: dark, a thin edge, lit in `tint` when on.
struct Pill: ButtonStyle {
  var on = false
  var tint: Color = .switchOn
  var height: CGFloat = 44
  var size: CGFloat = 13

  func makeBody(configuration: Configuration) -> some View {
    configuration.label
      .font(.system(size: size, weight: .bold))
      .lineLimit(1)
      .minimumScaleFactor(0.7)
      .foregroundColor(on ? Color.ground : Color.ink)
      .padding(.horizontal, 8)
      .frame(maxWidth: .infinity, minHeight: height, maxHeight: height)
      .background(RoundedRectangle(cornerRadius: 12).fill(on ? tint : Color.panel))
      .overlay(RoundedRectangle(cornerRadius: 12).stroke(on ? tint : Color.line, lineWidth: 1))
      .opacity(configuration.isPressed ? 0.7 : 1)
      .contentShape(Rectangle())
  }
}

/// A button that says when it goes down and when it comes up (REC, SUSTAIN): the engine times the hold itself.
struct HoldButton<Label: View>: View {
  let changed: (Bool) -> Void
  @ViewBuilder let label: (Bool) -> Label
  @State private var down = false

  var body: some View {
    label(down)
      .contentShape(Rectangle())
      .gesture(
        DragGesture(minimumDistance: 0)
          .onChanged { _ in
            if !down {
              down = true
              changed(true)
            }
          }
          .onEnded { _ in
            if down {
              down = false
              changed(false)
            }
          }
      )
      .onDisappear {
        if down {
          down = false
          changed(false)
        }
      }
  }
}

/// A button that acts once when touched, then again and again while it is held (the tempo).
struct RepeatButton<Label: View>: View {
  let once: () -> Void
  let again: () -> Void
  @ViewBuilder let label: () -> Label
  @State private var timer: Timer?

  var body: some View {
    label()
      .contentShape(Rectangle())
      .gesture(
        DragGesture(minimumDistance: 0)
          .onChanged { _ in
            guard timer == nil else { return }
            once()
            let t = Timer(timeInterval: 0.45, repeats: false) { _ in
              let r = Timer(timeInterval: 0.18, repeats: true) { _ in again() }
              RunLoop.main.add(r, forMode: .common)
              timer = r
            }
            RunLoop.main.add(t, forMode: .common)
            timer = t
          }
          .onEnded { _ in stop() }
      )
      .onDisappear { stop() }
  }

  private func stop() {
    timer?.invalidate()
    timer = nil
  }
}

/// A plain box drawn like a button (for what a HoldButton or RepeatButton shows).
struct PillFace: View {
  let text: String
  var on = false
  var tint: Color = .switchOn
  var height: CGFloat = 44
  var size: CGFloat = 13

  var body: some View {
    Text(text)
      .font(.system(size: size, weight: .bold))
      .lineLimit(1)
      .minimumScaleFactor(0.7)
      .foregroundColor(on ? Color.ground : Color.ink)
      .padding(.horizontal, 8)
      .frame(maxWidth: .infinity, minHeight: height, maxHeight: height)
      .background(RoundedRectangle(cornerRadius: 12).fill(on ? tint : Color.panel))
      .overlay(RoundedRectangle(cornerRadius: 12).stroke(on ? tint : Color.line, lineWidth: 1))
  }
}
