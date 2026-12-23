// The look of both apps – the pages of a chord and an arp, and an effect's field, as views: the wheel, the settings under it,
// the rings. What a touch does is the app's own.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit
import GlowCore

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

/// The settings of a chord, a pill each. `turn` changes them.
struct ChordPill: View {
  enum What { case shape, all, finger, strum, voicing, slide, bass }
  let what: What
  let now: PlayerDials
  let ink: Ink
  let turn: ((inout PlayerDials) -> Void) -> Void

  var body: some View {
    switch what {
    case .shape: Pill(title: "Shape", value: HandWords.of(HandWords.shapes, now.shape), ink: ink) { shapes }
    // (where there is room for one pill only: the rest of it in menus of their own)
    case .all:
      Pill(title: "Shape", value: HandWords.of(HandWords.shapes, now.shape), ink: ink) {
        Section { shapes }
        Menu("One finger: " + HandWords.of(HandWords.kinds, now.type).lowercased()) { kinds }
        Menu("Voicing: " + HandWords.of(HandWords.voicings, now.voicing).lowercased()) { voicings }
        Menu("Into the next: " + HandWords.slide(now.slide).lowercased()) { slides }
      }
    case .finger: Pill(title: "One finger", value: HandWords.of(HandWords.kinds, now.type), ink: ink) { kinds }
    case .strum:
      Pill(title: "Strum", value: HandWords.strum(now.strum), ink: ink) {
        ForEach(HandWords.strums.indices, id: \.self) { i in
          let s = HandWords.strums[i]
          Way(words: s.1, on: now.strum == s.0) { turn { $0.strum = s.0 } }
        }
      }
    case .voicing: Pill(title: "Voicing", value: HandWords.of(HandWords.voicings, now.voicing), ink: ink) { voicings }
    case .slide: Pill(title: "Into the next", value: HandWords.slide(now.slide), ink: ink) { slides }
    case .bass:
      Button { turn { $0.bass.toggle() } } label: { PillFace(title: "Low note", value: now.bass ? "On" : "Off", ink: ink, on: now.bass) }
        .buttonStyle(Dims())
        .accessibilityLabel("Low note under each chord")
        .accessibilityValue(now.bass ? "on" : "off")
    }
  }

  private var shapes: some View {
    ForEach(HandWords.shapes.indices, id: \.self) { i in Way(words: HandWords.shapes[i], on: now.shape == i) { turn { $0.shape = i } } }
  }
  private var kinds: some View {
    ForEach(HandWords.kinds.indices, id: \.self) { i in Way(words: HandWords.kinds[i], on: now.type == i) { turn { $0.type = i } } }
  }
  private var voicings: some View {
    ForEach(HandWords.voicings.indices, id: \.self) { i in Way(words: HandWords.voicings[i], on: now.voicing == i) { turn { $0.voicing = i } } }
  }
  @ViewBuilder private var slides: some View {
    Way(words: "At once", on: now.slide == 0) { turn { $0.slide = 0 } }
    Way(words: "Slides a little", on: now.slide > 0 && now.slide < 50) { turn { $0.slide = 25 } }
    Way(words: "Slides", on: now.slide >= 50) { turn { $0.slide = 70 } }
  }
}

/// The settings of an arp: how busy it is over the four pills.
struct ArpSettings: View {
  let now: PlayerDials
  let ink: Ink
  let turn: ((inout PlayerDials) -> Void) -> Void

  var body: some View {
    VStack(spacing: 8) {
      HStack(spacing: 14) {
        Text("Busy").font(.look(15.5)).foregroundColor(Ink.cream.color)
        DotFader(label: "How busy the arp is", value: Double(now.busy) / 100, ink: ink, reset: 0.5) { v in turn { $0.busy = Int((v * 100).rounded()) } }
      }
      .frame(height: 50)
      HStack(spacing: 6) {
        Pill(title: "Rhythm", value: HandWords.of(HandWords.rhythm, now.rhythm), ink: ink) {
          ForEach(HandWords.rhythms.indices, id: \.self) { i in Way(words: HandWords.rhythms[i], on: now.rhythm == i) { turn { $0.rhythm = i } } }
        }
        Pill(title: "Order", value: HandWords.of(HandWords.order, now.order), ink: ink) {
          ForEach(HandWords.orders.indices, id: \.self) { i in Way(words: HandWords.orders[i], on: now.order == i) { turn { $0.order = i } } }
        }
        Pill(title: "Octaves", value: "\(now.octaves)", ink: ink) {
          ForEach(1..<5, id: \.self) { i in Way(words: i == 1 ? "1 octave" : "\(i) octaves", on: now.octaves == i) { turn { $0.octaves = i } } }
        }
        Button { turn { $0.stays.toggle() } } label: { PillFace(title: "Notes stay", value: now.stays ? "On" : "Off", ink: ink, on: now.stays) }
          .buttonStyle(Dims())
          .accessibilityLabel("Notes stay when you let go")
          .accessibilityValue(now.stays ? "on" : "off")
      }
    }
  }
}

