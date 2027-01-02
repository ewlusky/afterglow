// AFTERGLOW for the iPhone – the screen you play on: the song at the top, the four instruments with their loops round
// them, the pads of the one in front, and what makes a loop near the thumb. The chosen instrument's tab is one piece
// with the panel its pads stand on. Its chords and its arp (HandsPage.swift), and the effects on the whole mix
// (EffectsPage.swift), take the pads' place while they are looked at. An iPad on its side has the pads beside the rest.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

/// Where everything stands: the pads get the most, the rest gives way on a smaller screen.
struct PlayLayout {
  let width: CGFloat
  let wide: Bool
  /// A face with its ring round it; the pads' square; the line's two rows of words.
  var disc: CGFloat
  var pads: CGFloat
  let line: CGFloat
  /// Between the parts.
  let gap: CGFloat

  static let foot: CGFloat = 70
  static let top: CGFloat = 44
  static let names: CGFloat = 62
  static let title: CGFloat = 48
  static let switches: CGFloat = 44
  /// Under the foot, where no home indicator keeps the words off the edge.
  let under: CGFloat

  init(_ size: CGSize) {
    width = size.width
    wide = size.width > size.height * 0.9
    let small = size.height < 700
    line = small ? 50 : 58
    gap = small ? 6 : 10
    under = small ? 5 : 0
    let rest = PlayLayout.top + 6 + PlayLayout.names + 3 + 8 + under + PlayLayout.title + line + 8 + gap + PlayLayout.switches + gap + LengthRow.high + PlayLayout.foot
    if wide {
      pads = max(240, min(size.height - 24, size.width * 0.56))
      disc = max(48, min(120, (size.width - pads - 40) / 4 - 14, size.height - rest - 40))
    } else {
      // (the pads as wide as the screen, as long as the faces keep 60 points; then both give way)
      let want = min(size.width - 32, 640), free = size.height - rest
      disc = min(86, max(small ? 46 : 60, free - want))
      pads = max(200, min(want, free - disc))
    }
  }

  var tabs: CGFloat { disc + 3 + PlayLayout.names }
}

struct PlayScreen: View {
  @EnvironmentObject private var app: Afterglow
  @StateObject private var desk = Desk()
  @StateObject private var songs = Songs()
  @EnvironmentObject private var takes: Takes
  @State private var song = false
  @State private var touch = false
  /// A page or a sheet is over this one, or still on its way out.
  @State private var covered = false

  var body: some View {
    GeometryReader { geo in
      let l = PlayLayout(geo.size)
      if l.wide { beside(l, geo.size) } else { upright(l) }
    }
    .background(Ink.ground.color.ignoresSafeArea())
    .environmentObject(desk)
    .environmentObject(desk.pictures)
    .environmentObject(songs)
    .dynamicTypeSize(...DynamicTypeSize.xLarge)
    .fullScreenCover(isPresented: shown(.sounds), onDismiss: uncover) {
      SoundsPage().environmentObject(app).environmentObject(desk).environmentObject(desk.pictures)
    }
    .sheet(isPresented: shown(.instruments), onDismiss: uncover) { InstrumentsView().environmentObject(app) }
    .sheet(isPresented: $song, onDismiss: uncover) {
      SongSheet().environmentObject(app).environmentObject(desk).environmentObject(songs).environmentObject(takes).presentationDetents([.large]).presentationDragIndicator(.visible)
    }
    // (a recording can end by itself at any time: its sheet waits for the others, or iOS would never show it)
    .sheet(item: Binding(get: { covered ? nil : takes.made }, set: { takes.made = $0 })) { TakenSheet(made: $0) }
    .fullScreenCover(isPresented: $touch, onDismiss: uncover) {
      TouchPage().environmentObject(app).environmentObject(desk).environmentObject(desk.pictures)
    }
    .overlay { if !app.ready { StartingView() } }
    // (nothing plays on behind a page)
    .onChange(of: open) { _, open in
      guard open else { return }
      covered = true
      desk.stopShowing()
    }
    .onChange(of: app.ready, initial: true) { _, ready in
      guard ready else { return }
      desk.follow(app)
      songs.follow(AfterglowHome(app, desk))
#if DEBUG
      Shots.pose(app, desk, song: { song = true }, touch: { touch = true })
#endif
    }
  }

