// AFTERGLOW for the iPhone – two buttons SwiftUI has not: one that is held, and one that repeats while it is held.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

/// A button that says when it goes down and when it comes up (Record, a note to try): the engine times the hold itself.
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
