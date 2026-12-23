// ATELIER for the iPad – the stage: three instruments side by side, as they lie on a table.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// LEFT PAD, KEYS, RIGHT PAD: each column is a seat with its own sound, its own level and its own loop, and whoever
// sits there (a Lightpad, a LUMI keyboard, any MIDI instrument a person puts there) plays that sound and nothing
// else. A seat with no instrument is played on the grid in its column, and the grid lights for every note of the seat
// whoever plays it: the screen, the instrument, or its loop. Under them the extra track, when an instrument has no
// seat and so plays it, and the loops' clock. The model (AtelierApp.swift) holds what is shown; GlowKit's GlowStage
// decides it.

import SwiftUI
import GlowKit

extension Color {
  /// 0xRRGGBB, as the engine gives a colour.
  init(rgb: UInt32) {
    self.init(red: Double((rgb >> 16) & 255) / 255, green: Double((rgb >> 8) & 255) / 255, blue: Double(rgb & 255) / 255)
  }
}

struct StageView: View {
  @EnvironmentObject private var model: AtelierModel
  @State private var library = false
  @State private var bluetooth = false
  @State private var clearing = false

  var body: some View {
    VStack(spacing: 10) {
      HStack(spacing: 14) {
        Text("ATELIER").font(.title3.weight(.bold))
        // what the player last said: a loop laid, a layer taken off; or, while REC is handed over, who is next
        Text(model.picture.next.map(GlowStage.said) ?? model.picture.said)
          .font(.footnote.weight(.semibold))
          .foregroundStyle(.yellow)
          .lineLimit(1)
          .frame(maxWidth: .infinity, alignment: .leading)
        Button("Bluetooth") { bluetooth = true }
        Button("Sounds and instruments") { library = true }
      }
      if model.picture.strips.count == AtelierModel.tracks {
        HStack(alignment: .top, spacing: 10) {
          ForEach(Array(model.picture.strips.prefix(3))) { strip in
            SeatColumn(strip: strip, packs: { packs(for: strip.track) })
          }
        }
        if StageView.shows(extra: model.picture.strips[3]) {
          ExtraRow(strip: model.picture.strips[3], packs: { packs(for: 3) })
        }
        ClockRow(clearing: $clearing)
      } else {
        Spacer()
        Text(model.status).foregroundStyle(.secondary)
        Spacer()
      }
    }
    .padding(12)
    .background(Color.black.ignoresSafeArea())
    .sheet(isPresented: $library) {
      LibraryView(done: { library = false })
        .environmentObject(model)
        .preferredColorScheme(.dark)
    }
    .sheet(isPresented: $bluetooth, onDismiss: { model.rescan() }) {
      BluetoothMIDI().ignoresSafeArea()
    }
    .confirmationDialog("Clear every loop?", isPresented: $clearing, titleVisibility: .visible) {
      Button("Clear all four", role: .destructive) { model.clearAll() }
    }
  }

  /// The sheet, looking at one track: a pack's sound tapped there goes onto it.
  private func packs(for track: Int) {
    model.choose(track: track)
    library = true
  }

  /// The extra track has a row of its own while somebody plays it, or it has a loop.
  static func shows(extra strip: GlowStage.Strip) -> Bool {
    !strip.instruments.isEmpty || strip.loop.state != .empty
  }
}

/// A seat: who sits there, its sound, its grid, its level and its loop.
struct SeatColumn: View {
  let strip: GlowStage.Strip
  let packs: () -> Void

  var body: some View {
    VStack(alignment: .leading, spacing: 8) {
      HStack {
        Text(strip.title).font(.headline)
        Spacer()
        Meter(track: strip.track)
      }
      Sitting(strip: strip)
        .frame(minHeight: 36, alignment: .topLeading)
      SoundLine(strip: strip, packs: packs)
      // (the grid is as large a square as the column has room for; on an upright iPad what is left stays below)
      Surface(strip: strip)
        .frame(maxWidth: .infinity)
        .layoutPriority(1)
      MixLine(strip: strip)
      LoopLine(strip: strip)
      Spacer(minLength: 0)
    }
    .padding(10)
    .background(RoundedRectangle(cornerRadius: 14).fill(Color.white.opacity(0.07)))
  }
}

