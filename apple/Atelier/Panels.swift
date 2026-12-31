// ATELIER for the iPad – what lies over a page until it is put away: how a pad is laid out, the key and the speed, and the
// instruments that are connected. (The sounds: SoundsPanel.swift.)
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

/// A panel's name, and the way out of it.
struct PanelTitle: View {
  @EnvironmentObject private var desk: StageDesk
  let words: String
  var note = ""
  var body: some View {
    HStack(alignment: .firstTextBaseline, spacing: 12) {
      Text(words).font(.look(24, .title)).tracking(-0.3).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.7).accessibilityAddTraits(.isHeader)
      if !note.isEmpty { Text(note).font(.look(15, .medium)).foregroundColor(Ink.quiet.color).lineLimit(1) }
      Spacer(minLength: 0)
      Button { desk.panel = nil } label: { Image(systemName: "xmark").font(.system(size: 19, weight: .bold)).foregroundColor(Ink.cream.color).frame(width: 48, height: 48) }
        .buttonStyle(Dims())
        .accessibilityLabel("Close")
    }
    .frame(height: 48)
  }
}

// MARK: a pad's layouts

struct LayoutsPanel: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let seat: GlowStage.Seat

  var body: some View {
    let t = seat.rawValue, ink = Ink.track(t), now = desk.strip(t)?.layout ?? 0
    VStack(spacing: 6) {
      PanelTitle(words: "How \(Seats.the(t)) is laid out")
      GeometryReader { geo in
        let columns = geo.size.width > 700 ? 4 : 3, rows = (Layouts.drums + 1 + columns - 1) / columns
        let side = min(geo.size.width / CGFloat(columns) - 22, geo.size.height / CGFloat(rows) - 56, 230)
        VStack(spacing: 0) {
          ForEach(0..<rows, id: \.self) { r in
            HStack(spacing: 0) {
              ForEach(0..<columns, id: \.self) { c in
                let n = r * columns + c
                Group { if n < Layouts.drums { one(n, now, side, ink) } else if n == Layouts.drums { own(side, ink) } else { Color.clear } }.frame(maxWidth: .infinity)
              }
            }
            .frame(maxHeight: .infinity)
          }
        }
      }
    }
    .padding(.horizontal, 22)
    .padding(.top, 10)
    .padding(.bottom, 12)
  }

  /// (the drums are a kit's own: they come with it, and with nothing else)
  private func one(_ n: Int, _ now: Int, _ side: CGFloat, _ ink: Ink) -> some View {
    let on = n == now
    return Button {
      desk.layOut(n, seat)
    } label: {
      VStack(spacing: 3) {
        LayoutPicture(layout: n, track: seat.rawValue).frame(width: side, height: side)
          .overlay(RoundedRectangle(cornerRadius: 20, style: .continuous).strokeBorder((on ? Ink.cream : Ink.edge).color, lineWidth: on ? 3 : 1.5))
        Text(Layouts.names[n]).font(.look(17)).foregroundColor(Ink.cream.color).padding(.top, 4)
        Text(Layouts.says[n]).font(.look(14, .medium)).foregroundColor(ink.say.color).lineLimit(1).minimumScaleFactor(0.7)
      }
      .contentShape(Rectangle())
    }
    .buttonStyle(Dims())
    .accessibilityElement(children: .combine)
    .accessibilityAddTraits(on ? [.isButton, .isSelected] : .isButton)
  }

  private func own(_ side: CGFloat, _ ink: Ink) -> some View {
    VStack(alignment: .leading, spacing: 14) {
      Text("Every sound picks the layout that suits it. Pick another and it stays with this sound.").font(.look(16, .medium)).lineSpacing(3).foregroundColor(ink.say.color)
      Button { desk.layOut(nil, seat) } label: { Text("Let the sound pick") }.buttonStyle(Chip(fill: ink.button, height: 48, size: 16, round: 24))
    }
    .frame(width: side, height: side)
  }
}

struct LayoutPicture: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let layout: Int
  let track: Int
  var body: some View {
    if let engine = model.engine {
      let ink = Ink.track(track), l = Layouts.layout(layout, look: NoteLook(engine: engine, track: track)), knobs = desk.dials.tracks[track].knobs + [0]
      LightCanvas(make: { size, list in
        let s = Double(size.width) - 20
        LayoutLight.draw(l, values: knobs, touches: [], rings: [], size: s, ink: ink, at: (10, 10), in: &list)
      })
      .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(ink.panel.mix(Ink.ground, 0.75).color))
    }
  }
}

// MARK: the key and the speed

