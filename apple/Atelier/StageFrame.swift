// ATELIER for the iPad – what stays on every page: the pages' names, the line that says what to do, the key and the speed
// at the top; the four players beside a page that is one player's; and what makes a loop, near the hands.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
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
    .dynamicTypeSize(...DynamicTypeSize.xLarge)
    .sheet(item: $takes.made) { TakenSheet(made: $0) }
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
        case .settings: SettingsPanel()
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
        ForEach(StagePage.allCases, id: \.self) { p in tab(p) }
        if layout.lineBelow { Spacer(minLength: 8) } else { LineWords().padding(.horizontal, 16).frame(maxWidth: .infinity) }
        buttons
      }
      .frame(height: StageLayout.header)
      if layout.lineBelow { LineWords().frame(maxWidth: .infinity).frame(height: 44) }
    }
  }

  private func tab(_ p: StagePage) -> some View {
    let on = desk.page == p
    return Button {
      desk.stopShowing()
      desk.panel = nil
      desk.page = p
    } label: {
      // (the longest name is a sign where the tabs have little room, and the last one's, so that the line keeps its own)
      Group {
        if p == .hub, layout.width < 1100 {
          Image(systemName: "square.grid.2x2.fill").font(.system(size: 17, weight: .semibold))
        } else if p == .wires, layout.width < 1200 {
          Image(systemName: "cable.connector").font(.system(size: 17, weight: .semibold))
        } else {
          Text(p.title).font(.look(17, on ? .strong : .medium))
        }
      }
        .foregroundColor((on ? Ink.cream : Ink.dim).color)
        .lineLimit(1).fixedSize()
        .overlay(alignment: .bottom) { Capsule().fill(on ? Ink.cream.color : Color.clear).frame(height: 3).offset(y: 9) }
        .frame(height: 44)
        .padding(.trailing, layout.width < 640 ? 5 : layout.width < 760 ? 14 : layout.width < 1160 ? 20 : 26)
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
          if layout.width >= 1160 { Text(short(songs.name)).font(.look(15, .medium)).foregroundColor((on ? Ink.onLight : Ink.quiet).color) }
          Text(desk.keyWords()).font(.look(16.5)).foregroundColor((on ? Ink.onLight : Ink.cream).color)
          if layout.width >= 900 { Text("\(Int(desk.dials.tempo.rounded())) bpm").font(.look(15, .medium)).foregroundColor((on ? Ink.onLight : Ink.quiet).color) }
        }
        .lineLimit(1)
        .minimumScaleFactor(0.7)
      }
      .buttonStyle(Chip(on: desk.panel == .song || desk.panel == .songs, wide: false, padding: 14))
      // (on an iPad on its side it keeps its words, and the line beside it gives way)
      .fixedSize(horizontal: layout.width >= 1000 && layout.width < 1160, vertical: false)
      .layoutPriority(-1)
      .accessibilityLabel("Key and speed: \(desk.keyWords()), \(Int(desk.dials.tempo.rounded())) beats a minute")
      .accessibilityHint("Your songs are here too. \(songs.name) is open.")
      SteerHolds(short: layout.width < 1160)
      if takes.going { TakeButton() }
      // (upright it is behind the cog: the key keeps its name)
      if layout.width >= 1160 || !takes.going && layout.width >= 900 { ClickMenu() }
      Button { flip(.instruments) } label: {
        Image(systemName: "pianokeys").font(.system(size: 18, weight: .semibold)).frame(width: 20)
      }
      .buttonStyle(Chip(on: desk.panel == .instruments, wide: false))
      .accessibilityLabel("Instruments")
      .accessibilityValue(model.sources.isEmpty ? "none connected" : "\(model.sources.count) connected")
      Button { flip(.settings) } label: { Image(systemName: "gearshape.fill").font(.system(size: 18, weight: .semibold)).frame(width: 20) }
        .buttonStyle(Chip(on: desk.panel == .settings, wide: false))
        .accessibilityLabel("Settings")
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
  static let ways: [(mode: Int, words: String)] = [(2, "Count me in, then stay quiet"), (0, "Click while I record"), (1, "Click all the time"), (3, "No click, start at once")]

  var body: some View {
    Menu {
      ForEach(ClickMenu.ways.indices, id: \.self) { i in
        let w = ClickMenu.ways[i]
        Button { model.setClick(w.mode) } label: { if desk.dials.click == w.mode { Label(w.words, systemImage: "checkmark") } else { Text(w.words) } }
      }
    } label: {
      Image(systemName: desk.dials.click == 3 ? "metronome" : "metronome.fill").font(.system(size: 18, weight: .semibold))
        .foregroundColor((desk.dials.click == 3 ? Ink.dim : Ink.cream).color)
        .frame(width: 44, height: 44)
        .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Ink.raised.color))
    }
    .accessibilityLabel("Click")
    .accessibilityValue(ClickMenu.ways.first { $0.mode == desk.dials.click }?.words ?? "")
  }
}

