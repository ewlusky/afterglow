// ATELIER for the iPad – a synth's own face: the drawing its maker gave it (modules/CONTRACT.md, `look`), with its knobs on it
// and what moves with the sound.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import UIKit
import GlowKit

struct SynthFace: View {
  @EnvironmentObject private var desk: StageDesk
  let s: (id: String, of: GlowInstrument, sound: Int)
  let face: GlowInstrument.Face
  let ink: Ink
  let words: RGB
  /// It lies under the same face, opened large: nothing on it moves.
  var under = false

  /// How large a drawing stands in a room, and whether a finger can still turn its smallest knob.
  static func scale(_ f: GlowInstrument.Face, width: Double, height: Double) -> Double { max(0, min(width / 1000, height / f.height)) }
  static func fits(_ f: GlowInstrument.Face, width: Double, height: Double) -> Bool { scale(f, width: width, height: height) * (f.least > 0 ? f.least : 60) >= 40 }

  var body: some View {
    GeometryReader { geo in
      let k = SynthFace.scale(face, width: Double(geo.size.width), height: Double(geo.size.height))
      ZStack(alignment: .topLeading) {
        if let art = face.art { SynthArt(module: s.of.id, file: art).frame(width: 1000 * k, height: face.height * k).accessibilityHidden(true) }
        // (the module draws it itself: then it lists nothing, and its own code says each frame what is seen and what a finger can take)
        if let d = face.draws { DrawnFace(s: s, draws: d, k: k, under: under).frame(width: 1000 * k, height: face.height * k) }
        ForEach(Array(face.items.enumerated()), id: \.offset) { _, i in
          item(i, k).frame(width: i.w * k, height: i.h * k).offset(x: i.x * k, y: i.y * k)
        }
      }
      .frame(width: 1000 * k, height: face.height * k, alignment: .topLeading)
      .clipShape(RoundedRectangle(cornerRadius: 12, style: .continuous))
      .frame(width: geo.size.width, height: geo.size.height)
    }
    .onDisappear {
      desk.model?.hand(s.id)?.watch(false)
      desk.facePadsUp()
    }
  }

  private func font(_ size: Double, _ letters: String? = nil) -> Font { SynthFace.font(size, letters ?? s.of.letters) }
  static func font(_ size: Double, _ letters: String) -> Font {
    switch letters {
    case "wide": return .system(size: size, weight: .semibold).width(.expanded)
    case "narrow": return .system(size: size, weight: .semibold).width(.compressed)
    case "round": return .system(size: size, weight: .semibold, design: .rounded)
    case "serif": return .system(size: size, weight: .semibold, design: .serif)
    case "mono": return .system(size: size, weight: .medium, design: .monospaced)
    default: return .look(size)
    }
  }

  /// Drawn again thirty times a second with the numbers the module writes.
  private func moving<What: View>(_ what: @escaping ([Float]) -> What) -> some View {
    TimelineView(.animation(minimumInterval: 1.0 / 30, paused: under)) { _ in what(now()) }
  }
  private func now() -> [Float] {
    guard let hand = desk.model?.hand(s.id) else { return [] }
    hand.watch(true)          // (a copy that came into its slot just now does not know yet that it is seen)
    return hand.view
  }

  @ViewBuilder private func item(_ i: GlowInstrument.Item, _ k: Double) -> some View {
    switch i.what {
    case .text:
      line(i.text, i, k)
    case .value:
      let r = row(i, 0)
      line(r.of.says(r.value), i, k).accessibilityHidden(true)
    case .picture:
      if !i.rows.isEmpty {
        let r = row(i, 0), p = i.moved(r.of, r.value)
        moved(i, k, p).animation(r.of.steps ? .easeOut(duration: 0.12) : nil, value: p)
      } else if let by = i.by { moving { v in moved(i, k, v.indices.contains(by) ? Double(min(1, max(0, v[by]))) : 0) } } else { moved(i, k, 0) }
    case .curve:
      moving { v in
        Canvas { gc, size in
          let y = (0..<i.count).map { n in v.indices.contains(i.from + n) ? Double(min(1, max(0, v[i.from + n]))) : 0 }
          SynthFace.curve(gc, y, i, Double(size.width), Double(size.height), k, (i.colour.map { RGB($0) } ?? ink.high).color)
        }
      }
      .blendMode(i.adds ? .plusLighter : .normal)
      .allowsHitTesting(false).accessibilityHidden(true)
    case .knob:
      let r = row(i, 0)
      FaceKnob(style: i.style, name: r.of.name, value: r.of.travel(r.value), flip: i.flip, says: face.items.contains { $0.what == .value && $0.rows == i.rows } && i.style == "none" ? "" : r.of.says(r.value), spoken: r.of.says(r.value), reset: r.of.travel(s.of.sounds[s.sound].knobs[i.rows[0]]), k: k, ink: ink, words: words, font: font(18 * k)) { p in desk.turn(s, i.rows[0], to: r.of.value(at: p)) }
    case .toggle:
      let r = row(i, 0), on = r.value > 0.5
      Button { desk.turn(s, i.rows[0], to: on ? 0 : 1) } label: { plate(r.of.name, i, k, lit: on, under: nil) }
        .buttonStyle(Pressed()).accessibilityLabel(r.of.name).accessibilityValue(r.of.says(r.value))
    case .choice:
      let r = row(i, 0)
      Menu {
        ForEach(Int(r.of.min)...max(Int(r.of.min), Int(r.of.max)), id: \.self) { n in Way(words: r.of.says(Double(n)), on: n == Int(r.value)) { desk.turn(s, i.rows[0], to: Double(n)) } }
      } label: { plate(r.of.says(r.value), i, k, lit: false, under: r.of.name) }
        .accessibilityLabel(r.of.name).accessibilityValue(r.of.says(r.value))
    case .envelope, .steps:
      let all = i.rows.indices.map { row(i, $0) }
      SynthSteps(names: all.map { $0.of.name }, says: all.map { $0.of.says($0.value) }, values: all.map { $0.of.travel($0.value) }, ink: ink) { n, p in desk.turn(s, i.rows[n], to: all[n].of.value(at: p)) }
    case .pad:
      ZStack {
        if i.style != "none" { plate(i.text, i, k, lit: false, under: nil) }
        PadHost(down: { desk.facePad(i.note, strike: $0) }, lean: { desk.facePad(i.note, up: $0, press: $1) }, up: { desk.facePad(up: i.note) })
      }
      .accessibilityElement()
      .accessibilityLabel(i.text)
      .accessibilityAddTraits(.allowsDirectInteraction)
    case .field:
      let x = row(i, 0), y = row(i, 1)
      FaceField(bare: i.style == "none", names: (x.of.name, y.of.name), at: (x.of.travel(x.value), y.of.travel(y.value)), k: k, ink: ink, words: words, font: font(18 * k)) { p, q in
        desk.turn(s, i.rows[0], to: x.of.value(at: p))
        desk.turn(s, i.rows[1], to: y.of.value(at: q))
      }
    }
  }

