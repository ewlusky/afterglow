// ATELIER for the iPad – a player's sound as a place: its land, which moves as it is played, its three knobs as the sun, a planet
// and a moon over it, the five touches with what each does and how much of it, and keys in rows. Warm light is the sound, cool light
// is what a hand adds.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit
import GlowCore

/// Where the page's parts are, in a window so wide and high (points).
struct SoundLayout: Equatable {
  static let gap = 8.0, side = 10.0, rail = 96.0
  let land: Double, cells: Double, keys: Double
  /// How many rows the keys have room for.
  let rows: Int

  init(width: Double, height: Double, rows wanted: Int, keys has: Bool) {
    let wide = width > height * 1.05, h = height - 2 * SoundLayout.gap
    let part = has ? (wide ? [0.28, 0.37, 0.45] : [0.2, 0.29, 0.37])[max(1, min(3, wanted)) - 1] : 0
    keys = (h * part).rounded()
    rows = max(1, min(wanted, Int((keys - 18) / 66)))
    cells = min(wide ? 126 : 158, max(84, h * (wide ? 0.17 : 0.14))).rounded()
    land = h - keys - cells - SoundLayout.gap
  }
}

struct SoundPage: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  @State private var ear = LandEar()
  /// What each touch does to this sound, as it was measured: its words.
  @State private var hands: [SoundPictures.Hand: SoundPictures.Answer] = [:]
  @State private var asked = 0
  @State private var worn = 0
  @State private var later: DispatchWorkItem?
  @State private var chord: [Int] = []

  /// All that the land depends on.
  private struct Of: Equatable {
    var sound: LandEar.Sound
    var knobs: [Double]
    var ways: [GlowWay]
  }

  var body: some View {
    let t = desk.front, strip = desk.strip(t), kit = strip?.kit ?? false
    GeometryReader { geo in
      if strip?.sound == GlowEngine.punchIns { punches(t) } else if let engine = model.engine {
        page(t, kit, NoteLook(engine: engine, track: t), width: Double(geo.size.width), height: Double(geo.size.height))
      }
    }
    .background(LandColour.page.color)
    .clipShape(RoundedRectangle(cornerRadius: RailShape.round - 6, style: .continuous))
    .padding(6)
    .onChange(of: now(t), initial: true) { old, new in wear(new, another: old.sound != new.sound || old == new) }
    .onDisappear {
      later?.cancel()
      desk.stopTrying()
      desk.shown = ""
      ear.close()
    }
  }

  private func now(_ t: Int) -> Of {
    let key = desk.key(t)
    var turned: [String: Double] = [:]
    if case .mine(let id) = key { turned = desk.synthKnobs.of[id] ?? [:] }
    return Of(sound: LandEar.Sound(key: key, turned: turned), knobs: desk.dials.tracks[t].knobs, ways: desk.ways(t))
  }

  /// The land is that of the sound as it stands now. Another sound shows itself at once; while a knob is turned, a moment after.
  private func wear(_ of: Of, another: Bool) {
    let mine = desk.mineOn(desk.front)
    ear.wear(of.sound, mine: mine, knobs: of.knobs, ways: of.ways, portrait: another)
    worn += 1
    later?.cancel()
    if another {
      chord = []
      hands = [:]
      desk.shown = ""
      return measure(of, mine)
    }
    let w = DispatchWorkItem {
      ear.wear(of.sound, mine: mine, knobs: of.knobs, ways: of.ways, portrait: true)
      worn += 1
      measure(of, mine)
    }
    later = w
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.12, execute: w)
  }
  private func measure(_ of: Of, _ mine: GlowPackSound?) {
    asked += 1
    let my = asked, kit = desk.strip(desk.front)?.kit ?? false
    desk.pictures.answers(of.sound.key, mine: mine, knobs: of.knobs, hands: SoundPictures.Hand.of(kit: kit)) { got in if my == asked { hands = got } }
  }

  // MARK: the page

  private func page(_ t: Int, _ kit: Bool, _ look: NoteLook, width: Double, height: Double) -> some View {
    let l = SoundLayout(width: width, height: height, rows: kit ? 1 : desk.keyLook.rows, keys: true)
    let inside = width - 2 * SoundLayout.side, most = KeyLook.most(width: inside - SoundLayout.rail, rows: l.rows), octaves = min(desk.keyLook.octaves, most)
    let board = Keys.board(low: desk.low, whites: 7 * octaves, ink: Ink.track(t), look: look, as: desk.keyLook, rows: l.rows, chords: desk.dials.tracks[t].chords)
    return VStack(spacing: SoundLayout.gap) {
      land(t, kit, look, board, LandLayout(width: width, height: l.land)).frame(height: l.land)
      TouchCells(kit: kit, hands: hands).frame(height: l.cells).padding(.horizontal, SoundLayout.side)
      HStack(spacing: 0) {
        if !kit { KeyRail(rows: l.rows, most: most, octaves: octaves, low: board.low).frame(width: SoundLayout.rail) }
        KeysHost(board: board, track: t, up: true, seated: false) { chord = $0 }
          .clipShape(RoundedRectangle(cornerRadius: 10, style: .continuous))
      }
      .frame(height: l.keys)
      .padding(.horizontal, SoundLayout.side)
      .padding(.bottom, SoundLayout.gap)
    }
  }

  private func land(_ t: Int, _ kit: Bool, _ look: NoteLook, _ board: KeyBoard, _ l: LandLayout) -> some View {
    let knobs = desk.dials.tracks[t].knobs
    return ZStack(alignment: .topLeading) {
      LandSky(layout: l)
      ForEach(0..<3, id: \.self) { i in
        SkyThing(which: i).frame(width: 4 * l.skyRadius, height: 4 * l.skyRadius).position(x: l.skyX(i), y: l.skyY(knobs[i]))
      }
      .accessibilityHidden(true)
      LandHost(ear: ear, track: t, look: look, keys: kit ? nil : board.low...board.high, worn: worn)
      ForEach(0..<3, id: \.self) { i in SkyKnob(which: i, name: knob(i), value: knobs[i], layout: l) }
      // (a finger that holds one while the player goes to its other sound turns nothing more)
      .id(desk.strip(t)?.second ?? false)
      SoundTitle(short: true).frame(maxWidth: l.narrow ? .infinity : l.skyX(0) - 2 * l.skyRadius, alignment: .leading).padding(.leading, 4).padding(.top, 2)
      if desk.dials.tracks[t].chords, let words = chordWords(look) {
        Text(words).font(.look(46, .title)).foregroundColor(LandColour.cream.color).shadow(color: LandColour.night.color, radius: 3)
          .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .bottomTrailing).padding(.trailing, 20).padding(.bottom, LandLayout.foot + 4)
          .allowsHitTesting(false)
      }
    }
    .clipped()
  }

  /// "Am7": what the keys' chord is called.
  private func chordWords(_ look: NoteLook) -> String? {
    guard let low = chord.first, let c = ChordName.of(chord, root: low % 12) else { return nil }
    let name = { Said.key(look.engine.keyName($0)) }
    return name(c.root) + c.sign + (low % 12 == c.root ? "" : "/" + name(low % 12))
  }

  private func knob(_ i: Int) -> String {
    guard let engine = model.engine, let s = desk.strip(desk.front) else { return "" }
    return Said.name(engine.macroName(s.sound, i))
  }

  /// The punch-ins make no sound of their own: no land, but the sixteen to play.
  private func punches(_ t: Int) -> some View {
    VStack(spacing: 10) {
      SoundTitle()
      Text("They make no sound of their own: each does something to all that plays while you hold it. Press harder or slide up for more of it.")
        .font(.look(15, .medium)).foregroundColor(Ink.track(t).say.color).frame(maxWidth: .infinity, alignment: .leading)
      PunchPads(track: t)
    }
    .padding(16)
  }
}

