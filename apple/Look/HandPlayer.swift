// The look of both apps – the five touches in words, and a touch played as its picture was measured, so that it is heard
// as well as seen.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import QuartzCore
import SwiftUI
import GlowCore

extension SoundPictures.Hand {
  var gesture: PadLight.Gesture {
    switch self {
    case .strike: return .strike
    case .press: return .press
    case .glide: return .glide
    case .slide: return .slide
    case .lift: return .lift
    }
  }

  var name: String {
    switch self {
    case .strike: return "Strike"
    case .press: return "Press"
    case .glide: return "Glide"
    case .slide: return "Slide"
    case .lift: return "Lift"
    }
  }

  private var how: String {
    switch self {
    case .strike: return "Harder"
    case .press: return "Leaning in"
    case .glide: return "Sideways"
    case .slide: return "Up"
    case .lift: return "Letting go slowly"
    }
  }

  /// What it does to a sound, as it was measured.
  func says(_ a: SoundPictures.Answer?) -> String {
    if self == .glide { return "Sideways bends the note" }
    guard let a = a else { return " " }
    return how + a.says
  }

  /// What the white in its picture is.
  var white: String {
    switch self {
    case .strike: return "White is what striking harder adds."
    case .press: return "White is what pressing adds."
    case .glide: return "White is where the note goes, an octave up."
    case .slide: return "White is what sliding up adds."
    case .lift: return "White is what letting go slowly adds."
    }
  }

  /// The ones a sound answers: a kit knows only how hard it is struck.
  static func of(kit: Bool) -> [SoundPictures.Hand] { kit ? [.strike] : [.strike, .press, .glide, .slide, .lift] }
}

extension SoundPictures.Answer {
  /// What it did to the sound, after the name of what did it.
  var says: String {
    if words.isEmpty { return changes ? " changes its tone" : " hardly changes this sound" }
    return " makes it " + (words.count == 1 ? words[0] : words.dropLast().joined(separator: ", ") + " and " + words.last!)
  }

  /// A knob and what it does where it stands, 0 ... 1. `a`: nil while it is not measured yet.
  static func says(knob name: String, at v: Double, _ a: SoundPictures.Answer?) -> String {
    if abs(v - 0.5) < 0.02 { return "\(name) is where this sound was made." }
    return a.map { "\(name) here" + $0.says + "." } ?? "White is what \(name) adds here."
  }
}

/// What the picture of a sound is, written round it: one note, from its start at the top to its end at the foot, down both
/// sides at once; low tones in the middle, high ones at the rim. Under it, what the three kinds of dots are.
struct PictureWords: View {
  let ink: Ink
  /// The picture's margin in its view (AnswerHost).
  let margin: CGFloat

  var body: some View {
    GeometryReader { geo in
      let r = min(geo.size.width, geo.size.height) / 2 - margin, x = geo.size.width / 2, y = geo.size.height / 2
      Text("note starts").position(x: x, y: y - r - margin / 2)
      Text("note ends").position(x: x, y: y + r + margin / 2)
      Text("low").position(x: x, y: y)
      Text("high").position(x: x + r * 0.71 + 24, y: y + r * 0.71 + 8)
      Text("left ear").frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .leading)
      Text("right ear").frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .trailing)
    }
    .lineLimit(1)
    .font(.look(13.5, .medium))
  }

  /// The key to the dots.
  static func key(_ ink: Ink) -> some View {
    HStack(spacing: 16) {
      one("this sound") { Circle().fill(ink.main.color) }
      one("added") { Circle().fill(Color.white) }
      one("taken away") { Circle().strokeBorder(ink.main.color, lineWidth: 1.5) }
    }
    .font(.look(13.5, .medium))
    .foregroundColor(ink.say.color)
    .lineLimit(1)
    .accessibilityHidden(true)
  }

  private static func one<Dot: View>(_ words: String, @ViewBuilder _ dot: () -> Dot) -> some View {
    HStack(spacing: 6) {
      dot().frame(width: 10, height: 10)
      Text(words)
    }
  }
}

