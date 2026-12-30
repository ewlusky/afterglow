// AFTERGLOW for the iPhone – the beat, where a kit's pads were: four colours, each a kind of drum. Its fader says how busy
// it is, the pad under it plays it.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

/// The style (a tap: every one), and what starts the beat.
struct BeatHead: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk

  var body: some View {
    let ink = Ink.track(app.song.selected), style = desk.beat.style, on = desk.beating(app)
    HStack(spacing: 4) {
      Steady(key: [app.song.selected, style]) {
        Menu {
          ForEach(Beat.styles.indices, id: \.self) { i in Way(words: Beat.styles[i], on: i == style) { desk.turnBeat { $0.style = i } } }
        } label: {
          HStack(alignment: .firstTextBaseline, spacing: 7) {
            Text(Beat.styles[style]).font(.look(30, .title)).tracking(-0.4).minimumScaleFactor(0.55).foregroundColor(Ink.cream.color)
            Image(systemName: "chevron.down").font(.system(size: 15, weight: .bold)).foregroundColor(ink.high.mix(Ink.cream, 0.3).color)
          }
          .lineLimit(1)
          .frame(height: 48)
        }
        .accessibilityLabel("The beat: \(Beat.styles[style]). All styles")
      }
      Spacer(minLength: 4)
      Button { desk.startBeat(!on) } label: { Label(on ? "Stop beat" : "Start beat", systemImage: on ? "stop.fill" : "play.fill") }
        .buttonStyle(Chip(on: on, fill: ink.button, lit: ink.high, height: 44, wide: false, round: 22, padding: 16))
        .fixedSize()
    }
    .frame(height: 48)
  }
}

struct BeatMain: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk

  var body: some View {
    let kit = desk.kit(app)
    HStack(spacing: 8) { ForEach(Beat.Group.allCases, id: \.self) { column($0, kit) } }
  }

  private func column(_ g: Beat.Group, _ kit: Beat.Kit) -> some View {
    let ink = g.ink, pad = kit.pad(g), pads = kit.pads(g), t = app.song.selected
    let now = app.live, busy = desk.beat.busy[g.rawValue]
    // (how loud its drums are at this moment)
    let live: () -> Double = {
      let loud = now.snap.voices.filter { $0.track == t && pads.contains($0.note - 36) }.map { $0.amp }.max() ?? 0
      return min(1, Double(loud)) * busy
    }
    return VStack(spacing: 8) {
      Text(g.name).font(.look(15)).foregroundColor(ink.high.color)
      DotFader(label: "How busy: \(g.name)", value: busy, ink: ink, reset: Beat().busy[g.rawValue], upright: true, steps: 12,
               live: live, rests: !app.transport.running) { v in desk.turnBeat { $0.busy[g.rawValue] = v } }
        .frame(maxHeight: .infinity)
      HoldButton(changed: { desk.drum(g, on: $0) }) { down in
        RoundedRectangle(cornerRadius: 18, style: .continuous)
          .fill(RadialGradient(colors: [(down ? ink.hot : ink.main).color, (down ? ink.main : ink.rest).color], center: .center, startRadius: 2, endRadius: 62))
          .shadow(color: ink.main.color.opacity(down ? 0.75 : 0.28), radius: down ? 16 : 7)
          .frame(height: 78)
      }
      .accessibilityElement()
      .accessibilityLabel(pad.map { app.grid.labels.indices.contains($0) ? Said.name(app.grid.labels[$0]) : g.name } ?? g.name)
      .accessibilityAddTraits(.isButton)
      .accessibilityAction {
        desk.drum(g, on: true)
        desk.drum(g, on: false)
      }
    }
    .padding(8)
    .frame(maxWidth: .infinity)
    .background(RoundedRectangle(cornerRadius: 22, style: .continuous).fill(LinearGradient(colors: [ink.deep.mix(Ink.board, 0.35).color, ink.deep.mix(Ink.board, 0.75).color], startPoint: .bottom, endPoint: .top)))
    .opacity(pad == nil ? 0.35 : 1)
    .disabled(pad == nil)
  }
}

/// Swing, how much the bars differ, and the fill.
struct BeatFoot: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk

  var body: some View {
    let ink = Ink.track(app.song.selected), look = Chip(fill: ink.button, lit: ink.high, size: 15.5, padding: 6), on = desk.beating(app)
    HStack(spacing: 12) {
      dial("Swing", desk.beat.swing, ink, Beat().swing) { v in desk.turnBeat { $0.swing = v } }
      dial("Vary", desk.beat.vary, ink, Beat().vary) { v in desk.turnBeat { $0.vary = v } }
      HoldButton(changed: { desk.fill($0) }) { down in
        Chip(on: down, fill: look.fill, lit: look.lit, size: look.size, padding: look.padding).face(Text("Hold: fill"), pressed: down, enabled: on)
      }
      .frame(width: 96)
      .disabled(!on)
      .accessibilityLabel("Fill")
      .accessibilityHint("Hold it for a drum fill")
      .accessibilityAddTraits(.isButton)
    }
    .frame(height: 44)
  }

  private func dial(_ name: String, _ value: Double, _ ink: Ink, _ reset: Double, _ set: @escaping (Double) -> Void) -> some View {
    VStack(spacing: 1) {
      Text(name).font(.look(13)).foregroundColor(Ink.cream.color)
      DotFader(label: name, value: value, ink: ink, reset: reset, steps: 10, set: set).frame(height: 26)
    }
  }
}
