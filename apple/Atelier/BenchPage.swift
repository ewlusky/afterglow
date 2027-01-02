// ATELIER for the iPad – the bench on the screen: the bar with its setups and the four players, and the modules, each under
// a name that is its menu. What they are and where they stand: Bench.swift; how to add one: docs/bench.md.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit
import GlowCore

struct BenchPage: View {
  @EnvironmentObject private var desk: StageDesk
  let margin: Double
  @State private var screen = 0
  @Environment(\.accessibilityReduceMotion) private var calm

  var body: some View {
    GeometryReader { geo in
      let setup = desk.bench.now, l = BenchLayout(setup, folded: desk.folded, width: Double(geo.size.width) - 2 * margin, height: Double(geo.size.height))
      let at = min(screen, l.screens.count - 1)
      VStack(spacing: 8) {
        BenchBar(layout: l, screen: at, width: Double(geo.size.width) - 2 * margin) {
          desk.turnBench()
          screen = (at + 1) % l.screens.count
        }
        .frame(height: BenchLayout.bar)
        columns(l.screens[at], width: Double(geo.size.width) - 2 * margin)
        if setup.keys { BenchKeys(width: Double(geo.size.width) - 2 * margin).frame(height: l.keysHeight).padding(.top, BenchLayout.gap - 8) }
      }
      .padding(.horizontal, margin)
      .onChange(of: l.modules(on: at), initial: true) { _, now in desk.benchShown = Set(now) }
      .onChange(of: desk.bench.on) { _, _ in screen = 0 }
      .onChange(of: desk.benchSeek) { _, want in
        guard let m = want else { return }
        if let s = l.screen(of: m) { screen = s }
        desk.benchSeek = nil
      }
    }
    .padding(.top, 8)
    // (under a panel the bench is still where the player is)
    .onDisappear { if desk.page != .bench { desk.benchShown = [] } }
  }

  private func columns(_ all: [[BenchLayout.Cell]], width: Double) -> some View {
    let n = Double(all.count), wide = (width - BenchLayout.gap * (n - 1)) / n
    return HStack(alignment: .top, spacing: BenchLayout.gap) {
      ForEach(all, id: \.first?.index) { column in
        VStack(spacing: BenchLayout.gap) {
          ForEach(column, id: \.index) { c in
            // (a module that changes its place, or gives it to another, is another view: what a finger held on it is let go)
            BenchCard(cell: c, narrow: wide < 420).id(c.module)
              .frame(width: wide, height: c.height)
              .transition(calm || !c.behind && c.module != .sounds ? .opacity : .move(edge: .leading).combined(with: .opacity))
          }
        }
      }
    }
    .frame(maxHeight: .infinity, alignment: .top)
    .animation(calm ? nil : .easeOut(duration: 0.18), value: desk.folded)
  }
}

// MARK: the bar

private struct BenchBar: View {
  @EnvironmentObject private var desk: StageDesk
  let layout: BenchLayout
  let screen: Int
  let width: Double
  let turn: () -> Void
  private enum Naming { case copy, rename }
  @State private var naming: Naming?
  @State private var deleting = false
  @State private var name = ""

  var body: some View {
    HStack(spacing: 8) {
      setups
      Spacer(minLength: 0)
      BenchPlayers(step: width < 640 ? 48 : 62)
      Spacer(minLength: 0)
      if layout.screens.count > 1 { next }
      Button { desk.setBench { $0.locked.toggle() } } label: { Image(systemName: desk.bench.locked ? "lock.fill" : "lock.open").font(.system(size: 17, weight: .semibold)).frame(width: 20) }
        .buttonStyle(Chip(on: desk.bench.locked, wide: false))
        .accessibilityLabel("Lock the modules")
        .accessibilityValue(desk.bench.locked ? "locked" : "open")
    }
    .alert(naming == .rename ? "Rename this setup" : "Keep it as your own", isPresented: Binding(get: { naming != nil }, set: { if !$0 { naming = nil } })) {
      TextField("Its name", text: $name)
      Button("Keep") {
        let how = naming, n = name
        desk.setBench { if how == .rename { $0.rename(n) } else { $0.copy(as: n) } }
      }
      Button("Cancel", role: .cancel) {}
    }
    .confirmationDialog("Delete \(desk.bench.now.name)?", isPresented: $deleting, titleVisibility: .visible) {
      Button("Delete this setup", role: .destructive) { desk.setBench { $0.delete() } }
    } message: { Text("Its modules stay in the app. Your sounds and loops stay as they are.") }
  }

