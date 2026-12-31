// ATELIER for the iPad – Steer: the pad on the glass that moves knobs in place of playing notes, the same as on a Lightpad
// (Core/glow_steer.c), drawn as a weave of light (Look/SteerLight.swift); and the panel where one says which knobs, and how
// far. The knobs hang on cables (Cables.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import UIKit
import GlowKit

struct SteerPad: View {
  @EnvironmentObject private var desk: StageDesk
  let steer: GlowSteer
  let place: Int
  /// It offers the knobs when it has none.
  var offers = true

  var body: some View {
    let hand = AtelierModel.hand(of: place), knobs = desk.steerKnobs(hand)
    ZStack {
      SteerHost(steer: steer, ink: Ink.track(hand).main, knobs: knobs) { [weak desk] v in desk?.shows(v) }
      if knobs.isEmpty {
        VStack(spacing: 10) {
          Text("It moves no knobs yet").font(.look(16)).foregroundColor(Ink.cream.color).multilineTextAlignment(.center)
          if offers { Button { desk.panel = .steer(place) } label: { Text("Choose knobs") }.buttonStyle(Chip(size: 15, wide: false, padding: 16)).fixedSize() }
        }
        .padding(12)
      } else {
        // (the words on the plates that the surface draws)
        GeometryReader { g in
          let boxes = Steering.boxes(knobs, width: Double(g.size.width), height: Double(g.size.height))
          ForEach(knobs.indices, id: \.self) { i in
            if let b = boxes[i] {
              Text(knobs[i].name).font(.look(13)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.6)
                .frame(width: CGFloat(b.width) - 10, height: 18)
                .position(x: CGFloat(b.x + b.width / 2), y: CGFloat(b.y + (knobs[i].stands == nil ? b.height / 2 : 13)))
            }
          }
        }
        .dynamicTypeSize(.large)
        .allowsHitTesting(false)
        .accessibilityHidden(true)
      }
    }
  }
}

extension StageDesk {
  /// The knobs that a pad moves, each on the side that turns it up.
  func steerKnobs(_ hand: Int) -> [Steering.Knob] {
    steered(hand).compactMap { i in
      let c = cables.all[i]
      guard case .steer(_, let way) = c.from else { return nil }
      let side: Steering.Side
      switch way {
      case .across: side = c.depth < 0 ? .left : .right
      case .up: side = c.depth < 0 ? .foot : .top
      case .press: side = .deep
      }
      return Steering.Knob(name: knob(i), side: side, stands: stands(c.to, c.module, c.row), far: side == .deep ? c.depth : abs(c.depth))
    }
  }
  /// Every pad that steers learns on which of its sides knobs are, for a Lightpad's lights.
  func lightSteers() {
    for (hand, s) in (model?.steers ?? []).enumerated() {
      let of: [Steering.Side: GlowSteer.Sides] = [.right: .right, .left: .left, .top: .top, .foot: .foot, .deep: .deep]
      s.sides = GlowSteer.Sides(steerKnobs(hand).compactMap { of[$0.side] })
    }
  }
  /// Where a module's knob stands by itself, 0 ... 1 of its travel. nil: it is not here now.
  func stands(_ end: Cables.End, _ module: String, _ row: String) -> Double? {
    var s: (id: String, of: GlowInstrument, sound: Int)?
    switch end {
    case .player(let t):
      // (either of a player's two sounds, the one that is up first)
      s = synth(t).flatMap { $0.of.id == module ? $0 : nil }
      for id in model?.packSounds(track: t) ?? [] where s == nil { if let i = mine(id)?.instrument, i.of.id == module { s = (id: id, of: i.of, sound: i.sound) } }
    case .effect(let tag): s = chains.of.first { $0.value.tag == tag }.flatMap { effect(at: $0.key) }
    }
    guard let m = s, m.of.id == module, let r = m.of.rows.firstIndex(where: { $0.key == row }) else { return nil }
    return m.of.rows[r].travel(knob(m, r))
  }
  func steer(_ hand: Int, _ way: Cables.Push, _ end: Cables.End, _ module: String, _ row: String) -> Int? {
    steered(hand, way).first { cables.all[$0].to == end && cables.all[$0].module == module && cables.all[$0].row == row }
  }
}

