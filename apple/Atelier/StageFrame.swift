// ATELIER for the iPad – what stays on every page: the pages' names, the line that says what to do, the key and the speed
// at the top; the four players beside a page that is one player's; and what makes a loop, near the hands.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import UniformTypeIdentifiers
import GlowKit

struct StageFrame: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var takes: Takes
  @StateObject private var desk = StageDesk()
  @StateObject private var songs = Songs()
  @Environment(\.scenePhase) private var phase

  var body: some View {
    GeometryReader { geo in
      let l = StageLayout(width: Double(geo.size.width), height: Double(geo.size.height), touched: touched)
      VStack(spacing: 0) {
        HeaderBar(layout: l).padding(.horizontal, l.margin)
        page(l).frame(maxWidth: .infinity, maxHeight: .infinity)
        FooterBar(layout: l).frame(height: StageLayout.foot).padding(.horizontal, l.margin)
      }
    }
    // (on the bench what is typed in its list of sounds moves nothing)
    .ignoresSafeArea(desk.page == .bench ? .keyboard : [], edges: .bottom)
    .background(Ink.table.color.ignoresSafeArea())
    .environmentObject(desk)
    .environmentObject(desk.pictures)
    .environmentObject(songs)
    // (the readout at the top says what stands beside a control elsewhere)
    .environment(\.fewWords, true)
    .environment(\.touchedControl, { [weak desk] name, at, says in desk?.tell(touched: name, at, says) })
    .dynamicTypeSize(...DynamicTypeSize.xLarge)
    .sheet(item: $takes.made) { TakenSheet(made: $0) }
    // (the files a pack of a person's own is picked from. Here, not in the list of sounds: whatever asks for them, on any
    // page, sets desk.addingPack or calls desk.addPack())
    .fileImporter(isPresented: $desk.addingPack, allowedContentTypes: [UTType.zip], allowsMultipleSelection: true) { result in if case .success(let urls) = result { model.add(urls) } }
    .overlay { if !desk.ready { Starting(words: model.status) } }
    .onAppear { desk.follow(model) }
    .onChange(of: desk.ready, initial: true) { _, ready in if ready { songs.follow(desk) } }
    .onChange(of: phase) { _, now in if now != .active { desk.rest() } }
  }

  /// A seat has to be played on the glass.
  private var touched: Bool { model.picture.strips.prefix(3).contains { $0.instruments.isEmpty } }

  @ViewBuilder private func page(_ l: StageLayout) -> some View {
    if let panel = desk.panel {
      PanelFrame(layout: l, players: panel.isPlayers) {
        switch panel {
        case .sounds: SoundsPanel()
        case .layouts(let seat): LayoutsPanel(seat: seat)
        case .song: SongPanel(mix: l.width < 900)
        case .songs: SongsPanel()
        case .instruments: InstrumentsPanel()
        case .steer(let place): SteerPanel(place: place)
        }
      }
    } else {
      switch desk.page {
      case .stage: StagePageView(layout: l)
      case .hub: HubPage(layout: l).modifier(Arrives())
      case .bench: BenchPage(margin: l.margin).modifier(Arrives())
      case .sound: PanelFrame(layout: l, players: true) { SoundPage().modifier(Arrives()) }
      case .chords: PanelFrame(layout: l, players: true) { ChordsPage().modifier(Arrives()) }
      case .effects: EffectsPage(wide: l.wide, margin: l.margin).modifier(Arrives())
      case .loops: LoopsPage(margin: l.margin).modifier(Arrives())
      case .wires: WiringPage().modifier(Arrives())
      }
    }
  }
}

/// While the sound starts: the app's mark at rest.
private struct Starting: View {
  let words: String
  var body: some View {
    VStack(spacing: 18) {
      HStack(spacing: 14) { ForEach(0..<4, id: \.self) { t in Circle().fill(Ink.track(t).main.color).frame(width: 14, height: 14) } }
      Text(words).font(.look(17)).foregroundColor(Ink.quiet.color).multilineTextAlignment(.center)
    }
    .frame(maxWidth: .infinity, maxHeight: .infinity)
    .background(Ink.table.color.ignoresSafeArea())
  }
}

// MARK: the top

