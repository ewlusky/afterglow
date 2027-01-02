// Both apps – a person's packs on the sounds page: each with its picture, on or off, and one of them opened, where its sounds can be
// heard before it is turned on. What they are: Packs.swift; what is behind them: `packHost`, the app's model (PackKeeper.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

/// All of them, side by side.
struct PackShelf: View {
  let cards: [PackCard]
  /// How wide a cover is: they are what a pack is known by, so as large as the page has room for.
  var side: CGFloat = 92
  let open: (String) -> Void

  var body: some View {
    LazyVGrid(columns: [GridItem(.adaptive(minimum: side + 12, maximum: max(150, side * 1.6)), spacing: 8, alignment: .top)], alignment: .leading, spacing: side > 100 ? 12 : 4) {
      ForEach(cards) { c in
        Button { open(c.id) } label: {
          VStack(spacing: 3) {
            PackPicture(card: c, side: side).opacity(c.state == .off ? 0.55 : 1)
            Text(c.name).font(.look(15)).foregroundColor(Ink.cream.color).lineLimit(2).multilineTextAlignment(.center).minimumScaleFactor(0.8)
            if !c.line.isEmpty {
              Text(c.line).font(.look(13.5, .medium)).foregroundColor(Ink.cream.color.opacity(0.8)).lineLimit(2).multilineTextAlignment(.center).minimumScaleFactor(0.85)
            }
            Text(c.says).font(.look(13.5, .medium)).foregroundColor(Ink.quiet.color).lineLimit(1).minimumScaleFactor(0.8)
          }
          .padding(.vertical, 6)
          .padding(.horizontal, 4)
          .frame(maxWidth: .infinity)
          .contentShape(Rectangle())
        }
        .buttonStyle(Dims())
      }
    }
  }
}

extension PackCard {
  /// How it stands, in a word or two.
  var says: String {
    switch state {
    case .off: return "Off"
    case .loading: return "On its way"
    case .lent: return "Off, one sound plays"
    case .cannot: return "Does not open"
    case .on: return sounds.count == 1 ? "1 sound" : "\(sounds.count) sounds"
    }
  }
}

/// A pack's own picture; without one a ring in the pack's colours, with a stroke for each of its sounds (12 at least, 24 at most).
struct PackPicture: View {
  @Environment(\.packHost) private var app
  let card: PackCard
  let side: CGFloat
  @Environment(\.displayScale) private var scale
  @State private var cover: UIImage?

  var body: some View {
    ZStack {
      if let cover = cover {
        Image(uiImage: cover).resizable().scaledToFill()
      } else {
        ring
      }
    }
    .frame(width: side, height: side)
    .clipShape(RoundedRectangle(cornerRadius: side * 0.14, style: .continuous))
    .onAppear(perform: look)
    .onChange(of: card.picture) { _, _ in look() }
    .accessibilityHidden(true)
  }

  private func look() { app?.cover(card.id, side: Int(side * scale)) { cover = $0 } }

  private var ring: some View {
    let n = min(max(card.sounds.count, 12), 24)
    return Canvas { g, size in
      let c = CGPoint(x: size.width / 2, y: size.height / 2), r = min(size.width, size.height) / 2
      for i in 0..<n {
        let a = Double(i) / Double(n) * 2 * .pi - .pi / 2, long = 0.56 + 0.34 * abs(sin(Double(i) * 2.4))
        var stroke = Path()
        stroke.move(to: CGPoint(x: c.x + cos(a) * r * 0.3, y: c.y + sin(a) * r * 0.3))
        stroke.addLine(to: CGPoint(x: c.x + cos(a) * r * long, y: c.y + sin(a) * r * long))
        g.stroke(stroke, with: .color(RGB(card.colours[i % max(card.colours.count, 1)]).color), style: StrokeStyle(lineWidth: side * 0.054, lineCap: .round))
      }
    }
  }
}

/// One pack: what it is, its switch, its sounds by their shelves, what it needs, and the way out.
struct PackInside<Tile: View>: View {
  @Environment(\.packHost) private var app
  let card: PackCard
  /// How wide its cover is here.
  var side: CGFloat = 96
  /// How a sound that can be chosen is drawn.
  let tile: (GlowPackSound) -> Tile
  let remove: () -> Void
  @State private var wrong = ""