/// The one plain line that says what to do now.
struct LineWords: View {
  @EnvironmentObject private var desk: StageDesk
  var body: some View {
    Moving(moves: desk.moves) {
      HStack(spacing: 14) {
        words
        if let o = desk.offer { OfferButton(offer: o) { desk.take(o) } }
      }
    }
  }

  private var words: some View {
    let l = desk.line
    return VStack(spacing: 1) {
      if let big = l.big { Text(big).font(.look(17)).foregroundColor((l.tone == .records ? Ink.redWord : Ink.cream).color).lineLimit(1).minimumScaleFactor(0.7) }
      Text(l.small).font(.look(l.big == nil ? 16.5 : 14, l.big == nil ? .strong : .medium)).foregroundColor((l.big == nil ? Ink.cream : Ink.quiet).color)
        .lineLimit(l.big == nil ? 2 : 1).minimumScaleFactor(0.7).multilineTextAlignment(.center)
    }
    .accessibilityElement(children: .combine)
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
        Text(Seats.name(t)).font(.look(13, .medium)).foregroundColor((on ? Ink.track(t).say : Ink.dim).color).lineLimit(1)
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
        if let mix = layout.footMix {
          HStack(spacing: 14) {
            if mix.named {
              Text("Whole mix").font(.look(15, .medium)).foregroundColor(Ink.quiet.color).fixedSize()
            } else {
              Image(systemName: "speaker.wave.2").font(.system(size: 15, weight: .medium)).foregroundColor(Ink.quiet.color).accessibilityHidden(true)
            }
            DotFader(label: "The whole mix", value: desk.dials.volume, ink: .bone, reset: 0.8) { v in desk.turn { $0.volume = v } }.frame(width: mix.fader, height: 44)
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
      FootButton(icon: "arrow.uturn.backward", word: "Undo") { desk.undo() }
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
      FootButton(icon: "bookmark.fill", word: "Keep that") { desk.keep() }
        .frame(width: side)
        .disabled(lays && t == desk.keepTrack)
        .accessibilityHint("Makes a loop of what was just played")
      Button { desk.record() } label: {
        VStack(spacing: 4) {
          RecordFace(state: face(lays), size: 48)
          Text(lays ? (p.strips[t].loop.state == .armed ? "Call it off" : "Loop it") : "Record \(Seats.short(t))").font(.look(13.5)).foregroundColor(Ink.cream.color).lineLimit(1)
        }
        .frame(width: layout.footRecord, height: 72)
        .contentShape(Rectangle())
      }
      .buttonStyle(Dims())
      .accessibilityLabel(lays ? "Loop it" : "Record \(Seats.the(t)), \(desk.name(t))")
      FootButton(icon: p.playing ? "stop.fill" : "play.fill", word: p.playing ? "Stop" : "Play") { desk.transport() }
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