struct HeaderBar: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  @EnvironmentObject private var songs: Songs
  @EnvironmentObject private var takes: Takes
  let layout: StageLayout

  var body: some View {
    VStack(spacing: 0) {
      HStack(spacing: 0) {
        HStack(spacing: 0) { ForEach(StagePage.allCases, id: \.self) { p in tab(p) } }.frame(maxWidth: .infinity, alignment: .leading)
        if !layout.lineBelow { Readout().frame(width: layout.readout, height: 44).padding(.horizontal, 12) }
        buttons.frame(maxWidth: layout.lineBelow ? nil : .infinity, alignment: .trailing)
      }
      .frame(height: StageLayout.header)
      if layout.lineBelow { Readout().frame(width: layout.readout, height: 39).frame(maxWidth: .infinity).frame(height: 44, alignment: .bottom) }
    }
  }

  private func tab(_ p: StagePage) -> some View {
    let on = desk.page == p
    return Button {
      desk.stopShowing()
      desk.panel = nil
      desk.page = p
    } label: {
      SignView(p.sign, size: 26, still: (on ? Ink.cream : Ink.dim).color, moves: (on ? Ink.track(desk.front).high : Ink.dim).color)
        .accessibilityHidden(true)
        .overlay(alignment: .bottom) { Capsule().fill(on ? Ink.cream.color : Color.clear).frame(height: 3).offset(y: 8) }
        .frame(width: StageLayout.tab, height: 44)
    }
    .buttonStyle(Dims())
    .accessibilityLabel(p.title)
    .accessibilityAddTraits(on ? [.isButton, .isSelected] : .isButton)
  }

  private var buttons: some View {
    HStack(spacing: 8) {
      Button { flip(.song) } label: {
        let on = desk.panel == .song || desk.panel == .songs
        HStack(alignment: .firstTextBaseline, spacing: 8) {
          // (a long name is cut: what stands beside it is played by)
          if layout.width >= 1300 { Text(short(songs.name)).font(.look(15, .medium)).foregroundColor((on ? Ink.onLight : Ink.quiet).color) }
          Text(desk.keyWords()).font(.look(16.5)).foregroundColor((on ? Ink.onLight : Ink.cream).color)
          if layout.width >= 740 { Text("\(Int(desk.dials.tempo.rounded())) bpm").font(.look(15, .medium)).foregroundColor((on ? Ink.onLight : Ink.quiet).color) }
        }
        .lineLimit(1)
        .minimumScaleFactor(0.7)
      }
      .buttonStyle(Chip(on: desk.panel == .song || desk.panel == .songs, wide: false, padding: 14))
      .layoutPriority(-1)
      .accessibilityLabel("Key and speed: \(desk.keyWords()), \(Int(desk.dials.tempo.rounded())) beats a minute")
      .accessibilityHint("Your songs are here too. \(songs.name) is open.")
      SteerHolds(short: layout.width < 1160)
      if takes.going { TakeButton() }
      if !takes.going || layout.width >= 1160 { ClickMenu() }
      Button { flip(.instruments) } label: {
        let on = desk.panel == .instruments
        SignView(.keys, size: 23, still: (on ? Ink.onLight : Ink.cream).color, moves: (on ? Ink.onLight : Ink.cream).color).accessibilityHidden(true)
      }
      .buttonStyle(Chip(on: desk.panel == .instruments, wide: false))
      .accessibilityLabel("Instruments")
      .accessibilityValue(model.sources.isEmpty ? "none connected" : "\(model.sources.count) connected")
    }
  }

  private func short(_ name: String) -> String { name.count > 16 ? String(name.prefix(15)) + "…" : name }

  private func flip(_ p: StagePanel) {
    desk.stopShowing()
    desk.panel = desk.panel == p ? nil : p
  }
}

/// When the click is heard.
struct ClickMenu: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  /// The engine's numbers (GS_CLICK), in the order a person thinks of them.
  private static let ways: [(mode: Int, words: String)] = [(2, "Count me in, then stay quiet"), (0, "Click while I record"), (1, "Click all the time"), (3, "No click, start at once")]

  var body: some View {
    Menu {
      ForEach(ClickMenu.ways.indices, id: \.self) { i in
        let w = ClickMenu.ways[i]
        Button { model.setClick(w.mode) } label: { if desk.dials.click == w.mode { Label(w.words, systemImage: "checkmark") } else { Text(w.words) } }
      }
    } label: {
      let c = (desk.dials.click == 3 ? Ink.dim : Ink.cream).color
      SignView(.metro, size: 24, still: c, moves: c).accessibilityHidden(true)
        .frame(width: 44, height: 44)
        .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Ink.raised.color))
    }
    .accessibilityLabel("Click")
    .accessibilityValue(ClickMenu.ways.first { $0.mode == desk.dials.click }?.words ?? "")
  }
}

