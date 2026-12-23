// ATELIER for the iPad – a player's chords and its arp. The wheel: every major and minor chord on the circle of fifths, the
// key's own large and home at the top; a tap plays one, and whatever is played anywhere lights up. The rings: the arp as it
// goes round, its three layers.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit
import GlowCore

struct ChordsPage: View {
  @EnvironmentObject private var desk: StageDesk
  /// Where there is room for one of the two: the arp is up.
  @State private var arp = false

  var body: some View {
    let ink = Ink.track(desk.front), kit = desk.strip(desk.front)?.kit ?? false
    GeometryReader { geo in
      Group {
        if kit {
          VStack(spacing: 10) {
            Text("Drums play no chords").font(.look(24, .title)).foregroundColor(Ink.cream.color)
            Text("Pick another player, or give this one a sound with notes.").font(.look(17, .medium)).foregroundColor(ink.say.color)
            Button { desk.panel = .sounds } label: { Text("Choose a sound") }.buttonStyle(Chip(fill: ink.button, height: 48, size: 16, wide: false, round: 24, padding: 22)).fixedSize().padding(.top, 8)
          }
          .frame(maxWidth: .infinity, maxHeight: .infinity)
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

private enum Half { case chords, arp }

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

private struct HalfSwitch: View {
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

/// A setting with a few ways: its name, the way it stands, and a menu of all.
struct Pill<Choices: View>: View {
  let title: String
  let value: String
  let ink: Ink
  @ViewBuilder let choices: () -> Choices
  var body: some View {
    Menu { choices() } label: { PillFace(title: title, value: value, ink: ink) }
      .accessibilityLabel(title)
      .accessibilityValue(value)
  }
}

struct PillFace: View {
  let title: String
  let value: String
  let ink: Ink
  var on = false
  var body: some View {
    VStack(spacing: 1) {
      Text(title).font(.look(13.5, .medium)).foregroundColor((on ? Ink.onLight : ink.say).color)
      Text(value).font(.look(15.5)).foregroundColor((on ? Ink.onLight : Ink.cream).color)
    }
    .lineLimit(1)
    .minimumScaleFactor(0.65)
    .padding(.horizontal, 8)
    .frame(maxWidth: .infinity, minHeight: 50, maxHeight: 50)
    .background(RoundedRectangle(cornerRadius: 16, style: .continuous).fill((on ? Ink.cream : ink.button).color))
    .contentShape(Rectangle())
  }
}

/// A row of a menu, ticked when it is the way it stands.
struct Way: View {
  let words: String
  let on: Bool
  let act: () -> Void
  var body: some View { Button(action: act) { if on { Label(words, systemImage: "checkmark") } else { Text(words) } } }
}

// MARK: the chords

private struct ChordHalf<Title: View>: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  /// The settings stand beside the wheel, not under it: it has more width than height.
  let beside: Bool
  @ViewBuilder let title: () -> Title

  private let shapes = ["Fifth", "Triad", "Seventh", "Ninth", "Eleventh", "Harder is fuller"]
  private let ways = [(0, "Off"), (30, "Quick, upwards"), (70, "Slow, upwards"), (-30, "Quick, downwards"), (-70, "Slow, downwards")]
  private let voicings = ["As played", "Nearest", "Four voices"]
  private let kinds = ["The key’s own", "Major", "Minor", "Diminished", "Half diminished", "Augmented", "Suspended second", "Suspended fourth"]

  var body: some View {
    let t = desk.front, ink = Ink.track(t), c = desk.dials.tracks[t]
    VStack(spacing: 8) {
      title()
      if desk.isSingle(t) { single(ink) } else if beside {
        HStack(spacing: 16) {
          Wheel(live: model.live, ink: ink).frame(maxWidth: .infinity, maxHeight: .infinity)
          VStack(spacing: 6) {
            Spacer(minLength: 0)
            HStack(spacing: 6) { shape(c, ink); finger(c, ink) }
            HStack(spacing: 6) { strums(c, ink); voicing(c, ink) }
            HStack(spacing: 6) { slide(c, ink); bass(c, ink) }
            Spacer(minLength: 0)
          }
          .frame(maxWidth: 300)
        }
      } else {
        Wheel(live: model.live, ink: ink).frame(maxWidth: .infinity, maxHeight: .infinity)
        HStack(spacing: 6) { shape(c, ink); finger(c, ink); strums(c, ink) }
        HStack(spacing: 6) { voicing(c, ink); slide(c, ink); bass(c, ink) }
      }
    }
  }

  /// A sound of one note at a time: no chord comes out of it by itself.
  private func single(_ ink: Ink) -> some View {
    VStack(spacing: 10) {
      Text("\(desk.names[desk.front]) plays one note at a time").font(.look(22, .title)).foregroundColor(Ink.cream.color)
      Text("With the arp on it plays the notes of a chord in turn. Another sound plays them together.").font(.look(17, .medium)).lineSpacing(3).foregroundColor(ink.say.color)
      HStack(spacing: 8) {
        Button {
          desk.turnTrack {
            $0.arp = true
            $0.chords = true
          }
        } label: { Text("Turn the arp on") }.buttonStyle(Chip(on: true, height: 48, size: 16, wide: false, round: 24, padding: 22)).fixedSize()
        Button { desk.panel = .sounds } label: { Text("Choose a sound") }.buttonStyle(Chip(fill: ink.button, height: 48, size: 16, wide: false, round: 24, padding: 22)).fixedSize()
      }
      .padding(.top, 8)
    }
    .multilineTextAlignment(.center)
    .frame(maxWidth: 420, maxHeight: .infinity)
    .frame(maxWidth: .infinity)
  }

  private func shape(_ c: Dials.Track, _ ink: Ink) -> some View {
    Pill(title: "Shape", value: shapes[min(5, max(0, c.shape))], ink: ink) {
      ForEach(shapes.indices, id: \.self) { i in Way(words: shapes[i], on: c.shape == i) { desk.turnTrack { $0.shape = i } } }
    }
  }
  private func finger(_ c: Dials.Track, _ ink: Ink) -> some View {
    Pill(title: "One finger", value: kinds[min(7, max(0, c.type))], ink: ink) {
      ForEach(kinds.indices, id: \.self) { i in Way(words: kinds[i], on: c.type == i) { desk.turnTrack { $0.type = i } } }
    }
  }
  private func strums(_ c: Dials.Track, _ ink: Ink) -> some View {
    Pill(title: "Strum", value: strum(c.strum), ink: ink) {
      ForEach(ways.indices, id: \.self) { i in
        let s = ways[i]
        Way(words: s.1, on: c.strum == s.0) { desk.turnTrack { $0.strum = s.0 } }
      }
    }
  }
  private func voicing(_ c: Dials.Track, _ ink: Ink) -> some View {
    Pill(title: "Voicing", value: voicings[min(2, max(0, c.voicing))], ink: ink) {
      ForEach(voicings.indices, id: \.self) { i in Way(words: voicings[i], on: c.voicing == i) { desk.turnTrack { $0.voicing = i } } }
    }
  }
  private func slide(_ c: Dials.Track, _ ink: Ink) -> some View {
    Pill(title: "Into the next", value: c.slide == 0 ? "At once" : c.slide < 50 ? "Slides a little" : "Slides", ink: ink) {
      Way(words: "At once", on: c.slide == 0) { desk.turnTrack { $0.slide = 0 } }
      Way(words: "Slides a little", on: c.slide > 0 && c.slide < 50) { desk.turnTrack { $0.slide = 25 } }
      Way(words: "Slides", on: c.slide >= 50) { desk.turnTrack { $0.slide = 70 } }
    }
  }
  private func bass(_ c: Dials.Track, _ ink: Ink) -> some View {
    Button { desk.turnTrack { $0.bass.toggle() } } label: { PillFace(title: "Low note", value: c.bass ? "On" : "Off", ink: ink, on: c.bass) }
      .buttonStyle(Dims())
      .accessibilityLabel("Low note under each chord")
      .accessibilityValue(c.bass ? "on" : "off")
  }

  private func strum(_ v: Int) -> String { v == 0 ? "Off" : (abs(v) < 50 ? "Quick " : "Slow ") + (v > 0 ? "up" : "down") }
}

private struct Wheel: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  @ObservedObject var live: StageLive
  let ink: Ink
  @State private var down: Set<Int> = []

  var body: some View {
    if let engine = model.engine {
      let look = NoteLook(engine: engine, track: desk.front), wheel = ChordWheel(key: look.key, scale: look.scale)
      let notes = desk.front < live.now.sounding.count ? live.now.sounding[desk.front] : [], heard = wheel.heard(notes)
      // (into a loop go the chords that the player makes by itself: the others rest meanwhile)
      let laying = model.picture.recording == desk.front && desk.dials.tracks[desk.front].chords
      let closed = laying ? Set(wheel.spots.filter { desk.way($0) == .cannot }.map { $0.id }) : []
      GeometryReader { geo in
        let r = Double(min(geo.size.width, geo.size.height)) / 2, x = Double(geo.size.width) / 2, y = Double(geo.size.height) / 2
        ZStack {
          ForEach(wheel.spots) { s in
            let name = Said.key(engine.keyName(s.root)) + s.kind.sign
            spot(s, name, lit: down.contains(s.id) || heard?.id == s.id, size: 2 * s.radius * r)
              .opacity(closed.contains(s.id) ? 0.3 : 1)
              .position(x: x + s.x * r, y: y + s.y * r)
              .accessibilityElement(children: .ignore)
              .accessibilityLabel(name + (s.home ? ", home" : s.fits ? "" : ", outside the key"))
              .accessibilityAddTraits(.isButton)
              .accessibilityAction {
                desk.chord(s, on: true)
                DispatchQueue.main.asyncAfter(deadline: .now() + 0.8) { [weak desk] in desk?.chord(s, on: false) }
              }
          }
          Group {
            if let h = heard { Text(Said.key(engine.keyName(h.root)) + h.kind.sign).font(.look(CGFloat(max(22, r * 0.17)), .title)).foregroundColor(ink.high.color) } else if !closed.isEmpty {
              Text("The loop takes\nthe bright ones").font(.look(14, .medium)).foregroundColor(ink.say.color).multilineTextAlignment(.center)
            }
          }
          .position(x: x, y: y)
          // (each finger plays the chord nearest to it: the spots are close together, and none is in another's way)
          NearestTouch(pick: { at, size in
            let r = Double(min(size.width, size.height)) / 2
            guard r > 0 else { return nil }
            let x = (Double(at.x) - Double(size.width) / 2) / r, y = (Double(at.y) - Double(size.height) / 2) / r
            return wheel.near(x, y).flatMap { closed.contains($0) ? nil : $0 }
          }, changed: { i, on in
            guard let s = wheel.spots.first(where: { $0.id == i }) else { return }
            if on { down.insert(i) } else { down.remove(i) }
            desk.chord(s, on: on)
          })
        }
      }
    }
  }

  private func spot(_ s: ChordWheel.Spot, _ name: String, lit: Bool, size: Double) -> some View {
    let fill = lit ? ink.hot : s.fits ? ink.rest.mix(ink.panel, 0.25) : ink.panel.mix(Ink.ground, 0.28)
    return ZStack {
      if lit { Circle().fill(ink.main.color).opacity(0.35).frame(width: size * 1.28, height: size * 1.28) }
      Circle().fill(fill.color).frame(width: size, height: size)
      if s.home { Circle().strokeBorder(Ink.cream.color, lineWidth: 2.5).frame(width: size + 1, height: size + 1) }
      Text(name).font(.look(s.fits ? 19 : 14.5, s.fits ? .title : .medium)).foregroundColor((lit ? Ink.onLight : s.fits ? Ink.cream : ink.say.mix(ink.panel, 0.25)).color)
        .lineLimit(1).minimumScaleFactor(0.6).padding(.horizontal, 3).frame(width: size)
    }
  }
}

// MARK: the arp

private struct ArpHalf<Title: View>: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  @ViewBuilder let title: () -> Title

  private let rhythms = ["Sixteenths", "Triplets", "Two parts, sixteenths", "Two parts, dotted", "Two parts, one after the other", "Two parts, falling", "Three parts", "My triplets", "Triplet march", "Wonky"]
  private let orders = ["The rhythm’s own", "Up", "Down", "Up and down", "Down and up", "Up twice, down", "Down twice, up", "As played", "Any", "Shuffled"]
  /// The same in a pill's width.
  private let rhythm = ["Sixteenths", "Triplets", "Two, sixteenths", "Two, dotted", "Two, in turn", "Two, falling", "Three parts", "My triplets", "Triplet march", "Wonky"]
  private let order = ["Its own", "Up", "Down", "Up, down", "Down, up", "Up, up, down", "Down, down, up", "As played", "Any", "Shuffled"]

  var body: some View {
    let t = desk.front, ink = Ink.track(t), a = desk.dials.tracks[t], rings = ArpRings.now(model.engine, t)
    VStack(spacing: 8) {
      title()
      GeometryReader { geo in
        HStack(spacing: 10) {
          ArpHost(rings: rings, ink: ink, track: t).frame(maxWidth: .infinity, maxHeight: .infinity).opacity(a.arp ? 1 : 0.55)
            .accessibilityLabel("The arp’s three rings")
          VStack(alignment: .leading, spacing: 6) {
            ring(0, "Outer ring", rings, "as you play it", ink)
            ring(1, "Middle ring", rings, "an octave down", ink)
            ring(2, "Inner ring", rings, "an octave up", ink)
          }
          .frame(width: min(150, geo.size.width * 0.34))
        }
      }
      HStack(spacing: 14) {
        Text("Busy").font(.look(15.5)).foregroundColor(Ink.cream.color)
        DotFader(label: "How busy the arp is", value: Double(a.busy) / 100, ink: ink, reset: 0.5) { v in desk.turnTrack { $0.busy = Int((v * 100).rounded()) } }
      }
      .frame(height: 50)
      HStack(spacing: 6) {
        Pill(title: "Rhythm", value: rhythm[min(9, max(0, a.rhythm))], ink: ink) {
          ForEach(rhythms.indices, id: \.self) { i in Way(words: rhythms[i], on: a.rhythm == i) { desk.turnTrack { $0.rhythm = i } } }
        }
        Pill(title: "Order", value: order[min(9, max(0, a.order))], ink: ink) {
          ForEach(orders.indices, id: \.self) { i in Way(words: orders[i], on: a.order == i) { desk.turnTrack { $0.order = i } } }
        }
        Pill(title: "Octaves", value: "\(a.octaves)", ink: ink) {
          ForEach(1..<5, id: \.self) { i in Way(words: i == 1 ? "1 octave" : "\(i) octaves", on: a.octaves == i) { desk.turnTrack { $0.octaves = i } } }
        }
        Button { desk.turnTrack { $0.stays.toggle() } } label: { PillFace(title: "Notes stay", value: a.stays ? "On" : "Off", ink: ink, on: a.stays) }
          .buttonStyle(Dims())
          .accessibilityLabel("Notes stay when you let go")
          .accessibilityValue(a.stays ? "on" : "off")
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

private enum ArpRings {
  /// The rings as the engine plays them now.
  static func now(_ engine: GlowEngine?, _ t: Int) -> [ArpRing] {
    guard let engine = engine else { return [] }
    let n = glow_names_of(engine.raw).pointee
    return (0..<3).map { l in
      // (the engine answers for one layer, then says the rest of it)
      let on = n.g_arp_layer(Int32(t), Int32(l)) != 0
      return ArpRing(on: on, steps: Int(n.g_arp_steps()), hits: n.g_arp_hits(), length: Int(n.g_arp_len96()))
    }
  }
}

private struct ArpHost: UIViewRepresentable {
  @EnvironmentObject private var desk: StageDesk
  let rings: [ArpRing]
  let ink: Ink
  let track: Int

  func makeUIView(context: Context) -> ArpSurface {
    let v = ArpSurface()
    v.at = { [weak desk] in
      guard let desk = desk, let live = desk.model?.live.now, desk.front < live.arps.count else { return [] }
      return live.arps[desk.front]
    }
    desk.shows(v)
    return v
  }

  func updateUIView(_ v: ArpSurface, context: Context) {
    v.ink = ink
    v.rings = rings
  }
}
