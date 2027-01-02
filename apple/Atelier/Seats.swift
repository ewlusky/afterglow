// ATELIER for the iPad – the seats at the front of the stage: a pad, the keys, a pad. A seat that has an instrument shows
// what it plays, as its own lights do; one that has none is played on the glass.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit
import GlowCore

/// One of the two pads.
struct PadSeat: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let seat: GlowStage.Seat

  var body: some View {
    let t = seat.rawValue
    if let strip = desk.strip(t), let engine = model.engine {
      let look = NoteLook(engine: engine, track: t), ink = Ink.track(t)
      Group {
        // (turned over: the chord pad; else a Lightpad's own pads, or the layout that suits the sound)
        if model.turned.contains(t), model.steering.contains(t), model.steers.indices.contains(t) {
          SteerPad(steer: model.steers[t], place: t)
        } else if model.turned.contains(t), let quads = model.quads {
          ChordPad(quads: quads).padding(6)
        } else if strip.instruments.contains(where: { $0.kind == .lightpad }) {
          PadsHost(seat: seat, board: board(strip, look, ink))
        } else {
          // (under the punch-ins the layout stays: a finger that holds a note while its player goes to them goes on holding it)
          let punches = strip.sound == GlowEngine.punchIns
          ZStack {
            LayoutHost(seat: seat, layout: Layouts.layout(max(0, strip.layout), look: look), ink: ink, up: !punches)
              .opacity(punches ? 0 : 1).allowsHitTesting(!punches).accessibilityHidden(punches)
            if punches { PunchPads(track: t).padding(6) }
          }
        }
      }
      .background(ink.panel.color)
      .overlay { if !strip.instruments.contains(where: { $0.kind == .lightpad }) { CountOver(track: t, ink: ink) } }
      .clipShape(RoundedRectangle(cornerRadius: 18, style: .continuous))
      .overlay(RoundedRectangle(cornerRadius: 18, style: .continuous).strokeBorder((desk.front == t ? ink.rest : Ink.edge).color, lineWidth: 1.5))
    }
  }

  private func board(_ s: GlowStage.Strip, _ look: NoteLook, _ ink: Ink) -> PadBoard {
    var b = PadBoard()
    b.side = max(1, s.side)
    b.notes = s.notes
    b.tiles = s.notes.map { look.tile($0) }
    b.ink = ink
    return b
  }
}

/// The chord pad with the effect it has under its fourth quadrant.
private struct ChordPad: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let quads: GlowQuads

  var body: some View {
    let kind = desk.dials.slots[desk.chordPadSlot].kind
    if let engine = model.engine {
      QuadPad(quads: quads, words: model.quadWords, effect: Said.name(Effects.name(kind, engine)), ink: Effects.colour(kind, engine)) { [weak desk] v in
        desk?.shows(v)
      }
    }
  }
}

private struct PadsHost: UIViewRepresentable {
  @EnvironmentObject private var desk: StageDesk
  let seat: GlowStage.Seat
  let board: PadBoard

  func makeUIView(context: Context) -> PadSurface {
    let v = PadSurface(), t = seat.rawValue
    v.emit = { [weak desk] s, a, b in desk?.send(s, a, b, track: t) }
    v.sounding = { [weak desk, weak v] in
      let lit = desk?.sounding(t) ?? [:]
      return (v?.board.notes ?? []).map { Float(lit[$0] ?? 0) }
    }
    v.counting = { [weak desk] in desk?.model?.picture.recording == t ? desk?.counting() ?? (0, 0) : (0, 0) }
    let later = context.coordinator
    v.onHeld = { [weak desk, weak v] held, _ in
      if !held.isEmpty, v?.played ?? false { desk?.stopShowing() }
      if held.isEmpty, let b = later.board {
        later.board = nil
        v?.board = b
      }
    }
    desk.seat(t, v)
    return v
  }

  func updateUIView(_ v: PadSurface, context: Context) {
    v.chords = desk.dials.tracks[seat.rawValue].chords
    // (other pads would let go of what is held: they come up once the fingers have left)
    let waits = v.played && v.board.side != board.side
    context.coordinator.board = waits ? board : nil
    if !waits { v.board = board }
  }

  final class Coordinator { var board: PadBoard? }
  func makeCoordinator() -> Coordinator { Coordinator() }
}

private struct LayoutHost: UIViewRepresentable {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let seat: GlowStage.Seat
  let layout: TouchLayout
  let ink: Ink
  /// It is seen: nothing lies over it.
  let up: Bool

