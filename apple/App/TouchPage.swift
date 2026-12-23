// AFTERGLOW for the iPhone – what your hands do to this sound: its picture, and in white what a touch adds to it, as
// measured on the sound itself. A touch chosen here is played, so that it is heard as well as seen. Then its three knobs.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

struct TouchPage: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  @Environment(\.dismiss) private var dismiss
  @State private var hand = SoundPictures.Hand.press
  @State private var answers: [SoundPictures.Hand: SoundPictures.Answer] = [:]
  /// Which measurement is awaited: an older one that comes late is not shown.
  @State private var asked = 0
  @State private var later: DispatchWorkItem?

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
          Text(hand.white).font(.look(17)).foregroundColor(.white).multilineTextAlignment(.center).padding(.horizontal, 20).padding(.bottom, 8)
          ForEach(SoundPictures.Hand.of(kit: look.isKit), id: \.self) { h in row(h, ink) }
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
          Button { for i in 0..<3 { app.setMacro(t, i, 0.5) } } label: { Text("Back to how it was made") }
            .buttonStyle(Chip(height: 48, round: 24))
            .disabled(tr.macros.allSatisfy { abs($0 - 0.5) < 0.01 })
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
    }
    // (a Lightpad's side button takes the next instrument, also while this is open)
    .onChange(of: StripSurface.key(app, t)) { _, _ in
      let kit = app.looks[app.song.selected].isKit
      if !SoundPictures.Hand.of(kit: kit).contains(hand) { hand = kit ? .strike : .press }
      answers = [:]
      measure()
    }
    .onChange(of: tr.macros) { _, _ in
      // (while a knob moves it is not measured at every step, but a moment after it rests)
      later?.cancel()
      let w = DispatchWorkItem { measure() }
      later = w
      DispatchQueue.main.asyncAfter(deadline: .now() + 0.25, execute: w)
    }
    .onDisappear { desk.stopTrying() }
  }

  private func picture(_ ink: Ink) -> some View {
    ZStack {
      AnswerHost(answer: answers[hand], ink: ink, player: desk.player) { desk.answer = $0 }
      VStack {
        Text("starts")
        Spacer()
        Text("fades")
      }
      .padding(.vertical, 2)
      HStack {
        Text("left ear")
        Spacer()
        Text("right ear")
      }
      .padding(.horizontal, 26)
    }
    .font(.look(13.5))
    .foregroundColor(Ink.quiet.color)
    .frame(height: 262)
    .accessibilityElement(children: .ignore)
    .accessibilityLabel("The picture of this sound. " + hand.white)
  }

  private func row(_ h: SoundPictures.Hand, _ ink: Ink) -> some View {
    let on = hand == h
    return Button {
      hand = h
      desk.play(h)
    } label: {
      HStack(spacing: 14) {
        LightCanvas(make: { size, list in PadLight.draw(h.gesture, size: Double(min(size.width, size.height)), at: (0, 0), ink: ink, in: &list) }, room: 300)
          .frame(width: 54, height: 54)
        VStack(alignment: .leading, spacing: 2) {
          Text(h.name).font(.look(17)).foregroundColor(Ink.cream.color)
          Text(h.says(answers[h])).font(.look(15, .medium)).foregroundColor((on ? ink.say : Ink.dim).color).lineLimit(1).minimumScaleFactor(0.7)
        }
        Spacer(minLength: 0)
        Image(systemName: "play.fill").font(.system(size: 15, weight: .semibold)).foregroundColor((on ? Ink.cream : Ink.dim).color).padding(.trailing, 8)
      }
      .padding(.horizontal, 10)
      .frame(height: 68)
      .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(on ? Ink.board.mix(ink.deep, 0.85).color : Color.clear))
    }
    .buttonStyle(Dims())
    .padding(.horizontal, 10)
    .accessibilityHint("Plays it and shows what it adds")
    .accessibilityAddTraits(on ? .isSelected : [])
  }

  private func measure() {
    let t = app.song.selected, tr = app.song.tracks[t], mine = tr.mine.flatMap { id in app.mySounds.first { $0.id == id } }
    asked += 1
    let my = asked
    desk.pictures.answers(StripSurface.key(app, t), mine: mine, knobs: tr.macros, hands: SoundPictures.Hand.of(kit: app.looks[t].isKit)) { got in
      if my == asked { answers = got }
    }
  }
}
