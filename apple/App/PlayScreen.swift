// AFTERGLOW for the iPhone – the screen you play on. Upright (the iPhone): the sound of the track on view, the four
// tracks with their loops, the transport, the grid as wide as the screen, NOISE's switches. On an iPad on its side
// the song and the switches stand beside the grid. MIX swaps the grid for the mixer and the song's settings.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

struct PlayScreen: View {
  @EnvironmentObject private var app: Afterglow

  var body: some View {
    GeometryReader { geo in
      let wide = geo.size.width > geo.size.height * 0.9
      ZStack(alignment: .top) {
        Color.ground.ignoresSafeArea()
        if wide { beside(geo.size) } else { upright(geo.size) }
        ToastView()
      }
    }
    .sheet(item: $app.sheet) { sheet in
      switch sheet {
      case .sounds:
        SoundBrowser()
          .environmentObject(app)
          .presentationDetents([.medium, .large])
          .presentationDragIndicator(.visible)
      case .instruments:
        InstrumentsView()
          .environmentObject(app)
      }
    }
    .overlay {
      if !app.ready { StartingView() }
    }
  }

  /// The iPhone: everything in one column, the grid as wide as the screen.
  private func upright(_ size: CGSize) -> some View {
    let pad: CGFloat = 8, gap: CGFloat = 8
    let column = (size.width - 2 * pad - 3 * 6) / 4
    let square = max(44, min(column - 10, 96))
    // (what stands above and below the grid: the sound, the tracks (a loop square and 104 points of name, info and
    // edges), the transport, two rows of switches, the gaps between the seven, the bottom edge. The grid takes what is
    // left, at most the width.)
    let fixed: CGFloat = 46 + (square + 104) + 46 + (44 * 2 + 6) + gap * 6 + 4
    let grid = max(160, min(size.width - 2 * pad, size.height - fixed))
    return VStack(spacing: gap) {
      SoundBar(browse: { app.sheet = .sounds }, instruments: { app.sheet = .instruments })
      TrackStrip(square: square)
      TransportBar()
      Spacer(minLength: 0)
      Group {
        if app.showMixer { MixView() } else { GridView() }
      }
      .frame(width: grid, height: grid)
      Spacer(minLength: 0)
      SwitchBar(columns: 4)
    }
    .padding(.horizontal, pad)
    .padding(.bottom, 4)
  }

  /// An iPad on its side (or any screen wider than tall): the song beside the grid.
  private func beside(_ size: CGSize) -> some View {
    let pad: CGFloat = 12
    let grid = max(200, min(size.height - 2 * pad, size.width * 0.58))
    let left = size.width - grid - 3 * pad
    let column = (left - 3 * 6) / 4
    let square = max(44, min(column - 10, 120))
    return HStack(alignment: .top, spacing: pad) {
      VStack(spacing: 10) {
        SoundBar(browse: { app.sheet = .sounds }, instruments: { app.sheet = .instruments })
        TrackStrip(square: square)
        TransportBar()
        Spacer(minLength: 0)
        SwitchBar(columns: 4)
      }
      .frame(width: left)
      Group {
        if app.showMixer { MixView() } else { GridView() }
      }
      .frame(width: grid, height: grid)
    }
    .padding(pad)
  }
}

/// The sound of the track on view: ◀ its name ▶ (a tap: every sound), and the instruments.
struct SoundBar: View {
  @EnvironmentObject private var app: Afterglow
  let browse: () -> Void
  let instruments: () -> Void