  private var setups: some View {
    let book = desk.bench
    return Menu {
      Section("Setups") { ForEach(book.all, id: \.id) { s in Way(words: s.name, on: s.id == book.on) { desk.setBench { $0.choose(s.id) } } } }
      if !book.locked {
        Section {
          Menu("Add a module") {
            ForEach(BenchModule.here.filter { !book.now.has($0) }, id: \.self) { m in
              Button("\(m.title): \(m.says)") {
                desk.setBench { $0.change { $0.add(m) } }
                desk.benchSeek = m
              }
            }
          }
          Way(words: "Keys along the foot", on: book.now.keys) { desk.setBench { $0.change { $0.keys.toggle() } } }
          Way(words: "Fold the sounds after one tap", on: book.quick) { desk.setBench { $0.quick.toggle() } }
        }
        Section {
          Button { ask(.copy, "") } label: { Label("Keep as your own", systemImage: "plus") }
          if book.isOwn {
            Button { ask(.rename, book.now.name) } label: { Label("Rename", systemImage: "pencil") }
            Button(role: .destructive) { deleting = true } label: { Label("Delete", systemImage: "trash") }
          } else if book.isChanged {
            Button { desk.setBench { $0.reset() } } label: { Label("Put it back as it came", systemImage: "arrow.uturn.backward") }
          }
        }
      }
    } label: {
      HStack(spacing: 7) {
        Image(systemName: "square.grid.2x2.fill").font(.system(size: 14, weight: .semibold))
        Text(book.now.name).lineLimit(1).minimumScaleFactor(0.7)
        Image(systemName: "chevron.down").font(.system(size: 11, weight: .bold))
      }
      .font(.look(16)).foregroundColor(Ink.cream.color)
      .padding(.horizontal, 12)
      .frame(height: 44)
      .background(CutPanel(cut: 9, round: 6).fill(Ink.raised.color))
    }
    .frame(maxWidth: 210, alignment: .leading)
    .accessibilityLabel("Setup")
    .accessibilityValue(book.now.name)
  }

  private func ask(_ what: Naming, _ was: String) {
    name = was
    naming = what
  }

  /// What is on the next screen, by the names of its modules.
  private var next: some View {
    let to = (screen + 1) % layout.screens.count, names = layout.modules(on: to).map { $0.title }.joined(separator: ", ")
    return Button(action: turn) {
      HStack(spacing: 6) {
        if width > 900 { Text(names).lineLimit(1) }
        Image(systemName: to == 0 ? "chevron.left" : "chevron.right").font(.system(size: 14, weight: .bold))
      }
    }
    .buttonStyle(Chip(size: 15, wide: false))
    .frame(maxWidth: 240, alignment: .trailing)
    .accessibilityLabel("More modules: \(names)")
  }
}

/// The four players with their loops round them, small: a tap brings one to the front, and what belongs to a player changes.
private struct BenchPlayers: View {
  @EnvironmentObject private var desk: StageDesk
  let step: Double

