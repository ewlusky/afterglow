// ATELIER for the iPad – what works on the whole mix. Four effects, each a field to touch: across is one knob, up another, and
// it is on while a finger is there, or for as long as it is left on. White is what it adds to the player in front, measured.
// Or the punch-ins (PunchPage.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

struct EffectsPage: View {
  @EnvironmentObject private var desk: StageDesk
  let wide: Bool
  let margin: Double

  var body: some View {
    VStack(spacing: 10) {
      HStack(spacing: 8) {
        way("Four effects", punches: false)
        way("Punch-ins", punches: true)
      }
      .frame(maxWidth: 420)
      if desk.punching { PunchPage() } else { EffectCards(wide: wide) }
    }
    .padding(.top, 8)
    .padding(.horizontal, margin)
  }

  private func way(_ words: String, punches: Bool) -> some View {
    Button { desk.punching = punches } label: { Text(words) }
      .buttonStyle(Chip(on: desk.punching == punches, height: 44, size: 15.5, round: 22))
      .accessibilityAddTraits(desk.punching == punches ? .isSelected : [])
  }
}

struct EffectCards: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  /// The four of them side by side.
  var wide = false
  /// It is a module among others: the cards alone.
  var module = false
  @State private var answers: [SoundPictures.Answer] = []
  @State private var asked = 0
  @State private var later: DispatchWorkItem?
  /// Where there is room for one card at a time: this one.
  @State private var one = 0

  /// All that the pictures depend on.
  private struct Of: Equatable {
    var key: SoundKey
    var knobs: [Double]
    var effects: [SoundPictures.Effect]
  }

  var body: some View {
    let of = Of(key: desk.key(desk.front), knobs: desk.dials.tracks[desk.front].knobs,
                effects: desk.dials.slots.map { SoundPictures.Effect(kind: $0.kind, x: $0.x, y: $0.y, z: $0.z) })
    VStack(spacing: 10) {
      GeometryReader { geo in
        if module ? geo.size.width > 760 : wide {
          HStack(spacing: 12) { ForEach(0..<Dials.cards, id: \.self) { i in card(i) } }
        } else if geo.size.height > 690 && geo.size.width > 480 {
          VStack(spacing: 12) {
            HStack(spacing: 12) { ForEach(0..<2, id: \.self) { i in card(i) } }
            HStack(spacing: 12) { ForEach(2..<4, id: \.self) { i in card(i) } }
          }
        } else {
          VStack(spacing: 10) {
            HStack(spacing: 8) { ForEach(0..<Dials.cards, id: \.self) { i in chip(i) } }
            card(one).id(one)
          }
        }
      }
      if !module { whole }
    }
    .onChange(of: of, initial: true) { _, new in
      later?.cancel()
      let w = DispatchWorkItem { measure(new) }
      later = w
      DispatchQueue.main.asyncAfter(deadline: .now() + 0.1, execute: w)
    }
    .onDisappear { later?.cancel() }
  }

  private func measure(_ of: Of) {
    asked += 1
    let my = asked
    desk.pictures.made(of: of.key, mine: desk.mineOn(desk.front), knobs: of.knobs, by: of.effects) { got in if my == asked, !got.isEmpty { answers = got } }
  }

  private func card(_ i: Int) -> some View {
    EffectCard(index: i, answer: i < answers.count ? answers[i] : nil)
  }

  /// A card's name; a dot says that it is left on.
  private func chip(_ i: Int) -> some View {
    let s = desk.dials.slots[i], name = model.engine.map { Said.name(Effects.name(s.kind, $0)) } ?? ""
    return Button { one = i } label: {
      HStack(spacing: 6) {
        if s.stays { Circle().fill((one == i ? Ink.onLight : Ink.cream).color).frame(width: 8, height: 8) }
        Text(name).lineLimit(1).minimumScaleFactor(0.6)
      }
    }
    .buttonStyle(Chip(on: one == i, height: 48, size: 15.5, padding: 6))
    .accessibilityLabel(name + (s.stays ? ", left on" : ""))
    .accessibilityAddTraits(one == i ? .isSelected : [])
  }

  /// What the whole mix always goes through: how bright it is, and how much room there is round it.
  private var whole: some View {
    HStack(spacing: 24) {
      slim("Tone", "darker", "brighter", desk.dials.tone) { v in desk.turn { $0.tone = v } }
      slim("Room", "dry", "wide", desk.dials.space) { v in desk.turn { $0.space = v } }
    }
    .frame(height: 48)
    .padding(.horizontal, 6)
  }

  private func slim(_ name: String, _ low: String, _ high: String, _ value: Double, _ set: @escaping (Double) -> Void) -> some View {
    HStack(spacing: 12) {
      Text(name).font(.look(16)).foregroundColor(Ink.cream.color)
      Text(low).font(.look(13.5, .medium)).foregroundColor(Ink.dim.color)
      DotFader(label: "\(name) of the whole mix", value: value, ink: .bone, reset: 0.5, steps: 17, set: set)
      Text(high).font(.look(13.5, .medium)).foregroundColor(Ink.dim.color)
    }
    .lineLimit(1)
  }
}