// MARK: the sky

/// What stands still behind the land.
private struct LandSky: View {
  let layout: LandLayout
  var body: some View {
    Canvas { g, size in
      let w = size.width, back = CGFloat(layout.back)
      g.fill(Path(CGRect(x: 0, y: 0, width: w, height: back + 1)), with: .linearGradient(Gradient(stops: LandColour.sky.map { .init(color: $0.colour.color, location: $0.at) }),
                                                                                       startPoint: .zero, endPoint: CGPoint(x: 0, y: back)))
      g.fill(Path(CGRect(x: 0, y: back, width: w, height: size.height - back)), with: .linearGradient(Gradient(colors: [LandColour.floor.0.color, LandColour.floor.1.color]),
                                                                                                    startPoint: CGPoint(x: 0, y: back), endPoint: CGPoint(x: 0, y: size.height)))
      var seed = 7
      func next() -> CGFloat {
        seed = seed * 16807 % 2_147_483_647
        return CGFloat(seed) / 2_147_483_647
      }
      for _ in 0..<80 {
        let y = next() * back * 0.6, bright = 0.25 + 0.6 * next(), r: CGFloat = next() > 0.9 ? 2.2 : 1.2
        g.fill(Path(CGRect(x: next() * w, y: y, width: r, height: r)), with: .color(LandColour.cream.color.opacity(Double(bright * (1 - y / back)))))
      }
    }
    .accessibilityHidden(true)
  }
}

