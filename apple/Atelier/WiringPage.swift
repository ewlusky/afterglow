// ATELIER for the iPad – the wiring page: the list of modules at the left and the table beside it. What the page does is
// in plain code that is tested without a screen (WiringList.swift has the hands, WiringPlan.swift the table and its
// line, WiringLife.swift when the song is written and read); here are only the touches that are handed to it and the
// drawing.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
//
// The shapes are stand-ins, drawn with lines: each kind of thing has one function below (`WiringDraw`), so that a
// better drawing of it takes that function's place and nothing else changes.

import SwiftUI
import UIKit
import GlowKit

struct WiringPage: View {
  @EnvironmentObject private var desk: StageDesk

  var body: some View {
    let life = desk.wires
    ZStack(alignment: .bottomTrailing) {
      TimelineView(.animation(minimumInterval: 1.0 / 60)) { time in
        let now = time.date.timeIntervalSinceReferenceDate
        Canvas { gc, size in
          life.picture(now, Tabletop.Size(w: Double(size.width), h: Double(size.height)), desk)
          WiringDraw.page(&gc, size, life.list, life.plan)
        }
      }
      .accessibilityHidden(true)
      WiringTouches(life: life)
      Button { life.seeAll() } label: { Text("See all") }
        .buttonStyle(Chip(height: 44, size: 15, wide: false))
        .padding(14)
    }
    .clipped()
    .onDisappear { life.rest(desk) }
  }
}

// MARK: the touches

/// One view over the whole page: every finger on it is the plain code's, by a number of its own.
private struct WiringTouches: UIViewRepresentable {
  let life: WiringLife

  func makeUIView(context: Context) -> WiringTouchView {
    let v = WiringTouchView()
    v.life = life
    return v
  }
  func updateUIView(_ v: WiringTouchView, context: Context) { v.life = life }
}

final class WiringTouchView: UIView {
  var life: WiringLife?
  private var numbers: [ObjectIdentifier: Int] = [:]

  override init(frame: CGRect) {
    super.init(frame: frame)
    isMultipleTouchEnabled = true
    isExclusiveTouch = false
    backgroundColor = .clear
    isAccessibilityElement = true
    accessibilityTraits = .allowsDirectInteraction
    accessibilityLabel = "Wiring table"
  }
  required init?(coder: NSCoder) { fatalError("made in code") }

  /// The table in words, as it is when it is asked for.
  override var accessibilityValue: String? {
    get { life?.words }
    set { }
  }

  private func place(_ t: UITouch) -> Tabletop.Point {
    let at = t.location(in: self)
    return Tabletop.Point(x: Double(at.x), y: Double(at.y))
  }

  override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
    for t in touches {
      let used = Set(numbers.values), n = (1...).first { !used.contains($0) } ?? 1
      numbers[ObjectIdentifier(t)] = n
      life?.down(n, at: place(t), time: t.timestamp)
    }
  }
  override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
    for t in touches { if let n = numbers[ObjectIdentifier(t)] { life?.moved(n, at: place(t), time: t.timestamp) } }
  }
  override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
    for t in touches { if let n = numbers.removeValue(forKey: ObjectIdentifier(t)) { life?.up(n, at: place(t), time: t.timestamp) } }
  }
  override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {
    for t in touches { if let n = numbers.removeValue(forKey: ObjectIdentifier(t)) { life?.cancel(n) } }
  }
  override func willMove(toWindow window: UIWindow?) {
    if window == nil {
      for n in numbers.values { life?.cancel(n) }
      numbers = [:]
    }
    super.willMove(toWindow: window)
  }
}

// MARK: the drawing

/// The page in lines: stand-ins for the shapes to come. One function for each kind of thing.
enum WiringDraw {
  typealias Point = Tabletop.Point

  static func page(_ gc: inout GraphicsContext, _ size: CGSize, _ list: WiringList, _ plan: WiringPlan?) {
    let left = CGFloat(WiringList.width), table = CGSize(width: max(0, size.width - left), height: size.height)
    gc.fill(Path(CGRect(origin: .zero, size: size)), with: .color(Ink.table.color))
    if let p = plan {
      var t = gc
      t.clip(to: Path(CGRect(x: left, y: 0, width: table.width, height: table.height)))
      t.translateBy(x: left, y: 0)
      ground(&t, table, p)
      for g in p.gaps { gap(&t, rect(g), p.zoom) }
      let strands = p.strands
      for s in strands where s.does != nil { fiber(&t, s, p.zoom) }
      for s in p.shapes { thing(&t, s, p.zoom) }
      // (one in a hand lies over everything)
      for s in strands where s.does == nil { fiber(&t, s, p.zoom) }
    }
    shelf(&gc, size, list, plan)
    // (the shapes are stand-ins: the page says so itself until they are drawn)
    words(&gc, "Plain shapes for now. The look is still to come.", in: CGRect(x: left + 14, y: size.height - 36, width: max(0, table.width - 150), height: 22), size: 12, Ink.dim.color, middle: false)
    for c in list.carried { carried(&gc, c, list, plan) }
  }