private struct EffectCard: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let index: Int
  let answer: SoundPictures.Answer?

  var body: some View {
    if let engine = model.engine {
      let s = desk.dials.slots[index], touched = desk.touched.contains(index), on = touched || s.stays, ink = Ink.effect(s.kind), ground = Ink.board.mix(ink.deep, on ? 0.75 : 0.3)
      // (two of one family share their place in the engine: the one touched last is heard)
      let twin = desk.dials.slots.indices.first { $0 != index && Effects.shares(desk.dials.slots[$0].kind, s.kind, engine) }
      VStack(alignment: .leading, spacing: 0) {
        FieldHost(dial: s, answer: answer, on: on, ink: ink, level: { [weak model] in Double(model?.live.now.peaks.max() ?? 0) }) { [weak desk] at in desk?.touch(card: index, at) }
          .frame(maxWidth: .infinity, maxHeight: .infinity)
          .accessibilityLabel("\(Said.name(Effects.name(s.kind, engine))): touch to hear it")
        VStack(alignment: .leading, spacing: 0) {
          HStack(alignment: .firstTextBaseline) {
            Text(Said.name(Effects.name(s.kind, engine))).font(.look(22, .title)).tracking(-0.3).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.6)
            Spacer(minLength: 4)
            Text(touched ? "On" : s.stays ? "Left on" : "Off").font(.look(16)).foregroundColor((on ? Ink.cream : Ink.dim).color).fixedSize()
          }
          Text(twin == nil ? Effects.says(s.kind) : "Takes turns with \(Said.name(Effects.name(desk.dials.slots[twin ?? 0].kind, engine)))")
            .font(.look(14.5, .medium)).foregroundColor(Ink.quiet.color).lineLimit(1).minimumScaleFactor(0.7).padding(.top, 2)
          HStack(spacing: 0) {
            value("arrow.right", Said.name(Effects.knob(s.kind, 0, engine)), s.x)
            value("arrow.up", Said.name(Effects.knob(s.kind, 1, engine)), s.y)
          }
          .padding(.top, 10)
          Text(Said.name(Effects.knob(s.kind, 2, engine))).font(.look(15)).foregroundColor(Ink.cream.color).padding(.top, 10)
          DotFader(label: Said.name(Effects.knob(s.kind, 2, engine)), value: s.z, ink: ink, steps: 14) { v in desk.turn { $0.slots[index].z = v } }.frame(height: 40)
          HStack(spacing: 8) {
            Button { desk.leave(card: index, on: !s.stays) } label: { Text(s.stays ? "Left on" : "Leave on") }
              .buttonStyle(Chip(on: s.stays, fill: ink.button, height: 48, size: 15.5, round: 18, padding: 6))
              .accessibilityAddTraits(s.stays ? .isSelected : [])
            Menu {
              ForEach(0..<Effects.count, id: \.self) { k in
                Way(words: "\(Said.name(Effects.name(k, engine))): \(Effects.says(k).lowercased())", on: s.kind == k) { desk.change(card: index, to: k) }
              }
            } label: {
              Text("Change").font(.look(15.5)).foregroundColor(Ink.cream.color).frame(maxWidth: .infinity, minHeight: 48)
                .background(RoundedRectangle(cornerRadius: 18, style: .continuous).fill(ink.button.color))
            }
            .accessibilityLabel("Another effect here")
          }
          .padding(.top, 8)
        }
        .padding(.horizontal, 16)
        .padding(.top, 14)
        .padding(.bottom, 14)
        // (the field above gives way, not the words)
        .fixedSize(horizontal: false, vertical: true)
      }
      .background(ground.color)
      .clipShape(RoundedRectangle(cornerRadius: 26, style: .continuous))
      .animation(.easeOut(duration: 0.12), value: on)
    }
  }

  private func value(_ icon: String, _ name: String, _ v: Double) -> some View {
    VStack(alignment: .leading, spacing: 1) {
      HStack(spacing: 5) {
        Image(systemName: icon).font(.system(size: 11, weight: .bold))
        Text(name).font(.look(14.5, .medium)).lineLimit(1).minimumScaleFactor(0.7)
      }
      .foregroundColor(Ink.quiet.color)
      Text("\(Int((v * 100).rounded()))").font(.look(22, .title).monospacedDigit()).foregroundColor(Ink.cream.color)
    }
    .frame(maxWidth: .infinity, alignment: .leading)
    .accessibilityElement(children: .combine)
  }
}