/// The sun, a planet with its ring, the moon: one for each knob. In a square four of its radii wide.
private struct SkyThing: View {
  let which: Int
  var body: some View {
    Canvas { g, size in
      let r = size.width / 4, c = CGPoint(x: size.width / 2, y: size.height / 2)
      func disc(_ r: CGFloat, _ dx: CGFloat = 0, _ dy: CGFloat = 0) -> Path { Path(ellipseIn: CGRect(x: c.x + dx - r, y: c.y + dy - r, width: 2 * r, height: 2 * r)) }
      switch which {
      case 0:
        g.fill(disc(1.35 * r), with: .color(RGB(0xFFB46A).color.opacity(0.15)))
        g.clip(to: disc(r))
        g.fill(disc(r), with: .linearGradient(Gradient(colors: [RGB(0xFFE37A).color, RGB(0xFF8A5B).color, RGB(0xF0409A).color]), startPoint: CGPoint(x: 0, y: c.y - r), endPoint: CGPoint(x: 0, y: c.y + r)))
        for k in 0..<5 { g.fill(Path(CGRect(x: c.x - r, y: c.y + r * (0.18 + CGFloat(k) * 0.17), width: 2 * r, height: 1.2 + CGFloat(k) * 1.1)), with: .color(RGB(0x8A2A8C).color)) }
      case 1:
        let a = 0.8 * r
        func half(_ front: Bool) -> Path {
          Path { p in p.addArc(center: .zero, radius: 1, startAngle: .radians(front ? 0 : .pi), endAngle: .radians(front ? .pi : 2 * .pi), clockwise: false) }
            .applying(CGAffineTransform(translationX: c.x, y: c.y).rotated(by: -0.32).scaledBy(x: 1.95 * a, y: 0.48 * a))
        }
        g.stroke(half(false), with: .color(RGB(0xFFD9A0).color), lineWidth: 0.2 * a)
        g.drawLayer { q in
          q.clip(to: disc(a))
          q.fill(disc(a), with: .color(RGB(0xFF7FB8).color))
          q.translateBy(x: c.x, y: c.y)
          q.rotate(by: .radians(-0.32))
          q.fill(Path(CGRect(x: -a, y: -0.62 * a, width: 2 * a, height: 0.3 * a)), with: .color(RGB(0xFFB0D2).color))
          q.fill(Path(CGRect(x: -a, y: 0.08 * a, width: 2 * a, height: 0.18 * a)), with: .color(RGB(0xFFB0D2).color))
          q.fill(Path(CGRect(x: -a, y: 0.5 * a, width: 2 * a, height: 0.6 * a)), with: .color(RGB(0xD24B9C).color))
        }
        g.stroke(half(true), with: .color(RGB(0xFFD9A0).color), lineWidth: 0.2 * a)
      default:
        let a = 0.78 * r
        g.clip(to: disc(a))
        g.fill(disc(a), with: .color(RGB(0xF3E6FF).color))
        g.fill(disc(1.05 * a, 0.5 * a, 0.25 * a), with: .color(RGB(0xC9A9F0).color))
        for (x, y, k) in [(-0.35, -0.3, 0.2), (0.3, -0.1, 0.26), (-0.05, 0.45, 0.18), (0.5, 0.5, 0.14), (0.1, -0.65, 0.12)] as [(CGFloat, CGFloat, CGFloat)] {
          g.fill(disc(k * a, x * a, y * a), with: .color(RGB(0xA583DB).color))
        }
      }
    }
  }
}

/// What can be dragged has an amber bead.
struct Bead: View {
  let held: Bool
  var body: some View {
    Circle().fill(LandColour.amber.color).overlay(Circle().strokeBorder(Color(red: 0.11, green: 0.04, blue: 0.16), lineWidth: 2.5)).frame(width: held ? 25 : 19, height: held ? 25 : 19)
  }
}

