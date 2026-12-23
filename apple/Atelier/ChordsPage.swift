// ATELIER for the iPad – a player's chords and its arp. The wheel: every major and minor chord on the circle of fifths, the
// key's own large and home at the top; a tap plays one, and whatever is played anywhere lights up. The rings: the arp as it
// goes round, its three layers.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit
import GlowCore

struct ChordsPage: View {
  @EnvironmentObject private var desk: StageDesk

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
            ChordHalf().frame(maxWidth: .infinity)
            Rectangle().fill(ink.button.color).frame(width: 2).padding(.vertical, 6).padding(.horizontal, 20)
            ArpHalf().frame(maxWidth: .infinity)
          }
        } else {
          VStack(spacing: 0) {
            ChordHalf().frame(maxHeight: .infinity)
            Rectangle().fill(ink.button.color).frame(height: 2).padding(.vertical, 12)
            ArpHalf().frame(maxHeight: .infinity)
          }
        }
      }
      .padding(.horizontal, 22)
      .padding(.vertical, 14)
    }
  }
}

/// A half's name and its switch.
private struct HalfTitle: View {
  let words: String
  let on: Bool
  let ink: Ink
  let flip: () -> Void
  var body: some View {
    HStack {
      Text(words).font(.look(24, .title)).tracking(-0.3).foregroundColor(Ink.cream.color).accessibilityAddTraits(.isHeader)
      Spacer()
      Button(action: flip) { if on { Label("On", systemImage: "checkmark") } else { Text("Off") } }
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

private struct ChordHalf: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk

  private static let shapes = ["Fifth", "Triad", "Seventh", "Ninth", "Eleventh", "Harder is fuller"]
  private static let strums = [(0, "Off"), (30, "Quick, upwards"), (70, "Slow, upwards"), (-30, "Quick, downwards"), (-70, "Slow, downwards")]
  private static let voicings = ["As played", "Nearest", "Four voices"]
  private static let kinds = ["The key’s own", "Major", "Minor", "Diminished", "Half diminished", "Augmented", "Suspended second", "Suspended fourth"]

  var body: some View {
    let t = desk.front, ink = Ink.track(t), c = desk.dials.tracks[t]
    VStack(spacing: 8) {
      HalfTitle(words: "Chords", on: c.chords, ink: ink) { desk.turnTrack { $0.chords.toggle() } }
      Wheel(live: model.live, ink: ink).frame(maxWidth: .infinity, maxHeight: .infinity)
      HStack(spacing: 6) {
        Pill(title: "Shape", value: ChordHalf.shapes[min(5, max(0, c.shape))], ink: ink) {
          ForEach(ChordHalf.shapes.indices, id: \.self) { i in Way(words: ChordHalf.shapes[i], on: c.shape == i) { desk.turnTrack { $0.shape = i } } }
        }
        Pill(title: "One finger", value: ChordHalf.kinds[min(7, max(0, c.type))], ink: ink) {
          ForEach(ChordHalf.kinds.indices, id: \.self) { i in Way(words: ChordHalf.kinds[i], on: c.type == i) { desk.turnTrack { $0.type = i } } }
        }
        Pill(title: "Strum", value: strum(c.strum), ink: ink) {
          ForEach(ChordHalf.strums.indices, id: \.self) { i in
            let s = ChordHalf.strums[i]
            Way(words: s.1, on: c.strum == s.0) { desk.turnTrack { $0.strum = s.0 } }
          }
        }
      }
      HStack(spacing: 6) {
        Pill(title: "Voicing", value: ChordHalf.voicings[min(2, max(0, c.voicing))], ink: ink) {
          ForEach(ChordHalf.voicings.indices, id: \.self) { i in Way(words: ChordHalf.voicings[i], on: c.voicing == i) { desk.turnTrack { $0.voicing = i } } }
        }
        Pill(title: "Into the next", value: c.slide == 0 ? "At once" : c.slide < 50 ? "Slides a little" : "Slides", ink: ink) {
          Way(words: "At once", on: c.slide == 0) { desk.turnTrack { $0.slide = 0 } }
          Way(words: "Slides a little", on: c.slide > 0 && c.slide < 50) { desk.turnTrack { $0.slide = 25 } }
          Way(words: "Slides", on: c.slide >= 50) { desk.turnTrack { $0.slide = 70 } }
        }
        Button { desk.turnTrack { $0.bass.toggle() } } label: { PillFace(title: "Low note", value: c.bass ? "On" : "Off", ink: ink, on: c.bass) }
          .buttonStyle(Dims())
          .accessibilityLabel("Low note under each chord")
          .accessibilityValue(c.bass ? "on" : "off")
      }
    }
  }

  private func strum(_ v: Int) -> String { v == 0 ? "Off" : (abs(v) < 50 ? "Quick " : "Slow ") + (v > 0 ? "up" : "down") }
}

private struct Wheel: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  @ObservedObject var live: StageLive
  let ink: Ink

  var body: some View {
    if let engine = model.engine {
      let look = NoteLook(engine: engine, track: desk.front), wheel = ChordWheel(key: look.key, scale: look.scale)
      let notes = desk.front < live.now.sounding.count ? live.now.sounding[desk.front] : [], heard = wheel.heard(notes)
      GeometryReader { geo in
        let r = Double(min(geo.size.width, geo.size.height)) / 2, x = Double(geo.size.width) / 2, y = Double(geo.size.height) / 2
        ZStack {
          ForEach(wheel.spots) { s in
            let name = Said.key(engine.keyName(s.root)) + s.kind.sign, d = max(44, 2 * s.radius * r)
            HoldButton(changed: { desk.chord(s, on: $0) }) { down in
              spot(s, name, lit: down || heard?.id == s.id, size: 2 * s.radius * r).frame(width: d, height: d)
            }
            .position(x: x + s.x * r, y: y + s.y * r)
            .accessibilityElement(children: .ignore)
            .accessibilityLabel(name + (s.home ? ", home" : s.fits ? "" : ", outside the key"))
            .accessibilityAddTraits(.isButton)
          }
          Text(heard.map { Said.key(engine.keyName($0.root)) + $0.kind.sign } ?? "").font(.look(CGFloat(max(22, r * 0.17)), .title)).foregroundColor(ink.high.color)
            .position(x: x, y: y)
            .allowsHitTesting(false)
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

private struct ArpHalf: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk

  private static let rhythms = ["Sixteenths", "Triplets", "Two parts, sixteenths", "Two parts, dotted", "Two parts, one after the other", "Two parts, falling", "Three parts", "My triplets", "Triplet march", "Wonky"]
  private static let orders = ["The rhythm’s own", "Up", "Down", "Up and down", "Down and up", "Up twice, down", "Down twice, up", "As played", "Any", "Shuffled"]

  var body: some View {
    let t = desk.front, ink = Ink.track(t), a = desk.dials.tracks[t], rings = ArpHalf.rings(model.engine, t)
    VStack(spacing: 8) {
      HalfTitle(words: "Arp", on: a.arp, ink: ink) { desk.turnTrack { $0.arp.toggle() } }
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
        Pill(title: "Rhythm", value: ArpHalf.rhythms[min(9, max(0, a.rhythm))], ink: ink) {
          ForEach(ArpHalf.rhythms.indices, id: \.self) { i in Way(words: ArpHalf.rhythms[i], on: a.rhythm == i) { desk.turnTrack { $0.rhythm = i } } }
        }
        Pill(title: "Order", value: ArpHalf.orders[min(9, max(0, a.order))], ink: ink) {
          ForEach(ArpHalf.orders.indices, id: \.self) { i in Way(words: ArpHalf.orders[i], on: a.order == i) { desk.turnTrack { $0.order = i } } }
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

  /// The rings as the engine plays them now.
  static func rings(_ engine: GlowEngine?, _ t: Int) -> [ArpRing] {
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
