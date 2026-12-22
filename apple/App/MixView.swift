// AFTERGLOW for the iPhone – MIX: each track's three macros, its level and its meter, mute and clear; then the song's
// key, scale, tempo, volume and click, CLEAR ALL, and the smoother room to try. It takes the grid's place (MIX again brings the grid back).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

struct MixView: View {
  @EnvironmentObject private var app: Afterglow

  var body: some View {
    ScrollView(.vertical, showsIndicators: false) {
      VStack(spacing: 8) {
        HStack(alignment: .top, spacing: 6) {
          ForEach(0..<Afterglow.tracks, id: \.self) { t in
            MixTrack(t: t)
          }
        }
        SongSettings()
      }
      .padding(8)
    }
    .background(RoundedRectangle(cornerRadius: 16).fill(Color.panel.opacity(0.6)))
    .overlay(RoundedRectangle(cornerRadius: 16).stroke(Color.line, lineWidth: 1))
  }
}

/// A track in the mixer.
private struct MixTrack: View {
  @EnvironmentObject private var app: Afterglow
  let t: Int
  @State private var clearArmed = false
  @State private var disarm: DispatchWorkItem?

  var body: some View {
    let look = app.looks[t]
    let tr = app.song.tracks[t]
    let col = look.colour
    VStack(spacing: 5) {
      HStack(spacing: 4) {
        Text("\(t + 1)")
          .font(.system(size: 11, weight: .heavy))
          .foregroundColor(Color.ground)
          .frame(minWidth: 18, minHeight: 18)
          .background(RoundedRectangle(cornerRadius: 5).fill(col.color))
        Text(look.name)
          .font(.system(size: 9, weight: .bold))
          .foregroundColor(.faint)
          .lineLimit(1)
          .minimumScaleFactor(0.7)
        Spacer(minLength: 0)
      }
      ForEach(0..<3, id: \.self) { i in
        Bar(label: i < look.macros.count ? look.macros[i] : "MACRO \(i + 1)", value: tr.macros[i], colour: col.color, reset: 0.5) {
          app.setMacro(t, i, $0)
        }
        .frame(height: 28)
      }
      Fader(t: t, value: tr.level, colour: col.color) { app.setLevel(t, $0) }
        .frame(minHeight: 70, maxHeight: 120)
      HStack(spacing: 4) {
        Button { app.toggleMute(t) } label: { Text("M") }
          .buttonStyle(Pill(on: tr.mute, height: 32, size: 12))
          .accessibilityLabel(tr.mute ? "Track \(t + 1) muted" : "Mute track \(t + 1)")
        Button(action: clear) { Text("✕") }
          .buttonStyle(Pill(on: clearArmed, tint: .rec, height: 32, size: 12))
          .accessibilityLabel("Clear track \(t + 1)'s loop")
      }
    }
    .padding(5)
    .frame(maxWidth: .infinity)
    .background(RoundedRectangle(cornerRadius: 12).fill(Color.panel))
    .overlay(RoundedRectangle(cornerRadius: 12).stroke(app.song.selected == t ? col.color : Color.line, lineWidth: 1))
  }

  /// Two taps: the loop goes.
  private func clear() {
    disarm?.cancel()
    if clearArmed {
      clearArmed = false
      app.clear(t)
      return
    }
    clearArmed = true
    app.say("TRACK \(t + 1) · TAP ✕ AGAIN TO CLEAR")
    let w = DispatchWorkItem { clearArmed = false }
    disarm = w
    DispatchQueue.main.asyncAfter(deadline: .now() + 2.5, execute: w)
  }
}

/// A value 0 ... 1 dragged across, its name inside; two quick taps put it back where it was made.
struct Bar: View {
  let label: String
  let value: Double
  let colour: Color
  let reset: Double
  let set: (Double) -> Void
  @State private var lastDown = Date.distantPast
  @State private var dragging = false

  var body: some View {
    GeometryReader { geo in
      ZStack(alignment: .leading) {
        RoundedRectangle(cornerRadius: 7).fill(Color.ground)
        RoundedRectangle(cornerRadius: 7).fill(colour.opacity(0.8))
          .frame(width: max(0, geo.size.width * value))
        Text(label)
          .font(.system(size: 8, weight: .heavy))
          .foregroundColor(.ink)
          .lineLimit(1)
          .minimumScaleFactor(0.6)
          .padding(.horizontal, 5)
          .shadow(color: .black.opacity(0.8), radius: 1)
      }
      .overlay(RoundedRectangle(cornerRadius: 7).stroke(Color.line, lineWidth: 1))
      .contentShape(Rectangle())
      .gesture(
        DragGesture(minimumDistance: 0)
          .onChanged { v in
            if !dragging {
              dragging = true
              let now = Date()
              if now.timeIntervalSince(lastDown) < 0.3 {
                lastDown = .distantPast
                set(reset)
                return
              }
              lastDown = now
            }
            set(min(1, max(0, v.location.x / max(1, geo.size.width))))
          }
          .onEnded { _ in dragging = false }
      )
    }
    .accessibilityElement()
    .accessibilityLabel(label)
    .accessibilityValue("\(Int((value * 100).rounded())) percent")
    .accessibilityAdjustableAction { d in
      set(min(1, max(0, value + (d == .increment ? 0.05 : -0.05))))
    }
  }
}