/// The track that has no seat: every instrument without a seat plays it.
struct ExtraRow: View {
  let strip: GlowStage.Strip
  let packs: () -> Void

  var body: some View {
    VStack(alignment: .leading, spacing: 8) {
      HStack(alignment: .top, spacing: 12) {
        Text(strip.title).font(.headline)
        Sitting(strip: strip)
        Meter(track: strip.track)
      }
      HStack(spacing: 12) {
        SoundLine(strip: strip, packs: packs)
        MixLine(strip: strip)
          .frame(width: 190)
        LoopButtons(strip: strip)
          .frame(width: 250)
      }
    }
    .padding(10)
    .background(RoundedRectangle(cornerRadius: 14).fill(Color.white.opacity(0.07)))
  }
}

/// Who plays a track, each with a menu that moves it to another seat.
struct Sitting: View {
  @EnvironmentObject private var model: AtelierModel
  let strip: GlowStage.Strip

  var body: some View {
    VStack(alignment: .leading, spacing: 4) {
      if strip.instruments.isEmpty {
        Text(strip.track < 3 ? "No instrument here: play it on the screen" : "Nobody plays it now")
          .font(.footnote)
          .foregroundStyle(.secondary)
          .lineLimit(1)
      }
      ForEach(strip.instruments) { source in
        HStack(spacing: 6) {
          Circle()
            .fill(source.shows == .lit ? Color.green : Color.gray)
            .frame(width: 8, height: 8)
          Text(source.name).font(.footnote).lineLimit(1)
          Spacer(minLength: 4)
          Menu {
            Button("Left pad") { model.move(source, to: .left) }
            Button("Keys") { model.move(source, to: .keys) }
            Button("Right pad") { model.move(source, to: .right) }
            Button("No seat: the extra track") { model.move(source, to: nil) }
          } label: {
            Text("Move").font(.footnote)
          }
        }
      }
      if strip.instruments.contains(where: { $0.shared }) {
        Text("Snapped together they come in as one instrument for now. Connect each by itself and each plays its own.")
          .font(.caption2)
          .foregroundStyle(.orange)
      }
    }
  }
}

/// A track's sound: any built-in one, or one of a person's packs that the engine holds; PACKS opens the library.
struct SoundLine: View {
  @EnvironmentObject private var model: AtelierModel
  let strip: GlowStage.Strip
  let packs: () -> Void

  var body: some View {
    HStack(spacing: 8) {
      Circle()
        .fill(Color(rgb: strip.colour))
        .frame(width: 10, height: 10)
      Picker("Sound", selection: Binding(get: { strip.sound }, set: { model.setSound($0, track: strip.track) })) {
        ForEach(model.sounds) { choice in
          Text(choice.name).tag(choice.id)
        }
      }
      .pickerStyle(.menu)
      Spacer(minLength: 0)
      Button("Packs") { packs() }.font(.footnote)
    }
  }
}

/// A seat's grid, in the colours a Lightpad shows for its track.
struct Surface: View {
  @EnvironmentObject private var live: StageLive
  let strip: GlowStage.Strip

  var body: some View {
    let side = max(1, strip.side)
    let sounding = strip.track < live.now.sounding.count ? live.now.sounding[strip.track] : []
    VStack(spacing: 5) {
      ForEach(Array((0..<side).reversed()), id: \.self) { row in
        HStack(spacing: 5) {
          ForEach(0..<side, id: \.self) { column in
            let i = row * side + column
            let note = i < strip.notes.count ? strip.notes[i] : 0
            SeatPad(track: strip.track, note: note, finger: 1 + i % 15, fill: i < strip.fills.count ? strip.fills[i] : 0,
                    sounds: sounding.contains(note))
          }
        }
      }
    }
    .aspectRatio(1, contentMode: .fit)
  }
}