  var body: some View {
    ZStack {
      CutPanel(cut: 9, round: 6).fill(Ink.track(desk.front).panel.color)
        .overlay(CutPanel(cut: 9, round: 6).stroke(Ink.track(desk.front).main.color, lineWidth: 1.5))
        .frame(width: step - 6, height: 43)
        .offset(x: step * (Double(desk.front) - 1.5))
      RailHost(across: true, step: step, middle: 22, radius: 16)
      HStack(spacing: 0) {
        ForEach(0..<GlowStage.tracks, id: \.self) { t in
          Moving(moves: desk.moves) {
            Button { desk.step(to: t) } label: { Color.clear.frame(width: step, height: 44).contentShape(Rectangle()) }
              .buttonStyle(Pressed())
              .accessibilityLabel("\(desk.names[t]), \(Seats.name(t)), \(desk.states[t])")
              .accessibilityAddTraits(desk.front == t ? [.isButton, .isSelected] : .isButton)
          }
        }
      }
    }
    .frame(width: 4 * step, height: 44)
    .animation(.easeOut(duration: 0.15), value: desk.front)
  }
}

private struct BenchKeys: View {
  let width: Double
  var body: some View {
    VStack(spacing: 0) {
      SeatLabel(seat: .keys, width: width)
      KeySeat(width: width)
    }
  }
}

// MARK: a module

/// A panel of the console: small round corners, and one cut off.
struct CutPanel: Shape {
  var cut: CGFloat = 16
  var round: CGFloat = 8
  func path(in r: CGRect) -> Path {
    let c = min(cut, min(r.width, r.height) / 2), q = min(round, min(r.width, r.height) / 2)
    var p = Path()
    p.move(to: CGPoint(x: r.minX + q, y: r.minY))
    p.addLine(to: CGPoint(x: r.maxX - q, y: r.minY))
    p.addQuadCurve(to: CGPoint(x: r.maxX, y: r.minY + q), control: CGPoint(x: r.maxX, y: r.minY))
    p.addLine(to: CGPoint(x: r.maxX, y: r.maxY - c))
    p.addLine(to: CGPoint(x: r.maxX - c, y: r.maxY))
    p.addLine(to: CGPoint(x: r.minX + q, y: r.maxY))
    p.addQuadCurve(to: CGPoint(x: r.minX, y: r.maxY - q), control: CGPoint(x: r.minX, y: r.maxY))
    p.addLine(to: CGPoint(x: r.minX, y: r.minY + q))
    p.addQuadCurve(to: CGPoint(x: r.minX + q, y: r.minY), control: CGPoint(x: r.minX, y: r.minY))
    p.closeSubpath()
    return p
  }
}

private struct BenchCard: View {
  @EnvironmentObject private var desk: StageDesk
  let cell: BenchLayout.Cell
  let narrow: Bool

  /// The player it is about; nil: all of them.
  private var player: Int? { cell.module.isPlayers ? desk.front : cell.module == .leftPad ? 0 : cell.module == .rightPad ? 2 : nil }

  var body: some View {
    let ink = player.map { Ink.track($0) }, ground = ink.map { Ink.board.mix($0.panel, 0.6) } ?? Ink.board
    BenchContent(cell: cell, narrow: narrow) { BenchHeader(cell: cell, player: player) }
      .padding(.horizontal, 12)
      .padding(.bottom, 8)
      .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
      .background(CutPanel().fill(ground.color))
      .clipShape(CutPanel())
      .overlay(CutPanel().stroke((ink.map { $0.rest.mix(Ink.edge, 0.35) } ?? Ink.edge).color, lineWidth: 1.2).allowsHitTesting(false))
  }
}

/// A module's name, which is its menu; whose it is; how it looks; and what else it has up there.
private struct BenchHeader: View {
  @EnvironmentObject private var desk: StageDesk
  let cell: BenchLayout.Cell
  let player: Int?

