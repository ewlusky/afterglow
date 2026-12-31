// ATELIER for the iPad – the back of a module, drawn: brushed steel with sockets, and the cables that hang there and glow with what
// they carry. Where it all stands and what a hand does: BackPlan.swift. Why it looks so: docs/back. The parts (Assets.xcassets/Back)
// were modelled and rendered for this page. VoiceOver has the list (SynthBack.swift) in its place.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowCore
import GlowKit

struct ModuleBack: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  @Environment(\.accessibilityVoiceOverEnabled) private var voiceOver
  @Environment(\.accessibilitySwitchControlEnabled) private var switches
  /// Who can't see or can't point gets the list: the plate is one picture to them.
  private var spoken: Bool { voiceOver || switches }
  @Environment(\.accessibilityReduceMotion) private var calm
  let end: Cables.End
  let of: GlowInstrument
  let ink: Ink
  let words: RGB

  @State private var hand: BackHand
  @State private var sources = 0
  @State private var knobs = 0
  /// Where the finger is, while it is there.
  @State private var finger: BackPlan.Spot?
  @GestureState private var touching = false
  @StateObject private var life = BackLife()

  init(end: Cables.End, of: GlowInstrument, ink: Ink, words: RGB) {
    (self.end, self.of, self.ink, self.words) = (end, of, ink, words)
    _hand = State(initialValue: BackHand(end: end, module: of.id))
  }

  /// The knobs that a cable can move, the main ones first.
  private var rows: [GlowInstrument.Row] {
    let all = of.rows.filter { !$0.steps }
    return all.filter { $0.main == true } + all.filter { $0.main != true }
  }

  var body: some View {
    if spoken { SynthBack(end: end, of: of, ink: ink, words: words) } else {
      GeometryReader { g in
        let groups = desk.backGroups(), all = rows
        let plan = BackPlan(width: Double(g.size.width), height: Double(g.size.height), groups: groups, knobs: all.count, page: sources)
        let page = min(knobs, max(0, (all.count - 1) / max(1, plan.perPage))), here = Array(all.dropFirst(page * plan.perPage).prefix(plan.perPage))
        plate(plan, groups, here, pages: (all.count - 1) / max(1, plan.perPage) + 1)
      }
    }
  }

  // MARK: what is there

  private struct Plugged { let cable: Int, one: Cables.One, source: BackSource?, from: BackPlan.Spot?, at: BackPlan.Spot }
  /// The cables of the knobs on this page, each with where its plugs are.
  private func plugged(_ plan: BackPlan, _ groups: [BackGroup], _ here: [GlowInstrument.Row]) -> [Plugged] {
    let mine = desk.cables.into(end, of.id)
    return mine.compactMap { i in
      let c = desk.cables.all[i]
      guard let n = here.firstIndex(where: { $0.key == c.row }), n < plan.cells.count else { return nil }
      let same = mine.filter { desk.cables.all[$0].row == c.row }, s = source(c.from, plan, groups)
      return Plugged(cable: i, one: c, source: s?.of, from: s?.at, at: BackPlan.plug(same.firstIndex(of: i) ?? 0, of: same.count, at: plan.cells[n]))
    }
  }
  private func source(_ f: Cables.From, _ plan: BackPlan, _ groups: [BackGroup]) -> (of: BackSource, at: BackPlan.Spot?)? {
    for (g, group) in groups.enumerated() {
      guard let n = group.sources.firstIndex(where: { BackSource.same($0.from, f) }) else { continue }
      return (group.sources[n], plan.rows.first(where: { $0.group == g })?.sockets[n])
    }
    return nil
  }

  private func plate(_ plan: BackPlan, _ groups: [BackGroup], _ here: [GlowInstrument.Row], pages: Int) -> some View {
    let cables = plugged(plan, groups, here), picked = hand.picked, pull = hand.pull
    return ZStack(alignment: .topLeading) {
      BackPart(name: "steel", corner: 60).padding(BackPlan.rim - 1)
      BackPart(name: "rim", corner: 44).colorMultiply(ink.main.mix(.white, 0.08).color)
      seam(plan)
      ForEach(plan.rows, id: \.group) { r in gives(r, groups[r.group]) }
      // (what stands still until something is turned)
      Canvas { gc, _ in rings(gc, plan, groups, here) }.allowsHitTesting(false).accessibilityHidden(true)
      ForEach(plan.cells.indices, id: \.self) { i in BackPart.jack(44).position(plan.cells[i]) }
      // (what moves)
      TimelineView(.animation(minimumInterval: 1.0 / 60)) { time in
        let now = time.date.timeIntervalSinceReferenceDate
        Canvas { gc, _ in light(gc, plan, groups, here, cables, now) }
      }
      .allowsHitTesting(false).accessibilityHidden(true)
      ForEach(plan.rows, id: \.group) { r in legends(r, groups[r.group]) }
      ForEach(plan.cells.indices, id: \.self) { i in if i < here.count { name(here[i], plan.cells[i], cables, groups) } }
      ForEach(cables, id: \.cable) { p in
        if let s = p.source {
          if let f = p.from { Plug(sign: s.sign, ink: s.ink, size: 38).position(f) }
          Plug(sign: s.sign, ink: s.ink, size: 40).position(p.at).opacity(picked == nil || picked == p.cable ? 1 : 0.75)
        }
      }
      if let q = pull, let s = source(q.from, plan, groups) {
        if let f = s.at { Plug(sign: s.of.sign, ink: s.of.ink, size: 38).position(f) }
        if q.moved { Plug(sign: s.of.sign, ink: s.of.ink, size: 48).position(q.at) }
      }
      Color.clear.contentShape(Rectangle()).gesture(touch(plan, groups, here, cables))
      foot(plan, groups, pages: pages)
    }
    .clipShape(RoundedRectangle(cornerRadius: 22, style: .continuous))
    .onChange(of: touching) { _, now in if !now, finger != nil { lets(plan, here, lost: true) } }
    .onAppear { life.calm = calm }
  }

  private func seam(_ plan: BackPlan) -> some View {
    Path { p in
      p.move(to: CGPoint(x: plan.seam.0.x, y: plan.seam.0.y))
      p.addLine(to: CGPoint(x: plan.seam.1.x, y: plan.seam.1.y))
    }
    .stroke(Color.black.opacity(0.5), lineWidth: 2)
  }

  /// A row of what gives: the plate with its name, and its sockets.
  private func gives(_ r: BackPlan.Row, _ g: BackGroup) -> some View {
    ZStack(alignment: .topLeading) {
      HStack(spacing: 7) {
        Rectangle().fill(g.ink.color).frame(width: 6)
        if let l = g.letter { Text(l).font(.look(20, .title)).foregroundColor(g.ink.color) }
        Text(g.name).font(.look(14)).foregroundColor(Ink.cream.color).lineLimit(2).minimumScaleFactor(0.7).multilineTextAlignment(.leading)
        Spacer(minLength: 0)
      }
      .frame(width: r.plate.width, height: r.plate.height)
      .background(Steering.night.color)
      .clipShape(RoundedRectangle(cornerRadius: 9, style: .continuous))
      .offset(x: r.plate.x, y: r.plate.y)
      ForEach(r.sockets.indices, id: \.self) { n in BackPart.jack(BackPlan.socket).position(r.sockets[n]) }
    }
    .allowsHitTesting(false).accessibilityHidden(true)
  }
  private func legends(_ r: BackPlan.Row, _ g: BackGroup) -> some View {
    ForEach(r.sockets.indices, id: \.self) { n in
      if !g.quiet || r.group == 0 {
        Text(g.sources[n].name).font(.look(12.5)).foregroundColor(Ink.quiet.color).lineLimit(1).minimumScaleFactor(0.7)
          .padding(.horizontal, 4).frame(maxWidth: BackPlan.step - 1).frame(height: 18).background(RoundedRectangle(cornerRadius: 6).fill(Steering.night.color.opacity(0.8)).fixedSize(horizontal: false, vertical: true))
          .position(BackPlan.Spot(x: r.sockets[n].x, y: r.sockets[n].y - 32))
      }
    }
    .allowsHitTesting(false).accessibilityHidden(true)
  }

  /// Under a knob: what it is called, and what moves it.
  private func name(_ row: GlowInstrument.Row, _ c: BackPlan.Spot, _ cables: [Plugged], _ groups: [BackGroup]) -> some View {
    let mine = cables.filter { $0.one.row == row.key }, one = mine.first { $0.cable == hand.picked } ?? mine.first, tint = one?.source?.ink ?? Ink.edge
    return VStack(spacing: 0) {
      Text(row.name).font(.look(14)).foregroundColor(Ink.cream.color).frame(height: 21)
      if let o = one {
        Text(o.cable == hand.picked || o.cable == hand.turns ? BackHand.far(o.one.depth) : mine.count > 1 ? "\(mine.count) cables" : short(o, groups))
          .font(.look(12)).monospacedDigit().foregroundColor(tint.color).frame(height: 17)
      }
    }
    .lineLimit(1).minimumScaleFactor(0.6).padding(.horizontal, 5)
    .frame(width: 108)
    .background(RoundedRectangle(cornerRadius: 8, style: .continuous).fill(Steering.night.color.opacity(0.92)))
    .overlay(RoundedRectangle(cornerRadius: 8, style: .continuous).strokeBorder(tint.color.opacity(one == nil ? 1 : 0.65), lineWidth: 1))
    .position(BackPlan.Spot(x: c.x, y: c.y + 50 + (one == nil ? 10.5 : 19)))
    .allowsHitTesting(false).accessibilityHidden(true)
  }
  /// "Left pad, press"; "Swing, 4".
  private func short(_ p: Plugged, _ groups: [BackGroup]) -> String {
    guard let s = p.source else { return "Not here now" }
    if case .wave(_, let b) = p.one.from { return "\(s.name) · \(b)" }
    guard let g = groups.first(where: { $0.sources.contains(s) }) else { return s.name }
    return (g.letter ?? g.name) + " · " + s.name
  }

  // MARK: what is drawn

  private static let a0 = 135.0, turn = 270.0
  private func rings(_ gc: GraphicsContext, _ plan: BackPlan, _ groups: [BackGroup], _ here: [GlowInstrument.Row]) {
    let mine = desk.cables.into(end, of.id)
    for (c, row) in zip(plan.cells, here) {
      func arc(_ a: Double, _ b: Double, _ r: Double, _ line: CGFloat, _ colour: Color) {
        guard abs(a - b) > 0.002 else { return }
        var p = Path()
        p.addArc(center: CGPoint(x: c.x, y: c.y), radius: r, startAngle: .degrees(ModuleBack.a0 + ModuleBack.turn * min(a, b)), endAngle: .degrees(ModuleBack.a0 + ModuleBack.turn * max(a, b)), clockwise: false)
        gc.stroke(p, with: .color(colour), style: StrokeStyle(lineWidth: line, lineCap: .round))
      }
      func held(_ v: Double) -> Double { min(1, max(0, v)) }
      arc(0, 1, BackPlan.ring, 7, Steering.night.color)
      arc(0, 1, BackPlan.ring, 5, Ink.raised.color)
      let at = desk.stands(end, of.id, row.key) ?? 0
      for (n, i) in mine.filter({ desk.cables.all[$0].row == row.key }).enumerated() {
        let one = desk.cables.all[i], r = BackPlan.ring + (n == 0 ? 0 : 3 + 3.5 * Double(n)), line: CGFloat = n == 0 ? 5 : 2.5
        guard let s = source(one.from, plan, groups)?.of else { continue }
        if s.both { arc(at, held(at - one.depth), r, line, s.ink.color.opacity(0.38)) }
        arc(at, held(at + one.depth), r, line, s.ink.color)
      }
    }
  }

  private func light(_ gc: GraphicsContext, _ plan: BackPlan, _ groups: [BackGroup], _ here: [GlowInstrument.Row], _ cables: [Plugged], _ now: Double) {
    life.tick(now, model.live.now, tempo: desk.dials.tempo)
    func value(_ f: Cables.From) -> Double { life.value(f) { desk.lane($0) } }
    func at(_ s: BackPlan.Spot) -> CGPoint { CGPoint(x: s.x, y: s.y) }
    func shine(_ gc: GraphicsContext, _ s: BackPlan.Spot, _ r: Double, _ ink: RGB, _ a: Double) {
      guard a > 0.02 else { return }
      gc.fill(Path(ellipseIn: CGRect(x: s.x - r, y: s.y - r, width: 2 * r, height: 2 * r)), with: .radialGradient(Gradient(stops: [.init(color: ink.mix(.white, 0.35).color.opacity(0.9 * a), location: 0), .init(color: ink.color.opacity(0.45 * a), location: 0.45), .init(color: ink.color.opacity(0), location: 1)]), center: at(s), startRadius: 0, endRadius: r))
    }
    // what comes out of each socket, cable or not
    var glow = gc
    glow.blendMode = .plusLighter
    for r in plan.rows { for (n, s) in r.sockets.enumerated() where n < groups[r.group].sources.count {
      let g = groups[r.group].sources[n]
      shine(glow, s, 26, g.ink, abs(value(g.from)))
    } }
    // where each knob is just now
    for (c, row) in zip(plan.cells, here) {
      var v = desk.stands(end, of.id, row.key) ?? 0
      for p in cables where p.one.row == row.key { v += p.one.depth * value(p.one.from) }
      let a = (ModuleBack.a0 + ModuleBack.turn * min(1, max(0, v))) * Double.pi / 180, s = BackPlan.Spot(x: c.x + cos(a) * BackPlan.ring, y: c.y + sin(a) * BackPlan.ring)
      gc.fill(Path(ellipseIn: CGRect(x: s.x - 3.6, y: s.y - 3.6, width: 7.2, height: 7.2)), with: .color(.white))
    }
    // where a loose plug could go
    if let q = hand.pull, let s = source(q.from, plan, groups)?.of {
      let over = plan.drop(q.at)
      for (n, c) in plan.cells.enumerated() {
        let r = BackPlan.ring + 9, on = q.moved && over == n
        gc.stroke(Path(ellipseIn: CGRect(x: c.x - r, y: c.y - r, width: 2 * r, height: 2 * r)), with: .color(s.ink.color.opacity(on ? 1 : 0.4)), lineWidth: on ? 3 : 1.6)
      }
    } else if let f = hand.armed, let s = source(f, plan, groups)?.of {
      for c in plan.cells { gc.stroke(Path(ellipseIn: CGRect(x: c.x - 46, y: c.y - 46, width: 92, height: 92)), with: .color(s.ink.color.opacity(0.4)), lineWidth: 1.6) }
    }
    // the cables. One that is held or picked is bright, the others step back
    func cable(_ a: BackPlan.Spot, _ b: BackPlan.Spot, _ ink: RGB, _ v: Double, _ key: String, _ clear: Double) {
      let k = BackPlan.hang(a, b, sway: life.sway(key)), w = 7.0
      var p = Path()
      p.move(to: at(k.0))
      p.addCurve(to: at(k.3), control1: at(k.1), control2: at(k.2))
      func stroke(_ path: Path, _ line: Double, _ colour: RGB, _ a: Double) { gc.stroke(path, with: .color(colour.color.opacity(a * clear)), style: StrokeStyle(lineWidth: line, lineCap: .round)) }
      stroke(p.offsetBy(dx: 2, dy: 7), w + 3, .black, 0.4)
      stroke(p, w + 1.6, ink.mix(.black, 0.72), 1)
      stroke(p, w - 1, ink.mix(.black, 0.34), 1)
      stroke(p.offsetBy(dx: -0.8, dy: -1.5), 1.3, ink.mix(.white, 0.6), 0.5)
      let much = min(1, abs(v)) * clear
      guard much > 0.02 else { return }
      glow.stroke(p, with: .color(ink.color.opacity(0.3 * much)), style: StrokeStyle(lineWidth: w + 9, lineCap: .round))
      let long = hypot(b.x - a.x, b.y - a.y) + 60, n = max(2, Int((long / 64).rounded())), way: Double = v < 0 ? -1 : 1
      for i in 0..<n {
        let t = Double(i) / Double(n) + (calm ? 0 : now * 130 / long * way), u = t - floor(t)
        shine(glow, BackPlan.along(k, u), w * 1.5, ink.mix(.white, 0.35), much * min(1, 8 * u, 8 * (1 - u)))
      }
    }
    let held = hand.pull != nil
    for p in cables { if let s = p.source, let f = p.from { cable(f, p.at, s.ink, value(p.one.from), p.one.row + p.one.from.word, held ? 0.25 : hand.picked == nil || hand.picked == p.cable ? 1 : 0.3) } }
    if let q = hand.pull, q.moved, let s = source(q.from, plan, groups), let f = s.at { cable(f, q.at, s.of.ink, value(q.from), "hand", 1) }
  }

  // MARK: the hand

  private func touch(_ plan: BackPlan, _ groups: [BackGroup], _ here: [GlowInstrument.Row], _ cables: [Plugged]) -> some Gesture {
    DragGesture(minimumDistance: 0)
      .updating($touching) { _, on, _ in on = true }
      .onChanged { v in
        let p = BackPlan.Spot(x: Double(v.location.x), y: Double(v.location.y))
        if finger == nil {
          let u = plan.under(BackPlan.Spot(x: Double(v.startLocation.x), y: Double(v.startLocation.y)), plugs: cables.map { (cable: $0.cable, at: $0.at) })
          change { hand, all in hand.down(u, p, source: { r, n in groups[plan.rows[r].group].sources[n].from }, row: { $0 < here.count ? here[$0].key : nil }, &all) }
        } else {
          if hand.pull != nil { life.push("hand", ((finger?.x ?? p.x) - p.x) * 3) }
          change { hand, all in
            hand.move(p, &all)
            return true
          }
        }
        finger = p
      }
      .onEnded { _ in lets(plan, here, lost: false) }
  }
  private func lets(_ plan: BackPlan, _ here: [GlowInstrument.Row], lost: Bool) {
    guard let p = finger else { return }
    finger = nil
    let onto = plan.drop(p).flatMap { $0 < here.count ? here[$0].key : nil }
    change { hand, all in hand.up(onto: onto, lost: lost, &all) }
  }
  private func change(_ how: (inout BackHand, inout Cables) -> Bool) {
    var h = hand
    let before = desk.cables.all.count
    desk.cable { _ = how(&h, &$0) }
    if h.pull == nil, desk.cables.all.count > before, let one = desk.cables.all.last { life.push(one.row + one.from.word, 260) }
    hand = h
  }

  // MARK: the foot

  /// What a hand can do next.
  private var hint: String {
    if hand.full { return "\(of.name) has \(Cables.most) cables already. Pull one out first." }
    if hand.pull?.moved == true { return "Drop it on a knob, or let go to leave it out." }
    return hand.armed != nil ? "Now tap the knob it goes to." : "Pull a cable from a socket to a knob. Turn a ring to say how far."
  }

  @ViewBuilder private func foot(_ plan: BackPlan, _ groups: [BackGroup], pages: Int) -> some View {
    let f = plan.foot
    VStack(alignment: .leading, spacing: 6) {
      if let i = hand.picked, desk.cables.into(end, of.id).contains(i) { line(i, plan, groups) } else {
        HStack(spacing: 10) {
          Text(hint)
            .font(.look(15)).foregroundColor(Ink.cream.color).lineLimit(2).minimumScaleFactor(0.8)
          Spacer(minLength: 0)
          if plan.sourcePages > 1 { more("Other modules") {
            sources = (sources + 1) % plan.sourcePages
            hand.otherSources()
          } }
          if pages > 1 { more(knobs == 0 ? "More knobs" : "Next knobs") { turnPage(pages) } }
        }
        .frame(minHeight: 44)
        waiting(groups)
      }
    }
    .frame(width: f.width, height: f.height, alignment: .topLeading)
    .offset(x: f.x, y: f.y)
  }
  private func turnPage(_ pages: Int) {
    knobs = (knobs + 1) % pages
    hand.otherKnobs()
  }
  private func more(_ says: String, _ act: @escaping () -> Void) -> some View {
    Button(action: act) { Text(says) }.buttonStyle(Chip(fill: Ink.raised, size: 15, wide: false, round: 22, padding: 16)).fixedSize()
  }
  /// The picked cable: what it moves, how long a wave is, and the way to the module it comes from.
  private func line(_ i: Int, _ plan: BackPlan, _ groups: [BackGroup]) -> some View {
    let c = desk.cables.all[i], s = source(c.from, plan, groups)?.of, row = of.rows.first { $0.key == c.row }?.name ?? ""
    return VStack(alignment: .leading, spacing: 4) {
      HStack(spacing: 8) {
        Text(desk.says(c.from)).foregroundColor((s?.ink ?? Ink.quiet).color)
        Text("to \(row), \(BackHand.far(c.depth))").monospacedDigit().foregroundColor(Ink.cream.color)
      }
      .font(.look(16)).lineLimit(1).minimumScaleFactor(0.7).frame(height: 24)
      HStack(spacing: 6) {
        if case .wave(let w, let b) = c.from {
          Text("Beats").font(.look(14)).foregroundColor(Ink.quiet.color)
          ForEach(Cables.beats, id: \.self) { n in
            Button { desk.cable { $0.change(i) { $0.from = .wave(w, n) } } } label: { Text("\(n)") }
              .buttonStyle(Chip(on: n == b, fill: Ink.raised, lit: Ink.bone.high, size: 15, round: 22, padding: 4)).frame(maxWidth: 50)
              .accessibilityLabel(n == 1 ? "1 beat" : "\(n) beats").accessibilityAddTraits(n == b ? .isSelected : [])
          }
        } else if case .out(let e, _, _) = c.from, e != end, let g = groups.first(where: { g in s.map { g.sources.contains($0) } ?? false }) {
          more("Go to \((g.letter ?? "") + " " + g.name)") {
            hand.forget()
            desk.openBack(e)
          }
        }
        Spacer(minLength: 0)
        more("Pull it out") {
          change { hand, all in
            hand.pullOut(&all)
            return true
          }
        }
      }
    }
  }
  /// Cables that were made for another module in this seat hang here until it is back.
  @ViewBuilder private func waiting(_ groups: [BackGroup]) -> some View {
    let who = desk.cables.all.filter { $0.to == end && $0.module != of.id }
    if !who.isEmpty {
      HStack(spacing: 10) {
        ZStack {
          Image("back-rail").resizable().frame(width: 34 + 30 * CGFloat(min(4, who.count)), height: 24)
          HStack(spacing: -4) {
            ForEach(who.prefix(4).indices, id: \.self) { n in
              if let s = groups.flatMap({ $0.sources }).first(where: { BackSource.same($0.from, who[n].from) }) { Plug(sign: s.sign, ink: s.ink, size: 32) }
            }
          }
          .opacity(0.65)
        }
        Text(who.count == 1 ? "A cable waits for the module that was here." : "\(who.count) cables wait for the module that was here.")
          .font(.look(14, .medium)).foregroundColor(Ink.quiet.color).lineLimit(1).minimumScaleFactor(0.7)
      }
    }
  }
}

