// ATELIER – playing the jams by hand: any player's part from any jam, on the beat; pads and a bend over all of it; and what was
// played kept as new blocks.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

struct PerformView: View {
  @EnvironmentObject private var jam: JamDesk
  @EnvironmentObject private var model: AtelierModel

  var body: some View {
    GeometryReader { geo in
      let wide = geo.size.width > 900
      if wide {
        HStack(spacing: 16) {
          left
          VStack(spacing: 10) {
            PunchPads()
            BendPad().frame(height: max(110, geo.size.height * 0.27))
          }
          .frame(width: min(420, geo.size.width * 0.37))
        }
      } else {
        VStack(spacing: 12) {
          left.frame(height: geo.size.height * 0.5)
          HStack(spacing: 12) {
            PunchPads()
            BendPad().frame(width: geo.size.width * 0.36)
          }
        }
      }
    }
  }

  private var left: some View {
    let l = model.letters
    return VStack(spacing: 10) {
      HStack(spacing: 8) {
        Choices(all: Perform.lines.map { ($0.0, $0.1) }, on: l.line, hint: "When what you tap comes in") { jam.line($0) }
        Button { jam.shuffle() } label: { Label("Mix it up", systemImage: "dice") }
          .buttonStyle(Chip(height: 40, size: 14, wide: false, round: 12))
          .accessibilityHint("Every player goes to another jam. Tap a player’s name to hold it.")
      }
      Matrix()
      HStack(spacing: 8) {
        Button { jam.keepWhatIPlay() } label: {
          Label(jam.keeps == .off ? "Keep what I play" : jam.keeps == .waits ? "From the next bar" : "Stop and keep it", systemImage: jam.keeps == .off ? "record.circle" : "stop.circle")
        }
        .buttonStyle(Chip(on: jam.keeps != .off))
        .accessibilityHint("It becomes new blocks at the end of your song")
        Button { jam.back() } label: { Text(l.back ? "Back on the bar" : "Back to the song") }
          .buttonStyle(Chip(on: l.back))
          .disabled(l.song || jam.song.blocks.isEmpty || !model.picture.playing)
      }
    }
  }
}

/// A row for each player, a column for each jam, and over them the whole jams.
private struct Matrix: View {
  @EnvironmentObject private var jam: JamDesk
  @EnvironmentObject private var model: AtelierModel

  var body: some View {
    let jams = jam.jams, letters = jams.letters
    GeometryReader { geo in
      let who = geo.size.width > 560 ? 148.0 : 104.0, gap = 8.0, free = Double(geo.size.width) - who - gap
      let one = max(74, (free - gap * Double(max(0, letters.count - 1))) / Double(max(1, letters.count))), top = 46.0
      let row = max(44, (Double(geo.size.height) - top - 4 * gap) / 4)
      HStack(alignment: .top, spacing: gap) {
        VStack(spacing: gap) {
          Text("Whole jam").font(.look(14.5, .medium)).foregroundColor(Ink.quiet.color).frame(maxWidth: .infinity, alignment: .leading).frame(height: top)
          ForEach(0..<GlowStage.tracks, id: \.self) { t in player(t).frame(height: row) }
        }
        .frame(width: who)
        if letters.isEmpty {
          Text("Record a few jams under Loops, then play them here.").font(.look(15, .medium)).foregroundColor(Ink.dim.color).frame(maxWidth: .infinity, maxHeight: .infinity)
        } else {
          ScrollView(.horizontal, showsIndicators: false) {
            HStack(spacing: gap) {
              ForEach(letters, id: \.self) { l in
                VStack(spacing: gap) {
                  whole(l).frame(height: top)
                  ForEach(0..<GlowStage.tracks, id: \.self) { t in ClipLamp(track: t, letter: l).frame(height: row) }
                }
                .frame(width: one)
              }
            }
          }
          .scrollDisabled(one * Double(letters.count) + gap * Double(letters.count - 1) <= free + 1)
        }
      }
    }
  }

  private func whole(_ letter: Int) -> some View {
    let l = model.letters, plays = model.picture.playing && !l.song && l.now == letter, comes = l.next == letter
    return Button { jam.whole(letter) } label: { LetterFace(letter: letter, plays: plays, comes: comes, size: 21).contentShape(Rectangle()) }
      .buttonStyle(Dims())
      .accessibilityLabel("All of jam \(GlowLetters.name(letter))")
      .accessibilityValue(plays ? "Plays" : comes ? "Comes in" : "")
  }

  private func player(_ t: Int) -> some View {
    let held = jam.held.contains(t), l = model.letters
    return VStack(alignment: .leading, spacing: 2) {
      Button { jam.hold(t) } label: {
        HStack(spacing: 6) {
          Text(Seats.name(t)).font(.look(15)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.7)
          if held { Image(systemName: "lock.fill").font(.system(size: 11)).foregroundColor(Ink.quiet.color) }
          Spacer(minLength: 0)
        }
        .frame(maxHeight: .infinity)
        .contentShape(Rectangle())
      }
      .buttonStyle(Dims())
      .accessibilityLabel("Hold \(Seats.the(t))")
      .accessibilityHint("It stays where it is when you mix it up")
      .accessibilityAddTraits(held ? .isSelected : [])
      DotFader(label: "How loud \(Seats.the(t)) is now", value: l.levels[t] / 1.3, ink: Ink.track(t), reset: 1 / 1.3) { jam.loud($0 * 1.3, t) }.frame(height: 30)
    }
  }
}