  var body: some View {
    HStack(spacing: 6) {
      if cell.behind {
        Button { desk.openSounds() } label: { Image(systemName: "sidebar.left").font(.system(size: 17, weight: .semibold)).foregroundColor(Ink.cream.color).frame(width: 40, height: 44) }
          .buttonStyle(Dims())
          .accessibilityLabel("Bring the sounds back")
      }
      if desk.bench.locked { title } else {
        Menu { menu } label: { title }.accessibilityHint("Puts another module here, or moves this one")
      }
      Spacer(minLength: 0)
      if !desk.bench.locked, cell.module.faces.count > 1 { brush }
      if cell.module == .sounds, desk.bench.now.behind != nil {
        Button { desk.fold(true) } label: { Image(systemName: "chevron.left").font(.system(size: 16, weight: .bold)).foregroundColor(Ink.cream.color).frame(width: 40, height: 44) }
          .buttonStyle(Dims())
          .accessibilityLabel("Fold the sounds away")
      }
      if cell.module == .chords { HalfSwitch(words: "Chords", what: .chords) }
      if cell.module == .arp { HalfSwitch(words: "Arp", what: .arp) }
    }
    .frame(height: BenchLayout.name)
  }

  private var title: some View {
    VStack(alignment: .leading, spacing: 0) {
      HStack(spacing: 5) {
        Text(cell.module.title).font(.look(18, .title)).foregroundColor(Ink.cream.color)
        if !desk.bench.locked { Image(systemName: "chevron.down").font(.system(size: 10, weight: .bold)).foregroundColor(Ink.dim.color) }
      }
      Text(player.map { desk.names[$0] } ?? "everyone").font(.look(13, .medium)).foregroundColor((player.map { Ink.track($0).high } ?? Ink.dim).color)
    }
    .lineLimit(1)
    .minimumScaleFactor(0.75)
    .frame(height: 44)
    .contentShape(Rectangle())
    .accessibilityElement(children: .combine)
  }

  @ViewBuilder private var menu: some View {
    let s = desk.bench.now, i = cell.index
    Section("Put here") {
      ForEach(BenchModule.here.filter { $0 != cell.module && !(cell.behind && s.has($0)) }, id: \.self) { m in
        Button("\(m.title): \(m.says)") { change { if cell.behind { $0.setBehind(m) } else { $0.put(m, at: i) } } }
      }
    }
    if !cell.behind {
      Section {
        if i > 0 { Button { change { $0.move(i, by: -1) } } label: { Label("Move it back", systemImage: "arrow.left") } }
        if i < s.slots.count - 1 { Button { change { $0.move(i, by: 1) } } label: { Label("Move it on", systemImage: "arrow.right") } }
        Way(words: "A column to itself", on: s.slots.indices.contains(i) && s.slots[i].alone) { change { $0.alone(!$0.slots[i].alone, at: i) } }
        if s.slots.count > 1 { Button(role: .destructive) { change { $0.remove(at: i) } } label: { Label("Take it away", systemImage: "minus.circle") } }
      }
    }
  }

  private var brush: some View {
    Menu {
      Section("How it looks and plays") {
        ForEach(cell.module.faces, id: \.self) { f in
          Way(words: f.title, on: f == cell.face) { change { if cell.behind { $0.setBehind(cell.module, f) } else { $0.look(f, at: cell.index) } } }
        }
      }
    } label: { Image(systemName: "paintbrush.pointed").font(.system(size: 16, weight: .semibold)).foregroundColor(Ink.quiet.color).frame(width: 40, height: 44).contentShape(Rectangle()) }
      .accessibilityLabel("How \(cell.module.title) looks")
      .accessibilityValue(cell.face.title)
  }

  private func change(_ how: @escaping (inout BenchSetup) -> Void) { desk.setBench { $0.change(how) } }
}

/// What stands in a module, under its header.
private struct BenchContent<Header: View>: View {
  @EnvironmentObject private var desk: StageDesk
  let cell: BenchLayout.Cell
  let narrow: Bool
  @ViewBuilder let header: () -> Header

  var body: some View {
    let kit = desk.strip(desk.front)?.kit ?? false
    switch cell.module {
    case .chords where !kit: ChordHalf(beside: false, settings: cell.face == .settings, tight: narrow, title: header)
    case .arp where !kit: ArpHalf(steps: cell.face == .steps, title: header)
    default:
      VStack(spacing: 4) {
        header()
        rest
      }
    }
  }