struct SongPanel: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  /// How loud the whole mix is stands here too: the foot of the screen has no room for it.
  let mix: Bool
  @State private var taps: [Date] = []

  var body: some View {
    VStack(spacing: 4) {
      PanelTitle(words: desk.keyWords(), note: "\(Int(desk.dials.tempo.rounded())) beats a minute")
      SongBar().padding(.bottom, 8)
      GeometryReader { geo in
        ScrollView {
          if geo.size.width > 760 {
            HStack(alignment: .top, spacing: 36) {
              VStack(alignment: .leading, spacing: 10) { keys }.frame(maxWidth: .infinity)
              VStack(alignment: .leading, spacing: 10) { rest }.frame(width: geo.size.width * 0.38)
            }
          } else {
            VStack(alignment: .leading, spacing: 10) {
              keys
              rest
            }
          }
        }
        .scrollIndicators(.hidden)
        .scrollBounceBehavior(.basedOnSize)
      }
    }
    .padding(.horizontal, 24)
    .padding(.top, 10)
    .padding(.bottom, 12)
  }

  @ViewBuilder private var keys: some View {
    if let engine = model.engine {
      heading("Home note")
      LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 6), count: 6), spacing: 6) {
        ForEach(0..<12, id: \.self) { k in
          Button { desk.turn { $0.key = k } } label: { Text(Said.key(engine.keyName(k))) }
            .buttonStyle(Chip(on: desk.dials.key == k, height: 48, size: 18, padding: 2))
            .accessibilityAddTraits(desk.dials.key == k ? .isSelected : [])
        }
      }
      heading("Scale").padding(.top, 8)
      ScalePicker(menu: engine.scaleMenu, name: { engine.scaleName($0) }, now: desk.dials.scale, columns: 4) { s in
        desk.turn { $0.scale = s }
        desk.hearScale()
      }
    }
  }

  @ViewBuilder private var rest: some View {
    let tempo = Int(desk.dials.tempo.rounded())
    heading("Speed")
    HStack(spacing: 6) {
      RepeatButton(once: { change(-1) }, again: { change(-5) }) { stepper("minus") }.accessibilityLabel("Slower")
      HStack(alignment: .firstTextBaseline, spacing: 5) {
        Text("\(tempo)").font(.look(30, .title).monospacedDigit()).foregroundColor(Ink.cream.color)
        Text("bpm").font(.look(15, .medium)).foregroundColor(Ink.quiet.color)
      }
      .frame(maxWidth: .infinity)
      .accessibilityElement(children: .combine)
      RepeatButton(once: { change(1) }, again: { change(5) }) { stepper("plus") }.accessibilityLabel("Faster")
    }
    Button(action: tap) { Text("Tap the beat") }.buttonStyle(Chip(height: 56, size: 17, round: 18))
    heading("The whole performance").padding(.top, 8)
    RecordSound()
    Text(Takes.about).font(.look(14, .medium)).foregroundColor(Ink.dim.color)
    if mix {
      heading("Whole mix").padding(.top, 8)
      DotFader(label: "The whole mix", value: desk.dials.volume, ink: .bone, reset: 0.8, steps: 17) { v in desk.turn { $0.volume = v } }.frame(height: 44)
    }
    heading("Room").padding(.top, 8)
    Toggle(isOn: $model.smoothRoom) { Text("Smoother room").font(.look(16, .medium)).foregroundColor(Ink.cream.color) }.tint(Ink.sun.main.color).frame(minHeight: 44)
    Text("Off, as it comes: single echoes at first. On: the room’s echo starts denser.").font(.look(14, .medium)).foregroundColor(Ink.dim.color)
  }

  private func heading(_ s: String) -> some View { Text(s).font(.look(17)).foregroundColor(Ink.cream.color).accessibilityAddTraits(.isHeader) }

  private func stepper(_ icon: String) -> some View {
    Image(systemName: icon).font(.system(size: 18, weight: .bold)).foregroundColor(Ink.cream.color).frame(width: 60, height: 52)
      .background(RoundedRectangle(cornerRadius: 16, style: .continuous).fill(Ink.raised.color))
  }

  private func change(_ by: Double) { desk.turn { $0.tempo = min(240, max(40, ($0.tempo + by).rounded())) } }

  /// Taps in time set the speed: the mean of the last few gaps.
  private func tap() {
    let now = Date()
    if let last = taps.last, now.timeIntervalSince(last) > 2 { taps = [] }
    taps.append(now)
    if taps.count > 6 { taps.removeFirst() }
    guard taps.count >= 3, let first = taps.first else { return }
    let speed = 60 * Double(taps.count - 1) / now.timeIntervalSince(first)
    desk.turn { $0.tempo = min(240, max(40, speed.rounded())) }
  }
}

// MARK: the instruments

