// ATELIER – building a song of jams: the jams on a shelf, the song as blocks on a grid, and a look into the one that is picked.
// A tap adds a jam at the end, as buttons are pressed in order on a small drum machine; a finger that rests lifts it to any place.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

struct BuildView: View {
  @EnvironmentObject private var jam: JamDesk

  var body: some View {
    GeometryReader { geo in
      let l = Arranging.Build(width: Double(geo.size.width))
      if l.wide {
        HStack(alignment: .top, spacing: Arranging.Build.gap) {
          JamShelf(upright: true).frame(width: l.shelf)
          song(l)
          JamLookIn().frame(width: l.panel)
        }
      } else {
        VStack(spacing: 10) {
          JamShelf(upright: false).frame(height: 96)
          song(l)
          if jam.picked != nil { JamLookIn().frame(height: min(440, geo.size.height * 0.48)) }
        }
      }
    }
  }

  private func song(_ l: Arranging.Build) -> some View {
    VStack(spacing: 10) {
      SongStrip().frame(height: 44)
      BlockGrid(layout: l)
    }
  }
}

/// The jams there are. A block that is let go here is taken out.
private struct JamShelf: View {
  @EnvironmentObject private var jam: JamDesk
  @EnvironmentObject private var model: AtelierModel
  let upright: Bool
  @State private var over = false

  var body: some View {
    let letters = jam.jams.letters
    Group {
      if letters.isEmpty {
        Text("Your jams come here. Record one under Loops.").font(.look(14.5, .medium)).foregroundColor(Ink.dim.color).multilineTextAlignment(.center)
          .frame(maxWidth: .infinity, maxHeight: .infinity)
      } else {
        ScrollView(upright ? .vertical : .horizontal, showsIndicators: false) {
          if upright { VStack(spacing: 8) { ForEach(letters, id: \.self) { tile($0).frame(height: 92) } } } else { HStack(spacing: 8) { ForEach(letters, id: \.self) { tile($0).frame(width: 124, height: 92) } } }
        }
      }
    }
    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
    .overlay {
      if over {
        Text("Let go to take it out").font(.look(15)).foregroundColor(Ink.cream.color).multilineTextAlignment(.center)
          .frame(maxWidth: .infinity, maxHeight: .infinity)
          .background(Cut().fill(Ink.table.color.opacity(0.92)))
          .overlay(Cut().stroke(Ink.cream.color, lineWidth: 2))
      }
    }
    .contentShape(Rectangle())
    .dropDestination(for: String.self) { words, _ in jam.throwOut(words) } isTargeted: { over = $0 }
  }

  private func tile(_ letter: Int) -> some View {
    let name = GlowLetters.name(letter), n = jam.jams.beats(letter)
    return VStack(spacing: 0) {
      Button { jam.add(letter) } label: {
        ZStack(alignment: .topLeading) {
          Lamp(letter: letter)
          Strings(lines: jam.lines(letter), lead: letter).padding(.top, 28).padding(.bottom, 2)
          HStack(alignment: .firstTextBaseline) {
            Text(name).font(.look(21, .title)).foregroundColor(.white)
            Spacer()
            Text(JamBlock.long(n)).font(.look(12.5, .medium)).foregroundColor(Ink.cream.color)
          }
          .padding(.horizontal, 10)
          .padding(.top, 4)
        }
        .contentShape(Rectangle())
      }
      .buttonStyle(Dims())
      .draggable(Arranging.Carried.jam(letter).word) { Carry(letter: letter) }
      .accessibilityLabel("Add jam \(name)")
      .accessibilityValue(JamBlock.long(n))
      Button { jam.opened = letter } label: { Text("Open").font(.look(13.5, .medium)).foregroundColor(Ink.quiet.color).frame(maxWidth: .infinity, minHeight: 28) }
        .buttonStyle(Dims())
        .accessibilityLabel("Open jam \(name)")
    }
  }
}