  func makeUIView(context: Context) -> LayoutSurface {
    let v = LayoutSurface(), t = seat.rawValue, glass = model.surface(of: seat)
    v.touch = { phase, id, x, y, z in glass?.finger(phase == .down ? .down : phase == .move ? .move : .up, id, x: x, y: y, z: z) }
    v.values = { [weak desk] in
      guard let desk = desk else { return [] }
      return desk.dials.tracks[t].knobs + [desk.model?.picture.hold ?? false ? 1 : 0]
    }
    v.sounding = { [weak desk] in desk?.sounding(t) ?? [:] }
    v.onHeld = { [weak desk, weak v] held, _ in if !held.isEmpty, v?.played ?? false { desk?.stopShowing() } }
    desk.seat(t, v)
    return v
  }

  func updateUIView(_ v: LayoutSurface, context: Context) {
    v.ink = ink
    v.layout = layout
    if up { desk.seatAgain(seat.rawValue, v) }
  }
}

/// The keys: a LUMI's two octaves when one lies there, else as many as fingers can play in the width.
struct KeySeat: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let width: Double

  /// As many rows as a person wants, and none so low that its black keys are missed.
  static func rows(_ look: KeyLook, height: Double) -> Int { max(1, min(look.rows, Int((height - 18) / 84))) }
  static func whites(_ strip: GlowStage.Strip?, _ width: Double) -> Int { strip?.instruments.contains { $0.kind == .lumi } ?? false ? Keys.lumi : Keys.whites(width: width) }

  var body: some View {
    let t = desk.keysTrack
    if let engine = model.engine, desk.strip(t) != nil {
      let look = NoteLook(engine: engine, track: t), ink = Ink.track(t)
      Group {
        // (which player's they are is settled when they come up)
        let punches = look.sound == GlowEngine.punchIns
        ZStack {
          GeometryReader { geo in
            // (a LUMI that lies there is shown as it is: one row)
            let lumi = desk.strip(1)?.instruments.contains { $0.kind == .lumi } ?? false
            let rows = lumi ? 1 : KeySeat.rows(desk.keyLook, height: Double(geo.size.height)), fit = KeySeat.whites(desk.strip(1), width)
            KeysHost(board: Keys.board(low: desk.low, whites: rows > 1 ? max(7, fit / 7 * 7) : fit, ink: ink, look: look, as: desk.keyLook, rows: rows, chords: desk.dials.tracks[t].chords), track: t, up: !punches)
          }
            .opacity(punches ? 0 : 1).allowsHitTesting(!punches).accessibilityHidden(punches)
          if punches { PunchPads(track: t).padding(6).id(t) }
        }
      }
        .background(ink.panel.color)
        .overlay { CountOver(track: t, ink: ink) }
        .clipShape(RoundedRectangle(cornerRadius: 18, style: .continuous))
        .overlay(RoundedRectangle(cornerRadius: 18, style: .continuous).strokeBorder((desk.front == t ? ink.rest : Ink.edge).color, lineWidth: 1.5))
    }
  }
}

struct KeysHost: UIViewRepresentable {
  @EnvironmentObject private var desk: StageDesk
  let board: KeyBoard
  let track: Int
  let up: Bool
  /// They are the keys of the stage ("Show me" plays on those, and they follow what is played elsewhere).
  var seated = true
  var chord: (([Int]) -> Void)?

  func makeUIView(context: Context) -> KeySurface {
    let v = KeySurface(), later = context.coordinator
    later.track = track
    v.sounding = { [weak desk, weak later] in later.flatMap { desk?.sounding($0.track) } ?? [:] }
    v.onHeld = { [weak desk, weak v] held, _ in
      if !held.isEmpty, v?.played ?? false { desk?.stopShowing() }
      if held.isEmpty, let b = later.board {
        later.board = nil
        v?.board = b
      }
    }
    if seated { desk.seat(1, v) } else { desk.shows(v) }
    return v
  }

  func updateUIView(_ v: KeySurface, context: Context) {
    if context.coordinator.track != track {
      v.releaseAll()                                 // (what the fingers hold is let go on the track it was played on)
      context.coordinator.track = track
    }
    let t = track
    v.onChord = chord
    v.emit = { [weak desk] s, a, b in desk?.send(s, a, b, track: t) }
    // (from keys to drums and back while a note is held: the others come up once the fingers have left, or it would end here)
    let waits = v.played && v.board.tiles.contains { $0.isDrum } != board.tiles.contains { $0.isDrum }
    context.coordinator.board = waits ? board : nil
    if !waits { v.board = board }
    if up, seated { desk.seatAgain(1, v) }
  }

  final class Coordinator {
    var track = 1
    /// The keys that wait for the fingers to leave.
    var board: KeyBoard?
  }
  func makeCoordinator() -> Coordinator { Coordinator() }
}