/// The readout at the top of every page (Look/TraceViews.swift): the control that is turned, or what a player has to know, or else
/// whose sound is in front.
struct Readout: View {
  @EnvironmentObject private var desk: StageDesk
  var body: some View { ReadoutNow(moves: desk.moves) }
}

private struct ReadoutNow: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  @ObservedObject var moves: StageMoves

  var body: some View {
    let t = desk.front
    HStack(spacing: 8) {
      TraceBar(shows: shows, ink: Ink.track(t), loud: { [weak model] in Double(model?.live.now.peaks.max() ?? 0) }, beat: { [weak model] in model?.picture.playing ?? false ? model?.live.now.beat ?? 0 : 0 },
               still: !moves.sounds && !model.picture.playing && moves.told == nil)
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(words)
      if moves.told == nil, let o = moves.offer { OfferButton(offer: o) { desk.take(o) } }
    }
  }

  private var shows: TraceShows {
    if let t = moves.told { return .reads(t) }
    if let l = moves.news { return .says(l) }
    return .rests(name: desk.names[desk.front], seat: Seats.name(desk.front))
  }
  /// (who cannot see the drawing hears the whole line, with what the page is for)
  private var words: String {
    if let r = moves.told?.reading { return "\(r.name) \(r.value) \(r.unit)" }
    return [moves.line.big, moves.line.small].compactMap { $0 }.joined(separator: " ")
  }
}

// MARK: a page that is one player's

/// The panel and the player it is joined to, as one shape. The tab slides from one player to the next.
struct RailShape: Shape {
  /// Which player, also between two while it slides.
  var at: Double
  /// The players stand in a row over the panel; else in a column at its left.
  let across: Bool
  /// How much of the shape the players take: the column's width, or the row's height.
  let rail: CGFloat
  /// A player's own part of it.
  let step: CGFloat
  let tall: CGFloat
  static let round: CGFloat = 26

  var animatableData: Double {
    get { at }
    set { at = newValue }
  }

  func path(in r: CGRect) -> Path {
    var p = Path()
    let body = across ? CGRect(x: r.minX, y: r.minY + rail, width: r.width, height: r.height - rail) : CGRect(x: r.minX + rail, y: r.minY, width: r.width - rail, height: r.height)
    p.addRoundedRect(in: body, cornerSize: CGSize(width: RailShape.round, height: RailShape.round), style: .continuous)
    let from = CGFloat(at) * step
    let tab = across ? CGRect(x: r.minX + from, y: r.minY, width: tall, height: rail + 30) : CGRect(x: r.minX, y: r.minY + from, width: rail + 30, height: tall)
    p.addRoundedRect(in: tab, cornerSize: CGSize(width: 20, height: 20), style: .continuous)
    return p
  }
}

struct PanelFrame<Content: View>: View {
  @EnvironmentObject private var desk: StageDesk
  let layout: StageLayout
  /// It is one player's: the four of them stand beside it.
  let players: Bool
  @ViewBuilder let content: () -> Content

  var body: some View {
    let ink = Ink.track(desk.front)
    GeometryReader { geo in
      if !players {
        content()
          .frame(maxWidth: .infinity, maxHeight: .infinity)
          .background(RoundedRectangle(cornerRadius: RailShape.round, style: .continuous).fill(Ink.board.color))
          .padding(.horizontal, layout.margin)
      } else if layout.wide {
        let step = min(138, geo.size.height / 4), tall = step - 8
        HStack(spacing: 0) {
          Rail(across: false, step: step, tall: tall).frame(width: StageLayout.railWide)
          content().frame(maxWidth: .infinity, maxHeight: .infinity)
        }
        .background(RailShape(at: Double(desk.front), across: false, rail: StageLayout.railWide, step: step, tall: tall).fill(ink.panel.color))
        .padding(.leading, 8)
        .padding(.trailing, layout.margin)
      } else {
        let wide = geo.size.width - 2 * layout.margin, step = wide / 4
        VStack(spacing: 0) {
          Rail(across: true, step: step, tall: step).frame(height: StageLayout.railHigh)
          content().frame(maxWidth: .infinity, maxHeight: .infinity)
        }
        .background(RailShape(at: Double(desk.front), across: true, rail: StageLayout.railHigh, step: step, tall: step).fill(ink.panel.color))
        .padding(.horizontal, layout.margin)
      }
    }
    .padding(.top, 8)
    .animation(.easeOut(duration: 0.18), value: desk.front)
  }
}