/// What hangs under the finger.
private struct Carry: View {
  let letter: Int?
  var body: some View {
    Text(GlowLetters.name(letter ?? -1)).font(.look(26, .title)).foregroundColor(.white).frame(width: 84, height: 64).background(Lamp(letter: letter, lit: 1))
  }
}

/// The whole song, as long as it is: a tap goes there.
private struct SongStrip: View {
  @EnvironmentObject private var jam: JamDesk
  @EnvironmentObject private var model: AtelierModel

  var body: some View {
    let song = jam.song, l = model.letters
    GeometryReader { geo in
      if song.blocks.isEmpty {
        Text("Your song shows here.").font(.look(14.5, .medium)).foregroundColor(Ink.dim.color).frame(maxWidth: .infinity, maxHeight: .infinity)
          .background(Cut(by: 10).fill(Ink.board.color))
      } else {
        let gap = song.blocks.count > 40 ? 1.0 : 2.0, one = max(0.1, (Double(geo.size.width) - gap * Double(song.blocks.count - 1)) / Double(song.beats))
        HStack(spacing: CGFloat(gap)) {
          ForEach(Array(song.blocks.enumerated()), id: \.element.id) { i, b in
            let here = l.song && l.block == b.id, wide = one * Double(b.beats)
            Button { jam.jump(i) } label: {
              Rectangle().fill(JamInk.hue(b.lead).color.opacity(here ? 1 : 0.5))
                .overlay { if wide > 18 { Text(GlowLetters.name(b.lead ?? -1)).font(.look(15, .title)).foregroundColor((here ? Ink.onLight : Ink.cream).color) } }
                .overlay { if l.jump == b.id { Rectangle().strokeBorder(Ink.cream.color, lineWidth: 2) } }
            }
            .buttonStyle(Dims())
            .frame(width: CGFloat(wide))
            .accessibilityLabel("Go to block \(i + 1)")
            .accessibilityValue(here ? "Plays" : l.jump == b.id ? "Next" : "")
          }
        }
        .clipShape(Cut(by: 10))
        .overlay(alignment: .leading) { if l.song { Playhead(live: model.live, song: song, one: one, gap: gap) } }
      }
    }
  }
}

private struct Playhead: View {
  @ObservedObject var live: StageLive
  let song: Arrangement
  let one: Double
  let gap: Double
  var body: some View {
    let l = live.now.letters
    if let i = song.place(l.block) {
      Rectangle().fill(Color.white).frame(width: 3).shadow(color: .white, radius: 4)
        .offset(x: CGFloat((Double(song.begins(i)) + min(l.at, Double(song.blocks[i].beats))) * one + gap * Double(i)) - 1.5)
        .allowsHitTesting(false)
    }
  }
}

private struct BlockGrid: View {
  @EnvironmentObject private var jam: JamDesk
  @EnvironmentObject private var model: AtelierModel
  let layout: Arranging.Build
  @State private var over: Int?

  var body: some View {
    let song = jam.song
    ScrollViewReader { reader in
      ScrollView(.vertical, showsIndicators: false) {
        LazyVGrid(columns: [GridItem](repeating: GridItem(.flexible(), spacing: 0), count: layout.columns), spacing: 12) {
          ForEach(Array(song.blocks.enumerated()), id: \.element.id) { i, b in
            HStack(spacing: 0) {
              BlockFace(place: i, block: b)
              Joint(place: i, block: b)
            }
            .frame(height: CGFloat(Arranging.Build.block))
            .modifier(DropsBefore(place: i, over: $over))
            .id(b.id)
          }
          Text(song.blocks.isEmpty ? "Tap jams in the order you want, or drag them here." : "Tap a jam to add it here").font(.look(14, .medium)).foregroundColor(Ink.dim.color)
            .multilineTextAlignment(.center)
            .padding(8)
            .frame(maxWidth: .infinity)
            .frame(height: CGFloat(Arranging.Build.block))
            .overlay(Cut().stroke(Ink.edge.color, style: StrokeStyle(lineWidth: 1.5, dash: [6, 6])))
            .padding(.trailing, CGFloat(Arranging.Build.joint))
            .contentShape(Rectangle())
            .modifier(DropsBefore(place: song.blocks.count, over: $over))
        }
        .padding(.vertical, 2)
      }
      .onChange(of: song.blocks.count) { was, now in if now > was, let last = song.blocks.last, jam.picked == nil || jam.picked?.id == last.id { withAnimation { reader.scrollTo(last.id, anchor: .bottom) } } }
      .onChange(of: model.letters.block) { _, id in if let id = id, model.letters.song, jam.picked == nil { withAnimation { reader.scrollTo(id) } } }
    }
  }
}

