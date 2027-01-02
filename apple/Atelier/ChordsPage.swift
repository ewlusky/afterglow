// ATELIER for the iPad – a player's chords and its arp. The wheel: every major and minor chord on the circle of fifths, the
// key's own large and home at the top; a tap plays one, and whatever is played anywhere lights up. The rings: the arp as it
// goes round, its three layers.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

struct ChordsPage: View {
  @EnvironmentObject private var desk: StageDesk
  /// Where there is room for one of the two: the arp is up.
  @State private var arp = false

  var body: some View {
    let ink = Ink.track(desk.front), kit = desk.strip(desk.front)?.kit ?? false
    GeometryReader { geo in
      Group {
        if kit {
          HandNote.drums(ink, other: "Pick another player, or give this one a sound with notes.") { desk.panel = .sounds }
        } else if geo.size.width > 760 {
          HStack(spacing: 0) {
            ChordHalf(beside: false) { HalfTitle(words: "Chords", what: .chords) }.frame(maxWidth: .infinity)
            Rectangle().fill(ink.button.color).frame(width: 2).padding(.vertical, 6).padding(.horizontal, 20)
            ArpHalf { HalfTitle(words: "Arp", what: .arp) }.frame(maxWidth: .infinity)
          }
        } else if geo.size.height > 700 {
          VStack(spacing: 0) {
            ChordHalf(beside: true) { HalfTitle(words: "Chords", what: .chords) }.frame(maxHeight: .infinity)
            Rectangle().fill(ink.button.color).frame(height: 2).padding(.vertical, 12)
            ArpHalf { HalfTitle(words: "Arp", what: .arp) }.frame(maxHeight: .infinity)
          }
        } else if arp {
          ArpHalf { both }
        } else {
          ChordHalf(beside: geo.size.height < 540) { both }
        }
      }
      .padding(.horizontal, 22)
      .padding(.vertical, 14)
    }
  }

  /// Both names where only one half fits: the other's name brings it.
  private var both: some View {
    HStack(spacing: 20) {
      name("Chords", !arp) { arp = false }
      name("Arp", arp) { arp = true }
      Spacer()
      HalfSwitch(words: arp ? "Arp" : "Chords", what: arp ? .arp : .chords)
    }
  }

  private func name(_ words: String, _ on: Bool, _ go: @escaping () -> Void) -> some View {
    Button(action: go) { Text(words).font(.look(24, .title)).tracking(-0.3).foregroundColor((on ? Ink.cream : Ink.track(desk.front).say.mix(Ink.track(desk.front).panel, 0.35)).color).frame(minHeight: 44).contentShape(Rectangle()) }
      .buttonStyle(Dims())
      .accessibilityAddTraits(on ? .isSelected : [])
  }
}

enum Half { case chords, arp }

/// A half's name and its switch.
private struct HalfTitle: View {
  let words: String
  let what: Half
  var body: some View {
    HStack {
      Text(words).font(.look(24, .title)).tracking(-0.3).foregroundColor(Ink.cream.color).accessibilityAddTraits(.isHeader)
      Spacer()
      HalfSwitch(words: words, what: what)
    }
  }
}

struct HalfSwitch: View {
  @EnvironmentObject private var desk: StageDesk
  let words: String
  let what: Half
  var body: some View {
    let d = desk.dials.tracks[desk.front], on = what == .arp ? d.arp : d.chords, ink = Ink.track(desk.front)
    HStack {
      Button { desk.turnTrack { if what == .arp { $0.arp.toggle() } else { $0.chords.toggle() } } } label: { if on { Label("On", systemImage: "checkmark") } else { Text("Off") } }
        .buttonStyle(Chip(on: on, fill: ink.button, lit: Ink.cream, size: 16, wide: false, padding: 18))
        .fixedSize()
        .accessibilityLabel(words)
        .accessibilityValue(on ? "on" : "off")
        .accessibilityAddTraits(on ? .isSelected : [])
    }
  }
}

// MARK: the chords

struct ChordHalf<Title: View>: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  /// The settings stand beside the wheel, not under it: it has more width than height.
  let beside: Bool
  /// The chords alone, as large as they can be.
  var settings = true
  /// There is little room beside the title.
  var tight = false
  @ViewBuilder let title: () -> Title

  var body: some View {
    let t = desk.front, ink = Ink.track(t)
    VStack(spacing: 8) {
      HStack(spacing: 8) {
        title()
        if !desk.isSingle(t) { ChordLayoutButton(inKey: desk.book.inKey, ink: ink, words: !tight) { desk.turnWheel() } }
      }
      if desk.isSingle(t) {
        HandNote.single(desk.names[t], ink, arp: {
          desk.turnTrack {
            $0.arp = true
            $0.chords = true
          }
        }) { desk.openSounds() }
      } else if beside {
        HStack(spacing: 16) {
          Wheel(live: model.live, ink: ink).frame(maxWidth: .infinity, maxHeight: .infinity)
          VStack(spacing: 6) {
            Spacer(minLength: 0)
            HStack(spacing: 6) { pill(.shape); pill(.finger) }
            HStack(spacing: 6) { pill(.strum); pill(.voicing) }
            HStack(spacing: 6) { pill(.slide); pill(.bass) }
            Spacer(minLength: 0)
          }
          .frame(maxWidth: 300)
        }
      } else {
        Wheel(live: model.live, ink: ink).frame(maxWidth: .infinity, maxHeight: .infinity)
        if settings {
          HStack(spacing: 6) { pill(.shape); pill(.finger); pill(.strum) }
          HStack(spacing: 6) { pill(.voicing); pill(.slide); pill(.bass) }
        }
      }
    }
  }

  private func pill(_ what: ChordPill.What) -> some View {
    ChordPill(what: what, now: desk.dials.tracks[desk.front], ink: Ink.track(desk.front)) { desk.turnTrack($0) }
  }
}