/// Where a page has nothing to show for this sound: why, and what helps.
struct HandNote: View {
  let title: String
  let words: String
  let ink: Ink
  /// Offered for a sound of one note at a time.
  var arp: (() -> Void)?
  let sounds: () -> Void

  static func drums(_ ink: Ink, other: String, sounds: @escaping () -> Void) -> HandNote {
    HandNote(title: "Drums play no chords", words: other, ink: ink, sounds: sounds)
  }
  /// No chord comes out of such a sound by itself.
  static func single(_ name: String, _ ink: Ink, arp: @escaping () -> Void, sounds: @escaping () -> Void) -> HandNote {
    HandNote(title: "\(name) plays one note at a time", words: "With the arp on it plays the notes of a chord in turn. Another sound plays them together.", ink: ink, arp: arp, sounds: sounds)
  }

  var body: some View {
    VStack(spacing: 10) {
      Text(title).font(.look(22, .title)).foregroundColor(Ink.cream.color)
      Text(words).font(.look(17, .medium)).lineSpacing(3).foregroundColor(ink.say.color)
      HStack(spacing: 8) {
        if let arp = arp {
          Button(action: arp) { Text("Turn the arp on") }.buttonStyle(Chip(on: true, height: 48, size: 16, wide: false, round: 24, padding: 20)).fixedSize()
        }
        Button(action: sounds) { Text("Choose a sound") }.buttonStyle(Chip(fill: ink.button, height: 48, size: 16, wide: false, round: 24, padding: 20)).fixedSize()
      }
      .padding(.top, 8)
    }
    .multilineTextAlignment(.center)
    .frame(maxWidth: 420, maxHeight: .infinity)
    .frame(maxWidth: .infinity)
  }
}

// MARK: the wheel

/// Every major and minor chord on the circle of fifths, the key's own large and home at the top: a finger plays the one
/// nearest to it, and whatever is played anywhere lights up.
struct WheelView: View {
  let wheel: ChordWheel
  let ink: Ink
  /// The notes that sound.
  let notes: [Int]
  /// The chords that may not be played now.
  var closed: Set<Int> = []
  /// A key's name by its number, 0 C ... 11 B.
  let name: (Int) -> String
  /// A chord goes down or comes up.
  let play: (ChordWheel.Spot, Bool) -> Void
  @State private var down: Set<Int> = []

  var body: some View {
    let heard = wheel.heard(notes)
    GeometryReader { geo in
      let r = Double(min(geo.size.width, geo.size.height)) / 2, x = Double(geo.size.width) / 2, y = Double(geo.size.height) / 2
      ZStack {
        ForEach(wheel.spots) { s in
          let words = Said.key(name(s.root)) + s.kind.sign
          spot(s, words, lit: down.contains(s.id) || heard?.id == s.id, size: 2 * s.radius * r)
            .opacity(closed.contains(s.id) ? 0.3 : 1)
            .position(x: x + s.x * r, y: y + s.y * r)
            .accessibilityElement(children: .ignore)
            .accessibilityLabel(words + (s.home ? ", home" : s.fits ? "" : ", outside the key"))
            .accessibilityAddTraits(.isButton)
            .accessibilityAction {
              play(s, true)
              DispatchQueue.main.asyncAfter(deadline: .now() + 0.8) { play(s, false) }
            }
        }
        Group {
          if let h = heard {
            Text(Said.key(name(h.root)) + h.kind.sign).font(.look(CGFloat(max(22, r * 0.17)), .title)).foregroundColor(ink.high.color)
          } else if !closed.isEmpty {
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
          play(s, on)
        })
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
        // (a small one's circle hardly shows: its name may be a little wider than it, so that it can be read on a small wheel)
        .lineLimit(1).minimumScaleFactor(0.6).padding(.horizontal, s.fits ? 2 : 0).frame(width: s.fits ? size : size * 1.3)
    }
  }
}

// MARK: the rings

enum ArpRings {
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

struct ArpHost: UIViewRepresentable {
  let rings: [ArpRing]
  let ink: Ink
  /// The step each ring is at; empty: it does not play. Read as it draws.
  let at: () -> [Int]
  /// The view, so that it can be woken when something plays.
  let made: (ArpSurface) -> Void

  func makeUIView(context: Context) -> ArpSurface {
    let v = ArpSurface()
    v.at = at
    made(v)
    return v
  }

  func updateUIView(_ v: ArpSurface, context: Context) {
    v.at = at
    v.ink = ink
    v.rings = rings
  }
}

// MARK: an effect's field

struct FieldHost: UIViewRepresentable {
  let dial: EffectDial
  let answer: SoundPictures.Answer?
  /// It is on: a finger is there, or it is left on.
  let on: Bool
  /// The finger is on the field at these knobs; nil: it left.
  let touched: ((x: Double, y: Double)?) -> Void

  func makeUIView(context: Context) -> FieldSurface { FieldSurface() }

  func updateUIView(_ v: FieldSurface, context: Context) {
    v.touched = touched
    v.knobs = (dial.x, dial.y)
    v.stays = on
    v.answer = answer
  }
}