/// What is let go on it goes in before it.
private struct DropsBefore: ViewModifier {
  @EnvironmentObject private var jam: JamDesk
  let place: Int
  @Binding var over: Int?
  func body(content: Content) -> some View {
    content
      .overlay(alignment: .leading) { if over == place { Capsule().fill(Ink.cream.color).frame(width: 4).offset(x: -4).allowsHitTesting(false) } }
      .dropDestination(for: String.self) { words, _ in
        over = nil
        return jam.drop(words, at: place)
      } isTargeted: { on in if on { over = place } else if over == place { over = nil } }
  }
}

private struct BlockFace: View {
  @EnvironmentObject private var jam: JamDesk
  @EnvironmentObject private var model: AtelierModel
  let place: Int
  let block: JamBlock

  var body: some View {
    let l = model.letters, plays = l.song && l.block == block.id, picked = jam.picked == .block(block.id), lines = jam.lines(block)
    Button { jam.pick(.block(block.id)) } label: {
      ZStack(alignment: .topLeading) {
        Lamp(letter: block.lead, lit: plays ? 1 : 0)
        Group { if plays { LiveStrings(live: model.live, lines: lines, lead: block.lead) } else { Strings(lines: lines, lead: block.lead) } }
          .padding(.top, 32).padding(.bottom, 18)
        VStack(spacing: 0) {
          HStack(alignment: .firstTextBaseline) {
            Text(block.lead.map(GlowLetters.name) ?? "–").font(.look(24, .title)).foregroundColor(.white)
            Spacer(minLength: 4)
            Text(JamBlock.long(block.beats)).font(.look(13, .medium)).foregroundColor(Ink.cream.color)
          }
          Spacer(minLength: 0)
          Text(says).font(.look(12.5, .medium)).foregroundColor(Ink.cream.color).frame(maxWidth: .infinity, alignment: .leading)
        }
        .lineLimit(1)
        .minimumScaleFactor(0.7)
        .padding(.horizontal, 11)
        .padding(.vertical, 5)
      }
      .overlay(alignment: .bottom) { if plays { LetterHand(live: model.live, colour: .white).padding(.trailing, 14) } }
      .overlay { if picked { Cut().stroke(Ink.cream.color, lineWidth: 2.5) } else if l.jump == block.id { Cut().stroke(Ink.cream.color, style: StrokeStyle(lineWidth: 2, dash: [5, 4])) } }
      .contentShape(Rectangle())
    }
    .buttonStyle(Dims())
    .draggable(Arranging.Carried.block(block.id).word) { Carry(letter: block.lead) }
    .accessibilityLabel("Block \(place + 1), \(block.lead.map { "jam " + GlowLetters.name($0) } ?? "silence")")
    .accessibilityValue([JamBlock.long(block.beats), says, plays ? "plays" : ""].filter { !$0.isEmpty }.joined(separator: ", "))
    .accessibilityAddTraits(picked ? .isSelected : [])
  }

  private var says: String { [block.effect?.name, block.moves.isEmpty ? nil : "Your moves", block.mixed ? "Mixed" : nil].compactMap { $0 }.first ?? "" }
}