  private var open: Bool { app.sheet != nil || song || touch }
  private func uncover() { covered = open }

  private func shown(_ s: Afterglow.Sheet) -> Binding<Bool> {
    Binding(get: { app.sheet == s }, set: { if !$0 && app.sheet == s { app.sheet = nil } })
  }

  /// The iPhone: everything in one column.
  private func upright(_ l: PlayLayout) -> some View {
    VStack(spacing: 0) {
      TopBar(song: $song).padding(.horizontal, 16)
      ZStack(alignment: .top) {
        if !app.showMixer { panel(l.tabs) }
        VStack(spacing: 0) {
          Tabs(disc: l.disc).frame(height: l.tabs)
          if app.showMixer {
            LoopsPage(width: l.width)
          } else {
            PadsPage(layout: l, touch: $touch)
          }
        }
      }
      .padding(.top, 6)
      LengthRow().padding(.horizontal, 16)
      FootBar().frame(height: PlayLayout.foot).padding(.horizontal, 14).padding(.bottom, l.under)
    }
    // (a take began from the loops, and nothing but the glass is there to play: the pads come back for it)
    .onChange(of: app.transport.recording) { old, now in
      guard old < 0, now >= 0, app.sources.isEmpty else { return }
      app.showMixer = false
      if desk.page == .effects { desk.page = .pads }
    }
  }

  /// The panel with the tab of the one in front: an instrument, or an effect on the whole mix.
  private func panel(_ tab: CGFloat, foot: CGFloat = 0) -> some View {
    let effects = desk.page == .effects, at = effects ? desk.card : app.song.selected
    return PanelShape(at: Double(at), tab: tab, foot: foot)
      .fill((effects ? Mix.panel : Ink.track(at).panel).color)
      .animation(.easeOut(duration: 0.18), value: at)
  }

  /// An iPad on its side: the pads beside the rest.
  private func beside(_ l: PlayLayout, _ size: CGSize) -> some View {
    let left = size.width - l.pads - 36
    return HStack(spacing: 12) {
      VStack(spacing: 0) {
        TopBar(song: $song)
        ZStack(alignment: .top) {
          if !app.showMixer { panel(l.tabs, foot: 24) }
          VStack(spacing: 0) {
            Tabs(disc: l.disc).frame(height: l.tabs)
            if app.showMixer {
              LoopsPage(width: left)
            } else {
              PageHead().padding(.horizontal, 20)
              HandsLine(height: 84).padding(.horizontal, 20)
              Spacer(minLength: 0)
              PageFoot(touch: $touch).padding(16)
            }
          }
        }
        .padding(.top, 6)
        LengthRow().padding(.horizontal, 16)
        FootBar().frame(height: PlayLayout.foot)
      }
      .frame(width: left)
      Group {
        switch app.showMixer ? .pads : desk.page {
        case .pads: Pads()
        case .chords, .arp: HandsMain().padding(16)
        case .effects: EffectsMain().padding(16)
        case .beat: BeatMain().padding(16)
        }
      }
      .frame(width: l.pads, height: l.pads)
      .background(RoundedRectangle(cornerRadius: 24, style: .continuous).fill((desk.page == .effects && !app.showMixer ? Mix.panel : Ink.track(app.song.selected).panel).color))
    }
    .padding(12)
  }
}

/// The panel and the tab it is joined to, as one shape. The tab slides from one instrument to the next.
struct PanelShape: Shape {
  /// Which tab, also between two while it slides.
  var at: Double
  let tab: CGFloat
  var foot: CGFloat = 0
  var animatableData: Double {
    get { at }
    set { at = newValue }
  }

