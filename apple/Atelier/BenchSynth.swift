// ATELIER for the iPad – every knob of the synth that the player in front plays: a module of modules/, on the pages and in the
// colours its maker gave it.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

struct BenchSynth: View {
  @EnvironmentObject private var desk: StageDesk
  @State private var on = 0

  var body: some View {
    let track = Ink.track(desk.front)
    if let s = desk.synth(desk.front) {
      let own = s.of.look, ink = own.map { Ink($0) } ?? track, words = own.map { RGB($0.ink) } ?? Ink.cream
      let onLit = RGB.black.contrast(ink.main) > RGB.white.contrast(ink.main) ? RGB.black : RGB.white
      GeometryReader { geo in
        let w = Double(geo.size.width) - 16, h = Double(geo.size.height) - 56
        // (its own face stands first, where the room is large enough to play it)
        let face = s.of.face.flatMap { SynthFace.fits($0, width: w, height: h) ? $0 : nil }, first = face == nil ? 0 : 1
        let screens = SynthScreen.fit(s.of.pages, width: w, height: h), titles = (face == nil ? [] : ["Face"]) + screens.map { $0.title }, at = min(on, max(0, titles.count - 1))
        VStack(spacing: 6) {
          HStack(spacing: 6) {
            ScrollView(.horizontal) {
              HStack(spacing: 6) {
                ForEach(titles.indices, id: \.self) { i in
                  Button { on = i } label: { Text(titles[i]).foregroundColor((i == at ? onLit : words).color) }
                    .buttonStyle(Chip(on: i == at, fill: ink.button, lit: ink.main, size: 15, wide: false))
                    .accessibilityAddTraits(i == at ? .isSelected : [])
                }
              }
            }
            .scrollIndicators(.hidden)
            if s.of.isEffect { EffectAim(track: desk.front, ink: ink, words: words, short: w < 560) }
            if s.of.face != nil {
              Button { desk.synthFace = true } label: { Image(systemName: "arrow.up.left.and.arrow.down.right").font(.system(size: 15, weight: .semibold)).foregroundColor(words.color).frame(width: 44, height: 44).contentShape(Rectangle()) }
                .accessibilityLabel("The face of \(s.of.name), large")
            }
            Button { desk.reset(s) } label: { Image(systemName: "arrow.uturn.backward").font(.system(size: 16, weight: .semibold)).foregroundColor(words.color).frame(width: 44, height: 44).contentShape(Rectangle()) }
              .disabled(desk.synthKnobs.of[s.id] == nil)
              .opacity(desk.synthKnobs.of[s.id] == nil ? 0.35 : 1)
              .accessibilityLabel("Every knob as the sound came")
          }
          if let f = face, at == 0 {
            SynthFace(s: s, face: f, ink: ink, words: words, under: desk.synthFace).frame(maxWidth: .infinity, maxHeight: .infinity)
          } else if screens.indices.contains(at - first) {
            SynthKnobRows(s: s, screen: screens[at - first], ink: ink, words: words)
          }
        }
        .padding(8)
      }
      .background(CutPanel(cut: 12, round: 8).fill(ink.panel.color))
      .onChange(of: s.of.id) { _, _ in on = 0 }
      .fullScreenCover(isPresented: $desk.synthFace) { SynthFacePage().environmentObject(desk) }
    } else {
      HandNote(title: "No synth here", words: "This sound has three knobs, on Shape. A sound from Synths has all of its own here.", ink: track) { desk.openSounds() }
    }
  }
}

/// Every knob of a module on its pages, over all the room there is: behind the face of one that is open (SynthFacePage), so that a
/// knob its face leaves out can be reached there as well.
struct SynthKnobPages: View {
  let s: (id: String, of: GlowInstrument, sound: Int)
  let ink: Ink
  let words: RGB
  @State private var on = 0