/// A track's level, dragged up and down, with its meter beside it; two quick taps: back to 0.8.
private struct Fader: View {
  @EnvironmentObject private var app: Afterglow
  let t: Int
  let value: Double
  let colour: Color
  let set: (Double) -> Void
  @State private var lastDown = Date.distantPast
  @State private var dragging = false

  var body: some View {
    GeometryReader { geo in
      let h = geo.size.height
      ZStack(alignment: .bottom) {
        RoundedRectangle(cornerRadius: 9).fill(Color.ground)
        LinearGradient(colors: [colour.opacity(0.7), colour.opacity(0.35)], startPoint: .top, endPoint: .bottom)
          .frame(height: max(0, h * value))
          .clipShape(RoundedRectangle(cornerRadius: 9))
        TimelineView(.animation(minimumInterval: 1.0 / 30)) { _ in
          let m = Double(app.live.meters[t])
          HStack {
            Spacer()
            Capsule().fill(m > 0.95 ? Color.rec : Color.ink.opacity(0.85))
              .frame(width: 4, height: max(0, min(1, sqrt(m))) * (h - 6))
          }
          .padding(3)
        }
        Text("\(Int((value * 100).rounded()))")
          .font(.system(size: 9, weight: .heavy).monospacedDigit())
          .foregroundColor(.ink)
          .padding(.bottom, 4)
      }
      .overlay(RoundedRectangle(cornerRadius: 9).stroke(colour.opacity(0.55), lineWidth: 1))
      .contentShape(Rectangle())
      .gesture(
        DragGesture(minimumDistance: 0)
          .onChanged { v in
            if !dragging {
              dragging = true
              let now = Date()
              if now.timeIntervalSince(lastDown) < 0.3 {
                lastDown = .distantPast
                set(0.8)
                return
              }
              lastDown = now
            }
            set(min(1, max(0, (h - v.location.y) / max(1, h))))
          }
          .onEnded { _ in dragging = false }
      )
    }
    .accessibilityElement()
    .accessibilityLabel("Track \(t + 1) level")
    .accessibilityValue("\(Int((value * 100).rounded())) percent")
    .accessibilityAdjustableAction { d in
      set(min(1, max(0, value + (d == .increment ? 0.05 : -0.05))))
    }
  }
}

/// The song's key, scale, tempo, volume and click; and CLEAR ALL.
private struct SongSettings: View {
  @EnvironmentObject private var app: Afterglow
  @State private var allArmed = false
  @State private var disarm: DispatchWorkItem?

  var body: some View {
    let song = app.song
    VStack(spacing: 6) {
      HStack(spacing: 6) {
        Menu {
          ForEach(0..<12, id: \.self) { k in
            Button(app.keyNames[k]) { app.setKey(k) }
          }
        } label: {
          PillFace(text: "KEY  " + app.keyNames[song.key], height: 38)
        }
        Menu {
          ForEach(0..<app.scaleNames.count, id: \.self) { s in
            Button(app.scaleNames[s]) { app.setScale(s) }
          }
        } label: {
          PillFace(text: app.scaleNames[min(song.scale, app.scaleNames.count - 1)], height: 38)
        }
      }
      HStack(spacing: 6) {
        RepeatButton(once: { app.setTempo(app.song.tempo - 1) }, again: { app.setTempo(app.song.tempo - 5) }) {
          PillFace(text: "−", height: 38, size: 16)
        }
        .frame(width: 48)
        .accessibilityLabel("Slower")
        VStack(spacing: 0) {
          Text("\(song.tempo)").font(.system(size: 17, weight: .heavy).monospacedDigit()).foregroundColor(.ink)
          Text("BPM").font(.system(size: 8, weight: .bold)).foregroundColor(.faint)
        }
        .frame(width: 48)
        .accessibilityElement(children: .combine)
        RepeatButton(once: { app.setTempo(app.song.tempo + 1) }, again: { app.setTempo(app.song.tempo + 5) }) {
          PillFace(text: "+", height: 38, size: 16)
        }
        .frame(width: 48)
        .accessibilityLabel("Faster")
        Menu {
          ForEach(0..<app.clickNames.count, id: \.self) { c in
            Button(app.clickNames[c]) { app.setClick(c) }
          }
        } label: {
          PillFace(text: "CLICK  " + app.clickNames[min(song.click, app.clickNames.count - 1)], height: 38, size: 11)
        }
      }
      HStack(spacing: 8) {
        Text("VOL").font(.system(size: 11, weight: .heavy)).foregroundColor(.faint)
        Slider(value: Binding(get: { app.song.volume }, set: { app.setVolume($0) }), in: 0...1)
          .tint(.switchOn)
        Button(action: clearAll) { Text(allArmed ? "TAP AGAIN" : "CLEAR ALL") }
          .buttonStyle(Pill(on: allArmed, tint: .rec, height: 38, size: 11))
          .frame(width: 104)
      }
      Button { app.smoothRoom.toggle() } label: { Text("SMOOTHER ROOM") }
        .buttonStyle(Pill(on: app.smoothRoom, height: 34, size: 11))
        .accessibilityLabel("Smoother room")
        .accessibilityValue(app.smoothRoom ? "on" : "off")
    }
  }

  private func clearAll() {
    disarm?.cancel()
    if allArmed {
      allArmed = false
      app.clearAll()
      return
    }
    allArmed = true
    let w = DispatchWorkItem { allArmed = false }
    disarm = w
    DispatchQueue.main.asyncAfter(deadline: .now() + 2.5, execute: w)
  }
}
