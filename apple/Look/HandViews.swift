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
  /// The place of the chord that is being changed (ChordWheel.Spot.place).
  var chosen: Int?
  @State private var down: Set<Int> = []
  @Environment(\.accessibilityReduceMotion) private var calm

  var body: some View {
    // (another layout is another view: what a finger held on the one before is let go)
    if wheel.inKey { tiles.id(true) } else { circle.id(false) }
  }

  private func words(_ s: ChordWheel.Spot) -> String { Said.key(name(s.root)) + s.kind.sign }

  private func says(_ s: ChordWheel.Spot) -> some ViewModifier {
    Spoken(words: words(s) + (s.home ? ", home" : s.fits ? "" : ", outside the key") + (s.shape == .own ? "" : ", changed"), chosen: chosen == s.place) { play(s, $0) }
  }

  /// The chords of the key by their steps.
  private var tiles: some View {
    let heard = wheel.heard(notes, down: down)
    return GeometryReader { geo in
      let w = Double(geo.size.width), h = Double(geo.size.height), gap = 8.0
      ZStack {
        ForEach(wheel.spots.indices, id: \.self) { i in
          let s = wheel.spots[i], t = ChordWheel.tile(i, of: wheel.spots.count), lit = down.contains(s.id) || heard?.id == s.id
          tile(s, lit: lit)
            .frame(width: max(1, w * t.w - gap), height: max(1, h * t.h - gap))
            .scaleEffect(lit && !calm ? 1.03 : 1)
            .animation(calm ? nil : .spring(response: 0.18, dampingFraction: 0.6), value: lit)
            .opacity(closed.contains(s.id) ? 0.3 : 1)
            .position(x: w * (t.x + t.w / 2), y: h * (t.y + t.h / 2))
            .modifier(says(s))
        }
        NearestTouch(pick: { at, size in
          guard size.width > 0, size.height > 0 else { return nil }
          return wheel.tile(at: Double(at.x / size.width), Double(at.y / size.height)).flatMap { closed.contains($0) ? nil : $0 }
        }, changed: touched)
      }
    }
  }

  private func tile(_ s: ChordWheel.Spot, lit: Bool) -> some View {
    let ground = s.home ? ink.rest.mix(ink.panel, 0.12) : ink.rest.mix(ink.panel, 0.5), word = lit ? Ink.onLight : Ink.cream
    return ZStack {
      RoundedRectangle(cornerRadius: 20, style: .continuous)
        .fill(LinearGradient(colors: lit ? [ink.hot.color, ink.high.color] : [ground.mix(.white, 0.06).color, ground.darker(0.93).color], startPoint: .top, endPoint: .bottom))
        .shadow(color: ink.main.color.opacity(lit ? 0.6 : 0), radius: 16)
      if chosen == s.place { RoundedRectangle(cornerRadius: 20, style: .continuous).strokeBorder(Color.white, lineWidth: 3) }
      // (on a low tile the step's name gives way)
      ViewThatFits(in: .vertical) {
        VStack(spacing: 3) {
          Text(ChordWheel.numeral(s)).font(.look(15)).foregroundColor(lit ? Ink.onLight.color : ink.say.mix(.white, 0.3).color)
          Text(words(s)).font(.look(26, .title)).foregroundColor(word.color)
          Text(wheel.stepName(s)).font(.look(13, .medium)).foregroundColor(lit ? Ink.onLight.color : ink.say.mix(.white, 0.3).color)
        }
        .padding(.vertical, 6)
        VStack(spacing: 2) {
          Text(ChordWheel.numeral(s)).font(.look(15)).foregroundColor(lit ? Ink.onLight.color : ink.say.mix(.white, 0.3).color)
          Text(words(s)).font(.look(26, .title)).foregroundColor(word.color)
        }
      }
      .lineLimit(1)
      .minimumScaleFactor(0.5)
      .padding(.horizontal, 6)
    }
  }

  private func touched(_ i: Int, _ on: Bool) {
    guard let s = wheel.spots.first(where: { $0.id == i }) else { return }
    if on { down.insert(i) } else { down.remove(i) }
    play(s, on)
  }

  private var circle: some View {
    let heard = wheel.heard(notes, down: down)
    return GeometryReader { geo in
      let r = Double(min(geo.size.width, geo.size.height)) / 2, x = Double(geo.size.width) / 2, y = Double(geo.size.height) / 2
      ZStack {
        ForEach(wheel.spots) { s in
          spot(s, words(s), lit: down.contains(s.id) || heard?.id == s.id, size: 2 * s.radius * r)
            .opacity(closed.contains(s.id) ? 0.3 : 1)
            .position(x: x + s.x * r, y: y + s.y * r)
            .modifier(says(s))
        }
        Group {
          if let h = heard {
            Text(words(h)).font(.look(CGFloat(max(22, r * 0.17)), .title)).foregroundColor(ink.high.color)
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
        }, changed: touched)
      }
    }
  }

  private func spot(_ s: ChordWheel.Spot, _ name: String, lit: Bool, size: Double) -> some View {
    let fill = lit ? ink.hot : s.fits ? ink.rest.mix(ink.panel, 0.25) : ink.panel.mix(Ink.ground, 0.28)
    return ZStack {
      Circle().fill(RadialGradient(colors: [ink.main.color.opacity(0.75), ink.main.color.opacity(0)], center: .center, startRadius: size * 0.4, endRadius: size * 0.86))
        .frame(width: size * 1.72, height: size * 1.72).scaleEffect(lit || calm ? 1 : 0.7).opacity(lit ? 1 : 0)
      Circle().fill(LinearGradient(colors: [fill.mix(.white, lit ? 0 : 0.06).color, fill.darker(lit ? 1 : 0.93).color], startPoint: .top, endPoint: .bottom))
        .frame(width: size, height: size).scaleEffect(lit && !calm ? 1.07 : 1)
      if chosen == s.place { Circle().strokeBorder(Color.white, lineWidth: 3).frame(width: size + 9, height: size + 9) }
      if s.home { Circle().strokeBorder(Ink.cream.color, lineWidth: 2.5).frame(width: size + 1, height: size + 1) }
      Text(name).font(.look(s.fits ? 19 : 14.5, s.fits ? .title : .medium)).foregroundColor((lit ? Ink.onLight : s.fits ? Ink.cream : ink.say.mix(ink.panel, 0.25)).color)
        // (a small one's circle hardly shows: its name may be a little wider than it, so that it can be read on a small wheel)
        .lineLimit(1).minimumScaleFactor(0.4).padding(.horizontal, s.fits ? 2 : 0).frame(width: s.fits ? size : size * 1.3)
    }
    // (it blooms: at once when it sounds, softly when it ends)
    .animation(calm ? nil : lit ? .spring(response: 0.18, dampingFraction: 0.6) : .easeOut(duration: 0.25), value: lit)
  }
}