extension BackHand { static func far(_ d: Double) -> String { (d > 0.004 ? "+" : "") + "\(Int((d * 100).rounded())) %" } }

private extension View {
  func position(_ s: BackPlan.Spot) -> some View { position(x: CGFloat(s.x), y: CGFloat(s.y)) }
}

/// A rendered part of the back, whose corners stay as they are at any size.
private struct BackPart: View {
  let name: String
  let corner: CGFloat
  var body: some View {
    Image("back-" + name).resizable(capInsets: EdgeInsets(top: corner, leading: corner, bottom: corner, trailing: corner), resizingMode: .stretch).accessibilityHidden(true).allowsHitTesting(false)
  }
  /// (its picture has room round it: 56 for a socket of 46)
  static func jack(_ size: Double) -> some View {
    Image("back-jack").resizable().frame(width: size * 56 / 46, height: size * 56 / 46).shadow(color: .black.opacity(0.7), radius: 3, y: 2).accessibilityHidden(true).allowsHitTesting(false)
  }
}

/// A plug in the colour of what it comes from, with its sign.
private struct Plug: View {
  let sign: BackSource.Sign
  let ink: RGB
  let size: Double
  var body: some View {
    ZStack {
      Image("back-plug").resizable().colorMultiply(ink.mix(.white, 0.12).color).frame(width: size * 56 / 46, height: size * 56 / 46).shadow(color: .black.opacity(0.7), radius: 4, y: 4)
      Group {
        switch sign {
        case .letter(let l): Text(l).font(.look(size * 0.36, .title))
        case .swing: Swing().stroke(style: StrokeStyle(lineWidth: size * 0.055, lineCap: .round)).frame(width: size * 0.34, height: size * 0.22)
        case .rise: Rise().stroke(style: StrokeStyle(lineWidth: size * 0.055, lineCap: .round, lineJoin: .round)).frame(width: size * 0.28, height: size * 0.22)
        case .chance: Image(systemName: "dice.fill").font(.system(size: size * 0.3))
        case .across: Image(systemName: "arrow.left.and.right").font(.system(size: size * 0.28, weight: .bold))
        case .up: Image(systemName: "arrow.up.and.down").font(.system(size: size * 0.28, weight: .bold))
        case .press: Circle().frame(width: size * 0.2, height: size * 0.2)
        }
      }
      .foregroundColor(RGB(0x14110C).color)
    }
    .allowsHitTesting(false).accessibilityHidden(true)
  }
  private struct Swing: Shape {
    func path(in r: CGRect) -> Path { Path { p in p.addLines((0...16).map { i in CGPoint(x: r.minX + r.width * CGFloat(i) / 16, y: r.midY - r.height / 2 * CGFloat(sin(Double(i) / 8 * Double.pi))) }) } }
  }
  private struct Rise: Shape {
    func path(in r: CGRect) -> Path { Path { p in p.addLines([CGPoint(x: r.minX, y: r.maxY), CGPoint(x: r.maxX, y: r.minY), CGPoint(x: r.maxX, y: r.maxY)]) } }
  }
}