extension Cables.Push {
  var ink: RGB {
    switch self {
    case .across: return Steering.across
    case .up: return Steering.up
    case .press: return Steering.press
    }
  }
}

private struct SteerHost: UIViewRepresentable {
  let steer: GlowSteer
  let ink: RGB
  let knobs: [Steering.Knob]
  let shows: (SteerSurface) -> Void

  func makeUIView(context: Context) -> SteerSurface {
    let v = SteerSurface(steer)
    shows(v)
    return v
  }
  func updateUIView(_ v: SteerSurface, context: Context) { (v.ink, v.knobs) = (ink, knobs) }
}

final class SteerSurface: FingerSurface {
  private let steer: GlowSteer
  var ink: RGB {
    get { scene.ink }
    set {
      guard newValue != scene.ink else { return }
      scene.ink = newValue
      wake()
    }
  }
  var knobs: [Steering.Knob] {
    get { scene.knobs }
    set {
      guard newValue != scene.knobs else { return }
      scene.knobs = newValue
      place()
      wake()
    }
  }
  private var scene = Steering.Scene()
  /// Two of these may play the same one: each has sixteen numbers for its fingers.
  private static var made = 0
  private let first: Int

  init(_ steer: GlowSteer) {
    self.steer = steer
    SteerSurface.made += 1
    first = SteerSurface.made % 16 * 16
    super.init(room: Steering.room, rate: 120, ground: nil)
    waits = 0
    accessibilityLabel = "Steer"
    accessibilityHint = "Slide or press to move the knobs you chose for it."
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  override func spot(at p: CGPoint) -> (index: Int, note: Int)? { bounds.contains(p) ? (0, -1) : nil }

  private func tell(_ phase: GlowSteer.Phase, _ f: Finger, _ z: Double) {
    let side = Double(GlowSteer.side), w = max(1, Double(bounds.width)), h = max(1, Double(bounds.height))
    func at(_ v: Double) -> Int { Int(min(1, max(0, v)) * side) }
    steer.finger(phase, first + f.voice, x: at(Double(f.x) / w), y: at(Double(f.y) / h), z: z)
  }

  override func begins(_ f: Finger) -> Bool {
    let taken = Set(fingers.values.filter { $0 !== f && $0.sounding }.map { $0.voice })
    guard let free = (0...15).first(where: { !taken.contains($0) }) else { return false }
    f.voice = free
    tell(.down, f, pressure(f))
    return true
  }
  override func moves(_ f: Finger) { tell(.moved, f, pressure(f)) }
  override func ends(_ f: Finger) { tell(.up, f, 0) }

  /// The names' plates, in a view of this size.
  private func place() {
    (scene.width, scene.height) = (max(1, Double(bounds.width)), max(1, Double(bounds.height)))
    scene.boxes = Steering.boxes(scene.knobs, width: scene.width, height: scene.height)
  }
  override func layoutSubviews() {
    super.layoutSubviews()
    place()
  }

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    scene.state = steer.state
    scene.calm = UIAccessibility.isReduceMotionEnabled
    let still = scene.step(dt)
    Steering.draw(scene, in: &list)
    return still
  }
}

/// What lies behind a pad's own notes, for a menu.
struct BehindWays: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let place: Int
  var body: some View {
    Section("Behind the notes") {
      Way(words: "Chord pad", on: !model.steering.contains(place)) { desk.puts(steer: false, behind: place) }
      Way(words: "Steer: move knobs", on: model.steering.contains(place)) { desk.puts(steer: true, behind: place) }
    }
  }
}

/// Over a pad that steers.
struct SteerMenu: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let place: Int
  var body: some View {
    let hand = AtelierModel.hand(of: place)
    Menu {
      Button { desk.panel = .steer(place) } label: { Label("Choose knobs", systemImage: "slider.horizontal.3") }
      Way(words: "Hold", on: model.steerKeeps.contains(hand)) { model.steers[hand].hold.toggle() }
      BehindWays(place: place)
    } label: {
      HStack(spacing: 5) {
        Text("Steer").font(.look(15)).foregroundColor(Ink.cream.color).lineLimit(1)
        Image(systemName: "chevron.down").font(.system(size: 11, weight: .bold)).foregroundColor(Ink.cream.color)
      }
      .frame(height: StageLayout.label)
      .contentShape(Rectangle())
    }
    .accessibilityLabel("Steer settings")
  }
}