  private func line(_ says: String, _ i: GlowInstrument.Item, _ k: Double) -> some View {
    Text(says).font(font(i.size * k, i.letters)).foregroundColor((i.colour.map { RGB($0) } ?? words).color).lineLimit(1).minimumScaleFactor(0.5)
      .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: i.align == "center" ? .center : i.align == "right" ? .trailing : .leading).allowsHitTesting(false)
  }

  /// The numbers a module writes, as a line, a filled shape, one mirrored round its middle, bars, dots, or a ring (0 at half
  /// the way out, 1 at the edge). modules/kit/face.py draws the same.
  private static func curve(_ gc: GraphicsContext, _ y: [Double], _ i: GlowInstrument.Item, _ w: Double, _ h: Double, _ k: Double, _ colour: Color) {
    guard y.count > 1 else { return }
    // (a line all at 0: the module has not run yet)
    if i.draw == "line", !y.contains(where: { $0 > 0 }) { return }
    let n = y.count, thick = max(1, i.line * k), step = w / Double(n - 1)
    var p = Path(), full = false
    func top(_ j: Int) -> CGPoint { CGPoint(x: Double(j) * step, y: h * (1 - y[j])) }
    func half(_ j: Int, _ side: Double) -> CGPoint { CGPoint(x: Double(j) * step, y: h / 2 * (1 - side * y[j])) }
    func round(_ j: Int) -> CGPoint {
      let a: Double = 2 * Double.pi * Double(j) / Double(n) - Double.pi / 2
      let q: Double = min(w, h) / 2 * (0.5 + 0.5 * y[j])
      return CGPoint(x: w / 2 + q * cos(a), y: h / 2 + q * sin(a))
    }
    switch i.draw {
    case "bars":
      let one = w / Double(n)
      for (j, v) in y.enumerated() { p.addRect(CGRect(x: (Double(j) + 0.15) * one, y: h * (1 - v), width: 0.7 * one, height: max(1, h * v))) }
      full = true
    case "dots":
      for (j, v) in y.enumerated() { p.addEllipse(in: CGRect(x: Double(j) * step - thick, y: h * (1 - v) - thick, width: 2 * thick, height: 2 * thick)) }
      full = true
    case "ring":
      p.addLines((0..<n).map { round($0) })
      p.closeSubpath()
    case "mirror":
      p.addLines((0..<n).map { half($0, 1) })
      for j in (0..<n).reversed() { p.addLine(to: half(j, -1)) }
      p.closeSubpath()
      full = true
    case "fill":
      p.addLines((0..<n).map { top($0) })
      p.addLine(to: CGPoint(x: w, y: h))
      p.addLine(to: CGPoint(x: 0, y: h))
      p.closeSubpath()
      full = true
    default:
      p.addLines((0..<n).map { top($0) })
    }
    let shine: [(Double, Double)] = i.glow ? [(6, 0.10), (3, 0.22)] : []
    for (wide, faint) in shine { gc.stroke(p, with: .color(colour.opacity(faint)), style: StrokeStyle(lineWidth: thick * wide, lineCap: .round, lineJoin: .round)) }
    if full { gc.fill(p, with: .color(colour)) } else { gc.stroke(p, with: .color(colour), style: StrokeStyle(lineWidth: thick, lineCap: .round, lineJoin: .round)) }
  }

  private func row(_ i: GlowInstrument.Item, _ n: Int) -> (of: GlowInstrument.Row, value: Double) { (of: s.of.rows[i.rows[n]], value: desk.knob(s, i.rows[n])) }

  private func moved(_ i: GlowInstrument.Item, _ k: Double, _ p: Double) -> some View {
    let grown = i.move == "grow" ? 1 + (i.to - 1) * p : 1
    return SynthArt(module: s.of.id, file: i.file)
      .scaleEffect(grown)
      .rotationEffect(.degrees(i.move == "turn" ? i.to * p : 0))
      .offset(x: i.move == "right" ? i.to * p * k : 0, y: i.move == "up" ? -i.to * p * k : 0)
      .opacity(i.seen(p))
      .blendMode(i.adds ? .plusLighter : .normal)
      .allowsHitTesting(false)
      .accessibilityHidden(true)
  }

  /// A box with a word in it, over `under`. (The box leaves 24 of the item's height to the name, as the kit's face.py draws it.)
  @ViewBuilder private func plate(_ says: String, _ i: GlowInstrument.Item, _ k: Double, lit: Bool, under: String?) -> some View {
    if i.style == "none" { Color.clear.contentShape(Rectangle()) } else {
      VStack(spacing: 0) {
        Text(says).font(font(18 * k)).foregroundColor((lit ? (ink.main.light ? RGB.black : .white) : words).color).lineLimit(1).minimumScaleFactor(0.5)
          .padding(.horizontal, 6 * k)
          .frame(maxWidth: .infinity, maxHeight: .infinity)
          .background(RoundedRectangle(cornerRadius: 12 * k, style: .continuous).fill((lit ? ink.main : ink.button).color))
          .overlay(RoundedRectangle(cornerRadius: 12 * k, style: .continuous).stroke(ink.main.color, lineWidth: max(1, 2 * k)))
        // (a pad has its name on it, and all its place)
        if i.what != .pad { Text(under ?? " ").font(font(16 * k)).foregroundColor(words.color).lineLimit(1).minimumScaleFactor(0.5).frame(maxWidth: .infinity).frame(height: min(24, i.h / 2) * k) }
      }
      .contentShape(Rectangle())
    }
  }
}