  private static func rect(_ r: Tabletop.Rect) -> CGRect { CGRect(x: r.x, y: r.y, width: r.w, height: r.h) }
  private static func at(_ p: Point) -> CGPoint { CGPoint(x: p.x, y: p.y) }
  private static func ink(_ player: Int?) -> Ink { player.map { Ink.track($0) } ?? Ink.bone }

  /// Words in the middle of a rectangle (or from its left), on as many lines as it takes.
  private static func words(_ gc: inout GraphicsContext, _ s: String, in r: CGRect, size: Double, _ color: Color, middle: Bool = true) {
    guard r.width > 4, r.height > 4 else { return }
    let text = gc.resolve(Text(s).font(.look(CGFloat(size), .medium)).foregroundColor(color)), m = text.measure(in: r.size)
    gc.draw(text, in: CGRect(x: middle ? r.midX - m.width / 2 : r.minX, y: r.midY - m.height / 2, width: m.width, height: m.height))
  }

  /// A thing's name in its frame: whole words, as big as there is room for, and none when the table is seen so small
  /// that it could not be read (WiringPlan.name says which). On a plate, so that the thing's sign does not run through
  /// the letters.
  private static func name(_ gc: inout GraphicsContext, _ s: String, in r: CGRect, size: Double, _ color: Color) {
    func text(_ words: String, _ letters: Double) -> GraphicsContext.ResolvedText {
      gc.resolve(Text(words).font(.look(CGFloat(letters), .medium)).foregroundColor(color))
    }
    let box = Tabletop.Size(w: Double(r.width), h: Double(r.height)), far = CGSize(width: 4000, height: 4000)
    let set = WiringPlan.name(s, in: box, size: size, least: 7) { (words: String) -> Tabletop.Size in
      let m: CGSize = text(words, size).measure(in: far)
      return Tabletop.Size(w: Double(m.width), h: Double(m.height))
    }
    guard !set.lines.isEmpty else { return }
    let all: Double = set.high * Double(set.lines.count), x = Double(r.midX), top: Double = Double(r.midY) - all / 2
    let plate = CGRect(x: x - set.wide / 2 - 2, y: top - 1, width: set.wide + 4, height: all + 2)
    gc.fill(Path(roundedRect: plate, cornerRadius: 3), with: .color(Ink.board.color.opacity(0.88)))
    for (k, line) in set.lines.enumerated() { gc.draw(text(line, set.size), at: CGPoint(x: x, y: top + set.high * (Double(k) + 0.5))) }
  }

  /// The table's ground: a grid that lies on the table, so that it is seen to move and to come nearer.
  static func ground(_ gc: inout GraphicsContext, _ size: CGSize, _ p: WiringPlan) {
    let step = 56 * p.zoom, from = p.origin
    guard step >= 10, step.isFinite, from.real else { return }
    var lines = Path()
    var x = from.x.truncatingRemainder(dividingBy: step)
    if x < 0 { x += step }
    while x < Double(size.width) {
      lines.move(to: CGPoint(x: x, y: 0))
      lines.addLine(to: CGPoint(x: x, y: Double(size.height)))
      x += step
    }
    var y = from.y.truncatingRemainder(dividingBy: step)
    if y < 0 { y += step }
    while y < Double(size.height) {
      lines.move(to: CGPoint(x: 0, y: y))
      lines.addLine(to: CGPoint(x: Double(size.width), y: y))
      y += step
    }
    gc.stroke(lines, with: .color(Ink.edge.color.opacity(0.45)), lineWidth: 1)
  }

  /// Where the effects in a hand would be set down.
  static func gap(_ gc: inout GraphicsContext, _ r: CGRect, _ zoom: Double) {
    gc.stroke(Path(roundedRect: r.insetBy(dx: 3, dy: 3), cornerRadius: CGFloat(8 * zoom)), with: .color(Ink.cream.color.opacity(0.75)), style: StrokeStyle(lineWidth: 1.5, dash: [5, 4]))
  }