private struct SkyKnob: View {
  @EnvironmentObject private var desk: StageDesk
  let which: Int
  let name: String
  let value: Double
  let layout: LandLayout
  @State private var from: Double?

  var body: some View {
    let r = CGFloat(layout.skyRadius), x = CGFloat(layout.skyX(which)), y = CGFloat(layout.skyY(value)), small = layout.narrow
    let said = Int(((value - 0.5) * 100).rounded())
    ZStack(alignment: .topLeading) {
      Color.clear.contentShape(Rectangle()).frame(width: max(68, 2.6 * r), height: max(68, 2.6 * r)).overlay { Bead(held: from != nil) }
        .gesture(
          DragGesture(minimumDistance: 0)
            .onChanged { d in
              if from == nil {
                from = value
                desk.leans(on: true)
              }
              let sky = layout.sky, v = min(1, max(0, (from ?? value) - Double(d.translation.height) / (sky.low - sky.high)))
              set(abs(v - 0.5) < 0.025 ? 0.5 : v)
            }
            .onEnded { _ in
              from = nil
              desk.leans(on: false)
            })
        .position(x: x, y: y)
      VStack(alignment: small ? .center : .leading, spacing: 0) {
        Text(name).font(.look(small ? 14 : 16)).foregroundColor(LandColour.cream.color)
        Text(said > 0 ? "+\(said)" : "\(said)").font(.look(from != nil ? 20 : 14, .title).monospacedDigit()).foregroundColor(RGB(0xFFD9A0).color)
      }
      .lineLimit(1).fixedSize()
      .shadow(color: LandColour.night.color, radius: 2).shadow(color: LandColour.night.color, radius: 2)
      .frame(width: 1, height: 1, alignment: small ? .top : .leading)
      .position(x: small ? x : x + r * (which == 1 ? 1.75 : 1.1) + 8, y: small ? y + r + 2 : y)
      .allowsHitTesting(false)
    }
    .accessibilityElement(children: .ignore)
    .accessibilityLabel(name)
    .accessibilityValue("\(said)")
    .accessibilityAdjustableAction { d in set(min(1, max(0, value + (d == .increment ? 0.05 : -0.05)))) }
  }

  private func set(_ v: Double) { if v != value { desk.turnTrack { $0.knobs[which] = v } } }
}

// MARK: the five touches

/// Where a touch can go, as a screen says it.
struct TouchTarget: Identifiable {
  let id: Int
  let name: String
  let icon: String

  /// By the sound's knobs (ag_engine.h AGK_*).
  static let all = [
    TouchTarget(id: 0, name: "Brightness", icon: "sun.max"), TouchTarget(id: 1, name: "Ring", icon: "bell"), TouchTarget(id: 2, name: "Drive", icon: "bolt"),
    TouchTarget(id: 3, name: "Sub", icon: "water.waves"), TouchTarget(id: 4, name: "Breath", icon: "wind"), TouchTarget(id: 5, name: "Wider", icon: "arrow.left.and.right"),
    TouchTarget(id: 10, name: "Vibrato", icon: "waveform.path"), TouchTarget(id: 11, name: "Tremolo", icon: "waveform"), TouchTarget(id: 12, name: "Chorus", icon: "person.3"),
    TouchTarget(id: 13, name: "Echo", icon: "dot.radiowaves.right"), TouchTarget(id: 14, name: "Room", icon: "square.inset.filled")
  ]
  static func of(_ knob: Int) -> TouchTarget? { all.first { $0.id == knob } }
}