/// A picture of a module: a drawing from the app's store, anything else from the module's own folder.
struct SynthArt: View {
  let module: String
  let file: String
  /// The pictures read so far, up to 160 MB of them unpacked (about two of the largest faces), and none after a warning that memory is short.
  private static let read: NSCache<NSString, UIImage> = {
    let c = NSCache<NSString, UIImage>()
    c.totalCostLimit = 160 << 20
    NotificationCenter.default.addObserver(c, selector: #selector(NSCache<NSString, UIImage>.removeAllObjects), name: UIApplication.didReceiveMemoryWarningNotification, object: nil)
    return c
  }()

  static func image(module: String, file: String) -> UIImage? {
    if file.hasSuffix(".svg") { return UIImage(named: GlowInstrument.drawing(module, file)) }
    let name = (module + "/" + file) as NSString
    if let had = SynthArt.read.object(forKey: name) { return had }
    guard let url = GlowLibrary.file(of: module, file), let new = UIImage(contentsOfFile: url.path) else { return nil }
    SynthArt.read.setObject(new, forKey: name, cost: Int(new.size.width * new.scale * new.size.height * new.scale) * 4)
    return new
  }
  var body: some View { if let p = SynthArt.image(module: module, file: file) { Image(uiImage: p).resizable() } else { Color.clear } }
}

/// A face the module draws itself (modules/agm.h, "A face the module draws itself"): its own code lists sixty times a second what
/// is seen, GlowCore makes the list safe, and this paints it by the rules modules/kit/list.js paints by (CONTRACT.md has them).
/// A finger takes what the face says can be taken, up to four at once, and what the face turns goes the way every knob goes.
/// With Reduce Motion the module is told, and then moves only what is heard and what a finger does.
private struct DrawnFace: View {
  @EnvironmentObject private var desk: StageDesk
  @Environment(\.accessibilityReduceMotion) private var calm
  let s: (id: String, of: GlowInstrument, sound: Int)
  let draws: GlowInstrument.Draws
  let k: Double
  /// It lies under the same face, opened large: it stands as it is.
  let under: Bool
  @State private var life = DrawnLife()