  var body: some View {
    let onLit = RGB.black.contrast(ink.main) > RGB.white.contrast(ink.main) ? RGB.black : RGB.white
    GeometryReader { geo in
      let screens = SynthScreen.fit(s.of.pages, width: Double(geo.size.width), height: Double(geo.size.height) - SynthScreen.tabs), at = min(on, max(0, screens.count - 1))
      VStack(spacing: 6) {
        ScrollView(.horizontal) {
          HStack(spacing: 6) {
            ForEach(screens.indices, id: \.self) { i in
              Button { on = i } label: { Text(screens[i].title).foregroundColor((i == at ? onLit : words).color) }
                .buttonStyle(Chip(on: i == at, fill: ink.button, lit: ink.main, size: 15, wide: false))
                .accessibilityAddTraits(i == at ? .isSelected : [])
            }
          }
        }
        .scrollIndicators(.hidden)
        .frame(height: SynthScreen.tabs - 6)
        if screens.indices.contains(at) { SynthKnobRows(s: s, screen: screens[at], ink: ink, words: words) }
      }
    }
  }
}

/// One screen of a module's knobs, line by line.
struct SynthKnobRows: View {
  @EnvironmentObject private var desk: StageDesk
  let s: (id: String, of: GlowInstrument, sound: Int)
  let screen: SynthScreen
  let ink: Ink
  let words: RGB

  var body: some View {
    VStack(spacing: 0) {
      ForEach(Array(screen.lines.enumerated()), id: \.offset) { _, line in
        HStack(spacing: 0) {
          ForEach(line, id: \.rows) { c in control(c, s, ink, words).frame(maxWidth: .infinity) }
        }
        .frame(maxHeight: .infinity)
      }
    }
  }

  @ViewBuilder private func control(_ c: GlowInstrument.Control, _ s: (id: String, of: GlowInstrument, sound: Int), _ ink: Ink, _ words: RGB) -> some View {
    let i = c.rows[0], r = s.of.rows[i], v = desk.knob(s, i)
    switch c.kind {
    case .knob:
      DotKnob(label: r.name, note: c.part, value: r.travel(v), ink: ink, reset: r.travel(s.of.sounds[s.sound].knobs[i]), says: r.says(v), words: words) { p in desk.turn(s, i, to: r.value(at: p)) }
    case .toggle:
      named(r.name, c.part, ink, words) {
        Button { desk.turn(s, i, to: v > 0.5 ? 0 : 1) } label: { face(r.says(v), ink, words) }
          .buttonStyle(Pressed())
          .accessibilityLabel(r.name)
          .accessibilityValue(r.says(v))
      }
    case .choice:
      named(r.name, c.part, ink, words) {
        Menu {
          ForEach(Int(r.min)...max(Int(r.min), Int(r.max)), id: \.self) { n in Way(words: r.says(Double(n)), on: n == Int(v)) { desk.turn(s, i, to: Double(n)) } }
        } label: { face(r.says(v), ink, words) }
          .accessibilityLabel(r.name)
          .accessibilityValue(r.says(v))
      }
    case .steps:
      SynthSteps(names: c.rows.map { s.of.rows[$0].name }, says: c.rows.map { s.of.rows[$0].says(desk.knob(s, $0)) }, values: c.rows.map { s.of.rows[$0].travel(desk.knob(s, $0)) }, ink: ink) { n, p in
        desk.turn(s, c.rows[n], to: s.of.rows[c.rows[n]].value(at: p))
      }
      .padding(6)
    }
  }

  private func named<What: View>(_ name: String, _ part: String, _ ink: Ink, _ words: RGB, @ViewBuilder _ what: () -> What) -> some View {
    VStack(spacing: 1) {
      what().frame(width: 96, height: 92)
      Text(name).font(.look(17, .strong)).foregroundColor(words.color).lineLimit(1).minimumScaleFactor(0.7).accessibilityHidden(true)
      if !part.isEmpty { Text(part).font(.look(13.5, .medium)).foregroundColor(ink.say.color).lineLimit(1).minimumScaleFactor(0.8).accessibilityHidden(true) }
    }
  }

