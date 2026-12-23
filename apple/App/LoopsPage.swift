// AFTERGLOW for the iPhone – the loops and the mix, where the pads were. A column is an instrument, as the tabs above it:
// its loops, the one it is at in its full colour, then how loud it is and whether it is heard. A row is a part of the song.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

struct LoopsPage: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  let width: CGFloat
  @State private var clearing = false

  var body: some View {
    let snap = app.live.snap, rows = Parts.rows(snap), any = (0..<rows).contains { Parts.any(snap, in: $0) }
    GeometryReader { geo in
      let l = PartsLayout(width: Double(width - 32), height: Double(geo.size.height), rows: rows, clears: any)
      VStack(spacing: 0) {
        LineView(plain: true).frame(height: 56, alignment: .top).padding(.horizontal, 4).padding(.top, 10)
        ScrollView(.vertical, showsIndicators: false) { places(l, rows: rows, clears: any) }
          .scrollDisabled(l.whole <= l.shown)
          .frame(height: l.shown)
          .padding(.top, PartsLayout.gap)
        faders(l).padding(.vertical, 12)
      }
      .padding(.horizontal, 16)
    }
    .confirmationDialog("Clear all loops?", isPresented: $clearing, titleVisibility: .visible) {
      Button("Clear all loops", role: .destructive) { desk.clearLoops() }
    } message: {
      Text("Every instrument’s loops go, in every row. This cannot be undone.")
    }
  }

  private func places(_ l: PartsLayout, rows: Int, clears: Bool) -> some View {
    let snap = app.live.snap, gap = PartsLayout.gap
    return VStack(spacing: gap) {
      ZStack(alignment: .topLeading) {
        TileHost(layout: l).frame(width: l.x(Afterglow.tracks) - gap, height: l.y(rows) - gap)
        VStack(spacing: gap) {
          ForEach(0..<rows, id: \.self) { row in
            HStack(spacing: gap) {
              ForEach(0..<Afterglow.tracks, id: \.self) { t in LoopPlace(t: t, row: row, place: Parts.place(snap, t, row)).frame(width: l.tile, height: l.high) }
              number(row, snap).frame(width: PartsLayout.last, height: l.high)
            }
          }
        }
      }
      if clears {
        Button { clearing = true } label: { Label("Clear all loops", systemImage: "trash").font(.look(14.5)).foregroundColor(Ink.quiet.color).frame(maxWidth: .infinity, minHeight: PartsLayout.clear) }
          .buttonStyle(Dims())
      }
    }
  }

  /// A row's number brings all of its loops in together.
  private func number(_ row: Int, _ snap: Snap) -> some View {
    let any = Parts.any(snap, in: row), plays = Parts.plays(snap, row), comes = snap.queued.contains(row)
    return Button { desk.bring(row: row) } label: {
      Text("\(row + 1)")
        .font(.look(20, .title).monospacedDigit())
        .foregroundColor((plays ? Ink.onLight : Ink.cream).color)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(RoundedRectangle(cornerRadius: 15, style: .continuous).fill((plays ? Ink.cream : Ink.raised).color))
        .overlay { if comes { RoundedRectangle(cornerRadius: 15, style: .continuous).strokeBorder(Ink.cream.color, lineWidth: 2) } }
    }
    .buttonStyle(Dims())
    .disabled(!any)
    .accessibilityLabel("Row \(row + 1)")
    .accessibilityValue(plays ? "Plays" : comes ? "Comes in" : "")
    .accessibilityHint(comes ? "Calls it off" : "Brings its loops in together")
    .accessibilityAddTraits(plays ? .isSelected : [])
  }

  private func faders(_ l: PartsLayout) -> some View {
    HStack(alignment: .bottom, spacing: PartsLayout.gap) {
      ForEach(0..<Afterglow.tracks, id: \.self) { t in Strip(t: t, high: l.fader).frame(width: l.tile) }
      VStack(spacing: PartsLayout.gap) {
        DotFader(label: "The whole mix", value: app.song.volume, ink: .bone, reset: 0.8, upright: true, steps: l.fader < 130 ? 7 : 11,
                 live: { min(1, sqrt(Double(app.live.meters.max() ?? 0)) * app.song.volume) }, rests: !desk.sounds) { app.setVolume($0) }
          .frame(height: l.fader)
        Text("Whole\nmix").font(.look(13.5)).foregroundColor(Ink.quiet.color).multilineTextAlignment(.center).frame(height: PartsLayout.mute)
      }
      .frame(width: PartsLayout.last)
    }
  }
}

