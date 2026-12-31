// ATELIER for the iPad – Steer: the pad on the glass that moves knobs in place of playing notes, the same as on a Lightpad
// (Core/glow_steer.c); and the panel where one says which knobs, and how far. The knobs hang on cables (Cables.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import UIKit
import GlowKit

struct SteerPad: View {
  @EnvironmentObject private var desk: StageDesk
  let steer: GlowSteer
  let place: Int

  var body: some View {
    let hand = AtelierModel.hand(of: place), none = desk.steered(hand).isEmpty
    ZStack {
      SteerHost(steer: steer, ink: Ink.track(hand).main, bare: none) { [weak desk] v in desk?.shows(v) }
      if none {
        VStack(spacing: 10) {
          Text("It moves no knobs yet").font(.look(16)).foregroundColor(Ink.cream.color).multilineTextAlignment(.center)
          Button { desk.panel = .steer(place) } label: { Text("Choose knobs") }.buttonStyle(Chip(size: 15, wide: false, padding: 16)).fixedSize()
        }
        .padding(12)
      } else {
        Group {
          names(hand, .up).frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
          names(hand, .across).frame(maxWidth: 110, alignment: .trailing).frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .trailing)
          names(hand, .press, "Press: ").frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .bottom)
        }
        .padding(10)
        .dynamicTypeSize(.large)
        .allowsHitTesting(false)
        .accessibilityHidden(true)
      }
    }
  }

  @ViewBuilder private func names(_ hand: Int, _ way: Cables.Push, _ first: String = "") -> some View {
    let all = desk.steered(hand, way).map { desk.knob($0) }
    if !all.isEmpty { Text(first + all.joined(separator: ", ")).font(.look(14)).foregroundColor(Ink.cream.color).lineLimit(2).minimumScaleFactor(0.7).multilineTextAlignment(.center) }
  }
}

private struct SteerHost: UIViewRepresentable {
  let steer: GlowSteer
  let ink: RGB
  /// It moves nothing yet, and words stand where its lines would be.
  let bare: Bool
  let shows: (SteerSurface) -> Void

  func makeUIView(context: Context) -> SteerSurface {
    let v = SteerSurface(steer)
    shows(v)
    return v
  }
  func updateUIView(_ v: SteerSurface, context: Context) { (v.ink, v.bare) = (ink, bare) }
}

final class SteerSurface: FingerSurface {
  private let steer: GlowSteer
  var ink = RGB.white { didSet { if ink != oldValue { wake() } } }
  var bare = false { didSet { if bare != oldValue { wake() } } }
  private var lit = 0.0
  /// Two of these may play the same one: each has sixteen numbers for its fingers.
  private static var made = 0
  private let first: Int

