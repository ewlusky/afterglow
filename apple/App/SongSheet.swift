// AFTERGLOW for the iPhone – the song: its key and scale, its speed, how loud it is.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

struct SongSheet: View {
  @EnvironmentObject private var app: Afterglow
  @Environment(\.dismiss) private var dismiss
  @State private var taps: [Date] = []

  var body: some View {
    let song = app.song
    ScrollView {
      VStack(alignment: .leading, spacing: 12) {
        HStack {
          Text(TopBar.key(app)).font(.look(28, .title)).tracking(-0.4).foregroundColor(Ink.cream.color)
          Spacer()
          Button { dismiss() } label: { Image(systemName: "xmark").font(.system(size: 18, weight: .semibold)).foregroundColor(Ink.cream.color).frame(width: 44, height: 44) }
            .buttonStyle(Dims())
            .accessibilityLabel("Close")
        }

        heading("Home note")
        LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 6), count: 6), spacing: 6) {
          ForEach(0..<12, id: \.self) { k in
            Button { app.setKey(k) } label: { Text(Said.key(app.keyNames[k])) }
              .buttonStyle(Chip(on: song.key == k, size: 17, padding: 2))
              .accessibilityAddTraits(song.key == k ? .isSelected : [])
          }
        }

        heading("Scale")
        LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 6), count: 3), spacing: 6) {
          ForEach(app.scaleMenu, id: \.self) { s in
            Button { app.setScale(s) } label: { Text(Said.scale(app.scaleNames[s])) }
              .buttonStyle(Chip(on: song.scale == s, size: 14.5, padding: 6))
              .accessibilityAddTraits(song.scale == s ? .isSelected : [])
          }
        }
        toggle("Only the scale’s notes on the pads", song.hide) { app.toggleHide() }

        heading("Speed")
        HStack(spacing: 6) {
          RepeatButton(once: { app.setTempo(app.song.tempo - 1) }, again: { app.setTempo(app.song.tempo - 5) }) { stepper("minus") }
            .accessibilityLabel("Slower")
          HStack(alignment: .firstTextBaseline, spacing: 5) {
            Text("\(song.tempo)").font(.look(26, .title).monospacedDigit()).foregroundColor(Ink.cream.color)
            Text("bpm").font(.look(15, .medium)).foregroundColor(Ink.quiet.color)
          }
          .frame(maxWidth: .infinity)
          .accessibilityElement(children: .combine)
          RepeatButton(once: { app.setTempo(app.song.tempo + 1) }, again: { app.setTempo(app.song.tempo + 5) }) { stepper("plus") }
            .accessibilityLabel("Faster")
          Button(action: tap) { Text("Tap the beat") }.buttonStyle(Chip(padding: 8)).frame(width: 128)
        }

        heading("Whole mix")
        DotFader(label: "The whole mix", value: song.volume, ink: .bone, reset: 0.8, steps: 17) { app.setVolume($0) }.frame(height: 44)

        heading("To try")
        toggle("Smoother room", app.smoothRoom) { app.smoothRoom.toggle() }
        Text("The echo of the room starts denser. Play a short sound with it on and off, and tell us which you like.")
          .font(.look(14, .medium)).foregroundColor(Ink.dim.color)
      }
      .padding(.horizontal, 20)
      .padding(.top, 18)
      .padding(.bottom, 30)
    }
    .scrollIndicators(.hidden)
    .background(Ink.board.color.ignoresSafeArea())
    .dynamicTypeSize(...DynamicTypeSize.xxLarge)
    .preferredColorScheme(.dark)
  }

  private func heading(_ s: String) -> some View {
    Text(s).font(.look(17)).foregroundColor(Ink.cream.color).padding(.top, 8).accessibilityAddTraits(.isHeader)
  }

  private func stepper(_ icon: String) -> some View {
    Image(systemName: icon).font(.system(size: 17, weight: .bold)).foregroundColor(Ink.cream.color).frame(width: 52, height: 44)
      .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Ink.raised.color))
  }

  private func toggle(_ words: String, _ on: Bool, _ act: @escaping () -> Void) -> some View {
    Toggle(isOn: Binding(get: { on }, set: { _ in act() })) { Text(words).font(.look(16, .medium)).foregroundColor(Ink.cream.color) }
      .tint(Ink.sun.main.color)
      .frame(minHeight: 44)
  }

  /// Taps in time set the speed: the mean of the last few gaps.
  private func tap() {
    let now = Date()
    if let last = taps.last, now.timeIntervalSince(last) > 2 { taps = [] }
    taps.append(now)
    if taps.count > 6 { taps.removeFirst() }
    if taps.count >= 3, let first = taps.first {
      app.setTempo(Int((60 * Double(taps.count - 1) / now.timeIntervalSince(first)).rounded()))
    }
  }
}