struct InstrumentsPanel: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  @State private var bluetooth = false
  @State private var facts = false

  var body: some View {
    VStack(spacing: 6) {
      PanelTitle(words: "Instruments", note: model.sources.isEmpty ? "" : "\(model.sources.count) connected")
      ScrollView {
        VStack(alignment: .leading, spacing: 10) {
          if model.sources.isEmpty {
            Text("Nothing is connected yet: the stage plays on the glass. Plug in a Lightpad, a LUMI or any keyboard, or find one over Bluetooth. Lightpads take a place at either side and a LUMI the middle. Any other keyboard plays the fourth player until you give it a place here.")
              .font(.look(17, .medium)).lineSpacing(4).foregroundColor(Ink.quiet.color).frame(maxWidth: 640, alignment: .leading).padding(.bottom, 6)
          }
          ForEach(model.sources) { s in row(s) }
          HStack(spacing: 8) {
            Button { bluetooth = true } label: { Text("Find over Bluetooth") }.buttonStyle(Chip(on: model.sources.isEmpty, height: 48, size: 16, wide: false, round: 24, padding: 22)).fixedSize()
            Button { model.rescan() } label: { Text("Look again") }.buttonStyle(Chip(height: 48, size: 16, wide: false, round: 24, padding: 22)).fixedSize()
            if model.sources.filter({ $0.isPad }).count > 1 {
              Button { model.swapPads() } label: { Label("Swap the pads", systemImage: "arrow.left.arrow.right") }.buttonStyle(Chip(height: 48, size: 16, wide: false, round: 24, padding: 22)).fixedSize()
            }
          }
          .padding(.top, 4)
          Button { facts.toggle() } label: {
            HStack(spacing: 8) {
              Text("What this iPad reports").font(.look(17)).foregroundColor(Ink.cream.color)
              Image(systemName: facts ? "chevron.up" : "chevron.down").font(.system(size: 13, weight: .bold)).foregroundColor(Ink.quiet.color)
            }
            .frame(minHeight: 48)
            .contentShape(Rectangle())
          }
          .buttonStyle(Dims())
          .padding(.top, 10)
          if facts {
            ForEach(model.facts) { f in
              HStack(alignment: .firstTextBaseline) {
                Text(f.id).foregroundColor(Ink.quiet.color)
                Spacer()
                Text(f.value).monospacedDigit().foregroundColor(Ink.cream.color).multilineTextAlignment(.trailing)
              }
              .font(.look(15, .medium))
              .accessibilityElement(children: .combine)
            }
          }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
      }
      .scrollIndicators(.hidden)
      .scrollBounceBehavior(.basedOnSize)
    }
    .padding(.horizontal, 24)
    .padding(.top, 10)
    .padding(.bottom, 12)
    .sheet(isPresented: $bluetooth, onDismiss: { model.rescan() }) { BluetoothMIDI().ignoresSafeArea() }
    .onAppear { model.watchFacts(true) }
    .onDisappear { model.watchFacts(false) }
  }

  private func row(_ s: GlowSource) -> some View {
    let seat = model.picture.strips.first { $0.instruments.contains { $0.id == s.id } }?.track ?? 3
    return HStack(spacing: 14) {
      VStack(alignment: .leading, spacing: 2) {
        HStack(spacing: 10) {
          Text(s.name).font(.look(18)).foregroundColor(Ink.cream.color).lineLimit(1)
          if s.battery >= 0 { Battery(full: s.battery, charging: s.charging) }
        }
        Text(InstrumentsPanel.says(s)).font(.look(14.5, .medium)).foregroundColor(Ink.quiet.color).lineLimit(2)
      }
      Spacer(minLength: 8)
      // (one that sits nowhere has no words of its own on the stage: its chord pad is here too)
      if s.kind == .lightpad, model.stage?.seats[s.id] == nil {
        behind("Chord pad", steer: false)
        behind("Steer", steer: true)
        if model.steering.contains(-1) {
          Button { desk.panel = .steer(-1) } label: { Text("Knobs") }.buttonStyle(Chip(size: 14.5, wide: false, padding: 14)).fixedSize()
        }
      }
      HStack(spacing: 6) {
        ForEach(0..<GlowStage.tracks, id: \.self) { t in
          Button { model.move(s, to: GlowStage.Seat(rawValue: t)) } label: { Text(Seats.name(t)) }
            .buttonStyle(Chip(on: seat == t, lit: Ink.track(t).high, size: 14.5, wide: false, padding: 14))
            .fixedSize()
            .accessibilityAddTraits(seat == t ? .isSelected : [])
        }
      }
    }
    .padding(.horizontal, 18)
    .padding(.vertical, 12)
    .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(Ink.board.mix(Ink.raised, 0.5).color))
  }

  /// It shows this in place of its notes, or its notes again.
  private func behind(_ words: String, steer: Bool) -> some View {
    let on = model.turned.contains(-1) && model.steering.contains(-1) == steer
    return Button { if on { model.turnOver(-1) } else { desk.puts(steer: steer, behind: -1) } } label: { Text(words) }
      .buttonStyle(Chip(on: on, size: 14.5, wide: false, padding: 14)).fixedSize()
      .accessibilityAddTraits(on ? .isSelected : [])
  }

  /// What it is, and whose its lights are.
  static func says(_ s: GlowSource) -> String {
    let what: String
    switch s.kind {
    case .lightpad: what = "Lightpad"
    case .lumi: what = "LUMI keys"
    case .surface: what = "Pad"
    case .keyboard: what = "Keyboard"
    }
    let lights = s.shows == .lit ? "its lights follow the stage" : s.shows == .wait ? "its lights are on their way" : ""
    let together = s.shared ? "snapped to another, so they play one sound" : ""
    return [what, lights, together, s.shows == .lit || s.shows == .wait ? "" : s.detail].filter { !$0.isEmpty }.joined(separator: ", ")
  }
}