/// Plays one touch on a sound as Core/glow_picture.c measured it: it grows over the first half second and lets go at 1.4.
final class HandPlayer {
  /// A MIDI message for the engine: status, data 1, data 2.
  var emit: ((Int, Int, Int) -> Void)?
  /// When the touch that is being shown began; nil: none is.
  private(set) var since: CFTimeInterval?
  private var letGo: (() -> Void)?
  /// MPE's last channel: no finger on the glass has it.
  private static let channel = 15

  func play(_ hand: SoundPictures.Hand, note: Int, kit: Bool) {
    stop()
    guard let emit = emit else { return }
    let h = hand.hand, ch = HandPlayer.channel
    shape(h, 0)
    emit(0x90 | ch, note, Int(h.strike))
    let began = CACurrentMediaTime()
    since = began
    let timer = Timer(timeInterval: 1.0 / 60, repeats: true) { [weak self] timer in
      guard let self = self, self.since == began else { return timer.invalidate() }
      let t = CACurrentMediaTime() - began
      if t < 0.55 { self.shape(h, min(1, max(0, (t - 0.08) / 0.37))) }
      if t > (kit ? 0.3 : 1.4) {
        emit(0x80 | ch, note, Int(h.lift))
        self.letGo = nil
        timer.invalidate()
      }
    }
    letGo = { emit(0x80 | ch, note, 64) }
    RunLoop.main.add(timer, forMode: .common)
  }

  func stop() {
    letGo?()
    letGo = nil
    since = nil
  }

  /// The finger that far on its way (0 ... 1), as the picture's hand goes.
  private func shape(_ h: glow_hand, _ u: Double) {
    let ch = HandPlayer.channel, bend = min(16383, 8192 + Int((Double(h.glide) * u / HandSurface.bendRange * 8192).rounded()))
    emit?(0xE0 | ch, bend & 127, bend >> 7)
    emit?(0xB0 | ch, 74, 64 + Int((Double(h.slide - 64) * u).rounded()))
    emit?(0xD0 | ch, Int((Double(h.press) * (0.4 + 0.6 * u)).rounded()), 0)
  }
}

/// A sound and what a touch, a knob or an effect does to it: white is what it adds, an empty ring is what it takes away.
/// From one picture to the next the dots grow and shrink on their way.
final class AnswerSurface: LightSurface {
  /// When what is shown began to play; nil: it rests. Read as it draws.
  var since: (() -> CFTimeInterval?)?
  var answer: SoundPictures.Answer? { didSet { if answer != oldValue { dress() } } }
  var ink = Ink.sun { didSet { if ink != oldValue { wake() } } }
  /// Room round the picture, points.
  var margin = 20.0 { didSet { if margin != oldValue { wake() } } }
  private var before: [SoundPicture.Dot] = []
  private var after: [SoundPicture.Dot] = []
  /// Where they are on their way there.
  private var shownBefore: [SoundPicture.Dot] = []
  private var shownAfter: [SoundPicture.Dot] = []
  /// How long they take for two thirds of the way, seconds.
  private static let glide = 0.05

  init() {
    super.init(room: 2 * 1400, rate: 60, ground: Ink.ground)
    isUserInteractionEnabled = false
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  private func dress() {
    before = answer?.before.dots(rings: 13) ?? []
    after = answer?.after.dots(rings: 13) ?? []
    wake()
  }

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    let r = Double(min(bounds.width, bounds.height)) / 2 - margin, at = since?().map { SoundPicture.place(seconds: now - $0) }
    let k = UIAccessibility.isReduceMotionEnabled ? 1 : 1 - exp(-dt / AnswerSurface.glide)
    let a = AnswerSurface.step(&shownBefore, to: before, k), b = AnswerSurface.step(&shownAfter, to: after, k)
    let x = Double(bounds.width) / 2, y = Double(bounds.height) / 2
    if let at = at, at < 1.05 { list.glow(x, y, r * 1.4, ink.main, alpha: 0.3 * (1 - at * 0.7)) }
    PictureLight.changed(shownBefore, to: shownAfter, in: &list, x: x, y: y, radius: r, ink: ink, strength: 1, at: at, hollow: true)
    return (at ?? 9) > 1.05 && a && b
  }