/// One player's part from one jam.
private struct ClipLamp: View {
  @EnvironmentObject private var jam: JamDesk
  @EnvironmentObject private var model: AtelierModel
  let track: Int
  let letter: Int

  var body: some View {
    let sets = model.picture.sets
    let one = track < sets.count ? sets[track] : LoopSet()
    let clip = Perform.clip(model.letters, jam.jams, track, letter, at: one.at, queued: one.queued, runs: model.picture.playing)
    if clip == .none {
      Cut(by: 9).stroke(Ink.edge.color.opacity(0.6), lineWidth: 1).frame(maxWidth: .infinity, maxHeight: .infinity).accessibilityHidden(true)
    } else {
      Button { jam.tap(track, letter) } label: {
        ZStack {
          Lamp(letter: letter, lit: clip == .plays ? 1 : clip == .goes ? 0.55 : 0, cut: 9)
          if clip == .plays || clip == .goes { LiveStrings(live: model.live, lines: [jam.line(track, letter)], lead: letter, players: [track]) } else { Strings(lines: [jam.line(track, letter)], lead: letter) }
        }
        .overlay { if clip == .comes { Coming(live: model.live) } }
        .contentShape(Rectangle())
      }
      .buttonStyle(Dims())
      .accessibilityLabel("\(Seats.name(track)) from \(GlowLetters.name(letter))")
      .accessibilityValue(clip == .plays ? "Plays" : clip == .comes ? "Comes in" : clip == .goes ? "Goes out" : "")
      .accessibilityAddTraits(clip == .plays ? .isSelected : [])
    }
  }
}

/// It is on its way: it blinks with the beat.
private struct Coming: View {
  @ObservedObject var live: StageLive
  @Environment(\.accessibilityReduceMotion) private var calm
  var body: some View {
    let b = live.now.letters.beatsToGo ?? 0, on = calm ? 1 : 0.35 + 0.65 * (b - b.rounded(.down))
    Cut(by: 9).stroke(Ink.cream.color.opacity(on), lineWidth: 2.5).allowsHitTesting(false)
  }
}

/// A finger on it bends all that plays: dark to the left, thin to the right, and up into an echo.
private struct BendPad: View {
  @EnvironmentObject private var jam: JamDesk
  var body: some View {
    VStack(spacing: 8) {
      GeometryReader { geo in
        ZStack {
          Cut(by: 14).fill(LinearGradient(colors: [RGB(0x10233A).color, RGB(0x1C3E52).color, RGB(0x2A5A57).color], startPoint: .leading, endPoint: .trailing))
          Canvas { g, size in
            for i in 0..<9 { for j in 0..<5 {
              let x = CGFloat(i) / 8, y = CGFloat(j) / 4, at = CGPoint(x: 18 + x * (size.width - 36), y: 18 + y * (size.height - 36))
              var near = 0.0
              if let b = jam.bent { near = max(0, 1 - Double(hypot((b.x + 1) / 2 - x, (1 - b.y) - y)) * 2.6) }
              let r = 1.6 + 3.4 * near
              g.fill(Path(ellipseIn: CGRect(x: at.x - r, y: at.y - r, width: 2 * r, height: 2 * r)), with: .color(Ink.cream.color.opacity(0.22 + 0.7 * near)))
            } }
          }
          HStack {
            Text("Dark")
            Spacer()
            Text("Echo").frame(maxHeight: .infinity, alignment: .top).padding(.top, 8)
            Spacer()
            Text("Thin")
          }
          .font(.look(13.5, .medium))
          .foregroundColor(Ink.quiet.color)
          .padding(.horizontal, 14)
          if let b = jam.bent {
            Circle().fill(Color.white).frame(width: 26, height: 26).shadow(color: .white, radius: 12)
              .position(x: (b.x + 1) / 2 * geo.size.width, y: (1 - b.y) * geo.size.height)
          }
        }
        .contentShape(Rectangle())
        .gesture(DragGesture(minimumDistance: 0)
          .onChanged { v in jam.finger(CGPoint(x: 2 * v.location.x / max(1, geo.size.width) - 1, y: 1 - v.location.y / max(1, geo.size.height))) }
          .onEnded { _ in jam.finger(nil) })
        .accessibilityElement()
        .accessibilityLabel("Bend")
        .accessibilityHint("Drag across for dark or thin, up for echo")
      }
      Choices(all: Perform.Leaves.allCases.map { ($0, $0.name) }, on: jam.leaves, hint: "What the bend does when you let go") { jam.leaves = $0 }
    }
  }
}