private struct TouchCells: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let kit: Bool
  let hands: [SoundPictures.Hand: SoundPictures.Answer]

  /// Their places among the engine's five.
  private static let order: [SoundPictures.Hand] = [.strike, .press, .glide, .slide, .lift]
  static func limit(_ w: GlowWay) -> Double { w.to < 0 ? (1 + w.amount) / 2 : w.amount }

  var body: some View {
    let all = SoundPictures.Hand.of(kit: kit), ways = desk.ways(desk.front)
    let shown = all.compactMap { h in TouchCells.order.firstIndex(of: h).map { (touch: $0, limit: TouchCells.limit(ways[$0])) } }
    GeometryReader { geo in
      let cells = TouchCell.row(all.count, width: Double(geo.size.width), height: Double(geo.size.height))
      ZStack(alignment: .topLeading) {
        TouchesHost(touches: shown)
        ForEach(shown.indices, id: \.self) { i in
          OneTouch(hand: all[i], touch: shown[i].touch, way: ways[shown[i].touch], cell: cells[i], does: hands[all[i]], targets: targets(shown[i].touch))
        }
      }
      .id(desk.strip(desk.front)?.second ?? false)
    }
  }

  /// The knobs this sound has (GS_SHAPE_HAS); a lift comes too late for what goes on only while a note is held.
  private func targets(_ touch: Int) -> [TouchTarget] {
    guard let engine = model.engine, let s = desk.strip(desk.front) else { return [] }
    return TouchTarget.all.filter { t in (touch != 4 || [10, 12, 13, 14].contains(t.id)) && Int(engine.get(GS_SHAPE_HAS, s.sound | t.id << 8)) & 2 != 0 }
  }
}

private struct OneTouch: View {
  @EnvironmentObject private var desk: StageDesk
  let hand: SoundPictures.Hand
  let touch: Int
  let way: GlowWay
  let cell: TouchCell
  let does: SoundPictures.Answer?
  let targets: [TouchTarget]
  @State private var from: Double?

  var body: some View {
    let cool = LandColour.cool[touch], limit = TouchCells.limit(way), y = cell.bead(limit), target = TouchTarget.of(way.to)
    let word = target?.name ?? (touch == 2 ? "Bends" : does.map { $0.words.first.map { $0.prefix(1).uppercased() + $0.dropFirst() } ?? ($0.changes ? "Its tone" : "Little") } ?? " ")
    let percent = Int((100 * (way.to < 0 ? 1 + way.amount : way.amount)).rounded())
    // (its places are the cell's own: the whole stands at cell.x)
    ZStack(alignment: .topLeading) {
      // a tap plays it, so that it is heard as well as seen
      Button { desk.play(hand) } label: { Color.clear.contentShape(Rectangle()) }
        .buttonStyle(.plain)
        .accessibilityLabel(hand.name)
        .accessibilityHint("Plays it and shows what it adds")
      HStack(spacing: 6) {
        TouchSign(hand: hand, colour: cool).frame(width: 34, height: 36)
        Text(hand.name).font(.look(17, .title)).foregroundColor(LandColour.cream.color).lineLimit(1).fixedSize()
      }
      .padding(.leading, 8).padding(.top, 5)
      .allowsHitTesting(false)
      .accessibilityHidden(true)
      Menu {
        Button { turn(GlowWay()) } label: { Label("As the sound has it", systemImage: way.to < 0 ? "checkmark" : "music.note") }
        ForEach(targets) { t in Button { turn(GlowWay(to: t.id, amount: 0.7)) } label: { Label(t.name, systemImage: way.to == t.id ? "checkmark" : t.icon) } }
      } label: {
        HStack(spacing: 4) {
          if let t = target { Image(systemName: t.icon).font(.system(size: 13, weight: .semibold)) }
          Text(word).font(.look(14)).lineLimit(1).minimumScaleFactor(0.65)
          Image(systemName: "chevron.down").font(.system(size: 9, weight: .bold))
        }
        .foregroundColor(cool.mix(.white, 0.35).color)
        .frame(height: 40)
        .contentShape(Rectangle())
      }
      .frame(maxWidth: cell.roomy ? cell.width - 104 : cell.width - 52, alignment: cell.roomy ? .trailing : .leading)
      .offset(x: cell.roomy ? 98 : 46, y: cell.roomy ? 3 : 28)
      .accessibilityLabel("\(hand.name) moves \(word)")
      .accessibilityHint("Chooses what it moves")
      Text("\(percent)%").font(.look(from != nil ? 19 : 13, .title).monospacedDigit()).foregroundColor((from != nil ? LandColour.cream : cool.mix(.white, 0.4)).color).lineLimit(1).fixedSize()
        .frame(width: 1, height: 1, alignment: .trailing)
        .shadow(color: LandColour.night.color, radius: 2).shadow(color: LandColour.night.color, radius: 2)
        .position(x: cell.right - cell.x - 14, y: min(cell.base - 2, max(cell.top + 4, y)))
        .allowsHitTesting(false)
        .accessibilityHidden(true)
      Color.clear.contentShape(Rectangle()).frame(width: 48, height: 48).overlay { Bead(held: from != nil) }
        .gesture(
          DragGesture(minimumDistance: 0)
            .onChanged { d in
              if from == nil {
                from = limit
                desk.play(hand)
              }
              set((from ?? limit) - Double(d.translation.height) / (cell.base - cell.top))
            }
            .onEnded { _ in from = nil })
        .position(x: cell.right - cell.x, y: y)
        .accessibilityElement()
        .accessibilityLabel("How much of \(hand.name.lowercased())")
        .accessibilityValue("\(percent) percent")
        .accessibilityAdjustableAction { d in set(limit + (d == .increment ? 0.1 : -0.1)) }
    }
    .frame(width: cell.width, height: cell.height, alignment: .topLeading)
    .offset(x: cell.x)
  }

