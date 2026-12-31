// ATELIER for the iPad – a player's sound: its picture in the middle, its three knobs beside it, and what the five touches
// do to it. White is what a knob or a touch adds, measured on the sound itself; a touch is played as it is shown.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

struct SoundPage: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk

  /// What the picture shows in white.
  private enum Shown: Equatable { case hand(SoundPictures.Hand), knob(Int) }
  @State private var shown = Shown.hand(.press)
  @State private var hands: [SoundPictures.Hand: SoundPictures.Answer] = [:]
  @State private var knob: SoundPictures.Answer?
  @State private var turning = -1
  /// Which measurement is awaited: an older one that comes late is not shown.
  @State private var asked = 0
  /// Which sound and knob the picture is about: an answer for the one before is not shown.
  @State private var about = 0
  @State private var later: DispatchWorkItem?

  /// All that the measurements depend on.
  private struct Of: Equatable {
    var key: SoundKey
    var knobs: [Double]
  }

  var body: some View {
    let t = desk.front, ink = Ink.track(t), kit = desk.strip(t)?.kit ?? false, of = Of(key: desk.key(t), knobs: desk.dials.tracks[t].knobs)
    GeometryReader { geo in
      let wide = geo.size.width > 760
      VStack(spacing: 0) {
        SoundTitle()
        if wide {
          HStack(spacing: 0) {
            VStack(spacing: 0) {
              HStack(spacing: 4) {
                knobs(t, ink, across: false).frame(width: 132)
                picture(ink)
              }
              TryPads(notes: desk.tryNotes(), ink: ink) { desk.tries($0, finger: $1, on: $2) }.frame(height: min(76, geo.size.height * 0.13)).padding(.top, 6)
            }
            .frame(maxWidth: .infinity)
            VStack(alignment: .leading, spacing: 4) {
              Text("What your hands do").font(.look(20)).foregroundColor(Ink.cream.color).padding(.leading, 10).accessibilityAddTraits(.isHeader)
              rows(kit, ink)
              Spacer(minLength: 0)
            }
            .frame(width: min(380, geo.size.width * 0.37))
            .padding(.leading, 18)
          }
        } else {
          // (a window that is neither wide nor high: the picture stands beside what the hands do)
          let short = geo.size.height < 640
          if short {
            HStack(spacing: 8) {
              picture(ink)
              list(kit, ink)
            }
          } else { picture(ink).frame(height: max(180, geo.size.height * 0.34)) }
          TryPads(notes: desk.tryNotes(), ink: ink) { desk.tries($0, finger: $1, on: $2) }.frame(height: 64).padding(.vertical, 6)
          knobs(t, ink, across: true)
          if !short { list(kit, ink) }
        }
      }
      .padding(.horizontal, 22)
      .padding(.top, 14)
      .padding(.bottom, 16)
    }
    .onChange(of: of, initial: true) { old, new in
      // (the first time both are the same)
      if old.key != new.key || old == new {
        hands = [:]
        knob = nil
        shown = .hand(kit ? .strike : .press)
        turning = -1
        about += 1
      }
      // (while a knob is turned its own picture follows it; what the hands do is measured once it rests)
      if turning >= 0, case .knob(let i) = shown { follow(new, i) } else { measure(new, kit, after: 0.12) }
      say()
    }
    .onDisappear {
      later?.cancel()
      desk.stopTrying()
      desk.shown = ""
    }
  }

  // MARK: the picture

  private func picture(_ ink: Ink) -> some View {
    let answer: SoundPictures.Answer?
    switch shown {
    case .hand(let h): answer = hands[h]
    case .knob: answer = knob
    }
    return VStack(spacing: 4) {
      ZStack {
        AnswerHost(answer: answer, ink: ink, ground: ink.panel, margin: 26, player: desk.player) {
          desk.answer = $0
          desk.shows($0)
        }
        PictureWords(ink: ink, margin: 26)
      }
      PictureWords.key(ink)
    }
    .foregroundColor(ink.say.mix(ink.panel, 0.25).color)
    .frame(maxWidth: .infinity, maxHeight: .infinity)
    .accessibilityElement(children: .ignore)
    .accessibilityLabel("The picture of this sound. " + words())
  }

  private func words() -> String {
    switch shown {
    case .hand(let h): return h.white
    case .knob(let i): return SoundPictures.Answer.says(knob: label(i), at: desk.dials.tracks[desk.front].knobs[i], knob)
    }
  }
  private func say() { desk.shown = words() }

  // MARK: the knobs

  private func label(_ i: Int) -> String {
    guard let engine = model.engine, let s = desk.strip(desk.front) else { return "" }
    return Said.name(engine.macroName(s.sound, i))
  }

  @ViewBuilder private func knobs(_ t: Int, _ ink: Ink, across: Bool) -> some View {
    let kit = desk.strip(t)?.kit ?? false
    let all = ForEach(0..<3, id: \.self) { i in
      if i > 0 && !across { Spacer(minLength: 2).frame(maxHeight: 26) }
      DotKnob(label: label(i), value: desk.dials.tracks[t].knobs[i], ink: ink, reset: 0.5, hot: shown == .knob(i), set: { v in
        desk.turnTrack { $0.knobs[i] = v }
      }, held: { on in
        turning = on ? i : -1
        if on, shown != .knob(i) {
          shown = .knob(i)
          knob = nil
          about += 1
          follow(Of(key: desk.key(t), knobs: desk.dials.tracks[t].knobs), i)
          say()
        }
        // (let go: now what the hands do is measured with the knob where it stands)
        if !on { measure(Of(key: desk.key(t), knobs: desk.dials.tracks[t].knobs), kit, after: 0.12) }
      })
      // (a finger that holds it while the player goes to its other sound turns nothing more)
      .id(desk.strip(t)?.second ?? false)
      .frame(maxWidth: .infinity)
    }
    if across { HStack(spacing: 8) { all } } else {
      VStack(spacing: 0) {
        Spacer(minLength: 0)
        all
        Spacer(minLength: 0)
      }
    }
  }

  // MARK: what the hands do

  private func list(_ kit: Bool, _ ink: Ink) -> some View { ScrollView { rows(kit, ink) }.scrollIndicators(.hidden).scrollBounceBehavior(.basedOnSize) }

  private func rows(_ kit: Bool, _ ink: Ink) -> some View {
    let punches = desk.strip(desk.front)?.sound == GlowEngine.punchIns
    return VStack(spacing: 2) {
      if punches {
        Text("They make no sound of their own: each does something to all that plays while you hold it. Press harder or slide up for more of it.")
          .font(.look(15, .medium)).foregroundColor(ink.say.color).padding(.horizontal, 10).padding(.top, 6)
      } else { ForEach(SoundPictures.Hand.of(kit: kit), id: \.self) { h in row(h, ink) } }
      if kit && !punches { Text("Drums answer to how hard you hit them, and to nothing else.").font(.look(15, .medium)).foregroundColor(ink.say.color).padding(.horizontal, 10).padding(.top, 6) }
    }
  }

  private func row(_ h: SoundPictures.Hand, _ ink: Ink) -> some View {
    let on = shown == .hand(h)
    return Button {
      shown = .hand(h)
      say()
      desk.play(h)
    } label: {
      HStack(spacing: 14) {
        LightCanvas(make: { size, list in PadLight.draw(h.gesture, size: Double(min(size.width, size.height)), at: (0, 0), ink: ink, in: &list) }, room: 300)
          .frame(width: 58, height: 58)
        VStack(alignment: .leading, spacing: 2) {
          Text(h.name).font(.look(17)).foregroundColor(Ink.cream.color)
          Text(h.says(hands[h])).font(.look(15, .medium)).foregroundColor(ink.say.color).lineLimit(2).minimumScaleFactor(0.8).multilineTextAlignment(.leading)
        }
        Spacer(minLength: 0)
        Image(systemName: "play.fill").font(.system(size: 14, weight: .semibold)).foregroundColor((on ? Ink.cream : ink.say.mix(ink.panel, 0.4)).color).padding(.trailing, 8)
      }
      .padding(.horizontal, 10)
      .frame(minHeight: 74)
      .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(on ? ink.button.color : Color.clear))
    }
    .buttonStyle(Dims())
    .accessibilityHint("Plays it and shows what it adds")
    .accessibilityAddTraits(on ? .isSelected : [])
  }

  // MARK: measuring

  /// A knob is on its way: its picture goes with it.
  private func follow(_ of: Of, _ i: Int) {
    later?.cancel()
    asked += 1                                       // (what the hands did with the knob where it was comes too late)
    let my = about
    var plain = of.knobs
    plain[i] = 0.5
    desk.pictures.follow(of.key, mine: desk.mineOn(desk.front), from: plain, to: of.knobs) { got in
      guard my == about, let got = got else { return }
      knob = got
      say()
    }
  }

  private func measure(_ of: Of, _ kit: Bool, after: Double) {
    later?.cancel()
    let w = DispatchWorkItem { measure(of, kit) }
    later = w
    DispatchQueue.main.asyncAfter(deadline: .now() + after, execute: w)
  }

  private func measure(_ of: Of, _ kit: Bool) {
    asked += 1
    let my = asked, mine = desk.mineOn(desk.front)
    if case .knob(let i) = shown {
      var plain = of.knobs
      plain[i] = 0.5
      desk.pictures.turned(of.key, mine: mine, from: plain, to: of.knobs) { got in
        guard my == asked, let got = got else { return }
        knob = got
        say()
      }
      if turning >= 0 { return }
    }
    desk.pictures.answers(of.key, mine: mine, knobs: of.knobs, hands: SoundPictures.Hand.of(kit: kit)) { got in if my == asked { hands = got } }
  }
}

