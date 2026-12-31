// ATELIER for the iPad – the loops. Three words turn the page: Loops, where jams are recorded; Build, where a song is made of
// them; Perform, where they are played by hand (Arrange/). On the first a row is a player: the loop it is at with its notes as
// they were played (a tap records it or lays another layer over it), its other loops small beside that, how loud it is and
// whether it is heard. A column of the small ones is a letter, a jam: a tap brings one loop in on the next bar line, the letter
// at the foot all of them.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

struct LoopsPage: View {
  @EnvironmentObject private var desk: StageDesk
  let margin: Double
  var body: some View { JamPages(jam: desk.jam, margin: margin).environmentObject(desk.jam) }
}

private struct JamPages: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  @ObservedObject var jam: JamDesk
  let margin: Double

  var body: some View {
    GeometryReader { geo in
      let over = Arranging.room(Double(geo.size.height)), mode = over > 0 ? jam.mode : .loops
      VStack(spacing: CGFloat(Arranging.over)) {
        if over > 0 { bar(mode, wide: geo.size.width > 760).frame(height: CGFloat(Arranging.bar)) }
        switch mode {
        case .loops: LoopRowsPage(height: Double(geo.size.height) - over)
        case .build: BuildView()
        case .perform: PerformView()
        }
      }
    }
    .padding(.top, 8)
    .padding(.horizontal, margin)
    .sheet(isPresented: Binding(get: { jam.opened != nil }, set: { if !$0 { jam.opened = nil } })) {
      if let l = jam.opened { JamSheet(letter: l).environmentObject(jam).environmentObject(model).environmentObject(desk) }
    }
  }

  /// The three words, and beside them what the page is about.
  private func bar(_ mode: JamMode, wide: Bool) -> some View {
    let l = model.letters
    return HStack(spacing: 8) {
      Choices(all: JamMode.allCases.map { ($0, $0.title) }, on: mode) { jam.mode = $0 }.frame(width: wide ? 300 : 250)
      Text(jam.said.isEmpty && mode == .build && !jam.song.blocks.isEmpty ? Arranging.length(jam.song.beats, tempo: desk.dials.tempo) : jam.said)
        .font(.look(14.5, .medium)).foregroundColor(Ink.quiet.color).lineLimit(2).minimumScaleFactor(0.75)
        .frame(maxWidth: .infinity, alignment: .leading).padding(.leading, 6)
      if mode == .build {
        Button { jam.undo() } label: { Image(systemName: "arrow.uturn.backward") }
          .buttonStyle(Chip(wide: false)).disabled(!jam.canUndo).accessibilityLabel("Undo in the song")
        Button { jam.change { $0.round.toggle() } } label: { if wide { Text("Goes round") } else { Image(systemName: "repeat") } }
          .buttonStyle(Chip(on: jam.song.round, wide: false)).accessibilityLabel("Goes round").accessibilityAddTraits(jam.song.round ? .isSelected : [])
      }
      if mode != .loops {
        Button { if l.song { jam.stop() } else { jam.play() } } label: { Label(l.song ? "Stop" : "Play the song", systemImage: l.song ? "stop.fill" : "play.fill") }
          .buttonStyle(Chip(on: l.song, wide: false, whole: true)).disabled(jam.song.blocks.isEmpty)
      }
    }
  }
}

