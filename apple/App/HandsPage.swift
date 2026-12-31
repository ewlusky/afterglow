// AFTERGLOW for the iPhone – an instrument's chords and its arp, where the pads were: the wheel of every major and minor
// chord with the key's own large, and the arp as three rings that go round. A finger plays both.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

/// The two names and the switch of the one that is up.
struct HandsHead: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk

  var body: some View {
    let t = app.song.selected, ink = Ink.track(t), arp = desk.page == .arp, on = arp ? app.song.tracks[t].arp : app.song.tracks[t].chords
    ViewThatFits(in: .horizontal) {
      row(t, ink, arp: arp, on: on, words: true)
      row(t, ink, arp: arp, on: on, words: false)
    }
    .frame(height: 48)
  }

  private func row(_ t: Int, _ ink: Ink, arp: Bool, on: Bool, words: Bool) -> some View {
    HStack(spacing: 6) {
      name("Chords", .chords, ink)
      name("Arp", .arp, ink)
      Spacer(minLength: 8)
      if !arp, !app.looks[t].isKit, !desk.single(app) { ChordLayoutButton(inKey: desk.book.inKey, ink: ink, words: words) { desk.turnWheel() } }
      Button { if arp { app.toggleArp() } else { app.toggleChords() } } label: { if on { Label("On", systemImage: "checkmark") } else { Text("Off") } }
        .buttonStyle(Chip(fill: ink.button, size: 16, wide: false, padding: 18))
        .fixedSize()
        .disabled(app.looks[t].isKit)
        .accessibilityLabel(arp ? "Arp" : "Chords")
        .accessibilityValue(on ? "on" : "off")
        .accessibilityAddTraits(on ? .isSelected : [])
    }
  }

  private func name(_ words: String, _ page: DeskPage, _ ink: Ink) -> some View {
    Button { desk.page = page } label: { Text(words) }
      .buttonStyle(Chip(on: desk.page == page, fill: ink.button, lit: ink.high, size: 16, wide: false, padding: 18))
      .fixedSize()
      .accessibilityAddTraits(desk.page == page ? .isSelected : [])
  }
}

/// What the line says; once a chord was touched and there is nothing else to say, that chord, to be changed.
struct HandsLine: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  let height: CGFloat

  var body: some View {
    let t = app.song.selected
    let wheel = desk.wheel(app), ink = Ink.track(t), laying = app.transport.recording == t && app.song.tracks[t].chords
    if desk.page == .chords, desk.shapes, desk.chosen != nil || desk.book.piano, let s = desk.tuned(wheel) {
      ChordHead(wheel: wheel, spot: s, ink: ink, closed: laying, piano: desk.book.piano,
                  edit: { [weak desk] in desk?.edit($0) }, turnPiano: { [weak desk] in desk?.turnPiano() })
        .frame(height: height)
    } else {
      LineView(plain: desk.page == .effects).frame(height: height, alignment: .top)
    }
  }
}

/// The wheel, or the rings.
struct HandsMain: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk

  var body: some View {
    let t = app.song.selected, ink = Ink.track(t)
    if app.looks[t].isKit {
      HandNote.drums(ink, other: "Pick another instrument above, or give this one a sound with notes.") { app.sheet = .sounds }
    } else if desk.page == .arp {
      rings(t, ink)
    } else if desk.single(app) {
      HandNote.single(Said.name(app.looks[t].name), ink, arp: {
        if !app.song.tracks[t].arp { app.toggleArp() }
        if !app.song.tracks[t].chords { app.toggleChords() }
      }) { app.sheet = .sounds }
    } else {
      wheel(t)
    }
  }

  private func wheel(_ t: Int) -> some View {
    let wheel = desk.wheel(app), laying = app.transport.recording == t && app.song.tracks[t].chords
    // (made out here: a view's closure holds the desk, and one inside it can't hold it weakly)
    let play: (ChordWheel.Spot, Bool) -> Void = { [weak desk] s, on in desk?.chord(s, on: on) }
    let key: (Int) -> Void = { [weak desk] n in desk?.edit(.key(n)) }
    let string: (Int, Int?) -> Void = { [weak desk] n, at in desk?.string(n, at) }
    return ChordsAndStrings(strings: wheel.inKey || desk.book.piano) {
      WheelView(wheel: wheel, ink: Ink.track(t), notes: desk.notes, arp: app.song.tracks[t].arp,
                closed: laying ? Set(wheel.spots.filter { desk.way($0) == .cannot }.map { $0.id }) : [],
                play: play, chosen: desk.chosen)
    } under: {
      if let s = desk.tuned(wheel) {
        if desk.book.piano {
          ChordPiano(chord: s.voiced, sounding: desk.notes, ink: Ink.track(t), root: s.root, closed: laying, name: wheel.says(s), tap: key)
        } else {
          StringsView(ringing: desk.strings, notes: ChordStrings.notes(s), ink: Ink.track(t), root: s.root, closed: desk.stringsRest, name: wheel.says(s), play: string)
        }
      }
    }
  }

  /// The rings go round what is held on an instrument; a finger on them holds the key's home chord.
  private func rings(_ t: Int, _ ink: Ink) -> some View {
    let on = app.song.tracks[t].arp
    let touched: (Int, Bool) -> Void = { [weak desk] _, down in desk?.ring(on: down) }
    let over: () -> Void = { [weak desk] in desk?.ring(on: false) }
    return ArpHost(rings: ArpRings.now(app.engine, t), ink: ink, at: { [weak app] in app?.engine?.arpSteps(track: app?.song.selected ?? 0) ?? [] }) { desk.rings = $0 }
      .opacity(on ? 1 : 0.5)
      .overlay { if on { NearestTouch(pick: { _, _ in 0 }, changed: touched) } }
      .accessibilityElement()
      .accessibilityLabel("The arp’s three rings")
      .accessibilityHint(on ? "Plays the home chord through the arp" : "")
      .accessibilityAddTraits(on ? .isButton : [])
      .accessibilityAction {
        guard on else { return }
        desk.ring(on: true)
        DispatchQueue.main.asyncAfter(deadline: .now() + 2, execute: over)
      }
  }
}

/// How the chord, or the arp, is played.
struct HandsFoot: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk

  var body: some View {
    let t = app.song.selected, ink = Ink.track(t), now = desk.extras.tracks[t]
    if app.looks[t].isKit { Color.clear.frame(height: 50) } else {
      Steady(key: Key(now: now, ink: ink, arp: desk.page == .arp)) {
        if desk.page == .arp {
          ArpSettings(now: now, ink: ink) { desk.turn($0) }
        } else {
          HStack(spacing: 6) {
            ChordPill(what: .all, now: now, ink: ink) { desk.turn($0) }
            ChordPill(what: .strum, now: now, ink: ink) { desk.turn($0) }
            ChordPill(what: .bass, now: now, ink: ink) { desk.turn($0) }
          }
        }
      }
    }
  }

  private struct Key: Equatable {
    let now: PlayerDials
    let ink: Ink
    let arp: Bool
  }
}