  var body: some View {
    ZStack(alignment: .topLeading) {
      TimelineView(.animation(minimumInterval: 1.0 / 60, paused: under)) { t in
        let value = tick(t.date)
        Canvas { gc, _ in
          guard let f = life.face else { return }
          DrawnFace.paint(gc, k: k, entries: f.entries, corners: f.corners, pictures: life.pictures, words: draws.words, rows: s.of.rows, value: value, letters: s.of.letters)
        }
      }
      .accessibilityHidden(true)
      .allowsHitTesting(false)      // (or the drawing takes a touch where nothing can be taken, and what lies under the face never gets it)
      DrawnTouch(life: life, asked: { asked($0) }).accessibilityHidden(true)
      // what a finger can take, for VoiceOver and for a switch: each row of each handle where the handle lies (looked for twice a second)
      TimelineView(.periodic(from: .now, by: 0.5)) { _ in
        ZStack(alignment: .topLeading) {
          ForEach(reach(), id: \.id) { r in
            Color.clear
              .accessibilityElement()
              .accessibilityLabel(r.of.name)
              .accessibilityValue(r.of.says(desk.knob(s, r.row)))
              .accessibilityAdjustableAction { d in nudge(r.row, d == .increment ? 1 : -1) }
              .frame(width: r.w * k, height: r.h * k).offset(x: r.x * k, y: r.y * k)
          }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
      }
      .allowsHitTesting(false)
    }
  }

  /// The module's list for this moment, and each row as it stands. What the face turns is turned after the screen is drawn.
  private func tick(_ at: Date) -> [Double] {
    life.open(s.of)
    let value = s.of.rows.indices.map { desk.knob(s, $0) }, hand = desk.model?.hand(s.id)
    hand?.watch(true)           // (a copy that came into its slot just now does not know yet that it is seen)
    let turned = life.frame(at: at, value: value, seen: hand?.view ?? [], song: hand?.song, calm: calm)
    // (a knob must not be turned while the screen is being put together)
    if !turned.isEmpty { DispatchQueue.main.async { for t in turned where s.of.rows.indices.contains(t.row) { desk.turn(s, t.row, to: t.to) } } }
    return value
  }

  /// A finger went up: a tap steps a switch or a choice on, two taps send rows back to where the sound has them.
  private func asked(_ what: GlowDrawnFace.Asked) {
    switch what {
    case .nothing: break
    case .step(let row):
      if s.of.rows.indices.contains(row), let f = life.face { desk.turn(s, row, to: f.stepped(row, from: desk.knob(s, row))) }
    case .home(let rows):
      for row in rows where s.of.rows.indices.contains(row) { desk.turn(s, row, to: s.of.sounds[s.sound].knobs[row]) }
    }
  }

  private struct Reach { let id: String, row: Int, of: GlowInstrument.Row, x: Double, y: Double, w: Double, h: Double }
  /// Each row a handle moves, with its part of the handle's place: two rows share it side by side.
  private func reach() -> [Reach] {
    (life.face?.handles ?? []).enumerated().flatMap { n, h -> [Reach] in
      let rows = h.rows.filter { s.of.rows.indices.contains($0) }, wide = h.w / Double(max(1, rows.count))
      return rows.enumerated().map { i, row in Reach(id: "\(n).\(row)", row: row, of: s.of.rows[row], x: h.x + Double(i) * wide, y: h.y, w: wide, h: h.h) }
    }
  }
  /// A step up or down without a finger on the glass: a twentieth of the way, or one for a row of whole numbers.
  private func nudge(_ row: Int, _ by: Double) {
    let r = s.of.rows[row], v = desk.knob(s, row)
    desk.turn(s, row, to: r.steps ? min(r.max, max(r.min, v + by)) : r.value(at: min(1, max(0, r.travel(v) + 0.05 * by))))
  }

  private static func colour(_ c: UInt32) -> Color {
    let p = GlowDrawn.parts(c)
    return Color(.sRGB, red: p.r, green: p.g, blue: p.b, opacity: p.a)
  }
  /// The line through an entry's corners, straight or smooth.
  private static func path(_ e: GlowDrawn.Entry, _ corners: [GlowDrawn.Point], closed: Bool) -> Path {
    var p = Path()
    guard e.first >= 0, e.count >= 2, e.first + e.count <= corners.count else { return p }
    let c = Array(corners[e.first..<(e.first + e.count)])
    if e.flags.contains(.pairs) {                 // (every two corners a stroke of their own)
      for k in stride(from: 0, to: c.count - 1, by: 2) {
        p.move(to: CGPoint(x: c[k].x, y: c[k].y))
        p.addLine(to: CGPoint(x: c[k + 1].x, y: c[k + 1].y))
      }
      return p
    }
    p.move(to: CGPoint(x: c[0].x, y: c[0].y))
    if e.flags.contains(.smooth) {
      for q in GlowDrawn.smooth(c, closed: closed) { p.addCurve(to: CGPoint(x: q.to.x, y: q.to.y), control1: CGPoint(x: q.c1.x, y: q.c1.y), control2: CGPoint(x: q.c2.x, y: q.c2.y)) }
    } else {
      for q in c.dropFirst() { p.addLine(to: CGPoint(x: q.x, y: q.y)) }
    }
    if closed { p.closeSubpath() }
    return p
  }

  /// An oval or a part of it (GlowDrawn.arc). wedge: from the middle, as a filled part is.
  private static func oval(_ cx: Double, _ cy: Double, _ rx: Double, _ ry: Double, from: Double, to: Double, wedge: Bool, close: Bool) -> Path {
    let a = GlowDrawn.arc(cx: cx, cy: cy, rx: rx, ry: ry, from: from, to: to)
    var p = Path()
    if wedge {
      p.move(to: CGPoint(x: cx, y: cy))
      p.addLine(to: CGPoint(x: a.start.x, y: a.start.y))
    } else { p.move(to: CGPoint(x: a.start.x, y: a.start.y)) }
    for q in a.pieces { p.addCurve(to: CGPoint(x: q.to.x, y: q.to.y), control1: CGPoint(x: q.c1.x, y: q.c1.y), control2: CGPoint(x: q.c2.x, y: q.c2.y)) }
    if close { p.closeSubpath() }
    return p
  }

  /// Paints a list. k: how large the face stands (its own width is 1000). The list is safe already (modules/kit/list.h): every
  /// picture, word and row it names is there, every number is a number, and what opens is closed.
  static func paint(_ whole: GraphicsContext, k: Double, entries: [GlowDrawn.Entry], corners: [GlowDrawn.Point], pictures: [UIImage?], words: [String], rows: [GlowInstrument.Row], value: [Double], letters: String) {
    var gc = whole, seen = 1.0
    var open: [(gc: GraphicsContext, seen: Double)] = [], had: [Int: GraphicsContext.ResolvedImage] = [:]
    gc.scaleBy(x: CGFloat(k), y: CGFloat(k))
    for e in entries {
      let adds = e.flags.contains(.add)
      switch e.what {
      case .picture:
        guard pictures.indices.contains(e.id), let im = pictures[e.id] else { continue }
        let r = had[e.id] ?? gc.resolve(Image(uiImage: im))
        had[e.id] = r
        var g = gc
        g.opacity = seen * e.a
        g.blendMode = adds ? .plusLighter : .normal
        if e.p.0 <= 0, e.p.1 <= 0, e.p.2 >= 1, e.p.3 >= 1 { g.draw(r, in: CGRect(x: e.x, y: e.y, width: e.w, height: e.h)) } else {
          // (a part of the file: the whole of it lies so that the part fills the box, and the rest is cut off)
          let w = GlowDrawn.whole(part: (e.p.0, e.p.1, e.p.2, e.p.3), box: (e.x, e.y, e.w, e.h))
          g.clip(to: Path(CGRect(x: e.x, y: e.y, width: e.w, height: e.h)))
          g.draw(r, in: CGRect(x: w.x, y: w.y, width: w.w, height: w.h))
        }
      case .shape:
        gc.opacity = seen
        gc.blendMode = adds ? .plusLighter : .normal
        // (two colours: from the first at one place to the second at another)
        if e.flags.contains(.run) {
          gc.fill(path(e, corners, closed: true), with: .linearGradient(Gradient(colors: [colour(e.colour), colour(e.colour2)]), startPoint: CGPoint(x: e.p.0, y: e.p.1), endPoint: CGPoint(x: e.p.2, y: e.p.3)))
        } else { gc.fill(path(e, corners, closed: true), with: .color(colour(e.colour))) }
      case .line:
        gc.opacity = seen
        gc.blendMode = adds ? .plusLighter : .normal
        let round = e.flags.contains(.round)
        gc.stroke(path(e, corners, closed: e.flags.contains(.closed)), with: .color(colour(e.colour)),
                  style: StrokeStyle(lineWidth: CGFloat(e.a), lineCap: round ? .round : .butt, lineJoin: round ? .round : .miter, miterLimit: 10, dash: e.p.0 > 0 ? [CGFloat(e.p.0), CGFloat(e.p.1)] : []))
      case .oval:
        // (the core has made its part: from p.0, 0 or more and under 360, clockwise to p.1, more by up to a whole turn)
        gc.opacity = seen
        gc.blendMode = adds ? .plusLighter : .normal
        let rx = e.w / 2, ry = e.h / 2, cx = e.x + rx, cy = e.y + ry, whole = e.p.1 - e.p.0 >= 359.99, round = e.flags.contains(.round)
        if e.a > 0 {
          gc.stroke(oval(cx, cy, rx, ry, from: e.p.0, to: e.p.1, wedge: false, close: whole), with: .color(colour(e.colour)),
                    style: StrokeStyle(lineWidth: CGFloat(e.a), lineCap: round ? .round : .butt, lineJoin: round ? .round : .miter, miterLimit: 10))
        } else if e.flags.contains(.run) {
          // (from the middle to the rim: painted as a circle of 1 that is stretched)
          var g = gc
          g.translateBy(x: CGFloat(cx), y: CGFloat(cy))
          g.scaleBy(x: CGFloat(rx), y: CGFloat(ry))
          g.fill(oval(0, 0, 1, 1, from: e.p.0, to: e.p.1, wedge: !whole, close: true),
                 with: .radialGradient(Gradient(colors: [colour(e.colour), colour(e.colour2)]), center: .zero, startRadius: 0, endRadius: 1))
        } else { gc.fill(oval(cx, cy, rx, ry, from: e.p.0, to: e.p.1, wedge: !whole, close: true), with: .color(colour(e.colour))) }
      case .move:
        open.append((gc, seen))
        let m = GlowDrawn.sheet(x: e.x, y: e.y, turn: e.a, lean: e.p.0, w: e.w, h: e.h)
        gc.concatenate(CGAffineTransform(a: CGFloat(m.a), b: CGFloat(m.b), c: CGFloat(m.c), d: CGFloat(m.d), tx: CGFloat(m.tx), ty: CGFloat(m.ty)))
        seen *= e.p.1
      case .window:
        open.append((gc, seen))
        gc.clip(to: path(e, corners, closed: true))
      case .back:
        if let was = open.popLast() { (gc, seen) = was }
      case .words, .value, .number:
        let says: String
        if e.what == .words { says = words.indices.contains(e.id) ? words[e.id] : "" } else if e.what == .number {
          // (a number of the module's own, in a unit it names: written as any value of that unit is)
          let unit = GlowDrawn.units.indices.contains(e.id) ? GlowDrawn.units[e.id] : ""
          says = GlowInstrument.Row.written(unit == "count" ? (e.p.0 + 0.5).rounded(.down) : e.p.0, unit: unit)
        } else {
          guard rows.indices.contains(e.id), value.indices.contains(e.id) else { continue }
          says = rows[e.id].says(e.flags.contains(.other) ? e.p.0 : value[e.id])
        }
        let r = gc.resolve(Text(says).font(SynthFace.font(e.a, letters)).foregroundColor(colour(e.colour)))
        let centre = e.flags.contains(.center), right = e.flags.contains(.right), anchor: UnitPoint = centre ? .center : right ? .trailing : .leading
        // (too long for its box: smaller, about where it is held)
        let fit = GlowDrawn.fit(wide: Double(r.measure(in: CGSize(width: CGFloat.infinity, height: CGFloat.infinity)).width), box: e.w)
        var g = gc
        g.opacity = seen
        g.blendMode = .normal
        g.translateBy(x: CGFloat(centre ? e.x + e.w / 2 : right ? e.x + e.w : e.x), y: CGFloat(e.y + e.h / 2))
        g.scaleBy(x: CGFloat(fit), y: CGFloat(fit))
        if e.flags.contains(.edge) {
          // (an edge round the letters: the same letters eight times round their place, under them)
          let under = gc.resolve(Text(says).font(SynthFace.font(e.a, letters)).foregroundColor(colour(e.colour2)))
          for q in GlowDrawn.edge(size: e.a) { g.draw(under, at: CGPoint(x: q.x, y: q.y), anchor: anchor) }
        }
        g.draw(r, at: .zero, anchor: anchor)
      }
    }
  }
}

/// A face the module draws itself as it stands before anything sounds, with its first sound's knobs and nothing moving: for a
/// card. The module is asked once (half a second of frames, so that what glides has arrived), and the list is kept.
struct DrawnStill: View {
  let of: GlowInstrument
  private static var kept: [String: (entries: [GlowDrawn.Entry], corners: [GlowDrawn.Point])] = [:]