/// The count-in, as large as the seat it is about to be played on: whoever looks at their fingers sees it. (A Lightpad's
/// own pads light up as the digit.)
private struct CountOver: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let track: Int
  let ink: Ink
  var body: some View {
    Moving(moves: desk.moves) {
      if desk.count > 0, model.picture.recording == track {
        GeometryReader { geo in
          Text("\(desk.count)").font(.look(min(geo.size.width, geo.size.height) * 0.62, .title).monospacedDigit()).foregroundColor(ink.hot.color).opacity(0.85)
            .frame(maxWidth: .infinity, maxHeight: .infinity)
        }
        .allowsHitTesting(false)
        .accessibilityHidden(true)
      }
    }
  }
}

// MARK: the words over a seat

/// Whose seat it is, who sits there and how full its battery is; and what it is laid out as.
struct SeatLabel: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let seat: GlowStage.Seat
  let width: Double
  /// It says whose seat it is (a module of the bench has that in its header).
  var named = true

  var body: some View {
    let t = seat.rawValue, strip = desk.strip(t), here = strip?.instruments ?? []
    HStack(spacing: 6) {
      Menu {
        SeatMenu(seat: seat)
      } label: {
        HStack(spacing: 7) {
          Text(named ? seat == .keys && desk.keysTrack == 3 ? "Fourth" : Seats.name(t) : here.first?.name ?? "On the glass").font(.look(15, .medium)).foregroundColor(Ink.quiet.color).lineLimit(1).fixedSize()
          if let told = here.first(where: { $0.battery >= 0 }) { Battery(full: told.battery, charging: told.charging) } else if here.isEmpty {
            Image(systemName: "hand.point.up.left").font(.system(size: 13, weight: .semibold)).foregroundColor(Ink.dim.color)
          } else {
            Image(systemName: "cable.connector").font(.system(size: 13, weight: .semibold)).foregroundColor(Ink.quiet.color)
          }
        }
        .frame(height: StageLayout.label)
        .contentShape(Rectangle())
      }
      .accessibilityLabel("\(Seats.name(t)): \(here.isEmpty ? "played on the screen" : here.map { $0.name }.joined(separator: ", "))")
      Spacer(minLength: 0)
      let mine = seat == .keys ? desk.keysTrack : t
      if desk.strip(mine)?.hasSecond ?? false { FlipButton(track: mine) }
      // (the fourth player has no seat of its own on the stage while somebody sits at the keys)
      if seat == .keys, mine != 3, desk.strip(3)?.hasSecond ?? false {
        Text("Fourth").font(.look(14, .medium)).foregroundColor(Ink.quiet.color).lineLimit(1).fixedSize()
        FlipButton(track: 3)
      }
      if seat == .keys {
        // (a tap on its side button goes to the other sound then)
        if (desk.strip(t)?.hasSecond ?? false) || model.steering.contains(t), here.contains(where: { $0.kind == .lightpad }) { over(model.turned.contains(t)) }
        range
      } else {
        let turned = model.turned.contains(t)
        if turned, model.steering.contains(t) { SteerMenu(place: t) } else if turned { ChordPadMenu(seat: seat) } else if !here.contains(where: { $0.kind == .lightpad }) { layout(strip) }
        over(turned)
      }
    }
    .frame(height: StageLayout.label)
  }

  /// The pad turned over, as a tap on a Lightpad's side button does.
  private func over(_ turned: Bool) -> some View {
    Button { model.turnOver(seat.rawValue) } label: {
      Image(systemName: "arrow.triangle.2.circlepath").font(.system(size: 15, weight: .bold)).foregroundColor((turned ? Quad.warm : Ink.cream).color)
        .frame(width: 36, height: StageLayout.label).contentShape(Rectangle())
    }
    .buttonStyle(Dims())
    .accessibilityLabel(turned ? "\(Seats.name(seat.rawValue)): its own pads" : "\(Seats.name(seat.rawValue)): \(model.steering.contains(seat.rawValue) ? "Steer" : "chord pad")")
  }

  /// A pad's layout; a kit has only its drums.
  private func layout(_ strip: GlowStage.Strip?) -> some View {
    let n = max(0, strip?.layout ?? 0), words = strip?.sound == GlowEngine.punchIns ? "Punch-ins" : n < Layouts.names.count ? Layouts.names[n] : ""
    return Button {
      desk.step(to: seat.rawValue)
      desk.panel = .layouts(seat)
    } label: {
      HStack(spacing: 5) {
        Text(words).font(.look(15)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.7)
        if !(strip?.kit ?? false) { Image(systemName: "chevron.down").font(.system(size: 11, weight: .bold)).foregroundColor(Ink.cream.color) }
      }
      .frame(height: StageLayout.label)
      .contentShape(Rectangle())
    }
    .buttonStyle(Dims())
    .disabled(strip?.kit ?? true)
    .accessibilityLabel("Layout: \(words)")
  }

  /// Which keys are on the glass, and an octave down or up.
  @ViewBuilder private var range: some View {
    if let strip = desk.strip(desk.keysTrack), !strip.kit, let engine = model.engine {
      let whites = KeySeat.whites(desk.strip(1), width)
      // (they may stand in rows: as the keys themselves were laid last)
      let board = (desk.seats[1]?.it as? KeySurface)?.board, rows = board?.rows ?? 1, wide = rows > 1 ? board?.whites ?? whites : whites
      let low = rows > 1 ? Keys.start(desk.low, whites: wide, rows: rows) : desk.low
      let high = Keys.high(low: low, whites: wide) + (rows - 1) * 12 * (wide / 7)
      octave("chevron.left", "An octave down", -12)
      Text("\(Said.key(engine.keyName(low % 12)))\(low / 12 - 1) to \(Said.key(engine.keyName(high % 12)))\(high / 12 - 1)")
        .font(.look(15, .medium).monospacedDigit()).foregroundColor(Ink.quiet.color).lineLimit(1).fixedSize()
      octave("chevron.right", "An octave up", 12)
    }
  }

  private func octave(_ icon: String, _ words: String, _ by: Int) -> some View {
    Button { desk.low = min(Keys.highest, max(Keys.lowest, desk.low + by)) } label: {
      Image(systemName: icon).font(.system(size: 15, weight: .bold)).foregroundColor(Ink.cream.color).frame(width: 44, height: StageLayout.label)
    }
    .buttonStyle(Dims())
    .disabled(by < 0 ? desk.low <= Keys.lowest : desk.low >= Keys.highest)
    .accessibilityLabel(words)
  }
}

