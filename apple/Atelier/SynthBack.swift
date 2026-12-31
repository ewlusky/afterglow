// ATELIER for the iPad – the back of a module: the cables that go into it, what each comes from, which knob it moves and how
// far; and what the module gives to others.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

struct SynthBack: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let end: Cables.End
  let of: GlowInstrument
  let ink: Ink
  let words: RGB

  /// The knobs that a cable can move.
  private var rows: [GlowInstrument.Row] { of.rows.filter { !$0.steps } }

  var body: some View {
    // (as they are now: a row that is on its way out is drawn once more after its cable is gone)
    let now = desk.cables, mine = now.into(end, of.id)
    ScrollView {
      VStack(alignment: .leading, spacing: 10) {
        if mine.isEmpty {
          Text("A cable lets something move a knob of \(of.name) while you play: how hard you press, a wave in time with the song, or another module.")
            .font(.look(16)).fixedSize(horizontal: false, vertical: true).padding(.vertical, 6)
        }
        ForEach(mine, id: \.self) { i in line(i, now.all[i]) }
        if !rows.isEmpty, mine.count < Cables.most {
          Button { add(mine) } label: { Label("Put in a cable", systemImage: "plus") }
            .buttonStyle(Chip(fill: ink.button, size: 16, wide: false, round: 22, padding: 16)).fixedSize()
        }
        if !of.gives.isEmpty {
          Text("What it gives to others: " + of.gives.map { $0.name }.joined(separator: ", ")).font(.look(15)).opacity(0.75).padding(.top, 8)
        }
      }
      .foregroundColor(words.color)
      .frame(maxWidth: 900, alignment: .leading)
      .frame(maxWidth: .infinity)
    }
  }

  private func line(_ i: Int, _ c: Cables.One) -> some View {
    // (on a page that stands upright "How far" has a line of its own: beside the others a finger would hardly hit it)
    ViewThatFits(in: .horizontal) {
      HStack(spacing: 12) {
        goes(i, c)
        far(i, c)
        out(i)
      }
      VStack(spacing: 6) {
        HStack(spacing: 12) {
          goes(i, c)
          Spacer(minLength: 0)
          out(i)
        }
        far(i, c)
      }
    }
    .padding(.horizontal, 12).padding(.vertical, 8)
    .background(RoundedRectangle(cornerRadius: 16, style: .continuous).fill(ink.button.color.opacity(0.45)))
  }
  private func goes(_ i: Int, _ c: Cables.One) -> some View {
    let row = of.rows.first { $0.key == c.row }
    return HStack(spacing: 12) {
      Menu { sources(i) } label: { box(desk.says(c.from), 270) }.accessibilityLabel("Comes from").accessibilityValue(desk.says(c.from))
      Image(systemName: "arrow.right").accessibilityHidden(true)
      Menu {
        ForEach(rows, id: \.key) { r in Way(words: r.name, on: r.key == c.row) { desk.cable { $0.change(i) { $0.row = r.key } } } }
      } label: { box(row?.name ?? "No such knob", 170) }.accessibilityLabel("Moves").accessibilityValue(row?.name ?? "")
    }
  }
  private func far(_ i: Int, _ c: Cables.One) -> some View {
    HStack(spacing: 12) {
      Slider(value: Binding(get: { c.depth }, set: { v in desk.cable { $0.change(i) { $0.reach(v) } } }), in: -1...1).tint(ink.main.color)
        .frame(minWidth: 160, idealWidth: 160, maxWidth: .infinity)
        .accessibilityLabel("How far").accessibilityValue(c.far)
      Text(c.far).font(.look(15)).monospacedDigit().frame(width: 58, alignment: .trailing).accessibilityHidden(true)
    }
  }
  private func out(_ i: Int) -> some View {
    Button { desk.cable { $0.pull(i) } } label: { Image(systemName: "xmark").font(.system(size: 16, weight: .semibold)).frame(width: 44, height: 44).contentShape(Rectangle()) }
      .accessibilityLabel("Pull it out")
  }

  private func box(_ says: String, _ wide: CGFloat) -> some View {
    Text(says).font(.look(15)).foregroundColor(words.color).lineLimit(2).minimumScaleFactor(0.7).multilineTextAlignment(.leading)
      .padding(.horizontal, 12).frame(width: wide, alignment: .leading).frame(minHeight: 44)
      .background(RoundedRectangle(cornerRadius: 12, style: .continuous).fill(ink.button.color)).contentShape(Rectangle())
  }

  @ViewBuilder private func sources(_ i: Int) -> some View {
    let now = desk.cables.all.indices.contains(i) ? desk.cables.all[i].from : nil
    Section("What a player does") {
      ForEach(0..<GlowStage.tracks, id: \.self) { t in
        Menu(Seats.name(t)) { ForEach(Cables.Does.allCases, id: \.self) { d in from(i, .player(t, d), d.title, now) } }
      }
    }
    Section("In time with the song") {
      ForEach(Cables.Wave.allCases, id: \.self) { w in
        Menu(w.title) { ForEach(Cables.beats, id: \.self) { b in from(i, .wave(w, b), b == 1 ? "1 beat" : "\(b) beats", now) } }
      }
    }
    let hands = Set(model.steering.map { AtelierModel.hand(of: $0) }).sorted()
    if !hands.isEmpty {
      Section("A pad that steers") {
        ForEach(hands, id: \.self) { h in
          Menu(StageDesk.pad(h)) { ForEach(Cables.Push.allCases, id: \.self) { p in from(i, .steer(h, p), p.title, now) } }
        }
      }
    }
    let givers = desk.givers
    if !givers.isEmpty {
      Section("What a module gives") {
        ForEach(givers, id: \.key) { g in
          Menu("\(g.of.name) (\(desk.says(g.end)))") { ForEach(g.of.gives, id: \.key) { p in from(i, .out(g.end, module: g.of.id, port: p.key), p.name, now) } }
        }
      }
    }
  }
  private func from(_ i: Int, _ f: Cables.From, _ says: String, _ now: Cables.From?) -> some View {
    Way(words: says, on: f == now) { desk.cable { $0.change(i) { $0.from = f } } }
  }

  /// A new one: a wave into the first of the best knobs that has none yet.
  private func add(_ mine: [Int]) {
    let had = Set(mine.map { desk.cables.all[$0].row }), best = rows.filter { $0.main == true } + rows
    guard let row = best.first(where: { !had.contains($0.key) }) ?? rows.first else { return }
    desk.cable { _ = $0.put(Cables.One(from: .wave(.sine, 4), to: end, module: of.id, row: row.key, depth: 0.25)) }
  }
}