/// What moves at the back by itself: the cables' swing, and the waves. (The engine makes a wave where its cable ends and tells nobody,
/// so the picture keeps time by the song's beat: a swing and a rise are where the sound has them, a chance is only as lively.)
private final class BackLife: ObservableObject {
  var calm = false
  private var sways: [String: (at: Double, speed: Double)] = [:]
  private var last = 0.0
  private var beat = 0.0, seen = -1

  func tick(_ now: Double, _ live: GlowStage.Live, tempo: Double) {
    let dt = min(0.1, max(0, now - last))
    last = now
    beat += dt * tempo / 60
    let n = live.bar * 4 + live.beat
    if n != seen { (seen, beat) = (n, Double(n)) }
    let steps = max(1, Int((dt / 0.004).rounded(.up))), h = dt / Double(steps)
    for (k, s) in sways {
      var s = s
      for _ in 0..<steps {
        s.speed += h * (-90 * s.at - 3.4 * s.speed)
        s.at += h * s.speed
      }
      sways[k] = abs(s.at) + abs(s.speed) < 0.5 ? nil : s
    }
  }
  func push(_ key: String, _ speed: Double) {
    guard !calm else { return }
    var s = sways[key] ?? (at: 0, speed: 0)
    s.speed = max(-600, min(600, s.speed + speed))
    sways[key] = s
  }
  func sway(_ key: String) -> Double { sways[key]?.at ?? 0 }
  func value(_ f: Cables.From, _ lane: (Cables.From) -> Double) -> Double {
    guard case .wave(let w, let b) = f else { return lane(f) }
    let t = beat / Double(b), n = floor(t), p = t - n
    switch w {
    case .sine: return sin(2 * Double.pi * p)
    case .ramp: return 2 * p - 1
    case .chance:
      let r = sin((n + Double(b)) * 127.1) * 43758.5
      return 2 * (r - floor(r)) - 1
    }
  }
}