  @ViewBuilder private var rest: some View {
    switch cell.module {
    case .chords, .arp: HandNote.drums(Ink.track(desk.front), other: "Pick another player at the top.") { desk.openSounds() }
    case .sounds: SoundsPanel(module: true, done: { desk.fold(true) }).environment(\.soundRows, cell.face == .names)
    case .shape: BenchShape(field: cell.face == .field)
    case .synth: BenchSynth()
    case .drums: BenchDrums()
    case .effects: if cell.face == .fields { EffectCards(module: true) } else { BenchEffects() }
    case .loops: LoopsPage(margin: 0)
    case .mixer: BenchMixer()
    case .leftPad: BenchPad(seat: .left)
    case .rightPad: BenchPad(seat: .right)
    }
  }
}

extension BenchModule {
  /// The ones to choose from: a synth's knobs only where a synth is built in.
  static var here: [BenchModule] { allCases.filter { $0 != .synth || !GlowLibrary.instruments.isEmpty } }
}

// MARK: what only the bench has

/// The sound's three knobs, or two of them as a field with what they do to the sound behind the finger, and the third under it.
private struct BenchShape: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let field: Bool
  @State private var answer: SoundPictures.Answer?
  @State private var touched = false

  private struct Of: Equatable {
    var key: SoundKey
    var knobs: [Double]
  }

  var body: some View {
    let t = desk.front, ink = Ink.track(t), k = desk.dials.tracks[t].knobs, of = Of(key: desk.key(t), knobs: k)
    // (a finger that holds a knob while the player goes to its other sound turns nothing more: that sound's is its own)
    let up = desk.strip(t)?.second ?? false
    VStack(spacing: 4) {
      SoundTitle()
      if field {
        FieldHost(dial: EffectDial(kind: -1, x: k[0], y: k[1]), answer: answer, on: touched, ink: ink) { at in
          touched = at != nil
          if let p = at {
            desk.turnTrack {
              $0.knobs[0] = p.x
              $0.knobs[1] = p.y
            }
          }
        }
        .id(up)
        // (light of a size that its picture has room for)
        .frame(maxWidth: 480, maxHeight: 480)
        .clipShape(RoundedRectangle(cornerRadius: 12, style: .continuous))
        .overlay(alignment: .bottomTrailing) { axis("arrow.right", 0) }
        .overlay(alignment: .topLeading) { axis("arrow.up", 1) }
        .accessibilityLabel("\(label(0)) across, \(label(1)) up")
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        HStack(spacing: 10) {
          Text(label(2)).font(.look(15.5)).foregroundColor(Ink.cream.color).lineLimit(1)
          DotFader(label: label(2), value: k[2], ink: ink, reset: 0.5) { v in desk.turnTrack { $0.knobs[2] = v } }.id(up)
        }
        .frame(height: 44)
      } else {
        HStack(spacing: 2) {
          ForEach(0..<3, id: \.self) { i in
            DotKnob(label: label(i), value: k[i], ink: ink, reset: 0.5) { v in desk.turnTrack { $0.knobs[i] = v } }.id(up).frame(maxWidth: .infinity)
          }
        }
        .frame(maxHeight: .infinity)
      }
    }
    .onChange(of: of, initial: true) { old, new in
      guard field else { return }
      if old.key != new.key { answer = nil }
      desk.pictures.follow(new.key, mine: desk.mineOn(desk.front), from: [0.5, 0.5, 0.5], to: new.knobs) { got in
        if desk.key(desk.front) == new.key, let got = got { answer = got }
      }
    }
  }

  private func axis(_ icon: String, _ i: Int) -> some View {
    Label(label(i), systemImage: icon).font(.look(14, .medium)).foregroundColor(Ink.quiet.color).padding(9).allowsHitTesting(false).accessibilityHidden(true)
  }

  private func label(_ i: Int) -> String {
    guard let engine = model.engine, let s = desk.strip(desk.front) else { return "" }
    return Said.name(engine.macroName(s.sound, i))
  }
}