  func path(in rect: CGRect) -> Path {
    let w = rect.width / CGFloat(Afterglow.tracks), x = rect.minX + w * CGFloat(at), corner: CGFloat = 24
    // (where the tab stands at an edge the panel has no corner there)
    let left = min(corner, max(0, x - rect.minX)), right = min(corner, max(0, rect.maxX - x - w)), y = rect.minY + tab
    var p = Path()
    p.move(to: CGPoint(x: rect.minX + foot, y: rect.maxY))
    p.addArc(tangent1End: CGPoint(x: rect.minX, y: rect.maxY), tangent2End: CGPoint(x: rect.minX, y: y), radius: foot)
    p.addArc(tangent1End: CGPoint(x: rect.minX, y: y), tangent2End: CGPoint(x: rect.minX + corner, y: y), radius: left)
    p.addLine(to: CGPoint(x: x, y: y))
    p.addArc(tangent1End: CGPoint(x: x, y: rect.minY), tangent2End: CGPoint(x: x + corner, y: rect.minY), radius: corner)
    p.addArc(tangent1End: CGPoint(x: x + w, y: rect.minY), tangent2End: CGPoint(x: x + w, y: y), radius: corner)
    p.addLine(to: CGPoint(x: x + w, y: y))
    p.addArc(tangent1End: CGPoint(x: rect.maxX, y: y), tangent2End: CGPoint(x: rect.maxX, y: rect.maxY), radius: right)
    p.addArc(tangent1End: CGPoint(x: rect.maxX, y: rect.maxY), tangent2End: CGPoint(x: rect.minX, y: rect.maxY), radius: foot)
    p.closeSubpath()
    return p
  }
}

// MARK: the top

/// The song on the left; what is connected, on the right.
struct TopBar: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var takes: Takes
  @EnvironmentObject private var songs: Songs
  @Binding var song: Bool
  /// When the click sounds, as a player says it (GS_CLICK).
  static let clicks = ["While recording", "Always", "Only the count-in", "Never"]

  var body: some View {
    let s = app.song, undoes = app.transport.recording >= 0 || app.transport.canUndo
    HStack(spacing: 8) {
      Button { song = true } label: {
        ViewThatFits(in: .horizontal) {
          keyAndSpeed("\(s.tempo) bpm")
          keyAndSpeed("\(s.tempo)")
          keyAndSpeed("\(s.tempo)", least: 0.6)
        }
        .padding(.horizontal, 14)
        .frame(height: 44)
        .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Ink.raised.color))
      }
      .buttonStyle(Dims())
      .accessibilityLabel("Key \(TopBar.key(app)), speed \(s.tempo), \(songs.name)")
      .accessibilityHint("Your songs, and this one's key, scale, speed and volume")
      if takes.going { TakeButton() } else { Menu {
        Picker("The click sounds", selection: Binding(get: { app.song.click }, set: { app.setClick($0) })) {
          ForEach(0..<TopBar.clicks.count, id: \.self) { i in Text(TopBar.clicks[i]).tag(i) }
        }
      } label: {
        Image(systemName: "metronome")
          .font(.system(size: 19, weight: .semibold))
          .foregroundColor((s.click == 1 ? Ink.onLight : s.click == 3 ? Ink.dim : Ink.cream).color)
          .frame(width: 44, height: 44)
          .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill((s.click == 1 ? Ink.cream : Ink.raised).color))
      }
      .accessibilityLabel("The click")
      .accessibilityValue(TopBar.clicks[min(3, max(0, s.click))]) }
      Button { app.undo() } label: {
        Image(systemName: "arrow.uturn.backward")
          .font(.system(size: 18, weight: .semibold))
          .foregroundColor(Ink.cream.color)
          .frame(width: 44, height: 44)
          .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Ink.raised.color))
      }
      .buttonStyle(Dims())
      .contextMenu {
        Button { app.undo() } label: { Label("Undo", systemImage: "arrow.uturn.backward") }.disabled(!undoes)
        Button { app.redo() } label: { Label("Redo", systemImage: "arrow.uturn.forward") }.disabled(!app.transport.canRedo)
      }
      // (while there is something to do again, a hold still tells)
      .disabled(!undoes && !app.transport.canRedo)
      .opacity(undoes || !app.transport.canRedo ? 1 : 0.42)
      .accessibilityLabel("Undo")
      .accessibilityHint("Takes back the last change to your loops, or calls the recording off")
      .accessibilityAction(named: "Redo") { app.redo() }
      Spacer(minLength: 0)
      Button { app.sheet = .instruments } label: { Connected(sources: app.sources.count, lit: app.sources.contains { $0.shows == .lit }) }
        .buttonStyle(Dims())
        .accessibilityLabel(app.sources.isEmpty ? "No instrument connected" : "Connected: " + app.sources.map { $0.name }.joined(separator: ", "))
    }
    .frame(height: 44)
  }

  /// The song's name, and under it the key and the speed, as large as there is room beside the buttons.
  private func keyAndSpeed(_ speed: String, least: CGFloat = 1) -> some View {
    VStack(alignment: .leading, spacing: 0) {
      // (a long name ends in dots: the room is measured without it)
      Text(songs.name).font(.look(12.5, .medium)).foregroundColor(Ink.quiet.color).truncationMode(.tail).frame(minWidth: 0, idealWidth: 0, alignment: .leading)
      HStack(spacing: 8) {
        Text(TopBar.key(app)).font(.look(16)).foregroundColor(Ink.cream.color)
        Text(speed).font(.look(14.5, .medium).monospacedDigit()).foregroundColor(Ink.quiet.color)
      }
    }
    .lineLimit(1)
    .minimumScaleFactor(least)
  }

  static func key(_ app: Afterglow) -> String {
    let i = min(app.song.scale, app.scaleNames.count - 1)
    return Said.key(app.keyNames[app.song.key]) + " " + Said.scale(app.scaleNames[max(0, i)]).lowercased()
  }
}

