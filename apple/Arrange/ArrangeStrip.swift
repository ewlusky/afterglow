// ATELIER – the arrangement over the loops' rows, and the letters at their feet (Arranging.swift says what they are).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

extension AtelierModel {
  var letters: GlowLetters { picture.letters }
}

extension StageDesk {
  /// (a letter that is asked for is heard: the clock starts if it stood)
  private func heard() { if let model = model, !model.picture.playing, model.picture.recording < 0 { model.transport(play: true) } }

  func bring(letter: Int) {
    guard let model = model else { return }
    let tap = Arranging.tap(model.letters, letter)
    band.shelf.drop()
    model.stage?.bring(letter: letter, atEnd: tap.atEnd)
    if !tap.off { heard() }
  }
  func bringAtEnd(letter: Int) {
    band.shelf.drop()
    model?.stage?.bring(letter: letter, atEnd: true)
    heard()
  }
  func begin(letter: Int, empty: Bool) {
    band.shelf.drop()
    model?.stage?.newLetter(letter, empty: empty)
    if !empty { heard() }
  }
  func playArrangement(from place: Int? = nil) {
    guard let stage = model?.stage else { return }
    if let p = place { stage.playArrangement(from: p) } else { stage.playArrangement(true) }
    heard()
  }
}

/// The arrangement: its letters in a row, the one that plays lit. A tap goes on from there, a finger that rests on one can change
/// it. Beside them: write, stay, play.
struct ArrangeStrip: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  @Binding var writes: Bool
  let wide: Bool

  var body: some View {
    let l = model.letters, play = Arranging.play(l)
    HStack(spacing: 8) {
      ScrollViewReader { reader in
        ScrollView(.horizontal, showsIndicators: false) {
          HStack(spacing: 6) {
            if l.order.isEmpty {
              Text(Arranging.empty(writes: writes)).font(.look(14.5, .medium)).foregroundColor(Ink.dim.color).lineLimit(1).padding(.leading, 6)
            }
            ForEach(Array(l.order.enumerated()), id: \.offset) { place, letter in chip(place, letter, l).id(place) }
          }
          .frame(height: CGFloat(Arranging.strip))
        }
        .onChange(of: l.step) { _, at in if let at = at { withAnimation { reader.scrollTo(at, anchor: .center) } } }
        .onChange(of: l.order.count) { _, n in if writes { withAnimation { reader.scrollTo(n - 1, anchor: .trailing) } } }
      }
      .frame(maxWidth: .infinity, alignment: .leading)
      if writes {
        Button { model.stage?.unarrange(l.order.count - 1) } label: { Image(systemName: "delete.left") }
          .buttonStyle(Chip(size: 15, wide: false))
          .disabled(l.order.isEmpty)
          .accessibilityLabel("Take the last letter out")
      } else if l.song != .off {
        Button { model.stage?.stay(inLetter: !l.stays) } label: { Text("Stay") }
          .buttonStyle(Chip(on: l.stays, size: 15, wide: false))
          .accessibilityHint("This letter goes round until you tap it again")
          .accessibilityAddTraits(l.stays ? .isSelected : [])
      }
      Button { writes.toggle() } label: {
        Group { if wide || writes { Text(writes ? "Done" : "Write") } else { Image(systemName: "pencil") } }
      }
      .buttonStyle(Chip(on: writes, size: 15, wide: false))
      .accessibilityLabel(writes ? "Done with the arrangement" : "Write the arrangement")
      if !writes {
        Button { if l.song == .on { model.stage?.playArrangement(false) } else { desk.playArrangement() } } label: { Text(play.words) }
          .buttonStyle(Chip(on: play.on, size: 15, wide: false, whole: true))
          .disabled(l.order.isEmpty)
          .accessibilityLabel(l.song == .paused ? "Back to the arrangement" : "Play the arrangement")
          .accessibilityAddTraits(play.on ? .isSelected : [])
      }
    }
    .frame(height: CGFloat(Arranging.strip))
  }

  private func chip(_ place: Int, _ letter: Int, _ l: GlowLetters) -> some View {
    let here = l.song != .off && l.step == place, plays = here && l.song == .on, comes = Arranging.comes(l) == place
    return Menu {
      Menu("Change it to") { ForEach(0..<filled, id: \.self) { n in Button(GlowLetters.name(n)) { model.stage?.rearrange(place, to: n) } } }
      Menu("Put one before it") { ForEach(0..<filled, id: \.self) { n in Button(GlowLetters.name(n)) { model.stage?.arrange(n, at: place) } } }
      Button(role: .destructive) { model.stage?.unarrange(place) } label: { Label("Take it out", systemImage: "minus.circle") }
      Button(role: .destructive) { model.stage?.wipeArrangement() } label: { Label("Clear the arrangement", systemImage: "trash") }
    } label: {
      LetterFace(letter: letter, plays: plays, comes: here && !plays || comes, size: 18)
        .frame(width: CGFloat(Arranging.chip), height: CGFloat(Arranging.chip))
    } primaryAction: { desk.playArrangement(from: place) }
      .menuStyle(.button)
      .buttonStyle(Dims())
      .accessibilityLabel("\(GlowLetters.name(letter)), place \(place + 1) of \(l.order.count)")
      .accessibilityValue(plays ? "Plays" : here ? "Paused here" : comes ? "Next" : "")
      .accessibilityHint("Goes on from here")
      .accessibilityAddTraits(plays ? .isSelected : [])
  }

  /// The letters there are to choose from: up to the last with a loop.
  private var filled: Int { max(1, (0..<GlowLetters.most).last { Parts.any(model.picture.sets, in: $0) }.map { $0 + 1 } ?? 1) }
}