  private static func list(_ of: GlowInstrument) -> (entries: [GlowDrawn.Entry], corners: [GlowDrawn.Point])? {
    if let had = kept[of.id] { return had }
    guard let f = GlowDrawnFace(of), let value = of.sounds.first?.knobs else { return nil }
    for n in 0..<30 { f.frame(value: value, seen: [], time: Double(n) / 60, step: n == 0 ? 0 : 1.0 / 60, calm: true) }
    kept[of.id] = (f.entries, f.corners)
    return kept[of.id]
  }

  var body: some View {
    Canvas { gc, size in
      guard let d = of.face?.draws, let value = of.sounds.first?.knobs, let still = DrawnStill.list(of) else { return }
      DrawnFace.paint(gc, k: Double(size.width) / 1000, entries: still.entries, corners: still.corners, pictures: d.pictures.map { SynthArt.image(module: of.id, file: $0) },
                      words: d.words, rows: of.rows, value: value, letters: of.letters)
    }
    .accessibilityHidden(true)
  }
}

/// What a drawn face keeps while it is on screen: the module's face at work, its pictures, and its own clock (which stands
/// while the face is not drawn, so that nothing on it jumps).
private final class DrawnLife {
  private(set) var face: GlowDrawnFace?
  private(set) var pictures: [UIImage?] = []
  private var module = ""
  private var last: Date?
  private var clock = 0.0