/// A pad of a seat's grid. It is bright while its note sounds, whoever plays it.
struct SeatPad: View {
  @EnvironmentObject private var model: AtelierModel
  let track: Int
  let note: Int
  let finger: Int
  /// 0xRRGGBB, the colour a Lightpad shows for this pad.
  let fill: UInt32
  let sounds: Bool
  @State private var down = false
  /// The note this finger started, released as it was: the grid can change under a held finger (another sound).
  @State private var held = 0

  var body: some View {
    RoundedRectangle(cornerRadius: 8)
      .fill(Color(rgb: fill))
      .opacity(down || sounds ? 1 : 0.55)
      .overlay(RoundedRectangle(cornerRadius: 8).stroke(Color.white.opacity(down || sounds ? 0.9 : 0), lineWidth: 2))
      .gesture(
        DragGesture(minimumDistance: 0)
          .onChanged { _ in
            if !down {
              down = true
              held = note
              model.touch(track: track, finger: finger, note: note, on: true)
            }
          }
          .onEnded { _ in release() }
      )
      .onDisappear { release() }
  }

  private func release() {
    guard down else { return }
    down = false
    model.touch(track: track, finger: finger, note: held, on: false)
  }
}

/// How loud a track is now.
struct Meter: View {
  @EnvironmentObject private var live: StageLive
  let track: Int

  var body: some View {
    let peak = track < live.now.peaks.count ? Double(live.now.peaks[track]) : 0
    ZStack(alignment: .leading) {
      Capsule().fill(Color.white.opacity(0.14))
      Capsule().fill(peak > 0.9 ? Color.orange : Color.green).frame(width: 64 * CGFloat(min(1, peak.squareRoot())))
    }
    .frame(width: 64, height: 6)
  }
}

/// A track in the mix: muted or not, and its level.
struct MixLine: View {
  @EnvironmentObject private var model: AtelierModel
  let strip: GlowStage.Strip

  var body: some View {
    HStack(spacing: 8) {
      Button {
        model.setMuted(!strip.muted, track: strip.track)
      } label: {
        Text("MUTE")
          .font(.caption.weight(.bold))
          .foregroundStyle(strip.muted ? Color.black : Color.white)
          .padding(.horizontal, 10)
          .padding(.vertical, 7)
          .background(RoundedRectangle(cornerRadius: 8).fill(strip.muted ? Color.orange : Color.white.opacity(0.14)))
      }
      .buttonStyle(.plain)
      Slider(value: Binding(get: { Double(strip.level) }, set: { model.setLevel($0, track: strip.track) }), in: 0...1)
    }
  }
}

/// A track's loop: its buttons, how far round it is, and what it holds.
struct LoopLine: View {
  let strip: GlowStage.Strip

  var body: some View {
    VStack(alignment: .leading, spacing: 6) {
      LoopButtons(strip: strip)
      HStack(spacing: 8) {
        LoopHand(track: strip.track, state: strip.loop.state)
        Text(LoopLine.about(strip.loop))
          .font(.caption)
          .foregroundStyle(.secondary)
          .lineLimit(1)
      }
    }
  }

  static func about(_ loop: GlowStage.Loop) -> String {
    if loop.state == .empty || loop.bars == 0 { return "no loop" }
    return "\(loop.bars) bar" + (loop.bars == 1 ? "" : "s") + ", \(loop.layers) layer" + (loop.layers == 1 ? "" : "s")
  }
}

/// REC lays a track's loop, or a layer over it, and closes whatever is being laid; a Lightpad's side button is the
/// same button for the track that pad plays.
struct LoopButtons: View {
  @EnvironmentObject private var model: AtelierModel
  let strip: GlowStage.Strip

