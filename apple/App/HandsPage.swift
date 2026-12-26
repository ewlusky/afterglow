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
    HStack(spacing: 6) {
      name("Chords", .chords, ink)
      name("Arp", .arp, ink)
      Spacer(minLength: 8)
      Button { if arp { app.toggleArp() } else { app.toggleChords() } } label: { if on { Label("On", systemImage: "checkmark") } else { Text("Off") } }
        .buttonStyle(Chip(fill: ink.button, size: 16, wide: false, padding: 18))
        .fixedSize()
        .disabled(app.looks[t].isKit)
        .accessibilityLabel(arp ? "Arp" : "Chords")
        .accessibilityValue(on ? "on" : "off")
        .accessibilityAddTraits(on ? .isSelected : [])
    }
    .frame(height: 48)
  }

  private func name(_ words: String, _ page: DeskPage, _ ink: Ink) -> some View {
    Button { desk.page = page } label: { Text(words) }
      .buttonStyle(Chip(on: desk.page == page, fill: ink.button, lit: ink.high, size: 16, wide: false, padding: 18))
      .fixedSize()
      .accessibilityAddTraits(desk.page == page ? .isSelected : [])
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
    let name = { (n: Int) in app.keyNames[((n % 12) + 12) % 12] }
    return VStack(spacing: 8) {
      WheelView(wheel: wheel, ink: Ink.track(t), notes: desk.notes,
                closed: laying ? Set(wheel.spots.filter { desk.way($0) == .cannot }.map { $0.id }) : [],
                name: name, play: { [weak desk] s, on in desk?.chord(s, on: on) }, chosen: desk.chosen)
      ChordBar(wheel: wheel, ink: Ink.track(t), chosen: desk.chosen, closed: laying, name: name, layout: { desk.turnWheel() }) { desk.give($0) }
    }
  }

  /// The rings go round what is held on an instrument; a finger on them holds the key's home chord.
  private func rings(_ t: Int, _ ink: Ink) -> some View {
    let on = app.song.tracks[t].arp
    return ArpHost(rings: ArpRings.now(app.engine, t), ink: ink, at: { [weak app] in app?.engine?.arpSteps(track: app?.song.selected ?? 0) ?? [] }) { desk.rings = $0 }
      .opacity(on ? 1 : 0.5)
      .overlay { if on { NearestTouch(pick: { _, _ in 0 }, changed: { [weak desk] _, down in desk?.ring(on: down) }) } }
      .accessibilityElement()
      .accessibilityLabel("The arp’s three rings")
      .accessibilityHint(on ? "Plays the home chord through the arp" : "")
      .accessibilityAddTraits(on ? .isButton : [])
      .accessibilityAction {
        guard on else { return }
        desk.ring(on: true)
        DispatchQueue.main.asyncAfter(deadline: .now() + 2) { [weak desk] in desk?.ring(on: false) }
      }
  }
}

/// How the chord, or the arp, is played.
struct HandsFoot: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk

  var body: some View {
    let t = app.song.selected, ink = Ink.track(t), now = desk.extras.tracks[t]
    Group {
      if app.looks[t].isKit { Color.clear.frame(height: 50) } else if desk.page == .arp {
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