/// A pad with its lights: bright when one of a person's instruments shows ours, plain when one is connected, dim when
/// there is none.
private struct Connected: View {
  let sources: Int
  let lit: Bool
  var body: some View {
    let c = sources == 0 ? Ink.dim : Ink.cream
    HStack(spacing: 6) {
      Canvas { gc, size in
        let r = CGRect(origin: .zero, size: size).insetBy(dx: 1, dy: 1)
        gc.stroke(Path(roundedRect: r, cornerRadius: 5), with: .color(c.color), lineWidth: 1.8)
        for i in 0..<9 {
          let x = r.minX + r.width * (0.25 + 0.25 * CGFloat(i % 3)), y = r.minY + r.height * (0.25 + 0.25 * CGFloat(i / 3)), q: CGFloat = lit && i == 4 ? 2.6 : 1.4
          gc.fill(Path(ellipseIn: CGRect(x: x - q, y: y - q, width: 2 * q, height: 2 * q)), with: .color((lit && i == 4 ? Ink.sun.main : c).color))
        }
      }
      .frame(width: 22, height: 22)
      if sources > 1 { Text("\(sources)").font(.look(15)).foregroundColor(c.color) }
    }
    .frame(minWidth: 44, minHeight: 44)
  }
}

// MARK: the instruments

struct Tabs: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  let disc: CGFloat

  var body: some View {
    ZStack(alignment: .top) {
      StripHost(disc: Double(disc)).frame(height: disc + 10)
      HStack(spacing: 0) {
        ForEach(0..<Afterglow.tracks, id: \.self) { t in
          if desk.page == .effects && !app.showMixer { EffectTab(i: t, disc: disc) } else { Tab(t: t, disc: disc) }
        }
      }
    }
  }
}

/// One instrument: a touch brings it to the front, half a second on it mutes it.
private struct Tab: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  let t: Int
  let disc: CGFloat
  @State private var hold: DispatchWorkItem?
  @State private var muted = 0
  @GestureState private var touching = false

  var body: some View {
    let front = app.song.selected == t && !app.showMixer, state = desk.states[t], ink = Ink.track(t)
    VStack(spacing: 1) {
      Text(Said.name(app.looks[t].name))
        .font(.look(14))
        .foregroundColor((front ? Ink.cream : Ink.quiet).color)
      Text(state)
        .font(.look(15, state == "No loop" || state == "Stopped" ? .medium : .strong).monospacedDigit())
        .foregroundColor(colour(state, ink).color)
    }
    .lineLimit(1)
    .minimumScaleFactor(0.7)
    .padding(.horizontal, 4)
    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
    .padding(.top, disc + 11)
    .contentShape(Rectangle())
    .gesture(
      DragGesture(minimumDistance: 0)
        .updating($touching) { _, state, _ in state = true }
        .onChanged { v in
          if hold == nil {
            app.select(t)
            let w = DispatchWorkItem {
              app.toggleMute(t)
              muted += 1
              app.say(Said.name(app.looks[t].name) + (app.song.tracks[t].mute ? " is muted. Hold it again to bring it back." : " is back."))
            }
            hold = w
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.5, execute: w)
          } else if hypot(v.translation.width, v.translation.height) > 14 {
            hold?.cancel()
          }
        }
        .onEnded { _ in up() }
    )
    // (a touch that iOS takes away ends no gesture)
    .onChange(of: touching) { _, now in if !now { up() } }
    .sensoryFeedback(.impact, trigger: muted)
    .accessibilityElement()
    .accessibilityLabel(Said.name(app.looks[t].name))
    .accessibilityValue(state)
    .accessibilityAddTraits(front ? [.isButton, .isSelected] : .isButton)
    .accessibilityAction { app.select(t) }
    .accessibilityAction(named: app.song.tracks[t].mute ? "Unmute" : "Mute") { app.toggleMute(t) }
  }

  private func up() {
    hold?.cancel()
    hold = nil
  }

  private func colour(_ state: String, _ ink: Ink) -> RGB {
    switch app.transport.loops[t].state {
    case .rec, .dub, .armed: return Ink.redWord
    case .play where app.transport.running && !app.song.tracks[t].mute: return ink.high
    default: return Ink.dim
    }
  }
}