  var body: some View {
    HStack(spacing: 8) {
      Button {
        model.record(track: strip.track)
      } label: {
        Text(word)
          .font(.subheadline.weight(.bold))
          .foregroundStyle(Color.white)
          .lineLimit(1)
          .frame(maxWidth: .infinity)
          .padding(.vertical, 9)
          .background(RoundedRectangle(cornerRadius: 10).fill(colour))
      }
      .buttonStyle(.plain)
      Button("Undo") { model.undo(track: strip.track) }
        .disabled(strip.loop.state == .empty)
      Button("Clear") { model.clear(track: strip.track) }
        .disabled(strip.loop.state == .empty)
    }
    .font(.subheadline)
  }

  /// What REC does now. One loop is laid at a time: while another track's is, REC here hands over (that one closes
  /// on its bar line and this track's take begins there), and REC once more calls that off. A count-in moves here.
  private var word: String {
    let laid = model.picture.recording
    if next { return "IS NEXT" }
    if laid >= 0 && laid != strip.track && laid < model.picture.strips.count && model.picture.strips[laid].loop.state != .armed {
      return "GO NEXT"
    }
    switch strip.loop.state {
    case .empty: return "REC"
    case .armed: return "COUNT-IN"
    case .recording: return "CLOSE"
    case .playing: return "LAYER"
    case .layering: return "CLOSE"
    }
  }

  /// REC is handed over to this track: its take begins when the one being laid closes.
  private var next: Bool { model.picture.next?.asked == strip.track }

  private var colour: Color {
    if next { return Color.orange }
    switch strip.loop.state {
    case .empty: return Color.red.opacity(0.55)
    case .armed: return Color.orange
    case .recording, .layering: return Color.red
    case .playing: return Color.green.opacity(0.55)
    }
  }
}

/// How far round a loop is.
struct LoopHand: View {
  @EnvironmentObject private var live: StageLive
  let track: Int
  let state: GlowStage.LoopState

  var body: some View {
    let at = track < live.now.positions.count ? live.now.positions[track] : 0
    ProgressView(value: state == .empty ? 0 : min(1, max(0, at)))
  }
}

/// The loops' clock: play and stop, the beat, the tempo, the click; and the two pads changing places.
struct ClockRow: View {
  @EnvironmentObject private var model: AtelierModel
  @Binding var clearing: Bool

  var body: some View {
    HStack(spacing: 12) {
      Button {
        model.transport(play: !model.picture.playing)
      } label: {
        Text(model.picture.playing ? "STOP" : "PLAY")
          .font(.subheadline.weight(.bold))
          .frame(width: 64)
          .padding(.vertical, 9)
          .background(RoundedRectangle(cornerRadius: 10).fill(Color.white.opacity(0.14)))
      }
      .buttonStyle(.plain)
      Beat(playing: model.picture.playing)
      Text("\(Int(model.picture.tempo.rounded())) BPM").frame(width: 76, alignment: .trailing)
      Slider(value: Binding(get: { model.picture.tempo }, set: { model.setTempo($0.rounded()) }), in: 40...240)
        .frame(width: 120)
      // (the engine's four: while a loop is laid, always, for the count-in only, or none and no count-in)
      Picker("Click", selection: Binding(get: { model.picture.click }, set: { model.setClick($0) })) {
        Text("Click: recording").tag(0)
        Text("Click: always").tag(1)
        Text("Click: count-in").tag(2)
        Text("Click: off").tag(3)
      }
      .pickerStyle(.menu)
      Spacer(minLength: 0)
      Button("Swap pads") { model.swapPads() }
      Button("Clear all") { clearing = true }
    }
    .font(.subheadline)
  }
}

/// The bar's four beats, the one that sounds lit; while a count-in runs, the beats still to come.
struct Beat: View {
  @EnvironmentObject private var live: StageLive
  let playing: Bool

  var body: some View {
    HStack(spacing: 5) {
      ForEach(1..<5, id: \.self) { beat in
        Circle()
          .fill(colour(beat))
          .frame(width: 9, height: 9)
      }
    }
  }

  private func colour(_ beat: Int) -> Color {
    if live.now.countIn > 0 { return beat > 4 - live.now.countIn ? Color.orange : Color.white.opacity(0.18) }
    return playing && live.now.beat == beat ? Color.white : Color.white.opacity(0.18)
  }
}