/// The hand on a place in the rows (what is there is drawn by TileSurface). Where its instrument is: with no loop a touch
/// records one, while one is made it closes it, and a loop offers what can be done with it. Elsewhere: that loop comes in,
/// or one is recorded there.
private struct LoopPlace: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  let t: Int
  let row: Int
  let place: Parts.Place

  var body: some View {
    let loop = app.transport.loops[t], layers = loop.layers == 1 ? "1 layer" : "\(loop.layers) layers"
    Group {
      switch place {
      case .at:
        if loop.bars > 0 && app.transport.recording != t {
          Menu {
            Section("\(LoopTalk.bars(loop.bars)), \(layers)") {
              Button {
                app.rec(true, track: t)
                app.rec(false, track: t)
              } label: { Label("Add a layer", systemImage: "plus") }
              Button {
                app.select(t)
                app.undo()
              } label: { Label("Take the last layer off", systemImage: "arrow.uturn.backward") }
              Button(role: .destructive) { app.clear(t) } label: { Label("Clear this loop", systemImage: "trash") }
            }
          } label: { Color.clear.contentShape(Rectangle()) }
        } else {
          // (a button, not a pad: a finger that pushes the rows up records nothing)
          Button {
            app.rec(true, track: t)
            app.rec(false, track: t)
          } label: { Color.clear }
            .buttonStyle(Pressed())
            .overlay {
              if loop.state == .armed && app.transport.count > 0 {
                Text("\(app.transport.count)").font(.look(32, .title)).foregroundColor(Ink.track(t).high.color).allowsHitTesting(false)
              }
            }
        }
      default:
        Button { desk.bring(t, row) } label: { Color.clear }.buttonStyle(Pressed())
      }
    }
    .accessibilityLabel("\(Said.name(app.looks[t].name)), loop \(row + 1)")
    .accessibilityValue(says(loop))
    .accessibilityHint(hint(loop))
  }

  private func says(_ loop: Snap.Loop) -> String {
    let bars = app.live.snap.slotBars[t][row]
    switch place {
    case .at: return loop.state == .rec ? "Recording" : loop.bars > 0 ? "Plays, \(LoopTalk.bars(loop.bars)), \(loop.layers == 1 ? "1 layer" : "\(loop.layers) layers")" : "No loop"
    case .waits: return "Waits, " + LoopTalk.bars(bars)
    case .comes(let lays): return lays ? "Records on the next bar" : "Comes in on the next bar"
    case .free: return "No loop"
    }
  }

  private func hint(_ loop: Snap.Loop) -> String {
    switch place {
    case .at: return loop.state == .rec ? "Closes the loop" : loop.bars > 0 ? "" : "Records a loop"
    case .waits: return "Brings it in on the next bar"
    case .comes: return "Calls it off"
    case .free: return "Records a loop here from the next bar on"
    }
  }
}

/// A button over light: it brightens a little under the finger.
private struct Pressed: ButtonStyle {
  func makeBody(configuration: Configuration) -> some View {
    configuration.label
      .background(RoundedRectangle(cornerRadius: 15, style: .continuous).fill(Color.white.opacity(configuration.isPressed ? 0.14 : 0)))
      .contentShape(Rectangle())
  }
}

/// An instrument's level, and whether it is heard.
private struct Strip: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  let t: Int
  let high: Double

  var body: some View {
    let tr = app.song.tracks[t], name = Said.name(app.looks[t].name)
    VStack(spacing: 8) {
      DotFader(label: "\(name), how loud", value: tr.level, ink: Ink.track(t), reset: 0.8, upright: true, steps: high < 130 ? 7 : 11,
               live: { min(1, sqrt(Double(app.live.meters[t]))) }, rests: !desk.sounds, quiet: tr.mute) { app.setLevel(t, $0) }
        .frame(height: high)
      Button { app.toggleMute(t) } label: { Text(tr.mute ? "Muted" : "Mute") }
        .buttonStyle(Chip(on: tr.mute, size: 14.5, padding: 4))
        .accessibilityLabel(tr.mute ? "Unmute \(name)" : "Mute \(name)")
    }
  }
}