/// The four players: their faces with their loops round them, their names, where they sit.
struct Rail: View {
  @EnvironmentObject private var desk: StageDesk
  let across: Bool
  let step: CGFloat
  let tall: CGFloat

  var body: some View {
    let high = across ? StageLayout.railHigh : tall, radius = max(20, min(37, (high - 46) / 2 - 3)), middle = radius + 9
    ZStack(alignment: .topLeading) {
      RailHost(across: across, step: Double(step), middle: middle, radius: radius)
      if across {
        HStack(spacing: 0) { ForEach(0..<GlowStage.tracks, id: \.self) { t in player(t, middle + radius + 5).frame(width: step, height: high) } }
      } else {
        VStack(spacing: step - tall) { ForEach(0..<GlowStage.tracks, id: \.self) { t in player(t, middle + radius + 5).frame(width: StageLayout.railWide, height: tall) } }
      }
    }
  }

  private func player(_ t: Int, _ top: CGFloat) -> some View {
    let on = desk.front == t
    return Moving(moves: desk.moves) { Button { desk.step(to: t) } label: {
      VStack(spacing: 0) {
        Spacer().frame(height: top)
        Text(desk.names[t]).font(.look(14.5)).foregroundColor((on ? Ink.cream : Ink.quiet).color).lineLimit(1).minimumScaleFactor(0.7)
        Spacer(minLength: 0)
      }
      .padding(.horizontal, 6)
      .frame(maxWidth: .infinity, maxHeight: .infinity)
      .contentShape(Rectangle())
    }
    .buttonStyle(Dims())
    .accessibilityLabel("\(desk.names[t]), \(Seats.name(t)), \(desk.states[t])")
    .accessibilityAddTraits(on ? [.isButton, .isSelected] : .isButton) }
  }
}

struct RailHost: UIViewRepresentable {
  @EnvironmentObject private var desk: StageDesk
  let across: Bool
  let step: Double
  let middle: Double
  let radius: Double

  func makeUIView(context: Context) -> RailSurface {
    let v = RailSurface()
    v.band = desk.band
    desk.shows(v)
    return v
  }

  func updateUIView(_ v: RailSurface, context: Context) {
    v.across = across
    v.step = step
    v.middle = middle
    v.radius = radius
    v.wake()
  }
}

// MARK: the foot

