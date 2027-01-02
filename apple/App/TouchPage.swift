// AFTERGLOW for the iPhone – what your hands do to this sound: its picture, and in white what a touch adds to it, as
// measured on the sound itself. A touch chosen here is played, so that it is heard as well as seen, and turned: how much of it
// the sound takes. Then its three knobs.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

struct TouchPage: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  @Environment(\.dismiss) private var dismiss
  @State private var hand = SoundPictures.Hand.press
  @State private var answers: [SoundPictures.Hand: SoundPictures.Answer] = [:]
  /// The knob that was turned last and what it does (-1: the picture shows what the hand does).
  @State private var knob = -1
  @State private var turned: SoundPictures.Answer?
  /// Which sound and knob the picture is about: an answer for the one before is not shown.
  @State private var about = 0
  /// Which measurement is awaited: an older one that comes late is not shown.
  @State private var asked = 0
  @State private var later: DispatchWorkItem?
  /// Every knob of the sound (KnobsPage).
  @State private var knobs = false

  var body: some View {
    let t = app.song.selected, look = app.looks[t], tr = app.song.tracks[t], ink = Ink.track(t)
    VStack(spacing: 0) {
      HStack(spacing: 8) {
        Text(Said.name(look.name)).font(.look(28, .title)).tracking(-0.4).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.6)
        Spacer(minLength: 0)
        Button { dismiss() } label: {
          Image(systemName: "xmark").font(.system(size: 18, weight: .semibold)).foregroundColor(Ink.cream.color).frame(width: 44, height: 44)
        }
        .buttonStyle(Dims())
        .accessibilityLabel("Back to the pads")
      }
      .padding(.leading, 20)
      .padding(.trailing, 12)
      .frame(height: 48)

      ScrollView {
        VStack(spacing: 0) {
          picture(ink)
          PictureWords.key(ink).padding(.bottom, 8)
          Text(words(look, tr)).font(.look(17)).foregroundColor(.white).multilineTextAlignment(.center).padding(.horizontal, 20).padding(.bottom, 8)
          ForEach(SoundPictures.Hand.of(kit: look.isKit), id: \.self) { h in row(h, amount(h, t), ink) }
          HStack(alignment: .top, spacing: 14) {
            ForEach(0..<3, id: \.self) { i in
              VStack(alignment: .leading, spacing: 2) {
                Text(Said.name(i < look.macros.count ? look.macros[i] : "Knob \(i + 1)")).font(.look(15)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.7)
                DotFader(label: Said.name(i < look.macros.count ? look.macros[i] : "Knob \(i + 1)"), value: tr.macros[i], ink: ink, reset: 0.5, steps: 10) {
                  app.setMacro(t, i, $0)
                }
                .frame(height: 40)
              }
            }
          }
          .padding(.horizontal, 20)
          .padding(.top, 14)
          if !app.knobs(t).isEmpty {
            Button {
              desk.stopTrying()
              knobs = true
            } label: { Label("All \(app.knobs(t).reduce(0) { $0 + $1.knobs.count }) knobs", systemImage: "slider.horizontal.3") }
              .buttonStyle(Chip(on: true, height: 48, round: 24))
              .padding(.horizontal, 16)
              .padding(.top, 14)
          }
          Button {
            for i in 0..<3 { app.setMacro(t, i, 0.5) }
            for k in moved(t) { app.turn(t, k.key, to: k.made) }
          } label: { Text("Back to how it was made") }
            .buttonStyle(Chip(height: 48, round: 24))
            .disabled(tr.macros.allSatisfy { abs($0 - 0.5) < 0.01 } && moved(t).isEmpty)
            .padding(.horizontal, 16)
            .padding(.vertical, 12)
        }
      }
      .scrollIndicators(.hidden)
      .scrollBounceBehavior(.basedOnSize)
    }
    .background(Ink.ground.color.ignoresSafeArea())
    .dynamicTypeSize(...DynamicTypeSize.xLarge)
    .preferredColorScheme(.dark)
    .onAppear {
      if look.isKit { hand = .strike }
      measure()
      #if DEBUG
      if Shots.asked == "knobs" { DispatchQueue.main.asyncAfter(deadline: .now() + 1) { knobs = true } }
      #endif
    }
    // (a Lightpad's side button takes the next instrument, also while this is open)
    .onChange(of: StripSurface.key(app, t)) { _, _ in
      let kit = app.looks[app.song.selected].isKit
      if !SoundPictures.Hand.of(kit: kit).contains(hand) { hand = kit ? .strike : .press }
      answers = [:]
      still()
      measure()
    }
    .onChange(of: tr.macros) { old, new in
      // (one knob moves: its picture goes with it; what the hands do is measured a moment after it rests)
      let moved = new.indices.filter { !old.indices.contains($0) || old[$0] != new[$0] }
      if moved.count == 1 { follow(moved[0], new) } else { still() }
      later?.cancel()
      let w = DispatchWorkItem { measure() }
      later = w
      DispatchQueue.main.asyncAfter(deadline: .now() + 0.25, execute: w)
    }
    // (and when one of the touches was turned, here or among all the knobs)
    .onChange(of: app.shape(t)) { _, _ in
      later?.cancel()
      let w = DispatchWorkItem { measure() }
      later = w
      DispatchQueue.main.asyncAfter(deadline: .now() + 0.25, execute: w)
    }
    .onDisappear { desk.stopTrying() }
    .fullScreenCover(isPresented: $knobs) { KnobsPage().environmentObject(app).environmentObject(desk) }
  }

  /// The knob that says how much a touch does; nil: nothing of it can be turned on this sound.
  private func amount(_ h: SoundPictures.Hand, _ t: Int) -> SoundKnob? {
    guard let key = TouchPage.amounts[h].flatMap({ ShapeKnobs.key($0) }) else { return nil }
    return app.knobs(t).lazy.flatMap { $0.knobs }.first { $0.key == key }
  }

  private static let amounts: [SoundPictures.Hand: Int] = [.strike: 15, .press: 16, .slide: 17, .glide: 18, .lift: 19]
  /// Those of the five touches that were turned (the knobs of the page of every knob stay as they are).
  private func moved(_ t: Int) -> [SoundKnob] {
    let keys = TouchPage.amounts.values.compactMap { ShapeKnobs.key($0) }
    return app.knobs(t).flatMap { $0.knobs }.filter { $0.moved && keys.contains($0.key) }
  }

  /// What the picture shows, in words.
  private func words(_ look: TrackLook, _ tr: TrackSettings) -> String {
    guard knob >= 0, knob < tr.macros.count else {
      guard let k = amount(hand, app.song.selected), k.moved else { return hand.white }
      return hand.name + (k.at > k.made ? " does more now. " + TouchPage.heard(hand) : k.at < 0.005 ? " does nothing now." : " does less now. " + TouchPage.heard(hand))
    }
    return SoundPictures.Answer.says(knob: Said.name(knob < look.macros.count ? look.macros[knob] : "Knob \(knob + 1)"), at: tr.macros[knob], turned)
  }

  private static func heard(_ h: SoundPictures.Hand) -> String {
    switch h {
    case .strike: return "Hit hard to hear it."
    case .press: return "Lean in to hear it."
    case .glide: return "Lean sideways to hear it."
    case .slide: return "Slide up to hear it."
    case .lift: return "Let go slowly to hear it."
    }
  }

  /// The picture is about the hand again.
  private func still() {
    knob = -1
    turned = nil
    about += 1
  }

  private func follow(_ i: Int, _ knobs: [Double]) {
    if knob != i {
      still()
      knob = i
    }
    let t = app.song.selected, my = about
    var plain = knobs
    plain[i] = 0.5
    desk.pictures.follow(StripSurface.key(app, t), mine: app.song.tracks[t].mine.flatMap { app.mine($0) }, from: plain, to: knobs) { got in
      if my == about, let got = got { turned = got }
    }
  }

  private func picture(_ ink: Ink) -> some View {
    ZStack {
      AnswerHost(answer: knob >= 0 ? turned ?? answers[hand] : answers[hand], ink: ink, player: desk.player) { desk.answer = $0 }
      PictureWords(ink: ink, margin: 20).padding(.horizontal, 14)
    }
    .foregroundColor(Ink.quiet.color)
    .frame(height: 262)
    .accessibilityElement(children: .ignore)
    .accessibilityLabel("The picture of this sound. " + hand.white)
  }

  /// What a touch does, and how much of it: a tap plays it, the control under its name turns it, and it is played when let go.
  private func row(_ h: SoundPictures.Hand, _ k: SoundKnob?, _ ink: Ink) -> some View {
    let on = hand == h && knob < 0
    return Button {
      hand = h
      still()
      desk.play(h)
    } label: {
      HStack(spacing: 14) {
        LightCanvas(make: { size, list in PadLight.draw(h.gesture, size: Double(min(size.width, size.height)), at: (0, 0), ink: ink, in: &list) }, room: 300)
          .frame(width: 54, height: 54)
        HStack(alignment: .firstTextBaseline, spacing: 10) {
          Text(h.name).font(.look(17)).foregroundColor(Ink.cream.color)
          Text(h.says(answers[h])).font(.look(15, .medium)).foregroundColor((on ? ink.say : Ink.dim).color).lineLimit(1).minimumScaleFactor(0.7)
          Spacer(minLength: 0)
          Image(systemName: "play.fill").font(.system(size: 15, weight: .semibold)).foregroundColor((on ? Ink.cream : Ink.dim).color).padding(.trailing, 8)
        }
        .padding(.bottom, k == nil ? 0 : 36)
      }
      .padding(.horizontal, 10)
      .frame(height: k == nil ? 64 : 74)
      .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(on ? Ink.board.mix(ink.deep, 0.85).color : Color.clear))
    }
    .buttonStyle(Dims())
    .accessibilityHint("Plays it and shows what it adds")
    .accessibilityAddTraits(on ? .isSelected : [])
    .overlay(alignment: .bottomTrailing) {
      if let k = k {
        TouchAmount(hand: h, knob: k, ink: ink, on: on) {
          if hand != h || knob >= 0 {
            hand = h
            still()
          }
          app.turn(app.song.selected, k.key, to: $0)
        } done: { desk.play(h) }
        .frame(height: 42)
        .padding(.leading, 72)
        .padding(.trailing, 12)
      }
    }
    .padding(.horizontal, 10)
  }

  private func measure() {
    let t = app.song.selected, tr = app.song.tracks[t], mine = tr.mine.flatMap { app.mine($0) }
    asked += 1
    let my = asked
    desk.pictures.answers(StripSurface.key(app, t), mine: mine, knobs: tr.macros, shape: app.shape(t), hands: SoundPictures.Hand.of(kit: app.looks[t].isKit)) { got in
      if my == asked { answers = got }
    }
  }
}