/// A chord for who does not see it: its name, and a tap plays it for a moment.
private struct Spoken: ViewModifier {
  let words: String
  let chosen: Bool
  let play: (Bool) -> Void
  func body(content: Content) -> some View {
    content
      .accessibilityElement(children: .ignore)
      .accessibilityLabel(words)
      .accessibilityAddTraits(chosen ? [.isButton, .isSelected] : .isButton)
      .accessibilityAction {
        play(true)
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.8) { play(false) }
      }
  }
}

/// Which of the two layouts the chords stand in; a tap changes to the other.
struct ChordLayoutButton: View {
  let inKey: Bool
  let ink: Ink
  /// Where there is no room for the word, the picture says it.
  var words = true
  let turn: () -> Void

  var body: some View {
    Button(action: turn) {
      HStack(spacing: 6) {
        Image(systemName: inKey ? "square.grid.2x2.fill" : "circle.dotted").font(.system(size: 15, weight: .bold))
        if words { Text(inKey ? "In key" : "Circle") }
      }
    }
    .buttonStyle(Chip(fill: ink.button, size: 16, wide: false, padding: 14))
    .fixedSize()
    .accessibilityLabel("Chords as")
    .accessibilityValue(inKey ? "the seven of the key" : "the circle of fifths")
    .accessibilityHint("Changes to the other")
  }
}

/// The chord that was touched last, and the shapes it can have. A shape is that chord's alone; while a finger holds it, it
/// changes as it sounds.
struct ChordBar: View {
  let wheel: ChordWheel
  let ink: Ink
  let chosen: Int?
  /// A loop is being laid that keeps only the chords the instrument makes by itself.
  var closed = false
  let name: (Int) -> String
  let give: (ChordShape) -> Void