// MARK: the pads and what is round them

struct PadsPage: View {
  @EnvironmentObject private var desk: Desk
  let layout: PlayLayout
  @Binding var touch: Bool

  var body: some View {
    let l = layout, spill = 2 * PadSurface.margin, hands = desk.page == .chords || desk.page == .arp
    VStack(spacing: 0) {
      PageHead().padding(.leading, hands ? 16 : 20).padding(.trailing, hands ? 16 : 12).padding(.top, 8)
      // (over the pads' light, which reaches a little into it)
      HandsLine(height: l.line).padding(.horizontal, 20).padding(.top, hands ? 5 : 0).zIndex(1)
      switch desk.page {
      case .pads:
        Spacer(minLength: 0)
        Pads().frame(width: l.pads + spill, height: l.pads + spill).padding(.vertical, -PadSurface.margin + 4)
        Spacer(minLength: 0)
      case .effects:
        Spacer(minLength: 0)
        EffectsMain().frame(width: l.pads, height: l.pads).padding(.vertical, 4).modifier(Arrives())
        Spacer(minLength: 0)
      case .beat:
        BeatMain().frame(maxWidth: .infinity, maxHeight: .infinity).padding(.horizontal, 14).padding(.top, 4).modifier(Arrives())
      case .chords, .arp:
        // (as large as the settings under it leave it)
        HandsMain().frame(maxWidth: .infinity, maxHeight: .infinity).padding(.horizontal, 12).padding(.top, 4).modifier(Arrives())
      }
      PageFoot(touch: $touch).padding(.horizontal, 16).padding(.vertical, l.gap)
    }
  }
}

/// What the page is about, and what is chosen there.
struct PageHead: View {
  @EnvironmentObject private var desk: Desk
  var body: some View {
    switch desk.page {
    case .pads: PadsHead()
    case .chords, .arp: HandsHead()
    case .effects: EffectsHead()
    case .beat: BeatHead()
    }
  }
}

/// The settings under the pads, or under what stands in their place.
struct PageFoot: View {
  @EnvironmentObject private var desk: Desk
  @Binding var touch: Bool
  var body: some View {
    switch desk.page {
    case .pads: Switches(touch: $touch)
    case .chords, .arp: HandsFoot()
    case .effects: EffectsFoot()
    case .beat: BeatFoot()
    }
  }
}