/// The four effects in a row each: which, its two knobs, and whether it is on.
private struct BenchEffects: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk

  var body: some View {
    if let engine = model.engine { VStack(spacing: 6) { ForEach(0..<Dials.cards, id: \.self) { i in row(i, engine).frame(maxHeight: .infinity) } } }
  }

  private func row(_ i: Int, _ engine: GlowEngine) -> some View {
    let s = desk.dials.slots[i], ink = Ink.effect(s.kind), name = Said.name(Effects.name(s.kind, engine))
    return HStack(spacing: 8) {
      Menu {
        ForEach(0..<Effects.count, id: \.self) { k in Way(words: "\(Said.name(Effects.name(k, engine))): \(Effects.says(k).lowercased())", on: s.kind == k) { desk.change(card: i, to: k) } }
      } label: {
        HStack(spacing: 7) {
          Circle().fill((s.stays ? ink.main : ink.rest).color).frame(width: 10, height: 10)
          Text(name).font(.look(15.5)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.65)
          Spacer(minLength: 0)
        }
        .frame(width: 104, height: 44)
        .contentShape(Rectangle())
      }
      .accessibilityLabel("\(name). Another effect here")
      knob(i, 0, s.x, ink, engine) { v in desk.turn { $0.slots[i].x = v } }
      knob(i, 1, s.y, ink, engine) { v in desk.turn { $0.slots[i].y = v } }
      Button { desk.leave(card: i, on: !s.stays) } label: { Text(s.stays ? "On" : "Off") }
        .buttonStyle(Chip(on: s.stays, fill: ink.button, lit: ink.high, size: 15, wide: false))
        .frame(width: 52)
        .accessibilityLabel(name)
        .accessibilityValue(s.stays ? "on" : "off")
    }
  }

  private func knob(_ i: Int, _ k: Int, _ v: Double, _ ink: Ink, _ engine: GlowEngine, _ set: @escaping (Double) -> Void) -> some View {
    let word = Said.name(Effects.knob(desk.dials.slots[i].kind, k, engine))
    return DotFader(label: word, value: v, ink: ink, steps: 8, set: set)
      .frame(minHeight: 44, maxHeight: 56)            // (its word stands by it, however high the row is)
      .overlay(alignment: .bottom) { Foot(word: word, at: v) }
  }
}

/// What a fader turns, at its foot: its drawing, or its name where there is none. The readout says the rest.
private struct Foot: View {
  let word: String
  let at: Double
  var body: some View {
    Group {
      if let plot = TracePlot.known(word) { TraceSign(plot: plot, at: at, ink: Ink.quiet).frame(width: 34, height: 15) }
      else { Text(word).font(.look(11.5, .medium)).foregroundColor(Ink.dim.color).lineLimit(1).minimumScaleFactor(0.7) }
    }
    .allowsHitTesting(false)
    .accessibilityHidden(true)
  }
}

/// How loud each player is, and whether it is heard.
private struct BenchMixer: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk

  var body: some View { VStack(spacing: 4) { ForEach(0..<GlowStage.tracks, id: \.self) { t in row(t).frame(maxHeight: .infinity) } } }

  private func row(_ t: Int) -> some View {
    let s = desk.strip(t), muted = s?.muted ?? false, ink = Ink.track(t)
    return HStack(spacing: 8) {
      Button { desk.step(to: t) } label: {
        Text(desk.names[t]).font(.look(15.5)).foregroundColor((desk.front == t ? ink.high : Ink.quiet).color).lineLimit(1).minimumScaleFactor(0.65).frame(width: 96, height: 44, alignment: .leading).contentShape(Rectangle())
      }
      .buttonStyle(Dims())
      .accessibilityAddTraits(desk.front == t ? .isSelected : [])
      Moving(moves: desk.moves) { DotFader(label: "How loud \(desk.names[t]) is", value: Double(s?.level ?? 0.8), ink: ink, reset: Double(GlowStage.start[t]), live: desk.meter(t), rests: !desk.sounds, quiet: muted) { model.setLevel($0, track: t) }.id(s?.second ?? false) }
        .frame(minHeight: 44)
      Button { model.setMuted(!muted, track: t) } label: { Text(muted ? "Muted" : "Mute") }
        .buttonStyle(Chip(on: muted, size: 14.5, wide: false, padding: 8))
        .frame(width: 64)
        .accessibilityAddTraits(muted ? .isSelected : [])
    }
  }
}