/// The gap after a block: how it goes into the next.
private struct Joint: View {
  @EnvironmentObject private var jam: JamDesk
  let place: Int
  let block: JamBlock
  var body: some View {
    let on = block.blend != .straight, picked = jam.picked == .joint(block.id)
    Button { jam.pick(.joint(block.id)) } label: {
      ZStack {
        if on || picked { Circle().fill((on ? JamInk.hue(block.lead).mix(.white, 0.35) : Ink.raised).color).frame(width: 30, height: 30) }
        if on {
          LineShape(art: LineArt(block.blend.line)).stroke(Ink.onLight.color, style: StrokeStyle(lineWidth: 1.6, lineCap: .round, lineJoin: .round)).frame(width: 24, height: 14)
        } else {
          Image(systemName: "plus").font(.system(size: 12, weight: .bold)).foregroundColor((picked ? Ink.cream : Ink.dim).color)
        }
      }
      .overlay { if picked { Circle().stroke(Ink.cream.color, lineWidth: 2).frame(width: 32, height: 32) } }
      .frame(width: CGFloat(Arranging.Build.joint), height: CGFloat(Arranging.Build.block))
      .contentShape(Rectangle())
    }
    .buttonStyle(Dims())
    .accessibilityLabel("Blend after block \(place + 1)")
    .accessibilityValue(block.blend.name)
  }
}

// MARK: a look into one

private struct JamLookIn: View {
  @EnvironmentObject private var jam: JamDesk
  @EnvironmentObject private var desk: StageDesk

  var body: some View {
    ScrollView(.vertical, showsIndicators: false) {
      Group {
        if let p = jam.picked, let i = jam.song.place(p.id) {
          switch p {
          case .block: block(jam.song.blocks[i], i)
          case .joint: joint(jam.song.blocks[i], i)
          }
        } else { none }
      }
      .padding(14)
    }
    .background(Cut(by: 16).fill(Ink.board.color))
  }

  private func title(_ s: String) -> some View {
    HStack {
      Text(s).font(.look(19, .title)).foregroundColor(Ink.cream.color).lineLimit(1)
      Spacer()
      Button { jam.picked = nil } label: { Text("Done") }.buttonStyle(Chip(height: 38, size: 14.5, wide: false, round: 12))
    }
  }
  private func small(_ s: String) -> some View { Text(s).font(.look(13.5, .medium)).foregroundColor(Ink.dim.color) }

  private var none: some View {
    VStack(alignment: .leading, spacing: 12) {
      Text("Your song").font(.look(19, .title)).foregroundColor(Ink.cream.color)
      Text("Tap jams in the order you want them, or hold one and drag it to its place. Drag a block to move it, or onto the jams to take it out.")
      Text("Tap a block for its mix, length and effect. Tap the gap after it for a blend.")
      if !jam.song.blocks.isEmpty { Button { jam.change { $0.removeAll() } } label: { Text("Start empty") }.buttonStyle(Chip()) }
    }
    .font(.look(15, .medium))
    .foregroundColor(Ink.quiet.color)
    .frame(maxWidth: .infinity, alignment: .leading)
  }