/// How much a touch does (AmountLight). Two quick taps put it back to how it was made.
private struct TouchAmount: View {
  let hand: SoundPictures.Hand
  let knob: SoundKnob
  let ink: Ink
  let on: Bool
  let set: (Double) -> Void
  let done: () -> Void
  @State private var lastDown = Date.distantPast
  @State private var down = false
  /// The second tap: it stays where it was made until the finger lifts.
  @State private var back = false
  @GestureState private var touching = false

  var body: some View {
    GeometryReader { geo in
      LightCanvas(make: { size, list in
        AmountLight.draw(hand.gesture, at: knob.at, made: knob.made, ink: ink, on: on, width: Double(size.width), height: Double(size.height), in: &list)
      }, room: AmountLight.room)
        .contentShape(Rectangle())
        .gesture(DragGesture(minimumDistance: 0).updating($touching) { _, state, _ in state = true }.onChanged { drag($0, Double(geo.size.width)) })
        .onChange(of: touching) { _, now in
          if !now {
            down = false
            done()
          }
        }
    }
    .accessibilityElement()
    .accessibilityLabel("How much \(hand.name.lowercased())")
    .accessibilityValue("\(Int((knob.at * 100).rounded())) percent")
    .accessibilityAdjustableAction { set(min(1, max(0, knob.at + ($0 == .increment ? 0.05 : -0.05)))) }
  }

  private func drag(_ v: DragGesture.Value, _ width: Double) {
    if !down {
      let now = Date()
      down = true
      back = now.timeIntervalSince(lastDown) < 0.3
      lastDown = back ? .distantPast : now
      if back { set(knob.made) }
    }
    if !back { set(min(1, max(0, (Double(v.location.x) - AmountLight.margin) / max(1, width - 2 * AmountLight.margin)))) }
  }
}