/// Steer keeps knobs away from where they stand, and nobody is touching it: said on every page, and a tap lets go.
struct SteerHolds: View {
  @EnvironmentObject private var model: AtelierModel
  let short: Bool
  var body: some View {
    if let hand = model.steerHolds.min() {
      let words = model.steerHolds.count > 1 ? "Pads hold" : "\(StageDesk.pad(hand)) holds"
      Button { model.letSteerGo() } label: {
        HStack(spacing: 7) {
          Image(systemName: "lock.fill").font(.system(size: 14, weight: .semibold))
          if !short { Text(words).font(.look(15)).lineLimit(1).fixedSize() }
        }
      }
      .buttonStyle(Chip(on: true, lit: Ink.track(hand).high, wide: false, padding: 14))
      .accessibilityLabel("\(words) knobs. Let go")
    }
  }
}

/// Which knobs a pad that steers moves, and how far. The pad stays in view and can be tried meanwhile: pick a way, tap a
/// module's knobs to hang them on it, drag one to say how far.
struct SteerPanel: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let place: Int
  @State private var way = Cables.Push.across
  /// Whose knobs are shown (`StageDesk.takers`); nil: the first's.
  @State private var whose: String?

  var body: some View {
    let hand = AtelierModel.hand(of: place), all = desk.takers, one = all.first { $0.key == whose } ?? all.first
    VStack(spacing: 8) {
      PanelTitle(words: "What \(place < 0 ? "a pad without a seat" : Seats.the(place)) steers")
      GeometryReader { g in
        let wide = g.size.width > g.size.height, side = wide ? min(g.size.height, g.size.width * 0.46) : min(g.size.width, g.size.height * 0.4)
        let stack = wide ? AnyLayout(HStackLayout(alignment: .top, spacing: 22)) : AnyLayout(VStackLayout(spacing: 14))
        stack {
          if model.steers.indices.contains(hand) {
            SteerPad(steer: model.steers[hand], place: place, offers: false)
              .frame(width: side, height: side)
              .clipShape(RoundedRectangle(cornerRadius: 22, style: .continuous))
              .overlay(RoundedRectangle(cornerRadius: 22, style: .continuous).strokeBorder(Ink.track(hand).rest.color, lineWidth: 1.5))
          }
          choice(hand, all, one).frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
        }
      }
    }
    .padding(.horizontal, 22).padding(.top, 10).padding(.bottom, 12)
  }

  private func choice(_ hand: Int, _ all: [(key: String, end: Cables.End, of: GlowInstrument)], _ one: (key: String, end: Cables.End, of: GlowInstrument)?) -> some View {
    VStack(alignment: .leading, spacing: 12) {
      HStack(spacing: 10) {
        ForEach(Cables.Push.allCases, id: \.self) { p in
          Button { way = p } label: { Text(p.title) }
            .buttonStyle(Chip(on: p == way, lit: p.ink, size: 16))
            .overlay(RoundedRectangle(cornerRadius: 14, style: .continuous).strokeBorder(p.ink.color, lineWidth: 1.5).opacity(p == way ? 0 : 0.6).allowsHitTesting(false))
            .accessibilityAddTraits(p == way ? .isSelected : [])
        }
      }
      if let one = one {
        if all.count > 1 {
          Menu {
            ForEach(all, id: \.key) { m in Way(words: "\(m.of.name) (\(desk.says(m.end)))", on: m.key == one.key) { whose = m.key } }
          } label: {
            HStack(spacing: 7) {
              Text(one.of.name).font(.look(18)).foregroundColor(Ink.cream.color)
              Text(desk.says(one.end)).font(.look(15, .medium)).foregroundColor(Ink.quiet.color)
              Image(systemName: "chevron.down").font(.system(size: 12, weight: .bold)).foregroundColor(Ink.cream.color)
            }
            .lineLimit(1).frame(minHeight: 44).contentShape(Rectangle())
          }
          .accessibilityLabel("Whose knobs").accessibilityValue("\(one.of.name), \(desk.says(one.end))")
        } else {
          Text(one.of.name).font(.look(18)).foregroundColor(Ink.cream.color).frame(minHeight: 44)
        }
      }
      ScrollView {
        VStack(alignment: .leading, spacing: 14) {
          if let one = one {
            LazyVGrid(columns: [GridItem(.adaptive(minimum: 100, maximum: 150), spacing: 8)], spacing: 8) {
              ForEach(one.of.rows.filter { !$0.steps }, id: \.key) { r in SteerKnob(hand: hand, way: way, end: one.end, of: one.of, row: r) }
            }
          } else {
            Text("Put a module on a player or on the rack first.").font(.look(16)).foregroundColor(Ink.cream.color)
          }
          // (those whose module is not here now, so that they can be taken off)
          ForEach(desk.steered(hand).filter { lost($0) }, id: \.self) { i in waits(i) }
          Button { model.steers[hand].hold.toggle() } label: { Text("Hold") }
            .buttonStyle(Chip(on: model.steerKeeps.contains(hand), lit: Steering.held, wide: false, padding: 18)).fixedSize()
            .accessibilityAddTraits(model.steerKeeps.contains(hand) ? .isSelected : [])
          Text("With Hold the knobs stay where you slide them when you lift. Pressing always lets go.")
            .font(.look(15, .medium)).foregroundColor(Ink.quiet.color).fixedSize(horizontal: false, vertical: true)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .padding(.bottom, 8)
      }
    }
  }

  private func lost(_ i: Int) -> Bool {
    let c = desk.cables.all[i]
    return desk.stands(c.to, c.module, c.row) == nil
  }
  private func waits(_ i: Int) -> some View {
    HStack(spacing: 12) {
      VStack(alignment: .leading, spacing: 1) {
        Text(desk.knob(i)).font(.look(16)).foregroundColor(Ink.cream.color)
        Text(desk.says(desk.cables.all[i].to)).font(.look(14, .medium)).foregroundColor(Ink.quiet.color)
      }
      .lineLimit(1)
      Spacer(minLength: 0)
      Button { desk.cable { $0.pull(i) } } label: { Image(systemName: "xmark").font(.system(size: 16, weight: .semibold)).foregroundColor(Ink.cream.color).frame(width: 44, height: 44).contentShape(Rectangle()) }
        .accessibilityLabel("Take \(desk.knob(i)) off")
    }
    .padding(.horizontal, 12).padding(.vertical, 6)
    .background(RoundedRectangle(cornerRadius: 16, style: .continuous).fill(Ink.board.mix(Ink.raised, 0.5).color))
  }
}