  private func block(_ b: JamBlock, _ i: Int) -> some View {
    let jams = jam.jams
    return VStack(alignment: .leading, spacing: 11) {
      title("Block \(i + 1)")
      Button { jam.play(from: i) } label: { Label("Play from here", systemImage: "play.fill") }.buttonStyle(Chip(on: true, lit: JamInk.hue(b.lead).mix(.white, 0.3)))
      small("The jam")
      letters { l in LetterLamp(letter: l, on: b.from == jams.players(l), says: "Make it jam \(GlowLetters.name(l))") { jam.change { $0.set(b.id, jam: l, jams) } } }
      HStack(spacing: 8) {
        Button { jam.change { $0.lengthen(b.id, by: -1) } } label: { Image(systemName: "minus") }.buttonStyle(Chip(wide: false)).disabled(b.beats <= 4).accessibilityLabel("A bar shorter")
        Text(JamBlock.long(b.beats)).font(.look(15.5)).foregroundColor(Ink.cream.color).frame(maxWidth: .infinity)
        Button { jam.change { $0.lengthen(b.id, by: 1) } } label: { Image(systemName: "plus") }.buttonStyle(Chip(wide: false)).disabled(b.beats >= GlowLetters.blockBeats).accessibilityLabel("A bar longer")
      }
      HStack(spacing: 8) {
        Button { jam.change { if let n = $0.copy(b.id) { jam.picked = .block(n) } } } label: { Text("Copy") }.buttonStyle(Chip())
        Button { jam.change { $0.remove(b.id) } } label: { Text("Take out") }.buttonStyle(Chip())
      }
      small("Who plays, and from which jam")
      // (who has no loop in any jam is left out: on an iPad mini the effects come into view that way)
      ForEach(jams.who, id: \.self) { t in player(b, t, jams) }
      effect(b)
      rest(b, i)
    }
  }
  private func effect(_ b: JamBlock) -> some View {
    VStack(alignment: .leading, spacing: 11) {
      small("Effect on this block")
      LazyVGrid(columns: [GridItem](repeating: GridItem(.flexible(), spacing: 6), count: 3), spacing: 6) {
        ForEach(JamEffect.allCases, id: \.self) { e in ArtTile(line: e.line, word: e.name, on: b.effect == e, letter: b.lead) { jam.change { $0.change(b.id) { $0.effect = e } } } }
        ArtTile(line: "M8 12 L46 12", word: "None", on: b.effect == nil, letter: b.lead) { jam.change { $0.change(b.id) { $0.effect = nil } } }
      }
      if b.effect != nil {
        DotFader(label: "How much of the effect", value: Double(b.amount) / 100, ink: JamInk.ink(b.lead)) { v in jam.change(run: "amount \(b.id)") { $0.change(b.id) { $0.amount = Int((v * 100).rounded()) } } }.frame(height: 40)
        Choices(all: JamSlope.allCases.map { ($0, $0.name) }, on: b.slope) { s in jam.change { $0.change(b.id) { $0.slope = s } } }
      }
    }
  }
  private func rest(_ b: JamBlock, _ i: Int) -> some View {
    VStack(alignment: .leading, spacing: 11) {
      if !b.moves.isEmpty { Button { jam.change { $0.change(b.id) { $0.moves = [] } } } label: { Text("Take my moves off") }.buttonStyle(Chip()) }
      HStack(spacing: 8) {
        Button { jam.change { $0.move(b.id, to: i - 1) } } label: { Text("Move earlier") }.buttonStyle(Chip()).disabled(i == 0)
        Button { jam.change { $0.move(b.id, to: i + 2) } } label: { Text("Move later") }.buttonStyle(Chip()).disabled(i + 1 >= jam.song.blocks.count)
      }
    }
  }

  private func letters<One: View>(@ViewBuilder _ one: @escaping (Int) -> One) -> some View {
    LazyVGrid(columns: [GridItem](repeating: GridItem(.flexible(), spacing: 6), count: 6), spacing: 6) { ForEach(jam.jams.letters, id: \.self) { one($0) } }
  }

  private func player(_ b: JamBlock, _ t: Int, _ jams: Jams) -> some View {
    let out = b.from[t] == nil
    return VStack(alignment: .leading, spacing: 5) {
      HStack {
        Text(Seats.name(t)).font(.look(14.5)).foregroundColor((out ? Ink.dim : Ink.cream).color)
        Spacer()
        Text(b.from[t].map { jam.name(t, $0) } ?? "Out").font(.look(13, .medium)).foregroundColor(Ink.dim.color).lineLimit(1)
      }
      letters { l in
        LetterLamp(letter: l, on: b.from[t] == l, says: "\(Seats.name(t)) from \(GlowLetters.name(l))") { jam.change { $0.set(b.id, player: t, from: l) } }
          .disabled(!jams.has(t, l))
          .opacity(jams.has(t, l) ? 1 : 0.25)
      }
      if !out {
        DotFader(label: "How loud \(Seats.the(t)) is in this block", value: Double(b.level[t]) / 130, ink: JamInk.ink(b.from[t]), reset: 100.0 / 130) { v in
          jam.change(run: "level \(b.id) \(t)") { $0.change(b.id) { $0.level[t] = Int((v * 130).rounded()) } }
        }
        .frame(height: 34)
      }
    }
  }