  private func face(_ says: String, _ ink: Ink, _ words: RGB) -> some View {
    Text(says).font(.look(16)).foregroundColor(words.color).lineLimit(1).minimumScaleFactor(0.6)
      .padding(.horizontal, 6)
      .frame(width: 96, height: 48)
      .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(ink.button.color))
      .overlay(RoundedRectangle(cornerRadius: 14, style: .continuous).stroke(ink.main.color, lineWidth: 1.5))
      .contentShape(Rectangle())
  }
}

/// What the effect of a player works on: everything that plays, or one of the other players.
struct EffectAim: View {
  @EnvironmentObject private var desk: StageDesk
  let track: Int
  let ink: Ink
  let words: RGB
  /// Little room: one word, and no arrow.
  var short = false

  var body: some View {
    let on = desk.dials.aim(track), says = on == 0 ? "Everything" : Seats.name(on - 1)
    Menu {
      Way(words: "Everything", on: on == 0) { set(0) }
      ForEach((0..<GlowStage.tracks).filter { $0 != track }, id: \.self) { t in Way(words: Seats.name(t), on: on == t + 1) { set(t + 1) } }
    } label: {
      Group {
        if short { Text(on == 0 ? "All" : ["Left", "Keys", "Right", "Fourth"][min(3, on - 1)]) } else { Label(says, systemImage: "arrow.right") }
      }
        .font(.look(15)).foregroundColor(words.color).lineLimit(1)
        .padding(.horizontal, short ? 10 : 14)
        .frame(height: 44)
        .background(Capsule().fill(ink.button.color))
        .contentShape(Rectangle())
    }
    .fixedSize()
    .accessibilityLabel("Works on")
    .accessibilityValue(says)
  }

  private func set(_ what: Int) { let t = track; desk.turn { $0.aim(t, at: what) } }
}

/// A row of steps, each as high as its value: a finger draws over them.
struct SynthSteps: View {
  let names: [String]
  let says: [String]
  let values: [Double]
  let ink: Ink
  let set: (Int, Double) -> Void

  var body: some View {
    GeometryReader { geo in
      Canvas { gc, size in
        let w = Double(size.width) / Double(values.count), h = Double(size.height)
        for (i, v) in values.enumerated() {
          let x = Double(i) * w + 1.5, top = h * (1 - v)
          gc.fill(Path(roundedRect: CGRect(x: x, y: 0, width: max(1, w - 3), height: h), cornerRadius: 4), with: .color(ink.button.color))
          gc.fill(Path(roundedRect: CGRect(x: x, y: min(top, h - 3), width: max(1, w - 3), height: max(3, h - top)), cornerRadius: 4), with: .color(ink.main.color))
        }
      }
      .contentShape(Rectangle())
      .gesture(DragGesture(minimumDistance: 0).onChanged { g in
        guard geo.size.width > 0, geo.size.height > 0 else { return }
        let i = min(values.count - 1, max(0, Int(g.location.x / geo.size.width * CGFloat(values.count))))
        set(i, min(1, max(0, 1 - Double(g.location.y / geo.size.height))))
      })
      .accessibilityRepresentation {
        HStack {
          ForEach(values.indices, id: \.self) { i in
            Slider(value: Binding(get: { values[i] }, set: { set(i, $0) })).accessibilityLabel(names[i]).accessibilityValue(says[i])
          }
        }
      }
    }
  }
}

extension Ink {
  /// A module's own.
  init(_ c: GlowInstrument.Colours) {
    let back = RGB(c.back), board = RGB(c.panel), words = RGB(c.ink), accent = RGB(c.accent)
    deep = board
    rest = accent.mix(back, 0.5)
    main = accent
    high = RGB(c.glow)
    hot = .white
    panel = back
    button = board
    say = words.mix(back, 0.25)
    faint = accent.mix(back, 0.75)
  }
}