/// A module's knob in the panel: a tap hangs it on the way that is picked or takes it off, a drag up or down says how far it
/// goes. The bright arc is where the pad turns it one way, the dim one the other; a thin arc of its colour for each other way.
private struct SteerKnob: View {
  @EnvironmentObject private var desk: StageDesk
  let hand: Int
  let way: Cables.Push
  let end: Cables.End
  let of: GlowInstrument
  let row: GlowInstrument.Row
  /// How far it went when the drag began.
  @State private var from: Double?

  private func far(_ w: Cables.Push) -> Double? { desk.steer(hand, w, end, of.id, row.key).map { desk.cables.all[$0].depth } }
  /// The other ways that it hangs on.
  private var others: [Other] { Cables.Push.allCases.filter { $0 != way }.compactMap { p in far(p).map { Other(ink: p.ink, far: $0, deep: p == .press) } } }
  private struct Other { let ink: RGB, far: Double, deep: Bool }
  private func put(_ v: Double) {
    guard let i = desk.steer(hand, way, end, of.id, row.key) else { return }
    desk.cable { $0.change(i) { $0.depth = abs(v) < 0.03 ? 0 : min(1, max(-1, v)) } }
  }
  private func toggle() {
    if let i = desk.steer(hand, way, end, of.id, row.key) { desk.cable { $0.pull(i) } } else { desk.steers(hand, way, end, of, row.key) }
  }
  private func says(_ v: Double) -> String { (v > 0.004 ? "+" : "") + "\(Int((v * 100).rounded())) %" }

