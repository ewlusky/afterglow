// ATELIER for the iPad – the loops. A row is a player: the loop it is at with its notes as they were played (a tap records it
// or lays another layer over it), its other loops small beside that, how loud it is and whether it is heard. A column of
// the small ones is a part of the song: a tap brings one loop in on the next bar line, the number at the foot all of them.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

struct LoopsPage: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let margin: Double
  @State private var clearing = false

  var body: some View {
    let sets = model.picture.sets, parts = Parts.rows(sets), any = (0..<Parts.most).contains { Parts.any(sets, in: $0) }
    GeometryReader { geo in
      let l = LoopsLayout(width: Double(geo.size.width), height: Double(geo.size.height), parts: parts)
      HStack(alignment: .top, spacing: LoopsLayout.between) {
        VStack(alignment: .leading, spacing: LoopsLayout.over) {
          ZStack(alignment: .topLeading) {
            RowsHost(faces: l.faces)
            VStack(spacing: LoopsLayout.gap) { ForEach(0..<GlowStage.tracks, id: \.self) { t in tile(t, l, many: parts > 2).frame(height: l.row) } }
          }
          .frame(height: l.rows)
          if !l.tiles && any {
            ScrollView(.horizontal, showsIndicators: false) {
              HStack(spacing: LoopsLayout.column) { ForEach(0..<parts, id: \.self) { row in number(row, sets).frame(width: 48, height: LoopsLayout.foot) } }
            }
            .frame(height: LoopsLayout.foot)
          } else {
            Text(parts > 2 ? "Hold a loop to clear it." : any ? "Up is higher, along is time." : "Every loop you record shows its notes here.").font(.look(14.5, .medium)).foregroundColor(Ink.dim.color)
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
    .padding(.top, 8)
    .padding(.horizontal, margin)
    .confirmationDialog("Clear all loops?", isPresented: $clearing, titleVisibility: .visible) {
      Button("Clear all loops", role: .destructive) { desk.clearLoops() }
    } message: { Text("Every player’s loops go, in every part. Undo brings them back. The sounds and the mix stay as they are.") }
  }

  private func clear(_ wide: Bool) -> some View {
    Button { clearing = true } label: {
      Group { if wide { Text("Clear all loops") } else { Image(systemName: "trash") } }
    }
    .buttonStyle(Chip(size: 15, round: 22))
    .frame(height: LoopsLayout.foot)
    .accessibilityLabel("Clear all loops")
  }

  /// The players' twelve loops, and under each column its number.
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
      HStack(spacing: LoopsLayout.column) { ForEach(0..<parts, id: \.self) { row in number(row, sets).frame(width: l.tile, height: LoopsLayout.foot) } }
    }
  }

  private func place(_ t: Int, _ row: Int, _ sets: [LoopSet]) -> some View {
    let p = Parts.place(sets, t, row), bars = t < sets.count ? sets[t].bars[row] : 0
    return Group {
      switch p {
      case .waits, .comes(lays: false): WaitingLoop(tap: { desk.bring(t, row) }, clear: { model.clear(track: t, slot: row) })
      default: Button { desk.bring(t, row) } label: { Color.clear }.buttonStyle(Pressed())
      }
    }
      .accessibilityLabel("\(desk.names[t]), loop \(row + 1)")
      .accessibilityValue(LoopTalk.place(p, bars: bars, now: desk.states[t]))
      .accessibilityHint(LoopTalk.hint(p, bars: bars))
  }

  /// A number brings in every loop above it.
  private func number(_ row: Int, _ sets: [LoopSet]) -> some View {
    let plays = Parts.plays(sets, row), comes = sets.contains { $0.queued == row }
    return Button { desk.bring(part: row) } label: { PartNumber(row: row, plays: plays, comes: comes) }
      .buttonStyle(Dims())
      .disabled(!Parts.any(sets, in: row))
      .accessibilityLabel("Part \(row + 1)")
      .accessibilityValue(plays ? "Plays" : comes ? "Comes in" : "")
      .accessibilityHint(comes ? "Calls it off" : "Brings its loops in together")
      .accessibilityAddTraits(plays ? .isSelected : [])
  }

  /// The words of a row, over its light. A tap on it records a loop where there is none, and closes the one that is made; a
  /// loop that is there says what can be done with it, as on the iPhone: a row is large, and a stray touch records nothing.
  private func tile(_ t: Int, _ l: LoopsLayout, many: Bool) -> some View {
    let s = desk.strip(t), empty = s?.loop.state == .empty, lays = model.picture.recording == t, next = model.picture.next?.asked == t
    let offers = !empty && model.picture.recording < 0
    return Group {
      if offers {
        Menu { can(t, others: !l.tiles) } label: { words(t, l, many: many) }
      } else {
        Button { desk.record(t) } label: { words(t, l, many: many) }
      }
    }
    .buttonStyle(Dims())
    .accessibilityLabel("\(desk.names[t]), \(Seats.name(t)). \(next ? "Records next" : desk.states[t])")
    .accessibilityHint(lays ? "Ends the recording" : next ? "Calls it off" : offers ? "What can be done with this loop" : model.picture.recording >= 0 ? "Records when the one being recorded loops" : "Records a loop")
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
          Button("Loop \(row + 1): \(brief(p))") { desk.bring(t, row) }.disabled(p == .at)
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
        if many && !empty { Text("Loop \((s?.slots.at ?? 0) + 1)").foregroundColor(Ink.cream.color) }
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
        Menu {
          can(t, others: !l.tiles)
          if !wide { Button { model.setMuted(!muted, track: t) } label: { Label(muted ? "Unmute" : "Mute", systemImage: muted ? "speaker.wave.2" : "speaker.slash") } }
        } label: {
          Image(systemName: "ellipsis").font(.system(size: 17, weight: .bold)).foregroundColor(Ink.cream.color).frame(width: 52, height: 44)
            .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Ink.raised.color))
        }
        .accessibilityLabel("More for \(desk.names[t])")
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
