// ATELIER for the iPad – a player's two sounds (GlowStage.Second): which of them the fingers play, and the way to a second one.
// A tap on a Lightpad's side button goes from one to the other too.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

/// The two places, over the sounds that go into them: the one that is lit gets the sound that is picked next.
struct TwoPlaces: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let track: Int

  /// A pad: an empty second place is the chord pad's there, and a tap on its side button opens it.
  private var pad: Bool { track != GlowStage.Seat.keys.rawValue && GlowStage.Seat(rawValue: track) != nil }

  var body: some View {
    let s = desk.strip(track), at = s?.atSecond ?? false, has = s?.hasSecond ?? false, ink = Ink.track(track)
    HStack(spacing: 6) {
      Button { desk.flip(track, toSecond: false) } label: { Text("1") }
        .buttonStyle(Chip(on: !at, fill: ink.button, size: 16, wide: false, round: 16, padding: 16)).fixedSize()
        .accessibilityLabel("First sound")
        .accessibilityAddTraits(at ? [] : .isSelected)
      Button { desk.flip(track, toSecond: true) } label: {
        HStack(spacing: 5) {
          Text("2")
          if !has { Image(systemName: "plus").font(.system(size: 12, weight: .bold)) }
        }
      }
      .buttonStyle(Chip(on: at, fill: ink.button, size: 16, wide: false, round: 16, padding: 16)).fixedSize()
      .accessibilityLabel(has ? "Second sound" : "Add a second sound")
      .accessibilityAddTraits(at ? .isSelected : [])
      if at && has {
        Button { model.takeOutSecond(track: track) } label: {
          Image(systemName: "minus.circle").font(.system(size: 18, weight: .semibold)).foregroundColor(Ink.quiet.color).frame(width: 44, height: 44).contentShape(Rectangle())
        }
        .buttonStyle(Dims())
        .accessibilityLabel("Take the second sound out")
      } else if !has && model.canPutBack(track) {
        Button {
          model.putBackSecond(track: track)
          desk.flip(track, toSecond: true)
        } label: { Label("Put it back", systemImage: "arrow.uturn.backward") }
          .buttonStyle(Chip(fill: ink.button, size: 15, wide: false, round: 16, padding: 14)).fixedSize()
          .accessibilityLabel("Put the second sound back")
      } else if at { Text(pad ? "The chord pad, until you pick a sound" : "Pick its second sound").font(.look(15, .medium)).foregroundColor(ink.say.color).lineLimit(1).minimumScaleFactor(0.7) }
    }
  }
}

/// Over a seat: which of its two sounds is up. A tap goes to the other one.
struct FlipButton: View {
  @EnvironmentObject private var desk: StageDesk
  let track: Int

  var body: some View {
    // (a second sound that is on its way, or whose pack is gone, is not up yet: the first plays meanwhile)
    let s = desk.strip(track), at = s?.atSecond ?? false, up = s?.second ?? false, ink = Ink.track(track)
    Button { desk.flip(track) } label: {
      HStack(spacing: 3) {
        Text("1").foregroundColor((at ? Ink.dim : ink.hot).color)
        Text(at && !up ? "2…" : "2").foregroundColor((up ? ink.hot : at ? ink.say : Ink.dim).color)
      }
      .font(.look(16)).frame(width: 40, height: StageLayout.label).contentShape(Rectangle())
    }
    .buttonStyle(Dims())
    .accessibilityLabel(at && !up ? "Second sound, not there yet. To the first" : up ? "Second sound. To the first" : "First sound. To the second")
  }
}