  var body: some View {
    let mine = far(way), at = desk.stands(end, of.id, row.key) ?? 0, rest = others
    VStack(spacing: 2) {
      Canvas { gc, size in draw(gc, size, at, mine, rest) }.frame(width: 76, height: 70)
      Text(row.name).font(.look(15)).foregroundColor((mine != nil || !rest.isEmpty ? Ink.cream : Ink.quiet).color).lineLimit(1).minimumScaleFactor(0.7)
      Text(mine.map { says($0) } ?? " ").font(.look(14)).monospacedDigit().foregroundColor(way.ink.color)
    }
    .padding(.vertical, 6)
    .frame(maxWidth: .infinity)
    .background(RoundedRectangle(cornerRadius: 16, style: .continuous).fill(way.ink.color.opacity(mine == nil ? 0 : 0.13)))
    .overlay(RoundedRectangle(cornerRadius: 16, style: .continuous).strokeBorder(way.ink.color.opacity(mine == nil ? 0 : 0.6), lineWidth: 1.5))
    .contentShape(Rectangle())
    .onTapGesture { toggle() }
    // (only one that hangs is dragged: over the others the list scrolls)
    .gesture(DragGesture(minimumDistance: 6).onChanged { v in
      guard let now = mine else { return }
      if from == nil { from = now }
      put((from ?? now) - Double(v.translation.height) / 160)
    }.onEnded { _ in from = nil }, including: mine == nil ? .subviews : .all)
    .accessibilityElement(children: .ignore)
    .accessibilityLabel(row.name)
    .accessibilityValue(mine.map { "\(way.title), \(says($0))" } ?? "Off")
    .accessibilityAddTraits(mine == nil ? .isButton : [.isButton, .isSelected])
    .accessibilityAction { toggle() }
    .accessibilityAdjustableAction { d in if let now = mine { put(now + (d == .increment ? 0.05 : -0.05)) } }
  }

  private func draw(_ gc: GraphicsContext, _ size: CGSize, _ at: Double, _ mine: Double?, _ others: [Other]) {
    let c = CGPoint(x: size.width / 2, y: size.height * 0.54), r = min(size.width, size.height) * 0.36
    func angle(_ v: Double) -> Double { 135 + 270 * min(1, max(0, v)) }
    func arc(_ a: Double, _ b: Double, _ r: CGFloat, _ line: CGFloat, _ ink: RGB, _ clear: Double = 1) {
      guard abs(a - b) > 0.002 else { return }
      var p = Path()
      p.addArc(center: c, radius: r, startAngle: .degrees(angle(min(a, b))), endAngle: .degrees(angle(max(a, b))), clockwise: false)
      gc.stroke(p, with: .color(ink.color.opacity(clear)), style: StrokeStyle(lineWidth: line, lineCap: .round))
    }
    arc(0, 1, r, 5, Ink.raised)
    if let far = mine {
      if way != .press { arc(at, at - far, r, 5, way.ink, 0.42) }
      arc(at, at + far, r, 5, way.ink)
    }
    for (n, o) in others.enumerated() { arc(o.deep ? at : at - o.far, at + o.far, r + 6 + 4 * CGFloat(n), 2, o.ink, 0.75) }
    let body = CGRect(x: c.x - r * 0.74, y: c.y - r * 0.74, width: r * 1.48, height: r * 1.48)
    gc.fill(Path(ellipseIn: body), with: .linearGradient(Gradient(colors: [Ink.edge.color, Ink.ground.color]), startPoint: CGPoint(x: c.x, y: body.minY), endPoint: CGPoint(x: c.x, y: body.maxY)))
    let a = angle(at) * Double.pi / 180, u = CGPoint(x: cos(a), y: sin(a))
    var hand = Path()
    hand.move(to: CGPoint(x: c.x + u.x * r * 0.32, y: c.y + u.y * r * 0.32))
    hand.addLine(to: CGPoint(x: c.x + u.x * r * 0.62, y: c.y + u.y * r * 0.62))
    gc.stroke(hand, with: .color(.white), style: StrokeStyle(lineWidth: 2.5, lineCap: .round))
  }
}
