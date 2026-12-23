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
    if a.words.isEmpty { return how + (a.changes ? " changes its tone" : " hardly changes this sound") }
    return how + " makes it " + (a.words.count == 1 ? a.words[0] : a.words.dropLast().joined(separator: ", ") + " and " + a.words.last!)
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

/// A sound and, in white, what a touch, a knob or an effect adds to it.
final class AnswerSurface: LightSurface {
  /// When what is shown began to play; nil: it rests. Read as it draws.
  var since: (() -> CFTimeInterval?)?
  var answer: SoundPictures.Answer? { didSet { if answer != oldValue { dress() } } }
  var ink = Ink.sun { didSet { if ink != oldValue { wake() } } }
  /// Room round the picture, points.
  var margin = 20.0 { didSet { if margin != oldValue { wake() } } }
  private var before: [SoundPicture.Dot] = []
  private var after: [SoundPicture.Dot] = []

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
    PictureLight.compare(before, with: after, in: &list, x: Double(bounds.width) / 2, y: Double(bounds.height) / 2, radius: r, ink: ink, at: at)
    return (at ?? 9) > 1.05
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

/// A sound among others: its picture, its name, what it is like.
struct SoundTile: View {
  @EnvironmentObject private var pictures: SoundPictures
  let name: String
  let key: SoundKey
  let ink: Ink
  let kit: Bool
  let chosen: Bool
  let loading: Bool

  var body: some View {
    VStack(spacing: 3) {
      SoundFace(picture: pictures.all[key], ink: ink, lit: chosen).frame(width: 92, height: 92)
        .overlay { if loading { ProgressView().tint(Ink.cream.color) } }
      Text(name).font(.look(15)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.7)
      Text(kit ? "drum kit" : pictures.characters[key] ?? " ").font(.look(13.5, .medium)).foregroundColor((chosen ? ink.say : Ink.dim).color).lineLimit(1).minimumScaleFactor(0.8)
    }
    .padding(.vertical, 6)
    .padding(.horizontal, 4)
    .frame(maxWidth: .infinity)
    .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(chosen ? Ink.board.mix(ink.deep, 0.85).color : Color.clear))
    .contentShape(Rectangle())
    .accessibilityElement(children: .combine)
    .accessibilityAddTraits(chosen ? [.isButton, .isSelected] : .isButton)
  }
}