/// A letter: lit while it plays, ringed while it is on its way.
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
      .background(RoundedRectangle(cornerRadius: 15, style: .continuous).fill((plays ? Ink.cream : Ink.raised).color))
      .overlay { if comes { RoundedRectangle(cornerRadius: 15, style: .continuous).strokeBorder(Ink.cream.color, lineWidth: 2) } }
  }
}

/// How far the letter that plays has come, a thin line at its foot.
private struct LetterHand: View {
  @ObservedObject var live: StageLive
  var body: some View {
    let l = live.now.letters, x = l.bars > 0 ? min(1, max(0, l.at / Double(l.bars))) : 0
    GeometryReader { g in
      Capsule().fill(Ink.onLight.color.opacity(0.55)).frame(width: g.size.width * CGFloat(x), height: 3)
    }
    .frame(height: 3)
  }
}

/// The foot of a column of loops: its letter brings it in, + begins it. While the arrangement is written it goes in there.
struct LetterFoot: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let row: Int
  let writes: Bool

  var body: some View {
    let l = model.letters, foot = Arranging.foot(l, model.picture.sets, row), says = Arranging.says(foot, asked: l.asked)
    Group {
      switch foot {
      case .letter(let plays, let comes):
        Menu {
          Button { desk.bringAtEnd(letter: row) } label: { Label("Bring it in when this one ends", systemImage: "arrow.turn.down.right") }
            .disabled(plays || comes && l.asked == .end)
          Button { model.stage?.arrange(row) } label: { Label("Add it to the arrangement", systemImage: "text.append") }
          Button(role: .destructive) { model.stage?.clear(letter: row) } label: { Label("Clear \(GlowLetters.name(row))", systemImage: "trash") }
            .disabled(!Parts.any(model.picture.sets, in: row))
        } label: {
          LetterFace(letter: row, plays: plays, comes: comes)
            .overlay(alignment: .bottom) { if plays && l.bars > 0 { LetterHand(live: model.live).padding(.horizontal, 12).padding(.bottom, 5) } }
        } primaryAction: { if writes { model.stage?.arrange(row) } else { desk.bring(letter: row) } }
          .accessibilityHint(writes ? "Adds it to the arrangement" : says.hint)
          .accessibilityAddTraits(plays ? .isSelected : [])
      case .begin(let copy):
        Menu {
          Button { desk.begin(letter: row, empty: true) } label: { Label("Begin it empty", systemImage: "square.dashed") }
        } label: {
          Image(systemName: "plus").font(.system(size: 17, weight: .bold)).foregroundColor(Ink.quiet.color)
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .background(RoundedRectangle(cornerRadius: 15, style: .continuous).strokeBorder(Ink.edge.color, lineWidth: 1.5))
        } primaryAction: { desk.begin(letter: row, empty: !copy) }
          .disabled(writes || model.picture.recording >= 0)
          .accessibilityHint(says.hint)
      }
    }
    .menuStyle(.button)
    .buttonStyle(Dims())
    .accessibilityLabel(GlowLetters.name(row))
    .accessibilityValue(says.value)
  }
}
