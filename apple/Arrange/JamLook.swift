// ATELIER – how a jam looks: a lamp in its colour with its four players as strings, which bend where they play.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

/// Corners cut at two of its ends, as a console's keys have them.
struct Cut: Shape {
  var by: CGFloat = 12
  func path(in r: CGRect) -> Path {
    let c = min(by, r.width / 3, r.height / 3)
    var p = Path()
    p.move(to: CGPoint(x: r.minX + c, y: r.minY))
    p.addLine(to: CGPoint(x: r.maxX, y: r.minY))
    p.addLine(to: CGPoint(x: r.maxX, y: r.maxY - c))
    p.addLine(to: CGPoint(x: r.maxX - c, y: r.maxY))
    p.addLine(to: CGPoint(x: r.minX, y: r.maxY))
    p.addLine(to: CGPoint(x: r.minX, y: r.minY + c))
    p.closeSubpath()
    return p
  }
}

/// A lamp's glass, lit from inside in a jam's colour. `lit`: 0 at rest ... 1 it plays.
struct Lamp: View {
  let letter: Int?
  var lit = 0.0
  var cut: CGFloat = 12
  var body: some View {
    let c = JamInk.hue(letter), k = 0.46 + 0.4 * lit
    Cut(by: cut)
      .fill(LinearGradient(colors: [Ink.board.mix(c, k + 0.12).color, Ink.board.mix(c, k * 0.5).color], startPoint: .top, endPoint: .bottom))
      .overlay {
        Cut(by: cut).fill(RadialGradient(colors: [c.mix(.white, 0.35).color.opacity(0.22 + 0.4 * lit), .clear], center: UnitPoint(x: 0.5, y: 0.1), startRadius: 0, endRadius: 110))
      }
      .overlay { Cut(by: cut).stroke(c.mix(.white, 0.25).color.opacity(0.45 + 0.5 * lit), lineWidth: 1.2) }
  }
}

/// One player along a block or a loop.
struct StringLine: Equatable {
  /// How loud its loop is along the way; empty: not known.
  var ring: [Double] = []
  var letter: Int?
  /// Where the loop begins, how many beats are shown, and how many it has.
  var start = 0
  var beats = 16
  var loop = 0
  var level = 1.0
}

/// Four strings. `rings`: how hard each rings now, 0 ... 1; `time`: moves them.
struct Strings: View {
  let lines: [StringLine]
  /// The jam the lamp behind them is lit in: a string from another one has that one's colour.
  let lead: Int?
  var rings: [Double] = []
  var time = 0.0
  var body: some View {
    Canvas { g, size in
      let w = Double(size.width), h = Double(size.height), n = Double(max(1, lines.count - 1))
      for (t, s) in lines.enumerated() {
        let y = lines.count == 1 ? h / 2 : h * (0.12 + 0.76 * Double(t) / n), wave = [70.0, 26, 44, 58][t % 4], hard = t < rings.count ? rings[t] : 0
        let steps = max(24, Int(w / 2.5)), tall = h * (lines.count == 1 ? 0.4 : 0.12)
        let shake: Double = sin(time * (40 + 9 * Double(t)))
        var p = Path()
        for i in 0...steps {
          let x = Double(i) / Double(steps)
          let a = s.letter == nil ? 0 : s.ring.isEmpty ? 0.12 : Arranging.loud(s.ring, x, start: s.start, beats: s.beats, loop: s.loop)
          let bends: Double = a * tall * sin(x * wave + time * 22)
          let swings: Double = sin(Double.pi * x) * hard * 4 * shake
          let at = CGPoint(x: x * w, y: y + bends + swings)
          if i == 0 { p.move(to: at) } else { p.addLine(to: at) }
        }
        let c = s.letter == nil ? Ink.dim : s.letter == lead ? RGB.white : JamInk.hue(s.letter).mix(.white, 0.25)
        let bright: Double = 0.45 + 0.55 * min(1, hard * 2), quiet: Double = 0.35 + 0.65 * min(1, s.level)
        g.stroke(p, with: .color(c.color.opacity(s.letter == nil ? 0.18 : bright * quiet)), lineWidth: hard > 0 ? 2 : 1.4)
      }
    }
    .allowsHitTesting(false)
    .accessibilityHidden(true)
  }
}