  var body: some View {
    HStack(spacing: 8) {
      if let s = wheel.spots.first(where: { $0.place == chosen }) {
        Text(Said.key(name(s.root)) + s.kind.sign).font(.look(19, .title)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.5).frame(width: 58)
          .accessibilityLabel("Changing " + Said.key(name(s.root)) + s.kind.sign)
        ScrollViewReader { shelf in
          ScrollView(.horizontal) {
            HStack(spacing: 5) {
              ForEach(ChordShape.allCases, id: \.self) { c in
                Button { give(c) } label: { Text(c.word) }
                  .buttonStyle(Chip(on: s.shape == c, fill: ink.button, lit: ink.high, size: 15, wide: false, padding: 9))
                  .fixedSize()
                  .id(c)
                  .accessibilityLabel(c.said)
                  .accessibilityAddTraits(s.shape == c ? .isSelected : [])
              }
            }
          }
          .scrollIndicators(.hidden)
          .onAppear { shelf.scrollTo(s.shape) }
          .onChange(of: s) { _, now in shelf.scrollTo(now.shape) }
        }
        .disabled(closed)
      } else {
        Text("Tap a chord, then change its shape here").font(.look(14, .medium)).foregroundColor(ink.say.color).lineLimit(2).minimumScaleFactor(0.8)
        Spacer(minLength: 0)
      }
    }
    .frame(height: 46)
  }
}

// MARK: the strings

/// The strings that ring: when each stops, and which are lit.
final class StringsRinging: ObservableObject {
  @Published private(set) var lit: Set<Int> = []
  /// Ends a string's note.
  var lift: (Int) -> Void = { _ in }
  private var ring = ChordStrings.Ring()
  private var ends: [Int: DispatchWorkItem] = [:]

  func down(_ i: Int, strike: () -> Void) {
    ends.removeValue(forKey: i)?.cancel()
    if let old = ring.pluck(i) { end(old) }
    strike()
    lit.insert(i)
  }

  /// The finger has left it.
  func up(_ i: Int) {
    guard ring.order.contains(i) else { return }
    ends.removeValue(forKey: i)?.cancel()
    let w = DispatchWorkItem { [weak self] in self?.end(i) }
    ends[i] = w
    DispatchQueue.main.asyncAfter(deadline: .now() + ChordStrings.rings, execute: w)
  }

  private func end(_ i: Int) {
    ends.removeValue(forKey: i)?.cancel()
    ring.end(i)
    lit.remove(i)
    lift(i)
  }
  func silence() { for i in ring.order { end(i) } }
}

/// The strings under the seven chords, tuned to the one touched last.
struct StringsView: View {
  @ObservedObject var ringing: StringsRinging
  let notes: [Int]
  let ink: Ink
  let root: Int
  /// Why they cannot be played now; nil: they can.
  let closed: String?
  let name: (Int) -> String
  /// A string is plucked, that hard, or the finger has left it (nil).
  let play: (Int, Int?) -> Void
  @Environment(\.accessibilityReduceMotion) private var calm

  var body: some View {
    GeometryReader { geo in
      let step = geo.size.width / CGFloat(max(1, notes.count))
      ZStack {
        RoundedRectangle(cornerRadius: 20, style: .continuous).fill(ink.rest.mix(ink.panel, 0.8).color)
        ForEach(notes.indices, id: \.self) { i in
          let on = ringing.lit.contains(i), home = notes[i] % 12 == root, thick = 5 - CGFloat(i) * 0.4
          VStack(spacing: 4) {
            Capsule().fill((on ? ink.hot : home ? Ink.cream : ink.high.mix(ink.panel, 0.35)).color)
              .frame(width: on ? thick + 3 : thick)
              .shadow(color: ink.main.color.opacity(on ? 0.9 : 0), radius: 9)
              .animation(calm ? nil : on ? .easeOut(duration: 0.04) : .easeOut(duration: 0.35), value: on)
            Text(Said.key(name(notes[i] % 12))).font(.look(13.5, .medium)).foregroundColor((home ? Ink.cream : ink.say.mix(.white, 0.3)).color).lineLimit(1)
          }
          .padding(.top, 10)
          .padding(.bottom, 6)
          .position(x: step * (CGFloat(i) + 0.5), y: geo.size.height / 2)
          .frame(height: geo.size.height)
        }
        .opacity(closed == nil ? 1 : 0.2)
        if let why = closed {
          Text(why).font(.look(15, .medium)).foregroundColor(Ink.cream.color).multilineTextAlignment(.center).padding(.horizontal, 12)
        } else {
          StrumTouch(count: notes.count, play: play)
        }
      }
    }
    .accessibilityElement(children: .ignore)
    .accessibilityLabel(closed ?? "Strings of the chord")
    .accessibilityHint(closed == nil ? "Strums them" : "")
    .accessibilityAddTraits(closed == nil ? .isButton : [])
    .accessibilityAction {
      guard closed == nil else { return }
      for i in notes.indices {
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.05 * Double(i)) {
          play(i, ChordStrings.velocity(nil))
          play(i, nil)
        }
      }
    }
  }
}

