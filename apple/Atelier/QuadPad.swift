// ATELIER for the iPad – the chord pad under the fingers: the same four quadrants as on a Lightpad (Look/QuadLight.swift).
// `QuadPad` is a view of its own: it needs a GlowQuads and what its effect is called, and nothing of the page it is on.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import UIKit
import GlowKit

/// What its words are about. (Its fingers move far more often than its words change.)
final class QuadWords: ObservableObject {
  @Published private(set) var colour = 0
  @Published private(set) var turn = 0
  @Published private(set) var wide = 0
  @Published private(set) var hold = false

  func read(_ s: GlowQuads.State) {
    if s.colour != colour { colour = s.colour }
    if s.turn != turn { turn = s.turn }
    if s.wide != wide { wide = s.wide }
    if s.hold != hold { hold = s.hold }
  }
}

struct QuadPad: View {
  let quads: GlowQuads
  @ObservedObject var words: QuadWords
  /// The effect of the fourth quadrant.
  let effect: String
  let ink: RGB
  /// The surface came up: whoever wakes the others wakes it too.
  let shows: (QuadSurface) -> Void

  var body: some View {
    GeometryReader { geo in
      let b = Quad.Board(width: Double(geo.size.width), height: Double(geo.size.height)), size = CGFloat(b.letters)
      ZStack(alignment: .topLeading) {
        QuadHost(quads: quads, ink: ink, said: said, shows: shows)
        Group {
          if !b.words { name(Quad.colour(words.colour), Quad.colour, b, size) }
          ForEach(b.words ? 1..<Quad.colours.count : 0..<0, id: \.self) { c in
            let at = b.word(c)
            Text(Quad.colour(c)).font(.look(CGFloat(b.small))).foregroundColor((c == words.colour ? RGB.white : Ink.quiet).color).fixedSize().position(x: CGFloat(at.x), y: CGFloat(at.y))
          }
          name(Quad.shape(turn: words.turn, wide: words.wide), Quad.shape, b, size)
          name("Strum", Quad.strum, b, size)
          name(effect, Quad.effect, b, size)
          Text("Hold").font(.look(size)).foregroundColor((words.hold ? Ink.onLight : Ink.cream).color).lineLimit(1).minimumScaleFactor(0.6)
            .frame(width: CGFloat(b.middle * 1.7)).position(x: geo.size.width / 2, y: geo.size.height / 2)
        }
        .dynamicTypeSize(.large)                       // (they stand where there is just room for them)
        .allowsHitTesting(false)
        .accessibilityHidden(true)
      }
    }
  }

  private var said: String {
    [words.colour > 0 ? Quad.colour(words.colour) : "", Quad.shape(turn: words.turn, wide: words.wide), words.hold ? "chords hold" : ""].filter { !$0.isEmpty }.joined(separator: ", ")
  }

  /// A quadrant's name in its outer corner, out of the way of HOLD.
  private func name(_ words: String, _ q: Int, _ b: Quad.Board, _ size: CGFloat) -> some View {
    let at = b.corner(q), high = CGFloat(b.letters * 1.5), top = q < 2
    return Text(words).font(.look(size)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.6)
      .padding(.horizontal, 7)
      .background(Capsule().fill(Quad.night.color.opacity(0.72)))
      .frame(width: CGFloat(b.cell.w) - 12, height: high, alignment: q & 1 == 1 ? .trailing : .leading)
      .offset(x: CGFloat(at.x) + 6, y: CGFloat(top ? at.y : at.y + b.cell.h) + (top ? 5 : -high - 5))
  }
}

private struct QuadHost: UIViewRepresentable {
  let quads: GlowQuads
  let ink: RGB
  let said: String
  let shows: (QuadSurface) -> Void

  func makeUIView(context: Context) -> QuadSurface {
    let v = QuadSurface(quads)
    shows(v)
    return v
  }