/// The same, moved by what is heard now, thirty times a second.
struct LiveStrings: View {
  @ObservedObject var live: StageLive
  let lines: [StringLine]
  let lead: Int?
  /// Which player each line is.
  var players = [0, 1, 2, 3]
  @Environment(\.accessibilityReduceMotion) private var calm
  var body: some View {
    let peaks = players.map { t in t < live.now.peaks.count ? min(1, Double(live.now.peaks[t]).squareRoot() * 1.4) : 0 }
    Strings(lines: lines, lead: lead, rings: calm ? [] : peaks, time: calm ? 0 : live.now.letters.clock * 0.5)
  }
}

struct LineShape: Shape {
  let art: LineArt
  func path(in r: CGRect) -> Path {
    let k = min(r.width / 54, r.height / 24), x0 = r.midX - 27 * k, y0 = r.midY - 12 * k
    func at(_ x: Double, _ y: Double) -> CGPoint { CGPoint(x: x0 + CGFloat(x) * k, y: y0 + CGFloat(y) * k) }
    var p = Path()
    for s in art.steps {
      switch s {
      case .move(let x, let y): p.move(to: at(x, y))
      case .line(let x, let y): p.addLine(to: at(x, y))
      case .curve(let a, let b, let c, let d, let x, let y): p.addCurve(to: at(x, y), control1: at(a, b), control2: at(c, d))
      case .close: p.closeSubpath()
      }
    }
    return p
  }
}
struct LineIcon: View {
  let line: String
  var colour = Ink.cream
  var body: some View {
    LineShape(art: LineArt(line)).stroke(colour.color, style: StrokeStyle(lineWidth: 1.8, lineCap: .round, lineJoin: .round)).frame(width: 46, height: 22).accessibilityHidden(true)
  }
}

/// A choice with a picture over its word.
struct ArtTile: View {
  let line: String
  let word: String
  let on: Bool
  var letter: Int?
  let act: () -> Void
  var body: some View {
    Button(action: act) {
      VStack(spacing: 5) {
        LineIcon(line: line, colour: on ? Ink.onLight : Ink.quiet)
        Text(word).font(.look(13)).lineLimit(1).minimumScaleFactor(0.7)
      }
      .foregroundColor((on ? Ink.onLight : Ink.cream).color)
      .frame(maxWidth: .infinity, minHeight: 58)
      .background(Cut(by: 9).fill((on ? JamInk.hue(letter).mix(.white, 0.3) : Ink.raised).color))
      .contentShape(Rectangle())
    }
    .buttonStyle(Dims())
    .accessibilityAddTraits(on ? .isSelected : [])
  }
}

/// A row of short choices, one of them on.
struct Choices<Value: Hashable>: View {
  let all: [(value: Value, word: String)]
  let on: Value?
  var hint = ""
  let pick: (Value) -> Void
  var body: some View {
    HStack(spacing: 6) {
      ForEach(all, id: \.value) { one in
        Button { pick(one.value) } label: { Text(one.word) }
          .buttonStyle(Chip(on: one.value == on, height: 40, size: 14, round: 12, padding: 6))
          .accessibilityAddTraits(one.value == on ? .isSelected : [])
          .accessibilityHint(hint)
      }
    }
  }
}

/// A jam's letter on a small lamp, to choose it.
struct LetterLamp: View {
  let letter: Int
  let on: Bool
  let says: String
  let act: () -> Void
  var body: some View {
    Button(action: act) {
      Text(GlowLetters.name(letter)).font(.look(17, .title)).foregroundColor((on ? Ink.onLight : Ink.cream).color)
        .frame(maxWidth: .infinity, minHeight: 40)
        .background { if on { Cut(by: 8).fill(JamInk.hue(letter).mix(.white, 0.3).color) } else { Lamp(letter: letter, cut: 8) } }
        .contentShape(Rectangle())
    }
    .buttonStyle(Dims())
    .accessibilityLabel(says)
    .accessibilityAddTraits(on ? .isSelected : [])
  }
}

/// A letter at the foot of its column on the loops' page: lit while it plays, ringed while it is on its way.
struct LetterFace: View {
  let letter: Int
  let plays: Bool
  let comes: Bool
  var size: CGFloat = 20
  var body: some View {
    Text(GlowLetters.name(letter))
      .font(.look(size, .title))
      .foregroundColor((plays ? Ink.onLight : Ink.cream).color)
      .frame(maxWidth: .infinity, maxHeight: .infinity)
      .background { if plays { Cut(by: 9).fill(JamInk.hue(letter).mix(.white, 0.3).color) } else { Lamp(letter: letter, cut: 9) } }
      .overlay { if comes { Cut(by: 9).stroke(Ink.cream.color, lineWidth: 2) } }
  }
}