  private func set(_ v: Double) {
    let u = min(1, max(0, v))
    var w = way
    w.amount = way.to < 0 ? (abs(u - 0.5) < 0.04 ? 0 : 2 * u - 1) : u
    if w != way { desk.turn(touch: touch, to: w) }
  }
  private func turn(_ w: GlowWay) {
    desk.turn(touch: touch, to: w)
    desk.play(hand)
  }
}

/// A little finger that does what the hand does.
struct TouchSign: View {
  let hand: SoundPictures.Hand
  let colour: RGB

  var body: some View {
    Canvas { g, size in
      let k = size.width / 42, x = size.width / 2, y = size.height * 0.5
      var dx: CGFloat = 0, dy: CGFloat = 0, sag: CGFloat = 0, line = y + 15 * k
      switch hand {
      case .strike: dy = -6 * k
      case .press: (sag, dy) = (6 * k, 6 * k)
      case .glide: dx = 5 * k
      case .slide: (dy, line) = (-4 * k, y + 22 * k)
      case .lift: dy = -11 * k
      }
      var marks = Path()
      marks.move(to: CGPoint(x: x - 17 * k, y: line))
      marks.addQuadCurve(to: CGPoint(x: x + 17 * k, y: line), control: CGPoint(x: x, y: line + 2 * sag))
      for s in [-1, 1] as [CGFloat] {
        switch hand {
        case .strike:
          marks.move(to: CGPoint(x: x + s * 10 * k, y: line - 5 * k))
          marks.addLine(to: CGPoint(x: x + s * 17 * k, y: line - 11 * k))
        case .glide:
          marks.addLines([CGPoint(x: x + s * 13 * k, y: line + 4 * k), CGPoint(x: x + s * 17 * k, y: line + 7 * k), CGPoint(x: x + s * 13 * k, y: line + 10 * k)])
        case .slide:
          marks.addLines([CGPoint(x: x + 13 * k, y: y + s * 7 * k), CGPoint(x: x + 16.5 * k, y: y + s * 11 * k), CGPoint(x: x + 20 * k, y: y + s * 7 * k)])
        case .lift:
          marks.move(to: CGPoint(x: x + s * 4.5 * k, y: line - 3 * k))
          marks.addLine(to: CGPoint(x: x + s * 4.5 * k, y: line - 9 * k))
        case .press: break
        }
      }
      let tall = 24 * k, r = 5.5 * k, top = y + 15 * k + dy - tall
      var finger = Path()
      finger.move(to: CGPoint(x: x + dx - r, y: top))
      finger.addLine(to: CGPoint(x: x + dx - r, y: top + tall - r))
      finger.addArc(center: CGPoint(x: x + dx, y: top + tall - r), radius: r, startAngle: .degrees(180), endAngle: .degrees(0), clockwise: true)
      finger.addLine(to: CGPoint(x: x + dx + r, y: top))
      let pen = StrokeStyle(lineWidth: 2, lineCap: .round, lineJoin: .round)
      g.fill(finger, with: .color(RGB(0x1A0D3A).mix(colour, 0.55).color))
      g.stroke(finger, with: .color(colour.color), style: pen)
      g.stroke(marks, with: .color(colour.color), style: pen)
    }
  }
}

// MARK: beside the keys

/// An octave up and down, how many rows, how many octaves in one, and whether a finger plays a chord.
private struct KeyRail: View {
  @EnvironmentObject private var desk: StageDesk
  let rows: Int
  let most: Int
  let octaves: Int
  let low: Int