struct FooterBar: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let layout: StageLayout

  var body: some View {
    if layout.width < 700 {
      HStack(spacing: 0) {
        BarWords(live: model.live, width: layout.footWords)
        Spacer(minLength: 0)
        buttons
      }
    } else {
      sides
    }
  }

  private var sides: some View {
    ZStack {
      HStack {
        BarWords(live: model.live, width: layout.footWords)
        Spacer(minLength: 0)
        if let fader = layout.footMix {
          HStack(spacing: 14) {
            SignView(.loud, size: 22, still: Ink.quiet.color, moves: Ink.quiet.color).accessibilityHidden(true)
            DotFader(label: "The whole mix", value: desk.dials.volume, ink: .bone, reset: 0.8) { v in desk.turn { $0.volume = v } }.frame(width: fader, height: 44)
          }
        }
      }
      buttons
    }
  }

  /// Record in the middle: what it is about to the left of it, what is heard to the right.
  private var buttons: some View {
    let p = model.picture, t = desk.recordTrack, lays = p.recording >= 0, loops = p.playing || p.sets.contains { $0.bars.contains { $0 > 0 } }
    let side = CGFloat(layout.footSide)
    return HStack(alignment: .center, spacing: layout.footGap) {
      FootButton(sign: .undo, word: "Undo") { desk.undo() }
        .frame(width: side)
        .contextMenu {
          Button { desk.undo() } label: { Label("Undo", systemImage: "arrow.uturn.backward") }.disabled(!desk.canUndo)
          Button { model.redo() } label: { Label("Redo", systemImage: "arrow.uturn.forward") }.disabled(!p.canRedo)
        }
        // (while there is something to do again, a hold still tells)
        .disabled(!desk.canUndo && !p.canRedo)
        .opacity(desk.canUndo || !p.canRedo ? 1 : 0.42)
        .accessibilityHint("Takes back the last change to the loops, or calls the recording off")
        .accessibilityAction(named: "Redo") { model.redo() }
      FootButton(sign: .keep, word: "Keep that") { desk.keep() }
        .frame(width: side)
        .disabled(lays && t == desk.keepTrack)
        .accessibilityHint("Makes a loop of what was just played")
      Button { desk.record() } label: {
        RecordFace(state: face(lays), size: 50)
        .frame(width: layout.footRecord, height: 72)
        .contentShape(Rectangle())
      }
      .buttonStyle(Dims())
      .accessibilityLabel(lays ? "Loop it" : "Record \(Seats.the(t)), \(desk.name(t))")
      FootButton(sign: p.playing ? .stop : .play, word: p.playing ? "Stop" : "Play") { desk.transport() }
        .frame(width: side)
        .disabled(!loops)
      FootButton(icon: desk.shows ? "xmark" : "hand.draw", word: desk.shows ? "My turn" : "Show me") { desk.show() }
        .frame(width: side)
        .disabled(lays)
        .accessibilityHint("Plays \(desk.name(desk.front)) with a finger of its own, to show what it can do")
    }
  }

  private func face(_ lays: Bool) -> RecordFace.State {
    guard lays else { return .ready }
    let p = model.picture
    return p.strips[p.recording].loop.state == .armed ? .counts(desk.counting().count) : .records
  }
}

/// The bar the loops are in, and the longest loop's steps: where in the round it is.
private struct BarWords: View {
  @EnvironmentObject private var model: AtelierModel
  @ObservedObject var live: StageLive
  let width: Double
  /// (four bars' beats, a dot each, take 216)
  private var narrow: Bool { width < 218 }

  var body: some View {
    let p = model.picture, now = live.now, take = p.recording >= 0 && p.strips[p.recording].loop.state == .recording
    let bars = take ? p.strips[p.recording].loop.closesAt : p.strips.map { $0.loop.bars }.max() ?? 0
    let bar = max(1, now.bar)
    VStack(alignment: .leading, spacing: 9) {
      if !p.playing && p.recording < 0 {
        Text(p.sets.contains { $0.bars.contains { $0 > 0 } } ? "Stopped" : narrow ? " " : "Nothing recorded yet").font(.look(narrow ? 17 : 19)).foregroundColor(Ink.dim.color)
      } else {
        Text(now.countIn > 0 ? "\(now.countIn)" : bars > 1 ? "Bar \(bar) of \(bars)" : take ? "Bar \(bar)" : "1 bar").font(.look(narrow ? 19 : 24, .title).monospacedDigit()).foregroundColor(Ink.cream.color)
        dots(bars: max(bars, bar), bar: bar, beat: max(1, now.beat))
      }
    }
    .frame(width: width, alignment: .leading)
    .accessibilityElement(children: .combine)
  }

  private func dots(bars: Int, bar: Int, beat: Int) -> some View {
    // (four beats a bar while they fit, else a dot a bar, and of a very long loop as many dots as there is room for)
    let fine = bars * 4 <= (narrow ? 8 : 16), n = fine ? bars * 4 : min(bars, Int((width + 3) / 10.5))
    let at = fine ? (bar - 1) * 4 + beat - 1 : (bar - 1) * n / max(1, bars)
    return HStack(spacing: fine ? 5.5 : 3) {
      ForEach(0..<max(1, n), id: \.self) { i in
        Circle().fill((i == at ? RGB.white : i < at ? Ink.cream : Ink.raised.mix(Ink.dim, 0.3)).color).frame(width: fine && i % 4 == 0 ? 11 : 7.5, height: fine && i % 4 == 0 ? 11 : 7.5)
      }
    }
    .frame(height: 12)
  }
}
