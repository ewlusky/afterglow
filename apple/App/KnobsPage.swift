// AFTERGLOW for the iPhone – all the knobs of the sound in front, page by page: a synth's as its maker sorted them, then those every
// sound has. With pads under them to hear what a knob does while it is turned.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

struct KnobsPage: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  @Environment(\.dismiss) private var dismiss
  @State private var page = 0
  /// The knob that is being turned.
  @State private var hot = ""

  var body: some View {
    let t = app.song.selected, ink = Ink.track(t), pages = app.knobs(t), at = min(page, max(0, pages.count - 1))
    VStack(spacing: 0) {
      HStack(spacing: 8) {
        VStack(alignment: .leading, spacing: 0) {
          Text(Said.name(app.looks[t].name)).font(.look(28, .title)).tracking(-0.4).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.6)
          Text(app.synth(t)?.name ?? "Every knob, and the pads to hear it").font(.look(15, .medium)).foregroundColor(ink.say.color).lineLimit(1)
        }
        Spacer(minLength: 0)
        Button { dismiss() } label: {
          Image(systemName: "xmark").font(.system(size: 18, weight: .semibold)).foregroundColor(Ink.cream.color).frame(width: 44, height: 44)
        }
        .buttonStyle(Dims())
        .accessibilityLabel("Close the knobs")
      }
      .padding(.leading, 20).padding(.trailing, 12).padding(.bottom, 8)
      if pages.count > 1 {
        // (side by side as wide as there is room; a synth's and every sound's together are pushed along)
        ScrollView(.horizontal, showsIndicators: false) {
          HStack(spacing: 8) {
            ForEach(pages.indices, id: \.self) { n in
              Button { page = n } label: { Text(pages[n].name) }
                .buttonStyle(Chip(on: n == at, height: 44, size: 16, wide: false, round: 22, padding: 20))
                .fixedSize()
                .accessibilityAddTraits(n == at ? .isSelected : [])
            }
          }
          .padding(.horizontal, 16)
        }
      }
      // (it scrolls only where the knobs do not fit: a finger that turns one moves nothing else)
      ScrollView {
        LazyVGrid(columns: [GridItem(.adaptive(minimum: 104, maximum: 150), spacing: 8)], spacing: 14) {
          ForEach(pages.indices.contains(at) ? pages[at].knobs : [], id: \.key) { k in
            DotKnob(label: k.name, value: k.at, ink: ink, reset: k.made, hot: hot == k.key, says: k.says) { app.turn(t, k.key, to: $0) } held: { down in
              if down { hot = k.key } else if hot == k.key { hot = "" }
            }
          }
        }
        .padding(.horizontal, 12)
        .padding(.top, 16)
      }
      .scrollIndicators(.hidden)
      .scrollBounceBehavior(.basedOnSize)
      VStack(spacing: 10) {
        TryPads(notes: desk.tryNotes(), ink: ink) { desk.tries($0, finger: $1, on: $2) }.frame(height: 64)
        HStack(spacing: 8) {
          Button { desk.phrase() } label: { Text(app.transport.phrase ? "Stop" : "Hear it") }
            .buttonStyle(Chip(on: app.transport.phrase, fill: ink.button, lit: ink.high, height: 52, size: 17, round: 26))
            .disabled(app.transport.recording >= 0)
            .accessibilityHint("Plays a phrase on this sound")
          Button { app.straighten(t) } label: { Text("Back to how it was made").lineLimit(1).minimumScaleFactor(0.7) }
            .buttonStyle(Chip(fill: ink.button, height: 52, size: 17, round: 26))
            .disabled(!pages.contains { $0.knobs.contains { $0.moved } })
        }
      }
      .padding(.horizontal, 16)
      .padding(.top, 14)
      .padding(.bottom, 8)
      .background(UnevenRoundedRectangle(topLeadingRadius: 24, topTrailingRadius: 24, style: .continuous).fill(ink.panel.color).ignoresSafeArea(edges: .bottom))
    }
    .background(Ink.ground.color.ignoresSafeArea())
    .dynamicTypeSize(...DynamicTypeSize.xLarge)
    .preferredColorScheme(.dark)
    // (a Lightpad's side button takes the next instrument, also while this is open)
    .onChange(of: app.song.selected) { _, _ in page = 0 }
    .onDisappear { desk.stopTrying() }
  }
}