  init(_ steer: GlowSteer) {
    self.steer = steer
    SteerSurface.made += 1
    first = SteerSurface.made % 16 * 16
    super.init(room: 32, rate: 120, ground: nil)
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

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    let s = steer.state, w = Double(bounds.width), h = Double(bounds.height), small = min(w, h), to: Double = s.on ? 1 : s.holds ? 0.6 : 0
    lit += (to - lit) * (1 - pow(to > lit ? 0.4 : 0.8, dt * 60))
    if abs(lit - to) < 0.01 { lit = to }
    // the two ways one can go
    let mx = s.on ? s.x0 * w : w / 2, my = s.on ? s.y0 * h : h / 2, dim = Ink.ground.mix(ink, 0.4)
    if !bare || s.on {
      list.string(8, my, w - 8, my, line: 2, dim)
      list.string(mx, 8, mx, h - 8, line: 2, dim)
      list.ring(mx, my, small * 0.05, line: 2, dim)
    }
    if lit > 0.02 {
      let x = s.on ? s.x * w : w * (0.5 + 0.5 * s.across), y = s.on ? s.y * h : h * (0.5 - 0.5 * s.up)
      list.string(mx, my, x, y, line: 3, Ink.ground.mix(ink, 0.7 * lit))
      list.glow(x, y, small * (0.2 + 0.2 * s.press), ink, alpha: 0.7 * lit)
      list.dot(x, y, small * (0.035 + 0.035 * s.press), ink.mix(.white, 0.4 + 0.6 * s.press), alpha: lit)
    }
    return !s.on && lit == to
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

/// Which knobs a pad that steers moves, and how far.
struct SteerPanel: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let place: Int

  var body: some View {
    let hand = AtelierModel.hand(of: place), now = desk.cables
    VStack(spacing: 8) {
      PanelTitle(words: "What \(place < 0 ? "a pad without a seat" : Seats.the(place)) steers")
      ScrollView {
        VStack(alignment: .leading, spacing: 18) {
          ForEach(Cables.Push.allCases, id: \.self) { way in
            VStack(alignment: .leading, spacing: 8) {
              HStack {
                Text(way.title).font(.look(18)).foregroundColor(Ink.cream.color)
                Spacer(minLength: 8)
                add(hand, way)
              }
              ForEach(desk.steered(hand, way), id: \.self) { i in line(i, now.all[i], hand) }
            }
          }
          Button { model.steers[hand].hold.toggle() } label: { Text("Hold") }
            .buttonStyle(Chip(on: model.steerKeeps.contains(hand), wide: false, padding: 18)).fixedSize()
            .accessibilityAddTraits(model.steerKeeps.contains(hand) ? .isSelected : [])
          Text("With Hold the knobs stay where you slide them when you lift. Pressing always lets go.")
            .font(.look(15, .medium)).foregroundColor(Ink.quiet.color).fixedSize(horizontal: false, vertical: true)
        }
        .frame(maxWidth: 900, alignment: .leading)
        .frame(maxWidth: .infinity)
        .padding(.vertical, 8)
      }
    }
    .padding(.horizontal, 22).padding(.top, 10).padding(.bottom, 12)
  }

  private func add(_ hand: Int, _ way: Cables.Push) -> some View {
    Menu {
      ForEach(desk.takers, id: \.key) { m in
        Menu("\(m.of.name) (\(desk.says(m.end)))") {
          ForEach(m.of.rows.filter { !$0.steps }, id: \.key) { r in
            Button(r.name) { desk.steers(hand, way, m.end, m.of, r.key) }
          }
        }
      }
      if desk.takers.isEmpty { Text("Put a module on a player or on the rack first") }
    } label: {
      Label("Add a knob", systemImage: "plus").font(.look(16)).foregroundColor(Ink.cream.color).frame(minHeight: 44).contentShape(Rectangle())
    }
  }

  private func line(_ i: Int, _ c: Cables.One, _ hand: Int) -> some View {
    HStack(spacing: 12) {
      VStack(alignment: .leading, spacing: 1) {
        Text(desk.knob(i)).font(.look(16)).foregroundColor(Ink.cream.color)
        Text(desk.says(c.to)).font(.look(14, .medium)).foregroundColor(Ink.quiet.color)
      }
      .lineLimit(1).minimumScaleFactor(0.7).frame(width: 200, alignment: .leading)
      Slider(value: Binding(get: { c.depth }, set: { v in desk.cable { $0.change(i) { $0.depth = abs(v) < 0.03 ? 0 : v } } }), in: -1...1).tint(Ink.track(hand).main.color)
        .accessibilityLabel("How far \(desk.knob(i))").accessibilityValue("\(Int((c.depth * 100).rounded())) %")
      Text((c.depth > 0.004 ? "+" : "") + "\(Int((c.depth * 100).rounded())) %").font(.look(15)).monospacedDigit().foregroundColor(Ink.cream.color).frame(width: 58, alignment: .trailing).accessibilityHidden(true)
      Button { desk.cable { $0.pull(i) } } label: { Image(systemName: "xmark").font(.system(size: 16, weight: .semibold)).foregroundColor(Ink.cream.color).frame(width: 44, height: 44).contentShape(Rectangle()) }
        .accessibilityLabel("Take \(desk.knob(i)) off")
    }
    .padding(.horizontal, 12).padding(.vertical, 6)
    .background(RoundedRectangle(cornerRadius: 16, style: .continuous).fill(Ink.board.mix(Ink.raised, 0.5).color))
  }
}