  var body: some View {
    let t = app.song.selected
    let look = app.looks[t]
    HStack(spacing: 6) {
      Button { app.step(-1) } label: { Image(systemName: "chevron.left") }
        .buttonStyle(Pill(height: 46, size: 15))
        .frame(width: 44)
        .accessibilityLabel("The sound before")
      Button(action: browse) {
        HStack(spacing: 8) {
          Text("\(t + 1)")
            .font(.system(size: 14, weight: .heavy))
            .foregroundColor(Color.ground)
            .frame(width: 26, height: 26)
            .background(RoundedRectangle(cornerRadius: 7).fill(look.colour.color))
          VStack(alignment: .leading, spacing: 1) {
            Text(look.name)
              .font(.system(size: 15, weight: .heavy))
              .foregroundColor(.ink)
              .lineLimit(1)
              .minimumScaleFactor(0.7)
            Text(look.detail)
              .font(.system(size: 10, weight: .bold))
              .foregroundColor(.faint)
              .lineLimit(1)
          }
          Spacer(minLength: 0)
          LinearGradient(colors: look.colours.map { $0.color }, startPoint: .leading, endPoint: .trailing)
            .frame(width: 28, height: 8)
            .clipShape(Capsule())
          Image(systemName: "chevron.down").font(.system(size: 11, weight: .bold)).foregroundColor(.faint)
        }
        .padding(.horizontal, 10)
        .frame(maxWidth: .infinity, minHeight: 46, maxHeight: 46)
        .background(RoundedRectangle(cornerRadius: 12).fill(Color.panel))
        .overlay(RoundedRectangle(cornerRadius: 12).stroke(look.colour.color.opacity(0.6), lineWidth: 1))
        .contentShape(Rectangle())
      }
      .buttonStyle(.plain)
      .accessibilityLabel("Track \(t + 1) sound: \(look.name). Choose another")
      Button { app.step(1) } label: { Image(systemName: "chevron.right") }
        .buttonStyle(Pill(height: 46, size: 15))
        .frame(width: 44)
        .accessibilityLabel("The next sound")
      Button(action: instruments) { Image(systemName: app.sources.isEmpty ? "pianokeys" : "pianokeys.inverse") }
        .buttonStyle(Pill(on: !app.sources.isEmpty, height: 46, size: 15))
        .frame(width: 44)
        .accessibilityLabel("Instruments")
    }
  }
}

/// PLAY, REC, UNDO, where the loops are, MIX.
struct TransportBar: View {
  @EnvironmentObject private var app: Afterglow

  var body: some View {
    let tp = app.transport
    let rec = tp.recState
    HStack(spacing: 6) {
      Button { app.play() } label: {
        Text(tp.running ? "■ STOP" : tp.phrase ? "■ PHRASE" : "▶ PLAY")
      }
      .buttonStyle(Pill(on: tp.running || tp.phrase, tint: .ink, height: 46, size: 14))
      .frame(maxWidth: 92)

      HoldButton(changed: { app.rec($0) }) { _ in
        TimelineView(.animation(minimumInterval: 0.5, paused: rec != .armed)) { time in
          let blink = rec == .armed && Int(time.date.timeIntervalSinceReferenceDate * 2) % 2 == 0
          Text("● REC")
            .font(.system(size: 14, weight: .heavy))
            .foregroundColor(rec == .rec || rec == .dub ? .white : Palette.recSoft.color)
            .frame(maxWidth: .infinity, minHeight: 46, maxHeight: 46)
            .background(RoundedRectangle(cornerRadius: 12).fill(rec == .rec || rec == .dub ? Color.rec : Color.panel))
            .overlay(RoundedRectangle(cornerRadius: 12).stroke(rec != .empty && !blink ? Color.rec : Color.line, lineWidth: rec == .armed ? 2 : 1))
        }
      }
      .frame(maxWidth: 92)
      .accessibilityLabel("Record on the track on view")
      .accessibilityHint("Tap to record or to close the loop, hold a second to take the last layer off")

      Button { app.undo() } label: { Text("UNDO") }
        .buttonStyle(Pill(height: 46, size: 13))
        .frame(maxWidth: 70)

      VStack(spacing: 1) {
        Text(tp.position)
          .font(.system(size: 12, weight: .heavy).monospacedDigit())
          .foregroundColor(tp.count > 0 ? Color.rec : Color.ink)
          .lineLimit(1)
          .minimumScaleFactor(0.7)
        if tp.memory >= 50 {
          Text("MEMORY \(tp.memory) %").font(.system(size: 9, weight: .bold)).foregroundColor(.arpYellow)
        }
      }
      .frame(maxWidth: .infinity)

      Button { app.showMixer.toggle() } label: { Text("MIX") }
        .buttonStyle(Pill(on: app.showMixer, height: 46, size: 13))
        .frame(maxWidth: 62)
    }
  }
}