/// The sound's name, which opens the browser, and the next and the last one of its kind.
struct SoundTitle: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk

  var body: some View {
    let ink = Ink.track(desk.front)
    HStack(spacing: 4) {
      Button { desk.openSounds() } label: {
        HStack(spacing: 12) {
          Text(desk.names[desk.front]).font(.look(30, .title)).tracking(-0.5).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.6)
          Image(systemName: "chevron.down").font(.system(size: 17, weight: .bold)).foregroundColor(ink.high.color)
          if desk.isAway(desk.front) { ProgressView().tint(Ink.cream.color) }
        }
        .frame(minHeight: 48)
        .contentShape(Rectangle())
      }
      .buttonStyle(Dims())
      .accessibilityHint("Opens the sounds")
      Spacer(minLength: 0)
      arrow("chevron.left", "The sound before", -1)
      arrow("chevron.right", "The next sound", 1)
    }
  }

  private func arrow(_ icon: String, _ words: String, _ by: Int) -> some View {
    Button { go(by) } label: { Image(systemName: icon).font(.system(size: 19, weight: .bold)).foregroundColor(Ink.cream.color).frame(width: 48, height: 48) }
      .buttonStyle(Dims())
      .disabled(model.loading != nil)
      .accessibilityLabel(words)
  }

  /// Round the sounds of the same kind; a person's own: round their pack.
  private func go(_ by: Int) {
    guard let engine = model.engine, let s = desk.strip(desk.front) else { return }
    if let id = model.packSound(track: desk.front).map({ GlowPackSound.base(of: $0) }), let pack = model.packs.first(where: { $0.sounds.contains { $0.id == id } }) {
      let all = pack.sounds.sorted { $0.name < $1.name }
      if let i = all.firstIndex(where: { $0.id == id }) { desk.choose(all[(i + by + all.count) % all.count]) }
      return
    }
    let kind = engine.soundCategory(s.sound), all = engine.ownSounds.filter { engine.soundCategory($0) == kind }
    if let i = all.firstIndex(of: s.sound) { desk.choose(all[(i + by + all.count) % all.count]) }
  }
}