/// The sound's name (a tap: every sound), "Show me", and the sounds beside it.
struct PadsHead: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk

  var body: some View {
    let t = app.song.selected, ink = Ink.track(t), name = Said.name(app.looks[t].name)
    HStack(spacing: 4) {
      Button { app.sheet = .sounds } label: {
        HStack(spacing: 6) {
          Text(name).font(.look(30, .title)).tracking(-0.4).lineLimit(1).minimumScaleFactor(0.55).foregroundColor(Ink.cream.color)
          Image(systemName: "chevron.down").font(.system(size: 15, weight: .bold)).foregroundColor(ink.high.mix(Ink.cream, 0.3).color)
        }
        .frame(height: 48)
      }
      .buttonStyle(Dims())
      .accessibilityLabel(name + ". All sounds")
      Spacer(minLength: 4)
      // (its touches first, then its own phrase)
      let learn = desk.teaches(app)
      Button { if learn { desk.learn() } else { desk.show() } } label: { Text(desk.shows ? "Stop" : learn ? "Learn" : "Show me") }
        .buttonStyle(Chip(on: desk.shows, fill: ink.button, lit: ink.high, height: 44, wide: false, round: 22, padding: 15))
        .fixedSize()
        .disabled(app.transport.recording >= 0 && !desk.shows)
        .accessibilityHint(learn ? "A light shows you its own phrase, note by note" : "Plays each touch of this sound for you")
      Button { app.step(-1) } label: { Image(systemName: "chevron.left").font(.system(size: 19, weight: .semibold)).frame(width: 44, height: 44) }
        .buttonStyle(Dims())
        .accessibilityLabel("The sound before")
      Button { app.step(1) } label: { Image(systemName: "chevron.right").font(.system(size: 19, weight: .semibold)).frame(width: 44, height: 44) }
        .buttonStyle(Dims())
        .accessibilityLabel("The next sound")
    }
    .foregroundColor(Ink.cream.color)
    .frame(height: 48)
  }
}

/// What to do now; and what the hand holds.
struct LineView: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  var plain = false

  var body: some View {
    let l = desk.line, ink = Ink.track(app.song.selected)
    let big: RGB = l.tone == .records ? Ink.redWord : l.tone == .strong ? .white : Ink.cream
    let quiet = plain ? Ink.quiet : ink.say
    VStack(alignment: .leading, spacing: 2) {
      if let s = l.big, desk.offer != nil {
        // (both rows beside the button)
        HStack(spacing: 10) {
          VStack(alignment: .leading, spacing: 2) {
            Text(s).font(.look(20, .title).monospacedDigit()).foregroundColor(big.color)
            Text(l.small).font(.look(16, .medium)).foregroundColor(quiet.color)
          }
          .lineLimit(1)
          .minimumScaleFactor(0.65)
          Spacer(minLength: 0)
          readout(ink)
        }
      } else if let s = l.big, l.tone == .teaches {
        Text(s).font(.look(17)).foregroundColor(.white).lineLimit(1).minimumScaleFactor(0.7)
        Text(l.small).font(.look(17, .medium)).foregroundColor(quiet.color).lineLimit(1).minimumScaleFactor(0.7)
      } else if let s = l.big {
        HStack(alignment: .firstTextBaseline, spacing: 8) {
          Text(s).font(.look(22, .title).monospacedDigit()).foregroundColor(big.color).lineLimit(1).minimumScaleFactor(0.7)
          Spacer(minLength: 0)
          readout(ink)
        }
        Text(l.small).font(.look(17, .medium)).foregroundColor(quiet.color).lineLimit(1).minimumScaleFactor(0.7)
      } else {
        HStack(alignment: .top, spacing: 8) {
          Text(l.small).font(.look(17, .medium)).lineSpacing(3).foregroundColor(quiet.color).lineLimit(2).minimumScaleFactor(0.7)
          Spacer(minLength: 0)
          readout(ink)
        }
      }
    }
    .frame(maxWidth: .infinity, alignment: .leading)
    .contentShape(Rectangle())
    .onTapGesture { app.dismissToast() }
    .accessibilityElement(children: .combine)
    .accessibilityAddTraits(.updatesFrequently)
  }

  /// What the hand holds; right after a change to the loops, the one thing a player may want next.
  @ViewBuilder private func readout(_ ink: Ink) -> some View {
    if let o = desk.offer {
      OfferButton(offer: o, fill: plain ? Ink.raised : ink.button) {
        switch o {
        case .stay: app.stay()
        case .undo: app.undo()
        case .redo: app.redo()
        }
      }
    } else if let l = desk.learning, !plain {
      LightCanvas(make: { size, list in
        LessonLight.small(l, notes: app.grid.notes, width: Double(size.width), height: Double(size.height), ink: ink, in: &list)
      }, room: 40)
        .frame(width: 150, height: 26)
        .accessibilityHidden(true)
    } else if !desk.read.isEmpty && !plain {
      Text(desk.read).font(.look(22, .title).monospacedDigit()).foregroundColor(ink.high.color).lineLimit(1).fixedSize()
    }
  }
}