  /// -> true: they are there.
  private static func step(_ now: inout [SoundPicture.Dot], to want: [SoundPicture.Dot], _ k: Double) -> Bool {
    guard k < 1, now.count == want.count else {
      now = want
      return true
    }
    var far = 0.0
    for i in now.indices {
      now[i] = now[i].toward(want[i], k)
      far = max(far, abs(now[i].r - want[i].r))
    }
    guard far < 0.0004 else { return false }
    now = want
    return true
  }
}

struct AnswerHost: UIViewRepresentable {
  let answer: SoundPictures.Answer?
  let ink: Ink
  var ground: RGB? = Ink.ground
  var margin = 20.0
  let player: HandPlayer
  /// The view, so that it can be woken when something plays.
  let made: (AnswerSurface) -> Void

  func makeUIView(context: Context) -> AnswerSurface {
    let v = AnswerSurface()
    v.since = { [weak player] in player?.since }
    made(v)
    return v
  }

  func updateUIView(_ v: AnswerSurface, context: Context) {
    v.ink = ink
    v.ground = ground
    v.margin = margin
    v.answer = answer
  }
}

/// A pad to try a sound with, away from the pads.
struct TryNote: Equatable {
  let note: Int
  let home: Bool
  let name: String
}

/// Eight pads in a row to try a sound with: an octave of the scale, or a kit's first drums.
struct TryPads: View {
  let notes: [TryNote]
  let ink: Ink
  /// One of them went down or came up: which, and its place in the row.
  let tries: (TryNote, Int, Bool) -> Void

  var body: some View {
    HStack(spacing: 6) {
      ForEach(notes.indices, id: \.self) { i in
        let n = notes[i]
        HoldButton(changed: { tries(n, i, $0) }) { down in
          ZStack {
            RoundedRectangle(cornerRadius: 13, style: .continuous).fill((down ? ink.main : n.home ? ink.rest : ink.deep.mix(ink.rest, 0.42)).color)
            Circle().fill((down ? ink.hot : n.home ? Ink.cream : ink.main.mix(Ink.cream, 0.45)).color).frame(width: n.home ? 24 : 13, height: n.home ? 24 : 13)
          }
        }
        .accessibilityLabel(n.name)
      }
    }
  }
}

/// The sounds in rows by their names, a small picture before each; else each by its picture.
private struct SoundRowsKey: EnvironmentKey { static let defaultValue = false }
extension EnvironmentValues {
  var soundRows: Bool {
    get { self[SoundRowsKey.self] }
    set { self[SoundRowsKey.self] = newValue }
  }
}

/// A sound among others: its picture, its name, what it is like.
struct SoundTile: View {
  @Environment(\.soundRows) private var rows
  @EnvironmentObject private var pictures: SoundPictures
  let name: String
  let key: SoundKey
  let ink: Ink
  let kit: Bool
  let chosen: Bool
  let loading: Bool

  var body: some View {
    Group { if rows { row } else { tile } }
      .frame(maxWidth: .infinity)
      .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(chosen ? Ink.board.mix(ink.deep, 0.85).color : Color.clear))
      .contentShape(Rectangle())
      .accessibilityElement(children: .combine)
      .accessibilityAddTraits(chosen ? [.isButton, .isSelected] : .isButton)
  }

  private var tile: some View {
    VStack(spacing: 3) {
      SoundFace(picture: pictures.all[key], ink: ink, lit: chosen).frame(width: 92, height: 92)
        .overlay { if loading { ProgressView().tint(Ink.cream.color) } }
      Text(name).font(.look(15)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.7)
      like(13.5)
    }
    .padding(.vertical, 6)
    .padding(.horizontal, 4)
  }

  private var row: some View {
    HStack(spacing: 10) {
      SoundFace(picture: pictures.all[key], ink: ink, lit: chosen).frame(width: 40, height: 40)
        .overlay { if loading { ProgressView().tint(Ink.cream.color) } }
      Text(name).font(.look(16)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.7)
      Spacer(minLength: 4)
      like(13.5)
    }
    .padding(.horizontal, 8)
    .frame(minHeight: 48)
  }

  private func like(_ size: CGFloat) -> some View {
    Text(kit ? "drum kit" : pictures.characters[key] ?? " ").font(.look(size, .medium)).foregroundColor((chosen ? ink.say : Ink.dim).color).lineLimit(1).minimumScaleFactor(0.8)
  }
}