  func open(_ of: GlowInstrument) {
    guard of.id != module else { return }
    module = of.id
    face = GlowDrawnFace(of)
    pictures = (of.face?.draws?.pictures ?? []).map { SynthArt.image(module: of.id, file: $0) }
    (last, clock) = (nil, 0)
  }
  /// The frame for this moment: asked for the same moment again, what is there stands. Returns what the face turns.
  func frame(at: Date, value: [Double], seen: [Float], song: GlowDrawnFace.Song?, calm: Bool) -> [(row: Int, to: Double)] {
    guard let face else { return [] }
    if let l = last, at <= l { return [] }
    let step = last.map { min(0.1, at.timeIntervalSince($0)) } ?? 0
    last = at
    clock += step
    return face.frame(value: value, seen: seen, song: song, time: clock, step: step, calm: calm)
  }
}

/// Fingers on a drawn face: each one that comes down where the face says something can be taken holds that until it goes up.
/// Where nothing can be taken the touch is not the face's, and goes to what lies under it.
/// Give no view that holds a live face a tap gesture of its own: it takes the taps (a switch, the two taps that bring a knob home)
/// and leaves the face only the drags. Seen on the MacBook, 2 January 2027, with a gesture a test added; the app has none there.
private struct DrawnTouch: UIViewRepresentable {
  let life: DrawnLife
  let asked: (GlowDrawnFace.Asked) -> Void

  func makeUIView(context: Context) -> Glass {
    let v = Glass()
    v.backgroundColor = .clear
    v.isMultipleTouchEnabled = true
    v.isAccessibilityElement = false
    return v
  }
  func updateUIView(_ v: Glass, context: Context) { (v.life, v.asked) = (life, asked) }
  static func dismantleUIView(_ v: Glass, coordinator: ()) { v.gone() }

  final class Glass: UIView {
    var life: DrawnLife?
    var asked: (GlowDrawnFace.Asked) -> Void = { _ in }
    private var who: [ObjectIdentifier: Int] = [:]
    private var number = 1          // (the next finger's; `next` is UIResponder's own name)

    /// A place of this view in the face's units: it is 1000 wide.
    private func place(_ p: CGPoint) -> (x: Double, y: Double) {
      let unit = bounds.width > 0 ? 1000 / Double(bounds.width) : 0
      return (Double(p.x) * unit, Double(p.y) * unit)
    }
    override func point(inside p: CGPoint, with event: UIEvent?) -> Bool {
      guard bounds.contains(p), let f = life?.face else { return false }
      let q = place(p)
      return f.handles.contains { $0.holds(q.x, q.y) }
    }
    override func touchesBegan(_ all: Set<UITouch>, with event: UIEvent?) {
      guard let f = life?.face else { return }
      for t in all {
        let q = place(t.location(in: self))
        if f.down(number, x: q.x, y: q.y, time: t.timestamp) {
          who[ObjectIdentifier(t)] = number
          number += 1
        }
      }
    }
    override func touchesMoved(_ all: Set<UITouch>, with event: UIEvent?) {
      guard let f = life?.face else { return }
      for t in all {
        guard let n = who[ObjectIdentifier(t)] else { continue }
        let q = place(t.location(in: self))
        f.moved(n, x: q.x, y: q.y)
      }
    }
    override func touchesEnded(_ all: Set<UITouch>, with event: UIEvent?) { left(all, lost: false) }
    override func touchesCancelled(_ all: Set<UITouch>, with event: UIEvent?) { left(all, lost: true) }
    private func left(_ all: Set<UITouch>, lost: Bool) {
      for t in all {
        guard let n = who.removeValue(forKey: ObjectIdentifier(t)) else { continue }
        asked(life?.face?.up(n, time: t.timestamp, lost: lost) ?? .nothing)
      }
    }
    /// The face leaves the screen: whatever was held is let go.
    func gone() {
      for n in who.values { _ = life?.face?.up(n, time: 0, lost: true) }
      who = [:]
    }
  }
}

/// A knob on a face: it turns under a finger as every knob of the app does, and says its value while it is held.
private struct FaceKnob: View {
  let style: String
  let name: String
  let value: Double
  /// Left is more, not right. Up is more either way.
  let flip: Bool
  let says: String
  let spoken: String
  let reset: Double
  let k: Double
  let ink: Ink
  let words: RGB
  let font: Font
  let set: (Double) -> Void
  @State private var from: Double?
  @State private var lastDown = Date.distantPast
  @GestureState private var touching = false

  var body: some View {
    VStack(spacing: 0) {
      Canvas { gc, size in draw(gc, Double(size.width), Double(size.height)) }
      if style != "none" || touching { Text(touching ? says : name).font(font).foregroundColor(words.color).lineLimit(1).minimumScaleFactor(0.6).frame(height: 26 * k) }
    }
    .contentShape(Rectangle())
    .gesture(DragGesture(minimumDistance: 0).updating($touching) { _, state, _ in state = true }.onChanged(turn).onEnded { _ in from = nil })
    // (a touch that iOS takes away ends no gesture)
    .onChange(of: touching) { _, now in if !now { from = nil } }
    .accessibilityElement()
    .accessibilityLabel(name)
    .accessibilityValue(spoken)
    .accessibilityAdjustableAction { d in set(min(1, max(0, value + (d == .increment ? 0.05 : -0.05)))) }
  }