private struct Wheel: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  @ObservedObject var live: StageLive
  let ink: Ink

  var body: some View {
    if let engine = model.engine {
      let wheel = desk.wheel(engine)
      // (into a loop go the chords that the player makes by itself: the others rest meanwhile)
      let laying = model.picture.recording == desk.front && desk.dials.tracks[desk.front].chords
      // (made out here: a view's closure holds the desk, and one inside it can't hold it weakly)
      let play: (ChordWheel.Spot, Bool) -> Void = { [weak desk] s, on in desk?.chord(s, on: on) }
      let key: (Int) -> Void = { [weak desk] n in desk?.edit(.key(n)) }
      let string: (Int, Int?) -> Void = { [weak desk] n, at in desk?.string(n, at) }
      VStack(spacing: 8) {
        ChordsAndStrings(strings: wheel.inKey || desk.book.piano) {
          WheelView(wheel: wheel, ink: ink, notes: desk.front < live.now.sounding.count ? live.now.sounding[desk.front] : [], arp: desk.dials.tracks[desk.front].arp,
                  closed: laying ? Set(wheel.spots.filter { desk.way($0) == .cannot }.map { $0.id }) : [],
                  play: play, chosen: desk.chosen)
        } under: {
          if let s = desk.tuned(wheel) {
            if desk.book.piano {
              ChordPiano(chord: s.voiced, sounding: desk.front < live.now.sounding.count ? live.now.sounding[desk.front] : [], ink: ink, root: s.root, closed: laying,
                         stays: true, name: wheel.says(s), tap: key)
            } else {
              StringsView(ringing: desk.strings, notes: ChordStrings.notes(s), ink: ink, root: s.root, closed: desk.stringsRest, name: wheel.says(s), play: string)
            }
          }
        }
        if let s = desk.tuned(wheel) {
          ChordHead(wheel: wheel, spot: s, ink: ink, closed: laying, piano: desk.book.piano,
                  edit: { [weak desk] in desk?.edit($0) }, turnPiano: { [weak desk] in desk?.turnPiano() })
        }
      }
    }
  }
}

// MARK: the arp

struct ArpHalf<Title: View>: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  /// Rows of steps, not rings.
  var steps = false
  @ViewBuilder let title: () -> Title

  var body: some View {
    let t = desk.front, ink = Ink.track(t), a = desk.dials.tracks[t], rings = ArpRings.now(model.engine, t)
    VStack(spacing: 8) {
      title()
      if steps {
        ArpHost(rings: rings, ink: ink, rows: true, at: { [weak desk] in desk?.arpAt() ?? [] }) { desk.shows($0) }.frame(maxWidth: .infinity, maxHeight: .infinity).opacity(a.arp ? 1 : 0.55)
          .accessibilityLabel("The arp’s three layers, step by step")
      } else {
        lit(rings, ink, a.arp)
      }
      ArpSettings(now: a, ink: ink) { desk.turnTrack($0) }
    }
  }

  private func lit(_ rings: [ArpRing], _ ink: Ink, _ on: Bool) -> some View {
    let at: () -> [Int] = { [weak desk] in desk?.arpAt() ?? [] }
    return GeometryReader { geo in
      HStack(spacing: 10) {
        ArpHost(rings: rings, ink: ink, at: at) { desk.shows($0) }.frame(maxWidth: .infinity, maxHeight: .infinity).opacity(on ? 1 : 0.55)
          .accessibilityLabel("The arp’s three rings")
        VStack(alignment: .leading, spacing: 6) {
          ring(0, "Outer ring", rings, "as you play it", ink)
          ring(1, "Middle ring", rings, "an octave down", ink)
          ring(2, "Inner ring", rings, "an octave up", ink)
        }
        .frame(width: min(150, geo.size.width * 0.34))
      }
    }
  }

  private func ring(_ l: Int, _ name: String, _ rings: [ArpRing], _ where_: String, _ ink: Ink) -> some View {
    let on = l < rings.count && rings[l].on && rings[l].played > 0
    return VStack(alignment: .leading, spacing: 1) {
      HStack(spacing: 8) {
        Circle().fill(ArpLight.colour(l, ink).color).frame(width: 13, height: 13)
        Text(name).font(.look(15.5)).foregroundColor(Ink.cream.color)
      }
      Text(on ? rings[l].said : "silent in this rhythm").font(.look(14, .medium)).foregroundColor(ink.say.color)
      if on { Text(where_).font(.look(14, .medium)).foregroundColor(ink.say.color) }
    }
    .lineLimit(1)
    .minimumScaleFactor(0.7)
    .opacity(on ? 1 : 0.6)
    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .leading)
    .accessibilityElement(children: .combine)
  }
}
