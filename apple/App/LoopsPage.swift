// AFTERGLOW for the iPhone – the loops and the mix, where the pads were: each instrument's loop as its notes, how loud it
// is, and whether it is heard; then the whole mix.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

struct LoopsPage: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  let width: CGFloat
  @State private var clearing = false

  var body: some View {
    let gap: CGFloat = 8, last: CGFloat = 52, tile = min(120, (width - 32 - last - 4 * gap) / 4)
    VStack(spacing: 0) {
      LineView(plain: true).frame(height: 56, alignment: .top).padding(.horizontal, 4).padding(.top, 10)
      HStack(alignment: .top, spacing: gap) {
        ZStack(alignment: .topLeading) {
          TileHost(side: Double(tile), gap: Double(gap)).frame(width: 4 * tile + 3 * gap, height: tile)
          HStack(alignment: .top, spacing: gap) {
            ForEach(0..<Afterglow.tracks, id: \.self) { t in LoopTile(t: t, side: tile) }
          }
        }
        Button { clearing = true } label: {
          VStack(spacing: 5) {
            Image(systemName: "trash").font(.system(size: 16, weight: .semibold))
            Text("Clear\nall").font(.look(13)).multilineTextAlignment(.center)
          }
          .foregroundColor(Ink.cream.color)
          .frame(width: last, height: tile)
          .background(RoundedRectangle(cornerRadius: 16, style: .continuous).fill(Ink.raised.color))
        }
        .buttonStyle(Dims())
        .disabled(app.transport.loops.allSatisfy { $0.bars == 0 })
        .accessibilityLabel("Clear all loops")
      }
      .padding(.top, 8)
      HStack(alignment: .bottom, spacing: gap) {
        ForEach(0..<Afterglow.tracks, id: \.self) { t in Strip(t: t).frame(width: tile) }
        VStack(spacing: 8) {
          DotFader(label: "The whole mix", value: app.song.volume, ink: .bone, reset: 0.8, upright: true, steps: 11,
                   live: { min(1, sqrt(Double(app.live.meters.max() ?? 0)) * app.song.volume) }, rests: !desk.sounds) { app.setVolume($0) }
          Text("Whole\nmix").font(.look(13.5)).foregroundColor(Ink.quiet.color).multilineTextAlignment(.center).frame(height: 44)
        }
        .frame(width: last)
      }
      .frame(minHeight: 120, maxHeight: 340)
      .padding(.vertical, 12)
      if app.transport.memory >= 50 {
        Text("The loops have used \(app.transport.memory) % of their room.").font(.look(13.5, .medium)).foregroundColor(Ink.dim.color).padding(.bottom, 8)
      }
    }
    .padding(.horizontal, 16)
    .frame(maxHeight: .infinity, alignment: .top)
    .confirmationDialog("Clear all loops?", isPresented: $clearing, titleVisibility: .visible) {
      Button("Clear all loops", role: .destructive) { app.clearAll() }
    } message: {
      Text("Every instrument’s loop goes. This cannot be undone.")
    }
  }
}

/// The hand on a loop's tile (the tile itself is drawn by TileSurface): with no loop a touch records one, while one is
/// laid it closes it, and a loop offers what can be done with it.
private struct LoopTile: View {
  @EnvironmentObject private var app: Afterglow
  let t: Int
  let side: CGFloat

  var body: some View {
    let loop = app.transport.loops[t], name = Said.name(app.looks[t].name)
    VStack(spacing: 5) {
      Group {
        if loop.bars > 0 && app.transport.recording != t {
          Menu {
            Button {
              app.rec(true, track: t)
              app.rec(false, track: t)
            } label: { Label("Add a layer", systemImage: "plus") }
            Button {
              app.select(t)
              app.undo()
            } label: { Label("Take the last layer off", systemImage: "arrow.uturn.backward") }
            Button(role: .destructive) { app.clear(t) } label: { Label("Clear this loop", systemImage: "trash") }
          } label: { Color.clear.contentShape(Rectangle()) }
        } else {
          HoldButton(changed: { app.rec($0, track: t) }) { _ in Color.clear }
        }
      }
      .frame(width: side, height: side)
      .overlay {
        if loop.state == .armed && app.transport.count > 0 {
          Text("\(app.transport.count)").font(.look(38, .title)).foregroundColor(Ink.track(t).high.color).allowsHitTesting(false)
        }
      }
      Text(words(loop)).font(.look(13.5, .medium).monospacedDigit()).foregroundColor(Ink.quiet.color)
        .multilineTextAlignment(.center).lineLimit(2).minimumScaleFactor(0.8).frame(height: 36, alignment: .top)
    }
    .accessibilityElement(children: .combine)
    .accessibilityLabel("\(name)’s loop")
    .accessibilityValue(words(loop))
  }

  private func words(_ loop: Snap.Loop) -> String {
    switch loop.state {
    case .empty: return app.live.snap.next == t ? "Records\nnext" : "Tap to\nrecord"
    case .armed: return "Get ready"
    case .rec: return "Tap to\nloop it"
    case .play, .dub:
      let n = loop.layers + (loop.state == .dub ? 1 : 0)
      return Guide.bars(loop.bars) + "\n" + (n == 1 ? "1 layer" : "\(n) layers")
    }
  }
}

/// An instrument's level, and whether it is heard.
private struct Strip: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  let t: Int

  var body: some View {
    let tr = app.song.tracks[t], name = Said.name(app.looks[t].name)
    VStack(spacing: 8) {
      DotFader(label: "\(name), how loud", value: tr.level, ink: Ink.track(t), reset: 0.8, upright: true, steps: 11,
               live: { min(1, sqrt(Double(app.live.meters[t]))) }, rests: !desk.sounds, quiet: tr.mute) { app.setLevel(t, $0) }
      Button { app.toggleMute(t) } label: { Text(tr.mute ? "Muted" : "Mute") }
        .buttonStyle(Chip(on: tr.mute, size: 14.5, padding: 4))
        .accessibilityLabel(tr.mute ? "Unmute \(name)" : "Mute \(name)")
    }
  }
}
