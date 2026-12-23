// The look of both apps – buttons SwiftUI has not: one that is held, one that repeats while it is held, one that means one
// thing for a tap and another when it is held, and places that many fingers hold at once.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import UIKit

/// A button that says when it goes down and when it comes up (Record, a note to try): the engine times the hold itself.
/// A touch that iOS takes away (a call, a swipe home) comes up too: SwiftUI then ends no gesture, it only forgets its state.
struct HoldButton<Label: View>: View {
  let changed: (Bool) -> Void
  @ViewBuilder let label: (Bool) -> Label
  @State private var down = false
  @GestureState private var touching = false

  var body: some View {
    label(down)
      .contentShape(Rectangle())
      .gesture(
        DragGesture(minimumDistance: 0)
          .updating($touching) { _, state, _ in state = true }
          .onChanged { _ in
            if !down {
              down = true
              changed(true)
            }
          }
          .onEnded { _ in up() }
      )
      .onChange(of: touching) { _, now in if !now { up() } }
      .onDisappear { up() }
  }

  private func up() {
    guard down else { return }
    down = false
    changed(false)
  }
}

/// A button that acts once when touched, then again and again while it is held (the tempo).
struct RepeatButton<Label: View>: View {
  let once: () -> Void
  let again: () -> Void
  @ViewBuilder let label: () -> Label
  @State private var timer: Timer?
  @GestureState private var touching = false

  var body: some View {
    label()
      .contentShape(Rectangle())
      .gesture(
        DragGesture(minimumDistance: 0)
          .updating($touching) { _, state, _ in state = true }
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
      .onChange(of: touching) { _, now in if !now { stop() } }
      .onDisappear { stop() }
  }

  private func stop() {
    timer?.invalidate()
    timer = nil
  }
}

/// A button with two meanings: a tap opens what it names, half a second on it switches that on or off.
struct TapOrHold<Label: View>: View {
  let tap: () -> Void
  let hold: () -> Void
  @ViewBuilder let label: (Bool) -> Label
  @Environment(\.isEnabled) private var enabled
  @State private var waits: DispatchWorkItem?
  @State private var down = false
  @State private var held = 0
  @GestureState private var touching = false

  var body: some View {
    label(down)
      .contentShape(Rectangle())
      .gesture(
        DragGesture(minimumDistance: 0)
          .updating($touching) { _, state, _ in state = true }
          .onChanged { v in
            if hypot(v.translation.width, v.translation.height) > 24 { return leave() }
            guard !down, waits == nil, enabled else { return }
            down = true
            let w = DispatchWorkItem {
              guard down else { return }
              down = false
              held += 1
              hold()
            }
            waits = w
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.5, execute: w)
          }
          .onEnded { _ in
            let was = down
            up()
            if was { tap() }
          },
        including: enabled ? .all : .none
      )
      // (a touch that iOS takes away ends no gesture)
      .onChange(of: touching) { _, now in if !now { up() } }
      .sensoryFeedback(.impact, trigger: held)
      .accessibilityElement(children: .combine)
      .accessibilityAddTraits(.isButton)
      .accessibilityAction { tap() }
  }

  /// The finger went off it: it means neither, until the next touch.
  private func leave() {
    waits?.cancel()
    down = false
  }
  private func up() {
    waits?.cancel()
    waits = nil
    down = false
  }
}

/// Fingers on a picture of many places (the wheel of chords): each finger holds the place nearest to it until it lifts.
struct NearestTouch: UIViewRepresentable {
  /// The place under a point of the view, if any.
  let pick: (CGPoint, CGSize) -> Int?
  /// A place goes down or comes up.
  let changed: (Int, Bool) -> Void

  func makeUIView(context: Context) -> NearestView {
    let v = NearestView()
    v.isMultipleTouchEnabled = true
    v.backgroundColor = .clear
    v.isAccessibilityElement = false
    return v
  }

  func updateUIView(_ v: NearestView, context: Context) {
    v.pick = pick
    v.changed = changed
  }

  static func dismantleUIView(_ v: NearestView, coordinator: ()) { v.releaseAll() }
}

final class NearestView: UIView {
  var pick: (CGPoint, CGSize) -> Int? = { _, _ in nil }
  var changed: (Int, Bool) -> Void = { _, _ in }
  private var held: [ObjectIdentifier: Int] = [:]

  override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
    for t in touches {
      guard let place = pick(t.location(in: self), bounds.size), !held.values.contains(place) else { continue }
      held[ObjectIdentifier(t)] = place
      changed(place, true)
    }
  }
  override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { up(touches) }
  override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { up(touches) }
  override func willMove(toWindow window: UIWindow?) {
    if window == nil { releaseAll() }
    super.willMove(toWindow: window)
  }

  private func up(_ touches: Set<UITouch>) {
    for t in touches { if let place = held.removeValue(forKey: ObjectIdentifier(t)) { changed(place, false) } }
  }
  func releaseAll() {
    let all = held.values
    held = [:]
    for place in all { changed(place, false) }
  }
}