  func updateUIView(_ v: QuadSurface, context: Context) {
    v.ink = ink
    v.accessibilityValue = said
  }
}

final class QuadSurface: FingerSurface {
  private let quads: GlowQuads
  var ink = RGB.white { didSet { if ink != oldValue { wake() } } }
  private var lit = [Double](repeating: 0, count: Quad.count)
  private var ring = [Double](repeating: 0, count: GlowQuads.strings)
  private var plucks: Int
  /// Two of these may be there at once, and play the same chord pad: each has sixteen numbers for its fingers.
  private static var taken: Set<Int> = []
  private let first: Int

  init(_ quads: GlowQuads) {
    self.quads = quads
    plucks = quads.state.plucks
    first = (0..<16).map { $0 * 16 }.first { !QuadSurface.taken.contains($0) } ?? 0
    QuadSurface.taken.insert(first)
    super.init(room: Quad.room, rate: 120, ground: nil)
    // (a colour changes when the finger lands, not when it is known how hard)
    waits = 0
    accessibilityLabel = "Chord pad"
    accessibilityHint = "It alters the chords that the keys play."
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  deinit { QuadSurface.taken.remove(first) }

  private var board: Quad.Board { Quad.Board(width: Double(bounds.width), height: Double(bounds.height)) }

  override func spot(at p: CGPoint) -> (index: Int, note: Int)? {
    guard bounds.contains(p) else { return nil }
    return (board.quad(Double(p.x), Double(p.y)), -1)
  }

  private func tell(_ phase: GlowQuads.Phase, _ f: Finger, _ z: Double) {
    // (HOLD is a button: where on it the finger is does not matter)
    let at = f.index == Quad.hold ? (x: GlowQuads.side / 2, y: GlowQuads.side / 2) : board.pad(Double(f.x), Double(f.y))
    quads.finger(phase, first + f.voice, x: at.x, y: at.y, z: z)
  }

  override func begins(_ f: Finger) -> Bool {
    // (a number no other finger here has)
    let taken = Set(fingers.values.filter { $0 !== f && $0.sounding }.map { $0.voice })
    guard let free = (1...15).first(where: { !taken.contains($0) }) else { return false }
    f.voice = free
    tell(.down, f, strike(f))
    return true
  }
  override func moves(_ f: Finger) { tell(.moved, f, pressure(f)) }
  override func ends(_ f: Finger) { tell(.up, f, 0.5) }

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    let st = quads.state
    if st.plucks != plucks {
      // (a strum may have crossed several since the last picture)
      let n = min(GlowQuads.strings, max(1, st.plucks - plucks))
      if n > 1 { for i in ring.indices where abs(i - st.string) < n { ring[i] = max(ring[i], 0.7) } }
      if ring.indices.contains(st.string) { ring[st.string] = 1 }
      plucks = st.plucks
    }
    var still = true
    for q in 0..<Quad.count {
      let to: Double = q == Quad.hold ? (st.hold ? 1 : 0) : st.fingers >> q & 1 == 1 ? 1 : 0
      lit[q] += (to - lit[q]) * (1 - pow(to > lit[q] ? 0.4 : 0.86, dt * 60))
      if abs(lit[q] - to) < 0.01 { lit[q] = to } else { still = false }
    }
    for i in ring.indices {
      ring[i] *= pow(0.93, dt * 60)
      if ring[i] < 0.02 { ring[i] = 0 } else { still = false }
    }
    var s = Quad.Scene()
    s.width = Double(bounds.width)
    s.height = Double(bounds.height)
    s.state = st
    s.lit = lit
    s.ring = ring
    s.ink = ink
    // (a day in seconds is too long a number for a sine that should not jump)
    s.time = now.truncatingRemainder(dividingBy: 600)
    s.calm = UIAccessibility.isReduceMotionEnabled
    Quad.draw(s, in: &list)
    return still && st.fingers == 0
  }
}