  private func turn(_ v: DragGesture.Value) {
    if from == nil {
      let now = Date()
      if now.timeIntervalSince(lastDown) < 0.3 {
        lastDown = .distantPast
        from = .nan                                    // (the second tap: it stays there until the finger lifts)
        set(reset)
        return
      }
      lastDown = now
      from = value
    }
    guard let start = from, !start.isNaN else { return }
    let way = (flip ? -1 : 1) * Double(v.translation.width) - Double(v.translation.height)
    if abs(way) > 2 { set(min(1, max(0, start + way / 220))) }
  }

  private func draw(_ gc: GraphicsContext, _ w: Double, _ h: Double) {
    guard style != "none" else { return }
    if style == "bar" {
      let high = 16 * k, y = h / 2 - high / 2, long = max(0, w - 12 * k)
      gc.fill(Path(roundedRect: CGRect(x: 6 * k, y: y, width: long, height: high), cornerRadius: high / 2), with: .color(ink.button.color))
      gc.fill(Path(roundedRect: CGRect(x: 6 * k, y: y, width: long * value, height: high), cornerRadius: high / 2), with: .color(ink.main.color))
      return
    }
    let r = max(4, min(w, h) / 2 - 8 * k), c = CGPoint(x: w / 2, y: h / 2), a = 135 + 270 * value
    func arc(_ to: Double, _ colour: RGB) {
      var p = Path()
      p.addArc(center: c, radius: r, startAngle: .degrees(135), endAngle: .degrees(to), clockwise: false)
      gc.stroke(p, with: .color(colour.color), style: StrokeStyle(lineWidth: 8 * k, lineCap: .round))
    }
    arc(405, ink.button)
    if value > 0.001 { arc(a, ink.main) }
    if style != "arc" {
      let q = max(2, r - 12 * k), cap = Path(ellipseIn: CGRect(x: w / 2 - q, y: h / 2 - q, width: 2 * q, height: 2 * q))
      gc.fill(cap, with: .color(ink.button.color))
      gc.stroke(cap, with: .color(words.color.opacity(0.25)), lineWidth: 1)
    }
    let q = max(0, r - (style == "dot" ? 24 : 16) * k), d = 5 * k, t = a * .pi / 180
    gc.fill(Path(ellipseIn: CGRect(x: w / 2 + q * cos(t) - d, y: h / 2 + q * sin(t) - d, width: 2 * d, height: 2 * d)), with: .color(ink.high.color))
  }
}

/// A finger or a Pencil on a pad: how hard it came (a Pencil's), how far it went up since, how hard it presses.
private struct PadHost: UIViewRepresentable {
  let down: (Int) -> Void
  let lean: (Double, Double?) -> Void
  let up: () -> Void

  func makeUIView(context: Context) -> Glass {
    let v = Glass()
    v.backgroundColor = .clear
    return v
  }
  func updateUIView(_ v: Glass, context: Context) { (v.down, v.lean, v.up) = (down, lean, up) }

  final class Glass: UIView {
    var down: (Int) -> Void = { _ in }
    var lean: (Double, Double?) -> Void = { _, _ in }
    var up: () -> Void = {}
    private var one: UITouch?
    private var from = 0.0

    private func force(_ t: UITouch) -> Double? { t.type == .pencil && t.maximumPossibleForce > 0 ? Double(t.force / t.maximumPossibleForce) : nil }
    override func touchesBegan(_ all: Set<UITouch>, with event: UIEvent?) {
      guard one == nil, let t = all.first else { return }
      one = t
      from = Double(t.location(in: self).y)
      down(force(t).map { 40 + Int(87 * $0) } ?? 100)
    }
    override func touchesMoved(_ all: Set<UITouch>, with event: UIEvent?) {
      guard let t = one, all.contains(t) else { return }
      lean((from - Double(t.location(in: self).y)) / 120, force(t))
    }
    override func touchesEnded(_ all: Set<UITouch>, with event: UIEvent?) { left(all) }
    override func touchesCancelled(_ all: Set<UITouch>, with event: UIEvent?) { left(all) }
    private func left(_ all: Set<UITouch>) {
      guard let t = one, all.contains(t) else { return }
      one = nil
      up()
    }
  }
}

/// Two knobs under one finger. Bare: the artwork shows where they stand, and only the finger is taken.
private struct FaceField: View {
  let bare: Bool
  let names: (String, String)
  let at: (Double, Double)
  let k: Double
  let ink: Ink
  let words: RGB
  let font: Font
  let set: (Double, Double) -> Void

  var body: some View {
    GeometryReader { geo in
      let w = Double(geo.size.width), h = Double(geo.size.height), d = max(18, 34 * k)
      ZStack(alignment: .bottom) {
        if bare { Color.clear } else {
          RoundedRectangle(cornerRadius: 14 * k, style: .continuous).fill(ink.button.color.opacity(0.85))
            .overlay(RoundedRectangle(cornerRadius: 14 * k, style: .continuous).stroke(ink.main.color, lineWidth: max(1, 2 * k)))
          Text("\(names.0) / \(names.1)").font(font).foregroundColor(words.color).lineLimit(1).minimumScaleFactor(0.6).padding(6 * k)
          Circle().fill(ink.high.color).frame(width: d, height: d).position(x: at.0 * w, y: (1 - at.1) * h)
        }
      }
      .contentShape(Rectangle())
      .gesture(DragGesture(minimumDistance: 0).onChanged { g in
        guard w > 0, h > 0 else { return }
        set(min(1, max(0, Double(g.location.x) / w)), min(1, max(0, 1 - Double(g.location.y) / h)))
      })
    }
    .accessibilityRepresentation {
      HStack {
        Slider(value: Binding(get: { at.0 }, set: { set($0, at.1) })).accessibilityLabel(names.0)
        Slider(value: Binding(get: { at.1 }, set: { set(at.0, $0) })).accessibilityLabel(names.1)
      }
    }
  }
}

/// The face over the whole screen, with the app's own thin frame: whose it is, its sounds back and next, all its knobs, its back, and the
/// way out.
struct SynthFacePage: View {
  @EnvironmentObject private var desk: StageDesk