struct Pads: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk

  var body: some View {
    let board = desk.board(app)
    ZStack {
      PadHost(board: board, chords: app.song.tracks[app.song.selected].chords)
      if app.grid.kit {
        KitNames(board: board).allowsHitTesting(false)
        if app.transport.count > 0 && app.transport.count < 5 {
          Text("\(app.transport.count)")
            .font(.custom(Letters.title.name, fixedSize: 150))
            .foregroundColor(board.ink.hot.color)
            .opacity(0.85)
            .allowsHitTesting(false)
            .accessibilityHidden(true)
        }
      }
    }
  }
}

/// What each pad of a kit is.
private struct KitNames: View {
  let board: PadBoard

  var body: some View {
    GeometryReader { geo in
      let side = min(geo.size.width, geo.size.height) - 2 * PadSurface.margin, cell = side / CGFloat(board.side)
      let x0 = (geo.size.width - side) / 2, y0 = (geo.size.height - side) / 2
      ForEach(board.tiles.indices, id: \.self) { i in
        Text(Said.name(board.tiles[i].label))
          .font(.custom(Letters.strong.name, fixedSize: max(10, cell * 0.155)))
          .foregroundColor(Ink.cream.color)
          .shadow(color: Ink.ground.color.opacity(0.9), radius: 1.5)      // (it is read on a pad that is lit, too)
          .lineLimit(1)
          .minimumScaleFactor(0.6)
          .frame(width: cell * 0.84)
          .position(x: x0 + cell * (CGFloat(i % board.side) + 0.5), y: y0 + cell * (CGFloat(board.side - 1 - i / board.side) + 0.21))
      }
    }
    .accessibilityHidden(true)
  }
}

/// How this instrument is played: its octave, chords, the arp, notes that stay; and what the hands do to the sound.
struct Switches: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  @Binding var touch: Bool

  var body: some View {
    let t = app.song.selected, tr = app.song.tracks[t], ink = Ink.track(t), kit = app.looks[t].isKit
    HStack(spacing: 6) {
      HStack(spacing: 0) {
        step("minus", -1, "Octave down").disabled(kit || tr.octave <= -2)
        Text(tr.octave == 0 || kit ? "Octave" : (tr.octave > 0 ? "+\(tr.octave)" : "−\(-tr.octave)"))
          .font(.look(tr.octave == 0 || kit ? 13 : 17).monospacedDigit())
          .foregroundColor(Ink.cream.color)
          .opacity(kit ? 0.42 : 1)
          .lineLimit(1)
          .minimumScaleFactor(0.8)
          .frame(maxWidth: .infinity)
        step("plus", 1, "Octave up").disabled(kit || tr.octave >= 2)
      }
      .frame(width: 124, height: 44)
      .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(ink.button.color))
      if kit {
        Button { desk.page = .beat } label: { Label("Beat", systemImage: "metronome.fill") }
          .buttonStyle(chip(desk.beating(app), ink))
          .accessibilityHint("A drummer for this kit")
      } else {
        hand("Chords", tr.chords, .chords, ink) { app.toggleChords() }
        hand("Arp", tr.arp, .arp, ink) { app.toggleArp() }
      }
      Button { app.sustain(!app.transport.sustain) } label: { Text("Hold") }
        .buttonStyle(chip(app.transport.sustain, ink)).accessibilityAddTraits(app.transport.sustain ? .isSelected : [])
      Button { touch = true } label: { Text("Touch") }
        .buttonStyle(chip(false, ink))
        .accessibilityHint("What your hands do to this sound")
    }
    .frame(height: 44)
  }

  /// Chords or the arp: a tap opens its page, and turns it on on the way (but not under a loop, which would be played
  /// another way from then on); half a second on it turns it on or off here.
  private func hand(_ words: String, _ on: Bool, _ page: DeskPage, _ ink: Ink, _ turn: @escaping () -> Void) -> some View {
    HandChip(words: words, look: chip(on, ink), tap: {
      if !on, app.transport.loops[app.song.selected].state == .empty { turn() }
      desk.page = page
    }, hold: turn)
      .accessibilityAddTraits(on ? .isSelected : [])
      .accessibilityHint("Opens its page. Hold to turn it on or off.")
      .accessibilityAction(named: on ? "Turn off" : "Turn on") { turn() }
  }

  private func chip(_ on: Bool, _ ink: Ink) -> Chip { Chip(on: on, fill: ink.button, lit: ink.high, size: 14.5, whole: true, padding: 2) }

  private func step(_ icon: String, _ d: Int, _ label: String) -> some View {
    Button { app.octave(d) } label: {
      Image(systemName: icon).font(.system(size: 14, weight: .bold)).foregroundColor(Ink.cream.color).frame(width: 40, height: 44)
    }
    .buttonStyle(Dims())
    .accessibilityLabel(label)
  }
}