/// NOISE's one-tap switches: the octave, only the scale's notes, Smart Chords, the arp, sustain.
struct SwitchBar: View {
  @EnvironmentObject private var app: Afterglow
  var columns: Int

  var body: some View {
    let t = app.song.selected
    let tr = app.song.tracks[t]
    let kit = app.looks[t].isKit
    VStack(spacing: 6) {
      HStack(spacing: 6) {
        Button { app.octave(-1) } label: { Text("OCT −") }
          .buttonStyle(Pill())
          .disabled(kit || tr.octave <= -2)
        Text(kit ? "–" : (tr.octave > 0 ? "+\(tr.octave)" : "\(tr.octave)"))
          .font(.system(size: 16, weight: .heavy).monospacedDigit())
          .foregroundColor(tr.octave != 0 && !kit ? .switchOn : .ink)
          .frame(width: 40, height: 44)
          .accessibilityLabel("Octave \(tr.octave)")
        Button { app.octave(1) } label: { Text("OCT +") }
          .buttonStyle(Pill())
          .disabled(kit || tr.octave >= 2)
        Button { app.toggleHide() } label: { Text("SCALE ONLY") }
          .buttonStyle(Pill(on: app.song.hide))
          .disabled(kit)
      }
      HStack(spacing: 6) {
        Button { app.toggleChords() } label: { Text("CHORDS") }
          .buttonStyle(Pill(on: tr.chords, tint: .chordPink))
        Button { app.toggleArp() } label: { Text("ARP") }
          .buttonStyle(Pill(on: tr.arp, tint: .arpYellow))
        HoldButton(changed: { app.sustain($0) }) { down in
          PillFace(text: "SUSTAIN", on: down || app.transport.sustain)
        }
        .accessibilityLabel("Sustain, while held")
      }
    }
    .opacity(app.showMixer ? 0.35 : 1)
    .disabled(app.showMixer)
  }
}

/// The player's messages, a moment over the top of the screen (a tap sends one away).
struct ToastView: View {
  @EnvironmentObject private var app: Afterglow

  var body: some View {
    VStack {
      if let toast = app.toast {
        Text(toast.text)
          .font(.system(size: 13, weight: .heavy))
          .foregroundColor(.ink)
          .multilineTextAlignment(.center)
          .padding(.horizontal, 16)
          .padding(.vertical, 10)
          .background(Capsule().fill(Color.raised))
          .overlay(Capsule().stroke(Color.line, lineWidth: 1))
          .shadow(color: .black.opacity(0.5), radius: 10)
          .onTapGesture { app.dismissToast() }
          .transition(.move(edge: .top).combined(with: .opacity))
          .id(toast.id)
          .padding(.top, 4)
          .accessibilityAddTraits(.updatesFrequently)
      }
      Spacer()
    }
    .animation(.easeOut(duration: 0.2), value: app.toast)
    .allowsHitTesting(app.toast != nil)
  }
}

/// Before the sound is there: its word, or what went wrong.
struct StartingView: View {
  @EnvironmentObject private var app: Afterglow

  var body: some View {
    ZStack {
      Color.ground.ignoresSafeArea()
      VStack(spacing: 14) {
        Text("AFTERGLOW").font(.system(size: 28, weight: .black)).foregroundColor(.ink)
        Text(app.status).font(.system(size: 14, weight: .semibold)).foregroundColor(.faint).multilineTextAlignment(.center)
        if app.status.hasPrefix("Starting") { ProgressView().tint(.switchOn) }
      }
      .padding(30)
    }
  }
}