/// What the chord pad does besides its quadrants.
private struct ChordPadMenu: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let seat: GlowStage.Seat

  var body: some View {
    let keys = desk.keysChords
    Menu {
      Section("The effect") {
        ForEach(0..<Dials.cards, id: \.self) { i in
          Way(words: model.engine.map { Said.name(Effects.name(desk.dials.slots[i].kind, $0)) } ?? "", on: desk.chordPadSlot == i) { desk.giveChordPad(slot: i) }
        }
      }
      Section("The keys") {
        Way(words: "Play chords", on: keys.chords) { desk.turnKeys { $0.chords.toggle() } }
        Way(words: "Pressing adds notes", on: keys.lean ?? false) { desk.turnKeys { $0.lean = !($0.lean ?? false) } }
      }
      Button("Shape as played") { desk.straighten() }
      BehindWays(place: seat.rawValue)
    } label: {
      HStack(spacing: 5) {
        Text("Chord pad").font(.look(15)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.7)
        Image(systemName: "chevron.down").font(.system(size: 11, weight: .bold)).foregroundColor(Ink.cream.color)
      }
      .frame(height: StageLayout.label)
      .contentShape(Rectangle())
    }
    .accessibilityLabel("Chord pad settings")
  }
}

/// Who may sit in a seat.
private struct SeatMenu: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let seat: GlowStage.Seat

  var body: some View {
    let here = desk.strip(seat.rawValue)?.instruments ?? []
    ForEach(model.sources) { s in
      let sits = here.contains { $0.id == s.id }
      Button { model.move(s, to: sits ? nil : seat) } label: { if sits { Label(s.name, systemImage: "checkmark") } else { Text("\(s.name) here") } }
    }
    if seat != .keys && !model.sources.isEmpty { Button { model.swapPads() } label: { Label("Swap the two pads", systemImage: "arrow.left.arrow.right") } }
    // (the keys on the glass have nothing behind them)
    if seat != .keys || here.contains(where: { $0.kind == .lightpad }) { BehindWays(place: seat.rawValue) }
    Button { desk.panel = .instruments } label: { Label(model.sources.isEmpty ? "Connect an instrument" : "All instruments", systemImage: "pianokeys") }
  }
}

/// How full a block's battery is, as it told: low under 20 of 100 (its red is a word's, not Record's).
struct Battery: View {
  let full: Int
  let charging: Bool
  var body: some View {
    let icon = charging ? "battery.100.bolt" : full < 13 ? "battery.0" : full < 38 ? "battery.25" : full < 63 ? "battery.50" : full < 88 ? "battery.75" : "battery.100"
    Image(systemName: icon).font(.system(size: 15, weight: .medium)).foregroundColor((full < 20 && !charging ? Ink.redWord : Ink.quiet).color)
      .accessibilityLabel("Battery \(full) percent" + (charging ? ", charging" : ""))
  }
}