private struct HandChip: View {
  @Environment(\.isEnabled) private var enabled
  let words: String
  let look: Chip
  let tap: () -> Void
  let hold: () -> Void
  var body: some View { TapOrHold(tap: tap, hold: hold) { down in look.face(Text(words), pressed: down, enabled: enabled) } }
}

// MARK: the foot

/// The loops, and keeping what was just played, at the left; in the middle, near the thumb, what records a loop; play and stop, and the effects,
/// at the right. Whatever stands in the pads' place, the way back to them is the last one (on the loops' page the first).
struct FootBar: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk

  var body: some View {
    let tp = app.transport, plays = tp.running || tp.phrase || tp.count > 0, away = desk.page != .pads && !app.showMixer
    // (another instrument is being recorded: Record is for the one in front, whose turn comes when that one closes)
    let other = tp.recording >= 0 && tp.recording != app.song.selected, next = other && app.live.snap.next == app.song.selected
    HStack(spacing: 0) {
      FootButton(icon: app.showMixer ? "circle.grid.3x3.fill" : "circle.dotted", word: app.showMixer ? "Pads" : "Loops") {
        desk.page = .pads
        app.showMixer.toggle()
      }
      .accessibilityHint(app.showMixer ? "Back to the pads" : "Each instrument's loop, and the mix")
      FootButton(icon: "bookmark.fill", word: "Keep that") { app.keep(app.song.selected, bars: app.song.length) }
        .disabled(tp.recording == app.song.selected)
        .accessibilityHint("Makes a loop of what you just played")
      // (it counts from the moment the finger is down, however long it stays)
      HoldButton(changed: { if $0 { app.rec() } }) { down in
        VStack(spacing: 4) {
          RecordFace(state: other && !next ? .ready : record(tp)).opacity(down ? 0.7 : 1)
          Text(next ? "Is next" : tp.recording < 0 || other ? "Record" : tp.recState == .armed ? "Not yet" : "Loop it").font(.look(13)).foregroundColor(Ink.cream.color)
        }
        .frame(maxWidth: .infinity, minHeight: 70)
      }
      .accessibilityElement()
      .accessibilityLabel(next ? "Records next. Call it off" : tp.recording < 0 || other ? "Record" : tp.recState == .armed ? "Call the recording off" : "Loop it now")
      .accessibilityHint(tp.recording < 0 ? "Records the instrument in front, and loops it" : "")
      .accessibilityAddTraits(.isButton)
      .accessibilityAction { app.rec() }
      FootButton(icon: plays ? "stop.fill" : "play.fill", word: plays ? "Stop" : "Play") { app.play() }
        .accessibilityHint(plays ? "Stops the loops" : "Plays the loops, or this sound by itself when there is none")
      FootButton(icon: away ? "circle.grid.3x3.fill" : "wave", word: away ? "Pads" : "Effects") {
        desk.page = away ? .pads : .effects
        app.showMixer = false
      }
      .accessibilityHint(away ? "Back to the pads" : "Four effects on the whole mix")
    }
  }

  private func record(_ tp: Transport) -> RecordFace.State {
    guard tp.recording >= 0 else { return .ready }
    return tp.recState == .armed ? .counts(tp.count) : .records
  }
}

/// Before the sound is there: its word, or what went wrong.
struct StartingView: View {
  @EnvironmentObject private var app: Afterglow

  var body: some View {
    ZStack {
      Ink.ground.color.ignoresSafeArea()
      VStack(spacing: 14) {
        Text(Brand.name).font(.look(28, .title)).foregroundColor(Ink.cream.color)
        Text(app.status).font(.look(16, .medium)).foregroundColor(Ink.dim.color).multilineTextAlignment(.center)
        if app.status.hasPrefix("Starting") { ProgressView().tint(Ink.cream.color) }
      }
      .padding(30)
    }
  }
}