extension StageDesk {
  /// Every module that stands somewhere has a letter in the rack, in the order they stand in.
  func backGroups() -> [BackGroup] {
    var all = BackGroup.players((0..<GlowStage.tracks).map { Seats.name($0) }, (0..<GlowStage.tracks).map { Ink.track($0).main })
    all.append(.waves(Ink.bone.high))
    for h in Set((model?.steering ?? []).map { AtelierModel.hand(of: $0) }).sorted() { all.append(.steers(h, StageDesk.pad(h) + " steers")) }
    let letters = takers.map { $0.key }
    for g in givers {
      let l = letters.firstIndex(of: g.key).flatMap { UnicodeScalar(65 + $0 % 26) }.map { String(Character($0)) } ?? "+", ink = RGB(g.of.colours.first ?? 0x5AA9E6)
      all.append(BackGroup(name: g.of.name, letter: l, ink: ink, sources: g.of.gives.map { p in
        BackSource(from: .out(g.end, module: g.of.id, port: p.key), name: p.name, sign: .letter(l), ink: ink, wide: p.both)
      }))
    }
    return all
  }
  /// Where what a cable comes from is just now, -1 ... 1 (the waves: 0).
  func lane(_ f: Cables.From) -> Double {
    guard let engine = model?.engine, let n = Cables.lane(f, { stands($0, $1) }) else { return 0 }
    return Double(glow_lane_at(engine.raw, Int32(n)))
  }
  /// The back of the module at the other end of a cable.
  func openBack(_ e: Cables.End) {
    switch e {
    case .player(let t):
      synthFace = false
      step(to: t)
      synthFace = true
    case .effect(let tag):
      guard let p = chains.of.first(where: { $0.value.tag == tag })?.key else { return }
      open(place: p)
    }
    faceBack = true
  }
}