  var body: some View {
    let on = desk.dials.tracks[desk.front].chords, top = 108 - 12 * octaves * rows
    HStack(spacing: 6) {
      VStack(spacing: 6) {
        sign("arrow.up.to.line", "An octave up") { desk.low = low + 12 }.disabled(low >= top)
        sign("arrow.down.to.line", "An octave down") { desk.low = low - 12 }.disabled(low <= Keys.lowest)
      }
      VStack(spacing: 6) {
        sign(rows == 1 ? "rectangle" : rows == 2 ? "rectangle.split.1x2" : "square.split.1x2.fill", "\(rows) \(rows == 1 ? "row" : "rows") of keys", word: "\(desk.keyLook.rows)") { desk.keyLook.rows = desk.keyLook.rows % KeyLook.mostRows + 1 }
        sign("arrow.left.and.right", "\(octaves) octaves in a row", word: "\(octaves)") { desk.keyLook.octaves = octaves % most + 1 }.disabled(most < 2)
        sign("pianokeys", on ? "A key plays a chord" : "A key plays one note", lit: on) {
          if !on, desk.isSingle(desk.front) { desk.model?.note = "\(desk.names[desk.front]) plays one note at a time: pick another sound to hear chords" }
          desk.turnTrack { $0.chords = !on }
        }
      }
    }
    .padding(.trailing, 8)
  }

  private func sign(_ icon: String, _ says: String, word: String? = nil, lit: Bool = false, _ act: @escaping () -> Void) -> some View {
    Button(action: act) {
      HStack(spacing: 3) {
        Image(systemName: icon).font(.system(size: 15, weight: .semibold))
        if let w = word { Text(w).font(.look(15, .title).monospacedDigit()) }
      }
      .foregroundColor((lit ? LandColour.night : LandColour.cream).color)
      .frame(maxWidth: .infinity, maxHeight: .infinity)
      .background(RoundedRectangle(cornerRadius: 9, style: .continuous).fill((lit ? LandColour.warm[5] : RGB(0x2A1752)).color))
    }
    .buttonStyle(Dims())
    .accessibilityLabel(says)
    .accessibilityAddTraits(lit ? .isSelected : [])
  }
}

/// The sound's name, which opens the browser, and the next and the last one of its kind.
struct SoundTitle: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  /// Where there is little room for it: smaller, and the arrows on either side.
  var short = false

  var body: some View {
    let ink = Ink.track(desk.front)
    HStack(spacing: short ? 0 : 4) {
      if short { arrow("chevron.left", "The sound before", -1) }
      Button { desk.openSounds() } label: {
        HStack(spacing: short ? 8 : 12) {
          Text(desk.names[desk.front]).font(.look(short ? 24 : 30, .title)).tracking(-0.5).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.6)
          Image(systemName: "chevron.down").font(.system(size: short ? 14 : 17, weight: .bold)).foregroundColor(ink.high.color)
          if desk.isAway(desk.front) { ProgressView().tint(Ink.cream.color) }
        }
        .frame(minHeight: 48)
        .contentShape(Rectangle())
      }
      .buttonStyle(Dims())
      .accessibilityHint("Opens the sounds")
      if !short {
        Spacer(minLength: 0)
        arrow("chevron.left", "The sound before", -1)
      }
      arrow("chevron.right", "The next sound", 1)
    }
  }

  private func arrow(_ icon: String, _ words: String, _ by: Int) -> some View {
    Button { go(by) } label: { Image(systemName: icon).font(.system(size: 19, weight: .bold)).foregroundColor(Ink.cream.color).frame(width: short ? 40 : 48, height: 48) }
      .buttonStyle(Dims())
      .disabled(model.loading != nil)
      .accessibilityLabel(words)
  }

  /// Round the sounds of the same kind; a person's own: round their pack.
  private func go(_ by: Int) {
    guard let engine = model.engine, let s = desk.strip(desk.front) else { return }
    if let id = model.packSound(track: desk.front).map({ GlowPackSound.base(of: $0) }), let pack = model.packs.first(where: { $0.sounds.contains { $0.id == id } }) {
      let all = pack.sounds.sorted { $0.name < $1.name }
      if let i = all.firstIndex(where: { $0.id == id }) { desk.choose(all[(i + by + all.count) % all.count]) }
      return
    }
    let kind = engine.soundCategory(s.sound), all = engine.ownSounds.filter { engine.soundCategory($0) == kind }
    if let i = all.firstIndex(of: s.sound) { desk.choose(all[(i + by + all.count) % all.count]) }
  }
}