/// The players' rows.
private struct LoopRowsPage: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let height: Double
  @State private var clearing = false

  var body: some View {
    let sets = model.picture.sets, parts = Parts.rows(sets), any = (0..<Parts.most).contains { Parts.any(sets, in: $0) }
    GeometryReader { geo in
      rows(LoopsLayout(width: Double(geo.size.width), height: height, parts: parts), sets, parts, any)
    }
    .confirmationDialog("Clear all loops?", isPresented: $clearing, titleVisibility: .visible) {
      Button("Clear all loops", role: .destructive) { desk.clearLoops() }
    } message: { Text("Every player’s loops go, in every letter. Undo brings them back. The sounds and the mix stay as they are.") }
  }

  private func rows(_ l: LoopsLayout, _ sets: [LoopSet], _ parts: Int, _ any: Bool) -> some View {
    HStack(alignment: .top, spacing: LoopsLayout.between) {
      VStack(alignment: .leading, spacing: LoopsLayout.over) {
        ZStack(alignment: .topLeading) {
          RowsHost(faces: l.faces)
          VStack(spacing: LoopsLayout.gap) { ForEach(0..<GlowStage.tracks, id: \.self) { t in tile(t, l, many: parts > 2).frame(height: l.row) } }
        }
        .frame(height: l.rows)
        if !l.tiles && any {
          ScrollView(.horizontal, showsIndicators: false) {
            HStack(spacing: LoopsLayout.column) { ForEach(0..<parts, id: \.self) { row in LetterFoot(row: row).frame(width: 48, height: LoopsLayout.foot) } }
          }
          .frame(height: LoopsLayout.foot)
        } else {
          Text(Arranging.words(any: any, parts: parts)).font(.look(14.5, .medium)).foregroundColor(Ink.dim.color)
            .lineLimit(1).minimumScaleFactor(0.7)
            .frame(height: LoopsLayout.foot)
        }
      }
      .frame(width: l.main)
      if l.tiles {
        ScrollView(.horizontal, showsIndicators: false) { places(l, sets, parts) }
          .scrollDisabled(l.whole <= l.shown)
          .frame(width: l.shown)
      }
      VStack(spacing: LoopsLayout.over) {
        VStack(spacing: LoopsLayout.gap) { ForEach(0..<GlowStage.tracks, id: \.self) { t in controls(t, l).frame(height: l.row) } }.frame(height: l.rows)
        clear(l.wide).disabled(!any)
      }
      .frame(width: l.side)
    }
  }

  private func clear(_ wide: Bool) -> some View {
    Button { clearing = true } label: {
      Group { if wide { Text("Clear all loops") } else { Image(systemName: "trash") } }
    }
    .buttonStyle(Chip(size: 15, round: 22))
    .frame(height: LoopsLayout.foot)
    .accessibilityLabel("Clear all loops")
  }

  /// The players' twelve loops, and under each column its letter.
  private func places(_ l: LoopsLayout, _ sets: [LoopSet], _ parts: Int) -> some View {
    VStack(alignment: .leading, spacing: LoopsLayout.over) {
      ZStack(alignment: .topLeading) {
        PlacesHost(tile: l.tile).frame(width: l.whole, height: l.rows)
        VStack(spacing: LoopsLayout.gap) {
          ForEach(0..<GlowStage.tracks, id: \.self) { t in
            HStack(spacing: LoopsLayout.column) {
              ForEach(0..<parts, id: \.self) { row in place(t, row, sets).frame(width: l.tile, height: l.row) }
            }
          }
        }
      }
      HStack(spacing: LoopsLayout.column) { ForEach(0..<parts, id: \.self) { row in LetterFoot(row: row).frame(width: l.tile, height: LoopsLayout.foot) } }
    }
  }

  private func place(_ t: Int, _ row: Int, _ sets: [LoopSet]) -> some View {
    let p = Parts.place(sets, t, row), bars = t < sets.count ? sets[t].bars[row] : 0
    let now = OnePlace(t: t, row: row, place: p, name: desk.names[t], value: LoopTalk.place(p, bars: bars, now: desk.states[t]), hint: LoopTalk.hint(p, bars: bars))
    return Steady(key: now) {
      Group {
        switch now.place {
        case .waits, .comes(lays: false): WaitingLoop(tap: { desk.bring(t, row) }, clear: { model.clear(track: t, slot: row) })
        default: Button { desk.bring(t, row) } label: { Color.clear }.buttonStyle(Pressed())
        }
      }
        .accessibilityLabel("\(now.name), loop \(GlowLetters.name(row))")
        .accessibilityValue(now.value)
        .accessibilityHint(now.hint)
    }
  }
  /// All that a small loop shows and says.
  private struct OnePlace: Equatable { let t: Int, row: Int, place: Parts.Place, name: String, value: String, hint: String }

  /// All that a player's menu shows and says. (Not the bar its loop is in, which moves.)
  private struct OneMenu: Equatable {
    let t: Int, name: String, muted: Bool, empty: Bool, layered: Bool, recording: Int, sets: [LoopSet], tiles: Bool, wide: Bool
  }
  private func now(_ t: Int, _ l: LoopsLayout) -> OneMenu {
    let s = desk.strip(t), p = model.picture
    return OneMenu(t: t, name: desk.names[t], muted: s?.muted ?? false, empty: s?.loop.state == .empty, layered: (s?.loop.layers ?? 0) > 0,
                   recording: p.recording, sets: p.sets, tiles: l.tiles, wide: l.wide)
  }

  /// The words of a row, over its light. A tap on it records a loop where there is none, and closes the one that is made; a
  /// loop that is there says what can be done with it, as on the iPhone: a row is large, and a stray touch records nothing.
  private func tile(_ t: Int, _ l: LoopsLayout, many: Bool) -> some View {
    let s = desk.strip(t), empty = s?.loop.state == .empty, lays = model.picture.recording == t, next = model.picture.next?.asked == t
    let offers = !empty && model.picture.recording < 0
    return Group {
      if offers {
        // (the words lie over the menu and are not in it: they count the bars, and the menu keeps still)
        Steady(key: now(t, l)) {
          Menu { can(t, others: !l.tiles) } label: { Color.clear.contentShape(Rectangle()) }
            .menuStyle(.button)
            .buttonStyle(Pressed())
            .accessibilityLabel("\(desk.names[t]), \(Seats.name(t))")
            .accessibilityHint("What can be done with this loop")
        }
        .overlay { words(t, l, many: many).allowsHitTesting(false).accessibilityElement(children: .ignore).accessibilityLabel(desk.states[t]) }
      } else {
        Button { desk.record(t) } label: { words(t, l, many: many) }
          .buttonStyle(Dims())
          .accessibilityLabel("\(desk.names[t]), \(Seats.name(t)). \(next ? "Records next" : desk.states[t])")
          .accessibilityHint(lays ? "Ends the recording" : next ? "Calls it off" : model.picture.recording >= 0 ? "Records when the one being recorded loops" : "Records a loop")
      }
    }
  }

  /// What a tap on a loop in the menu does, short enough for one line whatever the loop does: no line under it moves.
  private func brief(_ p: Parts.Place) -> String {
    switch p {
    case .at: return "here now"
    case .waits: return "next bar"
    case .comes: return "call it off"
    case .free: return "record"
    }
  }

  /// What can be done with the loop a player is at.
  @ViewBuilder private func can(_ t: Int, others: Bool) -> some View {
    let s = desk.strip(t), sets = model.picture.sets
    if others, t < sets.count {
      // (all of them, the one it is at too: no line moves while the menu is open and another loop comes in)
      Section("Its loops") {
        ForEach(0..<Parts.rows(sets), id: \.self) { row in
          let p = Parts.place(sets, t, row)
          Button("Loop \(GlowLetters.name(row)): \(brief(p))") { desk.bring(t, row) }.disabled(p == .at)
        }
      }
    }
    Button { desk.record(t) } label: { Label(s?.loop.state == .empty ? "Record a loop" : "Add a layer", systemImage: "record.circle") }
    Button { desk.keep(t) } label: { Label("Keep what was just played", systemImage: "bookmark") }.disabled(model.picture.recording == t)
    Button { model.undo(track: t) } label: { Label("Take the last layer off", systemImage: "minus.circle") }.disabled((s?.loop.layers ?? 0) == 0)
    Button(role: .destructive) { model.clear(track: t) } label: { Label("Clear this loop", systemImage: "trash") }.disabled(s?.loop.state == .empty)
  }

  private func words(_ t: Int, _ l: LoopsLayout, many: Bool) -> some View {
    let narrow = l.main - l.faces < 240, face = LoopRows.face(l.row), s = desk.strip(t), ink = Ink.track(t), layers = s?.loop.layers ?? 0, empty = s?.loop.state == .empty, lays = model.picture.recording == t
    let next = model.picture.next?.asked == t
    return HStack(alignment: .bottom, spacing: 0) {
      VStack(spacing: 0) {
        Text(desk.names[t]).font(.look(15)).foregroundColor((desk.front == t ? Ink.cream : Ink.quiet).color)
        Text(Seats.name(t)).font(.look(13, .medium)).foregroundColor(Ink.dim.color)
        Spacer(minLength: 0)
      }
      .padding(.top, face.top + 2 * face.radius + 4)
      .lineLimit(1)
      .minimumScaleFactor(0.65)
      .frame(width: l.faces - 14)
      .padding(.trailing, 14)
      HStack(spacing: 10) {
        if many && !empty { Text("Loop \(GlowLetters.name(s?.slots.at ?? 0))").foregroundColor(Ink.cream.color) }
        Text(next ? "Records next" : empty ? narrow ? "Tap to record" : "Tap to record \(Seats.the(t))" : desk.states[t]).foregroundColor((lays || next ? RGB.white : empty ? ink.high : Ink.cream).color)
        if layers > 1 { Text("\(layers) layers").foregroundColor(Ink.cream.color) }
      }
      .font(.look(14.5))
      .lineLimit(1)
      .minimumScaleFactor(0.7)
      .padding(.horizontal, 10)
      .padding(.vertical, 4)
      // (the notes of a loop are light: the words stand on something dark)
      .background(RoundedRectangle(cornerRadius: 11, style: .continuous).fill((empty ? Color.clear : ink.deep.color)))
      .padding(.leading, 8)
      .padding(.bottom, 7)
      Spacer(minLength: 0)
    }
    .frame(maxWidth: .infinity, maxHeight: .infinity)
    .contentShape(Rectangle())
  }

  private func controls(_ t: Int, _ l: LoopsLayout) -> some View {
    let wide = l.wide, s = desk.strip(t), muted = s?.muted ?? false, ink = Ink.track(t)
    return VStack(spacing: 4) {
      Spacer(minLength: 0)
      HStack(spacing: 8) {
        if wide {
          Button { model.setMuted(!muted, track: t) } label: { Text(muted ? "Muted" : "Mute") }
            .buttonStyle(Chip(on: muted, size: 15))
            .accessibilityAddTraits(muted ? .isSelected : [])
        }
        Steady(key: now(t, l)) {
          Menu {
            can(t, others: !l.tiles)
            if !wide { Button { model.setMuted(!muted, track: t) } label: { Label(muted ? "Unmute" : "Mute", systemImage: muted ? "speaker.wave.2" : "speaker.slash") } }
          } label: {
            Image(systemName: "ellipsis").font(.system(size: 17, weight: .bold)).foregroundColor(Ink.cream.color).frame(width: 52, height: 44)
              .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Ink.raised.color))
          }
          .accessibilityLabel("More for \(desk.names[t])")
        }
      }
      if wide {
        DotFader(label: "How loud \(desk.names[t]) is", value: Double(s?.level ?? 0.8), ink: ink, reset: Double(GlowStage.start[t]), live: { [weak desk] in
          let live = desk?.model?.live.now.peaks ?? []
          return t < live.count ? min(1, Double(live[t]).squareRoot()) : 0
        }, rests: !desk.sounds, quiet: muted) { model.setLevel($0, track: t) }
          .frame(height: 44)
      }
      Spacer(minLength: 0)
    }
  }
}

private struct RowsHost: UIViewRepresentable {
  @EnvironmentObject private var desk: StageDesk
  let faces: Double

  func makeUIView(context: Context) -> LoopRows {
    let v = LoopRows()
    v.band = desk.band
    v.gap = LoopsLayout.gap
    v.counting = { [weak desk] in desk?.counting().count ?? 0 }
    desk.shows(v)
    return v
  }

  func updateUIView(_ v: LoopRows, context: Context) {
    v.left = faces
    v.wake()
  }
}

private struct PlacesHost: UIViewRepresentable {
  @EnvironmentObject private var desk: StageDesk
  let tile: Double

  func makeUIView(context: Context) -> LoopPlaces {
    let v = LoopPlaces()
    v.band = desk.band
    v.gap = LoopsLayout.gap
    v.column = LoopsLayout.column
    v.counting = { [weak desk] in desk?.counting().count ?? 0 }
    v.toGo = { [weak desk] in desk?.model?.live.now.beatsToSwitch }
    desk.shows(v)
    return v
  }

  func updateUIView(_ v: LoopPlaces, context: Context) {
    v.tile = tile
    v.wake()
  }
}
