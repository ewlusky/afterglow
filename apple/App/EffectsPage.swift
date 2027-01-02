// AFTERGLOW for the iPhone – the four effects, each on the whole mix or on one instrument, where the pads were: each a tab, and the one in front a
// square to move a finger in. Across is one knob, up another; it is on while the finger is there, or for as long as it is
// left on. White is what it adds to the instrument in front, measured.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

enum Mix {
  /// The panel of what belongs to the whole mix, and a button on it.
  static let panel = RGB(0x28232D)
  static let button = RGB(0x403A47)
}

/// The words under an effect's face: a tap brings it to the front, half a second on it leaves it on, or no more.
struct EffectTab: View {
  @EnvironmentObject private var desk: Desk
  let i: Int
  let disc: CGFloat

  var body: some View {
    let front = desk.card == i, left = desk.extras.cards[i].stays, on = left || desk.touched.contains(i), name = desk.effect(i)
    TapOrHold(tap: { desk.card = i }, hold: { desk.leave(card: i, on: !left) }) { _ in
      VStack(spacing: 1) {
        Text(name).font(.look(14)).foregroundColor((front ? Ink.cream : Ink.quiet).color)
        Text(desk.touched.contains(i) ? "On" : left ? "Left on" : "Off").font(.look(15, on ? .strong : .medium)).foregroundColor((on ? .white : Ink.dim).color)
      }
      .lineLimit(1)
      .minimumScaleFactor(0.7)
      .padding(.horizontal, 4)
      .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
      .padding(.top, disc + 11)
    }
    .accessibilityAddTraits(front ? .isSelected : [])
    .accessibilityAction(named: left ? "Leave it off" : "Leave it on") { desk.leave(card: i, on: !left) }
  }
}

/// The effect's name (a tap: every effect), and those beside it.
struct EffectsHead: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk

  var body: some View {
    let i = desk.card
    HStack(spacing: 4) {
      Steady(key: [i, desk.extras.cards[i].kind, app.engine == nil ? 0 : 1]) {
        Menu {
          if let engine = app.engine {
            ForEach(0..<Effects.count, id: \.self) { k in
              Way(words: "\(Said.name(Effects.name(k, engine))): \(Effects.says(k).lowercased())", on: desk.extras.cards[i].kind == k) { desk.change(card: i, to: k) }
            }
          }
        } label: {
          HStack(alignment: .firstTextBaseline, spacing: 7) {
            Text(desk.effect(i)).font(.look(30, .title)).tracking(-0.4).minimumScaleFactor(0.55).foregroundColor(Ink.cream.color)
            Image(systemName: "chevron.down").font(.system(size: 15, weight: .bold)).foregroundColor(Ink.quiet.color)
          }
          .lineLimit(1)
          .frame(height: 48)
        }
        .accessibilityLabel("\(desk.effect(i)), \(on(i)). All effects")
      }
      Steady(key: ["\(i)", on(i)] + (0..<Afterglow.tracks).map(name)) {
        let to = desk.extras.cards[i].to
        Menu {
          Way(words: "The whole mix", on: to == nil) { desk.give(card: i, to: nil) }
          ForEach(0..<Afterglow.tracks, id: \.self) { t in Way(words: name(t), on: to == t) { desk.give(card: i, to: t) } }
        } label: {
          HStack(spacing: 5) {
            Text(on(i)).font(.look(15)).minimumScaleFactor(0.7)
            Image(systemName: "chevron.down").font(.system(size: 11, weight: .bold))
          }
          .foregroundColor((to.map { Ink.track($0).say } ?? Ink.quiet).color)
          .lineLimit(1)
          .frame(height: 44)
        }
        .accessibilityLabel("Works \(on(i)). Change what it works on")
      }
      Spacer(minLength: 4)
      arrow("chevron.left", -1, "The effect before")
      arrow("chevron.right", 1, "The next effect")
    }
    .frame(height: 48)
  }

  private func name(_ t: Int) -> String { t < app.looks.count ? Said.name(app.looks[t].name) : "" }
  /// What it works on, as the words after its name.
  private func on(_ i: Int) -> String { desk.extras.cards[i].to.map { "on \(name($0))" } ?? "on the whole mix" }

  private func arrow(_ icon: String, _ d: Int, _ label: String) -> some View {
    Button { desk.step(card: desk.card, d) } label: { Image(systemName: icon).font(.system(size: 19, weight: .semibold)).foregroundColor(Ink.cream.color).frame(width: 44, height: 44) }
      .buttonStyle(Dims())
      .accessibilityLabel(label)
  }
}

struct EffectsMain: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk

  var body: some View {
    let i = desk.card, dial = desk.extras.cards[i], of = desk.of(app)
    FieldHost(dial: dial, answer: i < desk.answers.count ? desk.answers[i] : nil, on: dial.stays || desk.touched.contains(i), ink: Ink.effect(dial.kind),
              level: { [weak app] in Double(app?.live.snap.peak.max() ?? 0) }) { [weak desk] at in desk?.touch(card: i, at) }
      .id(i)
      .accessibilityLabel("\(desk.effect(i)): touch to hear it")
      .accessibilityValue("\(word(0, dial.kind)) \(Int((dial.x * 100).rounded())) percent, \(word(1, dial.kind)) \(Int((dial.y * 100).rounded())) percent")
      .overlay(alignment: .topLeading) { knob(1, dial.kind, "arrow.up", first: true) }
      .overlay(alignment: .bottomTrailing) { knob(0, dial.kind, "arrow.right", first: false) }
      .clipShape(RoundedRectangle(cornerRadius: 24, style: .continuous))
      .onChange(of: of, initial: true) { _, new in desk.measure(new) }
  }

  private func word(_ k: Int, _ kind: Int) -> String { app.engine.map { Said.name(Effects.knob(kind, k, $0)) } ?? "" }

  /// What a direction turns.
  private func knob(_ k: Int, _ kind: Int, _ icon: String, first: Bool) -> some View {
    HStack(spacing: 7) {
      if first { Image(systemName: icon).font(.system(size: 13, weight: .bold)) }
      Text(word(k, kind)).font(.look(15.5))
      if !first { Image(systemName: icon).font(.system(size: 13, weight: .bold)) }
    }
    .foregroundColor(Ink.quiet.color)
    .padding(14)
    .allowsHitTesting(false)
    .accessibilityHidden(true)
  }
}

/// The third knob, and whether the effect stays.
struct EffectsFoot: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk

  var body: some View {
    let i = desk.card, dial = desk.extras.cards[i], third = app.engine.map { Said.name(Effects.knob(dial.kind, 2, $0)) } ?? ""
    HStack(spacing: 12) {
      Text(third).font(.look(15.5)).foregroundColor(Ink.cream.color).lineLimit(1).fixedSize()
      DotFader(label: third, value: dial.z, ink: Ink.effect(dial.kind), steps: 14) { desk.turn(card: i, third: $0) }
      Button { desk.leave(card: i, on: !dial.stays) } label: { Text(dial.stays ? "Left on" : "Leave on") }
        .buttonStyle(Chip(on: dial.stays, fill: Mix.button, size: 15.5, padding: 6))
        .frame(width: 107)
        .accessibilityAddTraits(dial.stays ? .isSelected : [])
    }
    .padding(.leading, 4)
    .frame(height: 44)
  }
}