  /// A fiber: in its player's colour, in dashes when it steers or moves a knob, lit as far as its light has run.
  static func fiber(_ gc: inout GraphicsContext, _ s: WiringPlan.Strand, _ zoom: Double) {
    guard let first = s.points.first, s.points.count > 1 else { return }
    var line = Path()
    line.move(to: at(first))
    for q in s.points.dropFirst() { line.addLine(to: at(q)) }
    let of = ink(s.player), wide = CGFloat(max(1.5, 3 * zoom) + 3 * s.pulse)
    let knob = s.does == .steers || s.does == .gives, dashes: [CGFloat] = knob ? [7, 6] : []
    let style = StrokeStyle(lineWidth: wide, lineCap: .round, lineJoin: .round, dash: dashes)
    guard s.does != nil else {
      // (in a hand: light when the rules would take it, red when not; on its way back it fades)
      var color: Color = of.high.color.opacity(s.done ? 0.45 : 0.85)
      if let would = s.would { color = would ? Ink.cream.color : Ink.redWord.color }
      gc.stroke(line, with: .color(color), style: style)
      return
    }
    if s.picked { gc.stroke(line, with: .color(Ink.cream.color.opacity(0.9)), style: StrokeStyle(lineWidth: wide + 6, lineCap: .round, lineJoin: .round)) }
    gc.stroke(line, with: .color(of.rest.color), style: style)
    let lit = CGFloat(max(0, min(1, s.lit)))
    let from: CGFloat = s.back ? 1 - lit : 0, to: CGFloat = s.back ? 1 : lit, glow: RGB = of.main.mix(of.hot, 0.7 * s.pulse)
    gc.stroke(line.trimmedPath(from: from, to: to), with: .color(glow.color), style: style)
    if lit < 1 {
      let r = Double(wide) + 3
      gc.fill(Path(ellipseIn: CGRect(x: s.head.x - r, y: s.head.y - r, width: 2 * r, height: 2 * r)), with: .color(of.hot.color))
    }
  }

  /// A thing: a frame with a corner to pull a fiber from at each of its four, a sign of its kind, and its name.
  static func thing(_ gc: inout GraphicsContext, _ s: WiringPlan.Shape, _ zoom: Double) {
    let r = rect(s.frame), of = ink(s.player), line = (s.lit ? of.high : of.rest).color
    let frame = Path(roundedRect: r, cornerRadius: CGFloat(6 * zoom))
    gc.fill(frame, with: .color(Ink.board.color.opacity(0.94)))
    var sign = gc
    sign.opacity = s.lit ? 0.5 : 0.3
    switch s.kind {
    case .instrument: instrument(&sign, r, line)
    case .sound: sound(&sign, r, line)
    case .effect: effect(&sign, r, line)
    case .out: out(&sign, r, line)
    }
    gc.stroke(frame, with: .color(line), lineWidth: s.held ? 3.5 : 2)
    let dot = max(2.5, 4.5 * zoom)
    for c in s.frame.corners { gc.fill(Path(ellipseIn: CGRect(x: c.x - dot, y: c.y - dot, width: 2 * dot, height: 2 * dot)), with: .color(line)) }
    name(&gc, s.name, in: r.insetBy(dx: 2, dy: 2), size: max(11, min(14, 13 * zoom)), Ink.cream.color)
  }

  /// An instrument: rows of keys or pads.
  static func instrument(_ gc: inout GraphicsContext, _ r: CGRect, _ line: Color) {
    var p = Path()
    let left = Double(r.minX), wide = Double(r.width), top = Double(r.minY) + Double(r.height) * 0.18, bottom = Double(r.maxY) - Double(r.height) * 0.18
    for k in 1..<6 {
      let x = left + wide * Double(k) / 6
      p.move(to: CGPoint(x: x, y: top))
      p.addLine(to: CGPoint(x: x, y: bottom))
    }
    gc.stroke(p, with: .color(line), lineWidth: 1.5)
  }
  /// A sound: a ring in a ring.
  static func sound(_ gc: inout GraphicsContext, _ r: CGRect, _ line: Color) {
    let side = Double(min(r.width, r.height)), x = Double(r.midX), y = Double(r.midY)
    for k in [0.84, 0.5] {
      let d = side * k
      gc.stroke(Path(ellipseIn: CGRect(x: x - d / 2, y: y - d / 2, width: d, height: d)), with: .color(line), lineWidth: 1.5)
    }
  }
  /// An effect: a square on its corner.
  static func effect(_ gc: inout GraphicsContext, _ r: CGRect, _ line: Color) {
    var p = Path()
    let room: CGFloat = 5
    p.move(to: CGPoint(x: r.midX, y: r.minY + room))
    p.addLine(to: CGPoint(x: r.maxX - room, y: r.midY))
    p.addLine(to: CGPoint(x: r.midX, y: r.maxY - room))
    p.addLine(to: CGPoint(x: r.minX + room, y: r.midY))
    p.closeSubpath()
    gc.stroke(p, with: .color(line), lineWidth: 1.5)
  }
  /// Out: a speaker.
  static func out(_ gc: inout GraphicsContext, _ r: CGRect, _ line: Color) {
    let wide = Double(min(r.width, r.height)) * 0.7, x = Double(r.midX), high = Double(r.height)
    let rings: [(d: Double, y: Double)] = [(wide, Double(r.midY) + high * 0.14), (wide * 0.42, Double(r.minY) + high * 0.2)]
    for ring in rings {
      gc.stroke(Path(ellipseIn: CGRect(x: x - ring.d / 2, y: ring.y - ring.d / 2, width: ring.d, height: ring.d)), with: .color(line), lineWidth: 1.5)
    }
  }