  private var packs: [GlowPack] { app?.packs ?? [] }
  private var there: [String: GlowPackSound] {
    Dictionary(packs.filter { $0.file == card.file }.flatMap { $0.sounds }.map { ($0.id, $0) }, uniquingKeysWith: { a, _ in a })
  }
  private var on: Bool { card.plain || card.state == .on || card.state == .loading }

  var body: some View {
    let there = self.there, kinds = Dictionary(grouping: card.sounds) { $0.shelf }
    VStack(alignment: .leading, spacing: 10) {
      HStack(alignment: .center, spacing: 14) {
        PackPicture(card: card, side: side)
        VStack(alignment: .leading, spacing: 3) {
          Text(card.name).font(.look(21, .title)).foregroundColor(Ink.cream.color).accessibilityAddTraits(.isHeader)
          if !card.line.isEmpty { Text(card.line).font(.look(15, .medium)).foregroundColor(Ink.quiet.color).fixedSize(horizontal: false, vertical: true) }
          if !card.plain {
            Button { app?.turn(pack: card.id, on: !on) } label: { Text(card.state == .loading ? "On its way" : on ? "Turn off" : "Turn on") }
              .buttonStyle(Chip(on: !on, wide: false, round: 22, padding: 16)).fixedSize().disabled(card.state == .loading)
              .accessibilityHint(on ? "Its sounds leave the shelves. The pack stays on this device" : "Its sounds come to the shelves")
          }
        }
      }
      .padding(.horizontal, 20)
      if case .cannot(let why) = card.state { said(why) }
      ForEach(card.needs.filter { !$0.here }) { n in said("Some of its sounds need the pack \(n.name), which is not here. Add that one too.") }
      if !on { said("Tap a sound to hear it. Turn the pack on to play it.") }
      if !wrong.isEmpty { said(wrong) }
      LazyVGrid(columns: [GridItem(.adaptive(minimum: 104, maximum: 150), spacing: 8, alignment: .top)], alignment: .leading, spacing: 4) {
        ForEach(Shelf.allCases.filter { kinds[$0] != nil }, id: \.self) { k in
          Section {
            ForEach(kinds[k] ?? []) { s in
              if let real = there[s.id] { tile(real) } else if !on { heard(s) } else if card.state != .loading { missing(s) }
            }
          } header: {
            Text(k.rawValue).font(.look(17)).foregroundColor(Ink.cream.color).padding(.leading, 8).padding(.top, 8).accessibilityAddTraits(.isHeader)
          }
        }
      }
      .padding(.horizontal, 12)
      ForEach(packs.filter { $0.file == card.file }.flatMap { p in p.skipped.map { (id: "\(p.id) \($0.id)", text: "\($0.name): \($0.why)") } }, id: \.id) { x in
        Text(x.text).font(.look(13.5, .medium)).foregroundColor(Ink.dim.color).padding(.horizontal, 20)
      }
      Button(role: .destructive, action: remove) { Text("Remove \(card.file)").font(.look(15)).foregroundColor(Ink.redWord.color) }
        .buttonStyle(Dims()).frame(minHeight: 44).padding(.horizontal, 20)
    }
  }

  private func said(_ s: String) -> some View {
    Text(s).font(.look(15, .medium)).foregroundColor(Ink.quiet.color).fixedSize(horizontal: false, vertical: true).padding(.horizontal, 20)
  }

  /// A sound of a pack that is off: its name, and how it sounds.
  private func heard(_ s: PackLine) -> some View {
    Button {
      wrong = ""
      app?.hear(pack: card.id, sound: s.id) { why in wrong = why.map { "\(s.name): \($0)" } ?? "" }
    } label: {
      VStack(spacing: 6) {
        Image(systemName: "speaker.wave.2.fill").font(.system(size: 20, weight: .semibold)).foregroundColor(RGB(card.colours.first ?? 0xF2E8D5).color).frame(height: 36)
        Text(s.name).font(.look(15)).foregroundColor(Ink.cream.color).lineLimit(2).multilineTextAlignment(.center).minimumScaleFactor(0.8)
      }
      .frame(maxWidth: .infinity, minHeight: 76)
      .contentShape(Rectangle())
    }
    .buttonStyle(Dims())
    .accessibilityHint("Plays it once")
  }
  private func missing(_ s: PackLine) -> some View {
    Text(s.name).font(.look(15)).foregroundColor(Ink.dim.color).lineLimit(2).multilineTextAlignment(.center).frame(maxWidth: .infinity, minHeight: 60).accessibilityLabel("\(s.name), cannot play")
  }
}
