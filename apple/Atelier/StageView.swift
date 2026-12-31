// ATELIER for the iPad – the stage: four players on a floor that lights up under whoever sounds, their names, and before
// them the three seats: a pad, the keys, a pad.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Tap a player and it stands in front; drag it sideways between the ears, towards you louder; hold it and it is silent.
// A tap on its name brings the sounds.

import SwiftUI
import GlowKit

struct StagePageView: View {
  @EnvironmentObject private var desk: StageDesk
  let layout: StageLayout

  var body: some View {
    VStack(spacing: 0) {
      Players(layout: layout)
      if layout.wide { across } else { upright }
      Spacer(minLength: 0)
    }
    .padding(.horizontal, layout.margin)
  }

  private var across: some View {
    HStack(alignment: .top, spacing: StageLayout.gap) {
      seat(.left, layout.pad, layout.pad)
      seat(.keys, layout.keysWidth, layout.keysHeight)
      seat(.right, layout.pad, layout.pad)
    }
  }

  private var upright: some View {
    VStack(spacing: 0) {
      HStack(alignment: .top, spacing: 0) {
        Spacer(minLength: 0)
        seat(.left, layout.pad, layout.pad)
        Spacer(minLength: StageLayout.gap)
        seat(.right, layout.pad, layout.pad)
        Spacer(minLength: 0)
      }
      seat(.keys, layout.keysWidth, layout.keysHeight)
    }
  }

  private func seat(_ s: GlowStage.Seat, _ w: Double, _ h: Double) -> some View {
    VStack(spacing: 0) {
      SeatLabel(seat: s, width: w)
      Group { if s == .keys { KeySeat(width: w) } else { PadSeat(seat: s) } }.frame(width: w, height: h)
    }
    .frame(width: w)
  }
}

/// The players, and their names under them.
private struct Players: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let layout: StageLayout

  var body: some View {
    let w = layout.width - 2 * layout.margin, plan = StagePlan(width: w, height: layout.art), back = plan.place(3, level: 1, pan: 0)
    ZStack(alignment: .topLeading) {
      StageHost().frame(width: w, height: layout.art)
      ForEach(0..<3, id: \.self) { t in
        name(t, large: true).frame(width: w * 0.32, height: StageLayout.names).position(x: plan.middle(t), y: layout.art + StageLayout.names / 2)
      }
      name(3, large: false).frame(width: max(96, w * 0.13), height: 44).position(x: plan.middle(3), y: back.y + back.radius + 26)
    }
    .frame(width: w, height: layout.art + StageLayout.names)
  }

  private func name(_ t: Int, large: Bool) -> some View {
    let on = desk.front == t, laying = model.picture.recording == t, ink = Ink.track(t)
    return Moving(moves: desk.moves) { Button {
      desk.step(to: t)
      desk.panel = .sounds
    } label: {
      VStack(spacing: large ? 1 : 0) {
        HStack(alignment: .firstTextBaseline, spacing: 6) {
          Text(desk.names[t]).font(.look(large ? (layout.width < 900 ? 24 : 31) : layout.width < 900 ? 15 : 16, .title)).tracking(large ? -0.5 : 0)
            .foregroundColor((on ? Ink.cream : Ink.quiet).color).lineLimit(1).minimumScaleFactor(0.55)
          // (upright there is no room for it between the keys' ring and the right pad's)
          if large || layout.width >= 900 { Image(systemName: "chevron.down").font(.system(size: large ? 13 : 9, weight: .bold)).foregroundColor((on ? ink.say : Ink.dim).color) }
        }
        Text(desk.states[t]).font(.look(large ? (layout.width < 900 ? 15 : 19) : 14)).foregroundColor((laying ? Ink.redWord : on ? ink.high : ink.high.mix(Ink.dim, 0.45)).color)
          .lineLimit(1).minimumScaleFactor(0.7)
      }
      .frame(maxWidth: .infinity, maxHeight: .infinity)
      .contentShape(Rectangle())
    }
    .buttonStyle(Dims())
    .accessibilityLabel("\(Seats.name(t)): \(desk.names[t]). \(desk.states[t]). \(mix(t))")
    .accessibilityHint("Opens the sounds")
    .accessibilityAction(named: desk.strip(t)?.muted ?? false ? "Unmute" : "Mute") { model.setMuted(!(desk.strip(t)?.muted ?? false), track: t) }
    .accessibilityAdjustableAction { d in
      let level = Double(desk.strip(t)?.level ?? 0.8)
      model.setLevel(min(1, max(0, level + (d == .increment ? 0.05 : -0.05))), track: t)
    } }
  }

  private func mix(_ t: Int) -> String { desk.strip(t).map { StagePlan.said(level: Double($0.level), pan: Double($0.pan)) } ?? "" }
}

private struct StageHost: UIViewRepresentable {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk

  func makeUIView(context: Context) -> StageSurface {
    let v = StageSurface()
    v.band = desk.band
    v.players = { [weak model] in (model?.picture.strips ?? []).map { StageSurface.Player(level: Double($0.level), pan: Double($0.pan)) } }
    v.tapped = { [weak desk] t in desk?.step(to: t) }
    v.held = { [weak desk, weak model] t in
      desk?.step(to: t)
      model?.setMuted(!(desk?.strip(t)?.muted ?? false), track: t)
    }
    // (a finger that mixes goes on with the sound it began with, when the player goes to its other one)
    var held: Bool?
    v.mixed = { [weak desk, weak model] t, level, pan, done in
      desk?.step(to: t)
      let second = held ?? model?.stage?.isUp(t) ?? false
      held = done ? nil : second
      model?.setLevel(level, track: t, second: second)
      model?.setPan(pan, track: t, second: second)
    }
    desk.shows(v)
    return v
  }

  func updateUIView(_ v: StageSurface, context: Context) { v.wake() }
}