  /// The list at the left: each module with a sign of what it is (a ring plays, a square works on what plays).
  static func shelf(_ gc: inout GraphicsContext, _ size: CGSize, _ list: WiringList, _ plan: WiringPlan?) {
    let wide = CGFloat(WiringList.width), all = CGRect(x: 0, y: 0, width: wide, height: size.height)
    gc.fill(Path(all), with: .color(Ink.board.color))
    var inner = gc
    inner.clip(to: Path(all))
    for row in list.rows {
      let r = rect(row.frame)
      inner.fill(Path(roundedRect: r, cornerRadius: 10), with: .color(Ink.raised.color.opacity(row.carried ? 0.45 : 1)))
      let mark = CGRect(x: r.minX + 12, y: r.midY - 7, width: 14, height: 14)
      inner.stroke(row.isEffect ? Path(roundedRect: mark, cornerRadius: 3) : Path(ellipseIn: mark), with: .color(Ink.quiet.color), lineWidth: 1.5)
      words(&inner, row.name, in: CGRect(x: mark.maxX + 10, y: r.minY + 2, width: r.maxX - mark.maxX - 16, height: r.height - 4), size: 14, (row.carried ? Ink.dim : Ink.cream).color, middle: false)
    }
    // (there is more of it: an arrow at that end)
    let more = list.more
    if more.above { arrow(&inner, CGPoint(x: wide / 2, y: 10), up: true, wide: wide) }
    if more.below { arrow(&inner, CGPoint(x: wide / 2, y: size.height - 10), up: false, wide: wide) }
    // (a thing of the table is carried over it: what letting go here does)
    let leaving = plan?.leaving
    if let l = leaving {
      gc.fill(Path(all), with: .color(Ink.table.color.opacity(0.72)))
      words(&gc, l.goes ? "Put away" : "Stays on the table", in: all.insetBy(dx: 12, dy: 12), size: 16, (l.goes ? Ink.cream : Ink.redWord).color)
    }
    var edge = Path()
    edge.move(to: CGPoint(x: wide - 0.5, y: 0))
    edge.addLine(to: CGPoint(x: wide - 0.5, y: size.height))
    var rim: RGB = Ink.edge
    if let l = leaving { rim = l.goes ? Ink.cream : Ink.redWord }
    gc.stroke(edge, with: .color(rim.color), lineWidth: leaving == nil ? 1 : 3)
  }
  /// An arrow at an end of the list, on a band of the list's own colour: it does not lie in a module's name.
  private static func arrow(_ gc: inout GraphicsContext, _ at: CGPoint, up: Bool, wide: CGFloat) {
    gc.fill(Path(CGRect(x: 0, y: at.y - 12, width: wide, height: 24)), with: .color(Ink.board.color.opacity(0.92)))
    let d: CGFloat = up ? -5 : 5
    var p = Path()
    p.move(to: CGPoint(x: at.x - 9, y: at.y - d))
    p.addLine(to: CGPoint(x: at.x, y: at.y + d))
    p.addLine(to: CGPoint(x: at.x + 9, y: at.y - d))
    gc.stroke(p, with: .color(Ink.cream.color), style: StrokeStyle(lineWidth: 2.5, lineCap: .round, lineJoin: .round))
  }

  /// A module on its way from the list to the table, under its finger: as big as it will stand there, in dashes while
  /// letting go would not set it down.
  static func carried(_ gc: inout GraphicsContext, _ c: WiringList.Carry, _ list: WiringList, _ plan: WiringPlan?) {
    guard list.entries.indices.contains(c.entry) else { return }
    let e = list.entries[c.entry], size = plan?.size(of: e.def.kind) ?? Tabletop.Size(w: 76, h: 76)
    let r = CGRect(x: c.at.x - size.w / 2, y: c.at.y - size.h / 2, width: size.w, height: size.h)
    let frame = Path(roundedRect: r, cornerRadius: 6)
    gc.fill(frame, with: .color(Ink.board.color.opacity(0.85)))
    let dashes: [CGFloat] = c.lands ? [] : [5, 4]
    gc.stroke(frame, with: .color((c.lands ? Ink.cream : Ink.dim).color), style: StrokeStyle(lineWidth: 2, dash: dashes))
    name(&gc, e.name, in: r.insetBy(dx: 2, dy: 2), size: 12, Ink.cream.color)
  }
}