/// Fingers on the strings: each string a finger crosses is plucked, as hard as the finger is fast.
private struct StrumTouch: UIViewRepresentable {
  let count: Int
  let play: (Int, Int?) -> Void

  func makeUIView(context: Context) -> StrumView {
    let v = StrumView()
    v.isMultipleTouchEnabled = true
    v.backgroundColor = .clear
    v.isAccessibilityElement = false
    return v
  }
  func updateUIView(_ v: StrumView, context: Context) {
    v.count = count
    v.play = play
  }
  static func dismantleUIView(_ v: StrumView, coordinator: ()) { v.releaseAll() }
}

private final class StrumView: UIView {
  var count = ChordStrings.count
  var play: (Int, Int?) -> Void = { _, _ in }
  private var held: [ObjectIdentifier: (string: Int, x: CGFloat, at: TimeInterval)] = [:]

  private func string(_ x: CGFloat) -> Int { min(count - 1, max(0, Int(x / max(1, bounds.width) * CGFloat(count)))) }

  override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
    for t in touches {
      let x = t.location(in: self).x, i = string(x)
      held[ObjectIdentifier(t)] = (i, x, t.timestamp)
      play(i, ChordStrings.velocity(nil))
    }
  }

  override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
    for t in touches {
      guard var h = held[ObjectIdentifier(t)] else { continue }
      for c in event?.coalescedTouches(for: t) ?? [t] {
        let x = c.location(in: self).x, i = string(x), dt = c.timestamp - h.at
        guard dt > 0 else { continue }
        let hard = ChordStrings.velocity(Double(abs(x - h.x)) / dt)
        for s in ChordStrings.crossed(from: h.string, to: i) {
          play(h.string, nil)
          play(s, hard)
          h.string = s
        }
        (h.x, h.at) = (x, c.timestamp)
      }
      held[ObjectIdentifier(t)] = h
    }
  }

  override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { up(touches) }
  override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { up(touches) }
  override func willMove(toWindow window: UIWindow?) {
    if window == nil { releaseAll() }
    super.willMove(toWindow: window)
  }

  private func up(_ touches: Set<UITouch>) { for t in touches { if let h = held.removeValue(forKey: ObjectIdentifier(t)) { play(h.string, nil) } } }
  func releaseAll() {
    let all = held.values
    held = [:]
    for h in all { play(h.string, nil) }
  }
}

/// The seven chords with the strings under them, or the circle by itself.
struct ChordsAndStrings<Chords: View, Strings: View>: View {
  let strings: Bool
  @ViewBuilder let chords: () -> Chords
  @ViewBuilder let under: () -> Strings

  var body: some View {
    if strings {
      GeometryReader { geo in
        VStack(spacing: 8) {
          chords().frame(maxHeight: .infinity)
          under().frame(height: min(170, max(80, geo.size.height * 0.34)))
        }
      }
    } else {
      chords()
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
  /// As rows of steps, not as rings.
  var rows = false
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
    v.rows = rows
    v.rings = rings
  }
}

// MARK: an effect's field

struct FieldHost: UIViewRepresentable {
  let dial: EffectDial
  let answer: SoundPictures.Answer?
  /// It is on: a finger is there, or it is left on.
  let on: Bool
  var ink = Ink.bone
  /// The finger is on the field at these knobs; nil: it left.
  let touched: ((x: Double, y: Double)?) -> Void

  func makeUIView(context: Context) -> FieldSurface { FieldSurface() }

  func updateUIView(_ v: FieldSurface, context: Context) {
    v.touched = touched
    v.knobs = (dial.x, dial.y)
    v.stays = on
    v.ink = ink
    v.answer = answer
  }
}