  var body: some View {
    let place = desk.placeOpen
    if let s = place.map({ desk.effect(at: $0) }) ?? desk.synth(desk.front) {
      let face = s.of.face, side = OpenSide.shown(face: face != nil, knobs: desk.faceKnobs, back: desk.faceBack)
      let own = s.of.look, ink = own.map { Ink($0) } ?? Ink.track(desk.front), words = own.map { RGB($0.ink) } ?? Ink.cream
      VStack(spacing: 8) {
        // (in one line where all of it has room; on an iPad mini held upright the names would be cut, so there it has two)
        ViewThatFits(in: .horizontal) {
          HStack(spacing: 10) {
            title(s.of)
            standing(place, s.of, ink, words)
            Spacer(minLength: 0)
            sounds(s, wide: 190)
            Spacer(minLength: 0)
            ways(s, side, ink)
          }
          VStack(spacing: 6) {
            HStack(spacing: 10) {
              title(s.of)
              Spacer(minLength: 0)
              ways(s, side, ink)
            }
            HStack(spacing: 10) {
              standing(place, s.of, ink, words)
              Spacer(minLength: 0)
              sounds(s, wide: 260)
            }
          }
        }
        .foregroundColor(words.color)
        if side == .knobs { SynthKnobPages(s: s, ink: ink, words: words).id(s.of.id) }
        if desk.faceBack { ModuleBack(end: desk.endOpen, of: s.of, ink: ink, words: words).id(desk.endOpen.word + s.of.id) } else if side == .face, let face { SynthFace(s: s, face: face, ink: ink, words: words) }
      }
      .padding(16)
      .background(ink.panel.color.ignoresSafeArea())
    } else {
      // (the player in front plays another sound now)
      Ink.board.color.ignoresSafeArea().onAppear { desk.synthFace = false }
    }
  }

  private func title(_ of: GlowInstrument) -> some View { Text(of.name).font(.look(20, .title)).lineLimit(1).accessibilityAddTraits(.isHeader) }

  @ViewBuilder private func standing(_ place: Int?, _ of: GlowInstrument, _ ink: Ink, _ words: RGB) -> some View {
    if let p = place { stands(p, ink, words) } else if of.isEffect { EffectAim(track: desk.front, ink: ink, words: words) }
  }

  /// Its sounds, back and next.
  @ViewBuilder private func sounds(_ s: (id: String, of: GlowInstrument, sound: Int), wide: Double) -> some View {
    way("chevron.left", "The sound before") { desk.next(s, -1) }
    Text(s.of.sounds[s.sound].name).font(.look(17)).lineLimit(1).minimumScaleFactor(0.7).frame(minWidth: 60, idealWidth: wide, maxWidth: wide)
    way("chevron.right", "The next sound") { desk.next(s, 1) }
  }

  /// All its knobs, its back, as it came, and the way out.
  @ViewBuilder private func ways(_ s: (id: String, of: GlowInstrument, sound: Int), _ side: OpenSide, _ ink: Ink) -> some View {
    if s.of.face != nil || side == .back {
      way("slider.horizontal.3", side == .knobs ? "To its face" : "All its knobs") { if side == .knobs { desk.faceKnobs = false } else { desk.faceKnobs = true } }
        .background(RoundedRectangle(cornerRadius: 12, style: .continuous).fill(side == .knobs ? ink.button.color : .clear))
    }
    way("cable.connector", desk.faceBack ? "To its front" : "To the cables at its back") { desk.faceBack.toggle() }
      .background(RoundedRectangle(cornerRadius: 12, style: .continuous).fill(desk.faceBack ? ink.button.color : .clear))
    way("arrow.uturn.backward", "Every knob as the sound came") { desk.reset(s) }.disabled(desk.synthKnobs.of[s.id] == nil).opacity(desk.synthKnobs.of[s.id] == nil ? 0.35 : 1)
    way("xmark", "Close") { desk.synthFace = false }
  }

  /// Where the effect stands in its chain, and what can be done about it.
  @ViewBuilder private func stands(_ p: Int, _ ink: Ink, _ words: RGB) -> some View {
    let off = desk.chains[p]?.off ?? false, c = EffectChains.chain(of: p)
    Menu {
      Button { desk.moveOpen(by: -1) } label: { Label("Earlier in the chain", systemImage: "arrow.left") }.disabled(!desk.chains.canMove(p, by: -1))
      Button { desk.moveOpen(by: 1) } label: { Label("Later in the chain", systemImage: "arrow.right") }.disabled(!desk.chains.canMove(p, by: 1))
      Button(role: .destructive) {
        desk.synthFace = false
        desk.takeOut(p)
      } label: { Label("Take it out", systemImage: "minus.circle") }
    } label: {
      Text("\(Seats.whole(c)), \(p % EffectChains.long + 1) of \(EffectChains.long)").font(.look(15)).foregroundColor(words.color).lineLimit(1)
        .padding(.horizontal, 14).frame(height: 44).background(Capsule().fill(ink.button.color)).contentShape(Rectangle())
    }
    .fixedSize()
    .accessibilityLabel("Where it stands")
    way("power", off ? "Off: switch it on" : "On: switch it off") { desk.change { $0.pass(p, !off) } }.opacity(off ? 0.35 : 1)
  }

  private func way(_ icon: String, _ says: String, _ act: @escaping () -> Void) -> some View {
    Button(action: act) { Image(systemName: icon).font(.system(size: 18, weight: .semibold)).frame(width: 44, height: 44).contentShape(Rectangle()) }.accessibilityLabel(says)
  }
}