/// The Drums generator (ADR-001 Slice 1b): the groove's style, four faders, swing, vary and pads, and writing it as a
/// loop of the front player's kit track.
private struct BenchDrums: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  @State private var drums = HubDrums()
  @State private var held = false
  @State private var status = ""
  private static let groups = ["KICK", "SNARE", "HATS", "PERC"]

  var body: some View {
    // (the drummer plays the player's first sound, whichever is up)
    let t = desk.front, ink = Ink.track(t), sound = model.engine.map { Int($0.get(GS_SOUND, t)) } ?? 0, kit = model.engine?.soundIsKit(sound) ?? false
    let p = model.picture, busy = p.recording >= 0
    let bars = GenLength.bars(firstBars: p.firstBars, phrase: HubDrums.phraseBars)
    VStack(spacing: 5) {
      HStack(spacing: 8) {
        Menu {
          ForEach(0..<max(1, model.engine?.grooveStyleCount ?? 1), id: \.self) { s in
            Way(words: styleName(s), on: drums.style == s) { change { $0.style = s } }
          }
        } label: {
          HStack(spacing: 6) {
            Text(styleName(drums.style)).font(.look(15.5)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.7)
            Spacer(minLength: 0)
            Image(systemName: "chevron.down").font(.system(size: 10, weight: .bold)).foregroundColor(Ink.dim.color)
          }
          .frame(height: 44)
          .contentShape(Rectangle())
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .disabled(!kit || busy)
        Button {
          if p.grooveOn { model.stopGroove() } else { model.startGroove(track: t) }
        } label: { Text(p.grooveOn ? "Stop" : "Try") }
          .buttonStyle(Chip(on: p.grooveOn, fill: ink.button, lit: ink.high, size: 15, wide: false))
          .frame(width: 74)
          .disabled(busy || !kit && !p.grooveOn)
      }
      // (with room to spare the four stand up, as a mixer's do)
      GeometryReader { geo in
        let up = geo.size.height >= 130
        HStack(spacing: 2) {
          ForEach(0..<HubDrums.groups, id: \.self) { g in
            fader(Self.groups[g], drums.density[g], ink, up: up) { v in change { $0.density[g] = v } }
          }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
      }
      .frame(minHeight: 44)
      HStack(spacing: 2) {
        fader("SWING", drums.swing, ink) { v in change { $0.swing = v } }
        fader("VARY", drums.vary, ink) { v in change { $0.vary = v } }
      }
      .frame(height: 58)
      lanes(sound: sound, ink: ink, kit: kit, busy: busy)
      HStack(spacing: 8) {
        Text("Fill")
          .font(.look(15.5))
          .foregroundColor((held || p.grooveFill ? ink.high : Ink.cream).color)
          .frame(maxWidth: .infinity, minHeight: 44)
          .background((held || p.grooveFill ? ink.button : Ink.raised).color)
          .clipShape(RoundedRectangle(cornerRadius: 14, style: .continuous))
          .contentShape(Rectangle())
          .gesture(DragGesture(minimumDistance: 0)
            .onChanged { _ in
              if !held, !busy, kit { held = true; model.grooveFill(true) }
            }
            .onEnded { _ in
              if held { held = false; model.grooveFill(false) }
            })
          .opacity(!kit || busy ? 0.42 : 1)
          .allowsHitTesting(kit && !busy)
          .accessibilityLabel("Fill while held")
        Button {
          let slot = model.writeGroove(track: t, bars: bars)
          status = slot.map { "Written to slot \($0 + 1) · \(bars) bar\(bars == 1 ? "" : "s")" } ?? "Not written"
        } label: { Text("Write") }
          .buttonStyle(Chip(on: false, fill: ink.button, lit: ink.high, size: 15, wide: true))
          .frame(maxWidth: .infinity)
          .disabled(!kit || busy)
          .accessibilityLabel("Write the groove as a loop of \(bars) bars")
      }
      .frame(height: 44)
      Text(line(kit: kit, picture: p, bars: bars))
        .font(.look(12.5, .medium))
        .foregroundColor(Ink.quiet.color)
        .lineLimit(1)
        .minimumScaleFactor(0.75)
        .frame(maxWidth: .infinity, alignment: .leading)
    }
    .onAppear { load() }
    .onChange(of: desk.front) { _, _ in
      if model.picture.grooveOn { model.stopGroove() }
      status = ""
      load()
    }
    .onChange(of: model.picture.saidCode) { _, code in
      if [26, 24, 14, 19].contains(code) { status = model.picture.said }
    }
  }

  /// `up`: it stands, with its word under it; else it lies, and its word is at its foot.
  private func fader(_ word: String, _ value: Double, _ ink: Ink, up: Bool = false, _ set: @escaping (Double) -> Void) -> some View {
    DotFader(label: word, value: value, ink: ink, upright: up, steps: 9, set: set)
      .padding(.bottom, up ? 18 : 0)
      .frame(minHeight: 44, maxHeight: up ? 260 : 56)
      .overlay(alignment: .bottom) { Foot(word: word, at: value) }
  }

  @ViewBuilder private func lanes(sound: Int, ink: Ink, kit: Bool, busy: Bool) -> some View {
    let names = (0..<HubDrums.pads).map { model.engine?.kitPadName(sound, pad: $0) ?? "PAD \($0 + 1)" }
    LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 3), count: 8), spacing: 3) {
      ForEach(0..<HubDrums.pads, id: \.self) { pad in
        let on = drums.lanes >> UInt32(pad) & 1 != 0
        Button {
          change { $0.lanes ^= UInt32(1) << UInt32(pad) }
        } label: {
          Text(names[pad])
            .font(.look(10, .medium))
            .foregroundColor((on ? Ink.cream : Ink.dim).color)
            .lineLimit(1)
            .minimumScaleFactor(0.5)
            .frame(maxWidth: .infinity, minHeight: 24)
            .background((on ? ink.button : Ink.raised).color)
            .clipShape(RoundedRectangle(cornerRadius: 5, style: .continuous))
        }
        .buttonStyle(Pressed())
        .disabled(!kit || busy)
        .opacity(kit ? 1 : 0.42)
        .accessibilityLabel("\(names[pad]) in the groove")
        .accessibilityValue(on ? "on" : "off")
      }
    }
  }

  private func styleName(_ s: Int) -> String { model.engine?.grooveStyleName(s) ?? "" }

  private func load() {
    var d = model.groove() ?? HubDrums()
    d.track = desk.front
    drums = d
  }

  private func change(_ how: (inout HubDrums) -> Void) {
    var d = drums
    how(&d)
    drums = d
    model.setGroove(d)
  }

  private func line(kit: Bool, picture: GlowStage.Picture, bars: Int) -> String {
    if !kit { return "Pick a kit player at the top." }
    if picture.recording >= 0 { return "Not while a loop is being recorded." }
    if !status.isEmpty { return status }
    return "Writes the groove from its first bar as a loop of \(bars) bars."
  }
}

/// A pad to play on the glass, as large as a square fits.
private struct BenchPad: View {
  let seat: GlowStage.Seat
  var body: some View {
    GeometryReader { geo in
      let side = max(100, min(geo.size.width, geo.size.height - StageLayout.label))
      VStack(spacing: 0) {
        SeatLabel(seat: seat, width: Double(side), named: false)
        PadSeat(seat: seat).frame(width: side, height: side)
      }
      .frame(width: side)
      .frame(maxWidth: .infinity, maxHeight: .infinity)
    }
  }
}