/// How far what plays has come, a thin line.
struct LetterHand: View {
  @ObservedObject var live: StageLive
  var colour = Ink.onLight
  var body: some View {
    let l = live.now.letters, x = l.beats > 0 ? min(1, max(0, l.at / l.beats)) : 0
    GeometryReader { g in Capsule().fill(colour.color.opacity(0.7)).frame(width: g.size.width * CGFloat(x), height: 3) }.frame(height: 3).allowsHitTesting(false)
  }
}

/// The foot of a column of loops: its letter brings it in, + begins it.
struct LetterFoot: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let row: Int

  var body: some View {
    let l = model.letters, foot = Arranging.foot(l, model.picture.sets, row)
    Steady(key: Now(row: row, foot: foot, asked: l.asked, any: Parts.any(model.picture.sets, in: row), records: model.picture.recording >= 0)) { face(foot, l.asked) }
      .overlay(alignment: .bottom) { if row == l.now && l.beats > 0 { LetterHand(live: model.live).padding(.horizontal, 12).padding(.bottom, 5) } }
  }

  /// All that it shows and says.
  private struct Now: Equatable { let row: Int, foot: Arranging.Foot, asked: GlowLetters.Asked, any: Bool, records: Bool }

  private func face(_ foot: Arranging.Foot, _ asked: GlowLetters.Asked) -> some View {
    let says = Arranging.says(foot, asked: asked)
    return Group {
      switch foot {
      case .letter(let plays, let comes):
        Menu {
          Button { desk.bringAtEnd(letter: row) } label: { Label("Bring it in when this one ends", systemImage: "arrow.turn.down.right") }
            .disabled(plays || comes && asked == .end)
          Button { desk.jam.add(row) } label: { Label("Add it to the song", systemImage: "text.append") }
            .disabled(!Parts.any(model.picture.sets, in: row))
          Button(role: .destructive) { model.stage?.clear(letter: row) } label: { Label("Clear \(GlowLetters.name(row))", systemImage: "trash") }
            .disabled(!Parts.any(model.picture.sets, in: row))
        } label: {
          LetterFace(letter: row, plays: plays, comes: comes)
        } primaryAction: { desk.bring(letter: row) }
          .accessibilityHint(says.hint)
          .accessibilityAddTraits(plays ? .isSelected : [])
      case .begin(let copy):
        Menu {
          Button { desk.begin(letter: row, empty: true) } label: { Label("Begin it empty", systemImage: "square.dashed") }
        } label: {
          Image(systemName: "plus").font(.system(size: 17, weight: .bold)).foregroundColor(Ink.quiet.color)
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .background(Cut(by: 9).stroke(JamInk.hue(row).color.opacity(0.5), lineWidth: 1.5))
        } primaryAction: { desk.begin(letter: row, empty: !copy) }
          .disabled(model.picture.recording >= 0)
          .accessibilityHint(says.hint)
      }
    }
    .menuStyle(.button)
    .buttonStyle(Dims())
    .accessibilityLabel(GlowLetters.name(row))
    .accessibilityValue(says.value)
  }
}

extension JamDesk {
  /// A block's four players as strings.
  func lines(_ b: JamBlock) -> [StringLine] {
    let jams = self.jams
    return (0..<GlowStage.tracks).map { t in
      guard let l = b.from[t], jams.has(t, l) else { return StringLine(beats: b.beats) }
      return StringLine(ring: ring(t, l), letter: l, start: b.start[t], beats: b.beats, loop: 4 * jams.bar(t, l), level: Double(b.level[t]) / 100)
    }
  }
  /// A whole jam's.
  func lines(_ letter: Int) -> [StringLine] {
    let jams = self.jams, n = max(4, jams.beats(letter))
    return (0..<GlowStage.tracks).map { t in jams.has(t, letter) ? StringLine(ring: ring(t, letter), letter: letter, beats: n, loop: 4 * jams.bar(t, letter)) : StringLine(beats: n) }
  }
  func line(_ t: Int, _ letter: Int) -> StringLine { StringLine(ring: ring(t, letter), letter: letter, beats: 4 * jams.bar(t, letter), loop: 4 * jams.bar(t, letter)) }
}