  private func joint(_ b: JamBlock, _ i: Int) -> some View {
    let next = jam.song.after(i)
    return VStack(alignment: .leading, spacing: 11) {
      title("\(b.lead.map(GlowLetters.name) ?? "Silence") into \(next?.lead.map(GlowLetters.name) ?? "silence")")
      LazyVGrid(columns: [GridItem](repeating: GridItem(.flexible(), spacing: 6), count: 3), spacing: 6) {
        ForEach(JamBlend.allCases, id: \.self) { k in ArtTile(line: k.line, word: k.name, on: b.blend == k, letter: b.lead) { jam.change { $0.set(b.id, blend: k) } } }
      }
      Text(b.blend.says).font(.look(15, .medium)).foregroundColor(Ink.quiet.color)
      if b.blend != .straight {
        Choices(all: JamBlend.lengths.filter { $0 <= b.beats }.map { ($0, JamBlock.long($0)) }, on: b.blendLength) { n in jam.change { $0.set(b.id, blend: b.blend, beats: n) } }
      }
      Button { jam.hear(b.id) } label: { Label("Hear it", systemImage: "play.fill") }.buttonStyle(Chip(on: true, lit: JamInk.hue(b.lead).mix(.white, 0.3)))
      Button { jam.change { $0.blendAll(as: b.id) } } label: { Text("Use it after every block") }.buttonStyle(Chip())
    }
  }
}

/// A jam opened: who plays on it and how loud each is, in every block that has it.
struct JamSheet: View {
  @EnvironmentObject private var jam: JamDesk
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let letter: Int

  var body: some View {
    let jams = jam.jams, name = GlowLetters.name(letter)
    VStack(alignment: .leading, spacing: 14) {
      HStack {
        Text("Jam \(name)").font(.look(24, .title)).foregroundColor(Ink.cream.color)
        Text(JamBlock.long(jams.beats(letter))).font(.look(15, .medium)).foregroundColor(Ink.quiet.color)
        Spacer()
        Button { jam.opened = nil } label: { Text("Done") }.buttonStyle(Chip(wide: false))
      }
      ForEach(0..<GlowStage.tracks, id: \.self) { t in
        HStack(spacing: 14) {
          VStack(alignment: .leading, spacing: 2) {
            Text(Seats.name(t)).font(.look(16)).foregroundColor((jams.has(t, letter) ? Ink.cream : Ink.dim).color)
            Text(jams.has(t, letter) ? jam.name(t, letter) : "Not on this one").font(.look(13.5, .medium)).foregroundColor(Ink.dim.color)
          }
          .lineLimit(1)
          .frame(width: 130, alignment: .leading)
          if jams.has(t, letter) {
            Strings(lines: [jam.line(t, letter)], lead: letter).frame(height: 54).background(Lamp(letter: letter, cut: 9))
            DotFader(label: "How loud \(Seats.the(t)) is in jam \(name)", value: jam.level(t, letter), ink: JamInk.ink(letter), reset: Double(GlowStage.start[t])) { jam.level($0, t, letter) }.frame(width: 190, height: 44)
          } else { Spacer(minLength: 0) }
        }
        .frame(height: 58)
      }
      Text("What you change here is heard wherever \(name) plays.").font(.look(14.5, .medium)).foregroundColor(Ink.quiet.color)
      HStack(spacing: 10) {
        Button { desk.bring(letter: letter) } label: { Label("Hear it", systemImage: "play.fill") }.buttonStyle(Chip(on: true, lit: JamInk.hue(letter).mix(.white, 0.3)))
        Button {
          jam.opened = nil
          desk.bring(letter: letter)
          desk.page = .stage
        } label: { Text("Play on it") }
          .buttonStyle(Chip())
          .accessibilityHint("Brings it in and goes to the stage")
      }
    }
    .padding(24)
    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
    .background(Ink.table.color.ignoresSafeArea())
    .preferredColorScheme(.dark)
  }
}
