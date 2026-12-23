// ATELIER for the iPad – the loops: a row for each player with its notes as they were played, a tap on it records it or
// lays another layer over it; beside it how loud it is and whether it is heard.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

struct LoopsPage: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let layout: StageLayout
  @State private var clearing = false

  static let left = 112.0, gap = 12.0, right = 214.0

  var body: some View {
    let any = model.picture.strips.contains { $0.loop.state != .empty }
    VStack(spacing: 10) {
      GeometryReader { geo in
        let row = LoopRows.row(Double(geo.size.height), gap: LoopsPage.gap), wide = geo.size.width > 690, side = wide ? LoopsPage.right : 60
        HStack(spacing: 16) {
          ZStack(alignment: .topLeading) {
            RowsHost()
            VStack(spacing: LoopsPage.gap) { ForEach(0..<GlowStage.tracks, id: \.self) { t in tile(t, row).frame(height: row) } }
          }
          VStack(spacing: LoopsPage.gap) { ForEach(0..<GlowStage.tracks, id: \.self) { t in controls(t, wide).frame(height: row) } }.frame(width: side)
        }
      }
      HStack(spacing: 10) {
        Text(any ? "Up is higher, along is time." : "Every loop you record shows its notes here.").font(.look(14.5, .medium)).foregroundColor(Ink.dim.color)
        Spacer(minLength: 0)
        Button { clearing = true } label: { Text("Clear all loops") }
          .buttonStyle(Chip(size: 15, wide: false, round: 22, padding: 18))
          .fixedSize()
          .disabled(!any)
      }
      .frame(height: 46)
    }
    .padding(.top, 8)
    .padding(.horizontal, layout.margin)
    .confirmationDialog("Clear all four loops?", isPresented: $clearing, titleVisibility: .visible) {
      Button("Clear all loops", role: .destructive) { model.clearAll() }
    } message: { Text("They cannot be brought back. The sounds and the mix stay as they are.") }
  }

  /// The words of a row, over its light; a tap on the row records it.
  private func tile(_ t: Int, _ row: Double) -> some View {
    let face = LoopRows.face(row), s = desk.strip(t), ink = Ink.track(t), layers = s?.loop.layers ?? 0, empty = s?.loop.state == .empty, lays = model.picture.recording == t
    let next = model.picture.next?.asked == t
    return Button { desk.record(t) } label: {
      HStack(alignment: .bottom, spacing: 0) {
        VStack(spacing: 0) {
          Text(desk.names[t]).font(.look(15)).foregroundColor((desk.front == t ? Ink.cream : Ink.quiet).color)
          Text(Seats.name(t)).font(.look(13, .medium)).foregroundColor(Ink.dim.color)
          Spacer(minLength: 0)
        }
        .padding(.top, face.top + 2 * face.radius + 4)
        .lineLimit(1)
        .minimumScaleFactor(0.65)
        .frame(width: LoopsPage.left - 14)
        .padding(.trailing, 14)
        HStack(spacing: 10) {
          Text(next ? "Records next" : empty ? "Tap to record \(Seats.the(t))" : desk.states[t]).foregroundColor((lays || next ? RGB.white : empty ? ink.high : Ink.cream).color)
          if layers > 1 { Text("\(layers) layers").foregroundColor(Ink.cream.color) }
        }
        .font(.look(14.5))
        .lineLimit(1)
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
    .buttonStyle(Dims())
    .accessibilityLabel("\(desk.names[t]), \(Seats.name(t)). \(next ? "Records next" : desk.states[t])")
    .accessibilityHint(lays ? "Ends the recording" : next ? "Calls it off" : model.picture.recording >= 0 ? "Records when the one being recorded loops" : empty ? "Records a loop" : "Records another layer over it")
  }

  private func controls(_ t: Int, _ wide: Bool) -> some View {
    let s = desk.strip(t), muted = s?.muted ?? false, ink = Ink.track(t)
    return VStack(spacing: 4) {
      Spacer(minLength: 0)
      HStack(spacing: 8) {
        if wide {
          Button { model.setMuted(!muted, track: t) } label: { Text(muted ? "Muted" : "Mute") }
            .buttonStyle(Chip(on: muted, size: 15))
            .accessibilityAddTraits(muted ? .isSelected : [])
        }
        Menu {
          Button { desk.record(t) } label: { Label(s?.loop.state == .empty ? "Record a loop" : "Add a layer", systemImage: "record.circle") }
          Button { model.undo(track: t) } label: { Label("Take the last layer off", systemImage: "arrow.uturn.backward") }.disabled((s?.loop.layers ?? 0) == 0)
          if !wide { Button { model.setMuted(!muted, track: t) } label: { Label(muted ? "Unmute" : "Mute", systemImage: muted ? "speaker.wave.2" : "speaker.slash") } }
          Button(role: .destructive) { model.clear(track: t) } label: { Label("Clear this loop", systemImage: "trash") }.disabled(s?.loop.state == .empty)
        } label: {
          Image(systemName: "ellipsis").font(.system(size: 17, weight: .bold)).foregroundColor(Ink.cream.color).frame(width: 52, height: 44)
            .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Ink.raised.color))
        }
        .accessibilityLabel("More for \(desk.names[t])")
      }
      if wide {
        DotFader(label: "How loud \(desk.names[t]) is", value: Double(s?.level ?? 0.8), ink: ink, reset: 0.8, live: { [weak desk] in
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

  func makeUIView(context: Context) -> LoopRows {
    let v = LoopRows()
    v.band = desk.band
    v.left = LoopsPage.left
    v.gap = LoopsPage.gap
    v.counting = { [weak desk] in desk?.counting().count ?? 0 }
    desk.shows(v)
    return v
  }

  func updateUIView(_ v: LoopRows, context: Context) { v.wake() }
}
