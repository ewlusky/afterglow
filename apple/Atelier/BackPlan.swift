// ATELIER for the iPad – the back of a module: where its sockets and knobs stand, what is under a finger, and what a hand does
// with a cable. BackView.swift draws it; the cables themselves are in Cables.swift. How it looks and why: docs/back.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift).

import Foundation
import GlowKit

/// What a cable can come from, on the back of every module.
struct BackSource: Equatable {
  /// What both plugs of its cables wear, so that nobody has to follow a line.
  enum Sign: Equatable { case letter(String), swing, rise, chance, across, up, press }
  /// (a wave stands there with the length a new cable gets)
  let from: Cables.From
  let name: String
  let sign: Sign
  let ink: RGB
  /// What a module gives here goes from -1 to 1.
  var wide = false

  /// The same source, whatever a wave's length.
  static func same(_ a: Cables.From, _ b: Cables.From) -> Bool {
    if case .wave(let v, _) = a, case .wave(let w, _) = b { return v == w }
    return a == b
  }
  /// It goes both ways from its middle (-1 ... 1), so a knob moves to both sides.
  var both: Bool {
    switch from {
    case .player(_, let d): return d == .slide
    case .wave: return true
    case .steer(_, let p): return p != .press
    case .out: return wide
    }
  }
}
/// Sources that belong together, with a plate that names them.
struct BackGroup: Equatable {
  let name: String
  /// A module's letter in the rack.
  var letter: String?
  let ink: RGB
  let sources: [BackSource]
  /// Its sockets' names are over the group before it already (the players').
  var quiet = false
  /// It is there on every page.
  var stays = false

  static func players(_ names: [String], _ inks: [RGB]) -> [BackGroup] {
    zip(names, inks).enumerated().map { t, of in
      BackGroup(name: of.0, ink: of.1, sources: Cables.Does.allCases.map { d in
        BackSource(from: .player(t, d), name: d.short, sign: .letter(String(of.0.prefix(1))), ink: of.1)
      }, quiet: t > 0, stays: true)
    }
  }
  static func waves(_ ink: RGB) -> BackGroup {
    BackGroup(name: "In time", ink: ink, sources: Cables.Wave.allCases.map { w in
      BackSource(from: .wave(w, 4), name: w.title, sign: w == .sine ? .swing : w == .ramp ? .rise : .chance, ink: ink)
    }, stays: true)
  }
  static func steers(_ hand: Int, _ name: String) -> BackGroup {
    let of: [(Cables.Push, String, BackSource.Sign, RGB)] = [(.across, "Sideways", .across, Steering.across), (.up, "Up", .up, Steering.up), (.press, "Press", .press, Steering.press)]
    return BackGroup(name: name, ink: Steering.across, sources: of.map { BackSource(from: .steer(hand, $0.0), name: $0.1, sign: $0.2, ink: $0.3) })
  }
}
extension Cables.Does {
  /// Over its socket.
  var short: String {
    switch self {
    case .loud: return "Loud"
    case .press: return "Press"
    case .slide: return "Slide"
    case .height: return "Height"
    }
  }
}

struct BackPlan: Equatable {
  struct Spot: Equatable { var x: Double, y: Double }
  struct Box: Equatable {
    var x: Double, y: Double, width: Double, height: Double
    func holds(_ p: Spot, more: Double = 0) -> Bool { p.x >= x - more && p.x <= x + width + more && p.y >= y - more && p.y <= y + height + more }
  }
  /// A row of sockets: which group, its name's plate, and where each of its sources stands.
  struct Row: Equatable { let group: Int, plate: Box, sockets: [Spot] }

  let width: Double, height: Double
  /// The sources' rows that have room at once, and on which page of them one is.
  let rows: [Row]
  let sourcePages: Int
  /// Where the knobs of a page stand.
  let cells: [Spot]
  let perPage: Int
  /// The two lines at the foot.
  let foot: Box
  /// The line between what gives and the knobs: where it begins and ends.
  let seam: (Spot, Spot)

  static let socket = 40.0, ring = 37.0, step = 62.0, cell = (w: 118.0, h: 150.0), rim = 20.0
  static func == (a: BackPlan, b: BackPlan) -> Bool { a.rows == b.rows && a.cells == b.cells && a.foot == b.foot && a.width == b.width && a.height == b.height }

  /// `groups`: how many sources each has, and whether their names have to stand over them. `page`: of the sources.
  init(width: Double, height: Double, groups: [BackGroup], knobs: Int, page: Int = 0) {
    (self.width, self.height) = (width, height)
    let wide = width >= height, plate = 104.0, left = BackPlan.rim + 14, across = 4.0, side = left + plate + 18 + across * BackPlan.step + 8, foot = 104.0
    let top = BackPlan.rim + 12, room = wide ? height - top - BackPlan.rim - 10 : (height - foot) * 0.52
    // the sources, one group under the other, on two sides where the page stands upright
    var rows: [Row] = [], page = page, pages = 1
    func lay(_ which: [Int]) -> [Row] {
      var out: [Row] = [], x = left, y = top
      for g in which {
        let of = groups[g], lines = max(1, Int((Double(of.sources.count) / across).rounded(.up))), named = !of.quiet || y == top
        let high = Double(lines) * 50 + (named ? 20 * Double(lines) : 0)
        if !wide, y + high > top + room, x == left { (x, y) = (max(side + 6, width - side + left - 6), top) }
        var sockets: [Spot] = []
        for i in of.sources.indices {
          sockets.append(Spot(x: x + plate + 18 + (Double(i % Int(across)) + 0.5) * BackPlan.step, y: y + (named ? 20 : 0) + 25 + Double(i / Int(across)) * (named ? 70 : 50)))
        }
        out.append(Row(group: g, plate: Box(x: x, y: (sockets.first?.y ?? y + 25) - 22, width: plate, height: 44), sockets: sockets))
        y += high + 4
      }
      return out
    }
    func fits(_ r: [Row]) -> Bool { r.allSatisfy { $0.sockets.allSatisfy { $0.y + 24 <= top + room && $0.x + 20 <= width - BackPlan.rim } } }
    // (the players and the waves stay on every page; the pads that steer and the modules that give something take turns)
    let steady = groups.indices.filter { groups[$0].stays }, more = groups.indices.filter { !groups[$0].stays }
    var turns: [[Int]] = [[]]
    for g in more { if fits(lay(steady + turns[turns.count - 1] + [g])) || turns[turns.count - 1].isEmpty { turns[turns.count - 1].append(g) } else { turns.append([g]) } }
    pages = turns.count
    page = min(max(0, page), pages - 1)
    rows = lay(steady + turns[page])
    (self.rows, sourcePages) = (rows, pages)
    // the knobs, beside them or under them
    let x0 = wide ? side + 10 : BackPlan.rim + 8, y0 = wide ? BackPlan.rim + 10 : top + room + 10, w = width - BackPlan.rim - 6 - x0, h = height - BackPlan.rim - foot - y0
    let cols = max(1, Int(w / BackPlan.cell.w)), lines = max(1, Int(h / BackPlan.cell.h)), cw = w / Double(cols), ch = min(176, h / Double(lines))
    perPage = cols * lines
    cells = (0..<min(perPage, max(0, knobs))).map { i in Spot(x: x0 + (Double(i % cols) + 0.5) * cw, y: y0 + Double(i / cols) * ch + 48) }
    self.foot = Box(x: x0 + 8, y: height - BackPlan.rim - foot + 2, width: w - 16, height: foot - 8)
    seam = wide ? (Spot(x: side + 4, y: BackPlan.rim + 14), Spot(x: side + 4, y: height - BackPlan.rim - 14)) : (Spot(x: BackPlan.rim + 14, y: top + room + 2), Spot(x: width - BackPlan.rim - 14, y: top + room + 2))
  }

  enum Under: Equatable { case source(row: Int, n: Int), plug(Int), knob(Int) }
  /// What a finger means: a plug that is in, a socket, or a knob's ring and name. `plugs`: where each plug at a knob is, by its cable.
  func under(_ p: Spot, plugs: [(cable: Int, at: Spot)]) -> Under? {
    func far(_ q: Spot) -> Double { hypot(q.x - p.x, q.y - p.y) }
    if let n = plugs.filter({ far($0.at) < 22 }).min(by: { far($0.at) < far($1.at) }) { return .plug(n.cable) }
    var best: (Double, Under)?
    for (r, row) in rows.enumerated() { for (n, s) in row.sockets.enumerated() where far(s) < 30 && far(s) < best?.0 ?? 99 { best = (far(s), .source(row: r, n: n)) } }
    if let b = best { return b.1 }
    return cells.firstIndex { abs($0.x - p.x) < 58 && p.y > $0.y - 50 && p.y < $0.y + 94 }.map { .knob($0) }
  }
  /// The knob that a plug is let go over.
  func drop(_ p: Spot) -> Int? { cells.indices.filter { hypot(cells[$0].x - p.x, cells[$0].y - p.y) < 54 }.min { hypot(cells[$0].x - p.x, cells[$0].y - p.y) < hypot(cells[$1].x - p.x, cells[$1].y - p.y) } }
  /// Several plugs in one knob stand side by side.
  static func plug(_ n: Int, of all: Int, at c: Spot) -> Spot { Spot(x: c.x + (Double(n) - Double(all - 1) / 2) * min(24, 60 / Double(max(1, all))), y: c.y + (n % 2 == 1 ? 6 : 0)) }

  /// A hanging cable, as the four points of a curve. `sway`: how far it swings to the side just now.
  static func hang(_ a: Spot, _ b: Spot, sway: Double = 0) -> (Spot, Spot, Spot, Spot) {
    let long = hypot(b.x - a.x, b.y - a.y), sag = 34 + long * 0.16, u = min(130, 40 + long * 0.25) * (b.x >= a.x ? 1 : -1)
    return (a, Spot(x: a.x + u * 0.5 + sway * 0.6, y: a.y + sag), Spot(x: b.x - u + sway, y: b.y + sag * 1.15), b)
  }
  static func along(_ k: (Spot, Spot, Spot, Spot), _ t: Double) -> Spot {
    let u = 1 - t, a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t
    return Spot(x: a * k.0.x + b * k.1.x + c * k.2.x + d * k.3.x, y: a * k.0.y + b * k.1.y + c * k.2.y + d * k.3.y)
  }
}

/// One hand at the back of a module: it pulls cables, turns rings, and picks a cable to say more of it. The view tells it where the
/// finger is; it changes the cables.
struct BackHand {
  let end: Cables.End
  let module: String
  /// The cable whose line stands at the foot, by its place among all.
  private(set) var picked: Int?
  /// A socket that was tapped: the next knob gets its cable.
  private(set) var armed: Cables.From?
  /// A cable in the hand: from where, how far it goes, where its loose plug is, and the one it was while it was in.
  struct Pull { var from: Cables.From, depth: Double, at: BackPlan.Spot, old: Cables.One?, moved = false }
  private(set) var pull: Pull?
  private var turning: (cable: Int, from: Double, y: Double, moved: Bool)?
  private var held: (cable: Int, at: BackPlan.Spot)?
  /// A knob that was touched while a socket waits. A tap puts the cable in; a finger that moves does what it always does.
  private var landed: (row: String, at: BackPlan.Spot)?
  /// The last cable found no room, until the next touch.
  private(set) var full = false

  init(end: Cables.End, module: String) { (self.end, self.module) = (end, module) }

  var busy: Bool { pull != nil || turning != nil || held != nil || landed != nil }
  /// The cable whose ring is being turned.
  var turns: Int? { turning.map { $0.cable } }
  mutating func forget() { (picked, armed) = (nil, nil) }
  /// Other knobs are shown: the picked cable is out of sight, and a socket that was tapped waits on, for one of them.
  mutating func otherKnobs() { picked = nil }
  /// Other sockets are shown: the one that was tapped is not meant any more.
  mutating func otherSources() { forget() }

  /// `source`: what a socket gives. `at`: the cables of a knob, by its row. False: there was no room for one more.
  mutating func down(_ u: BackPlan.Under?, _ p: BackPlan.Spot, source: (Int, Int) -> Cables.From, row: (Int) -> String?, _ c: inout Cables) -> Bool {
    guard !busy else { return true }
    full = false
    switch u {
    case .plug(let i):
      // (while a tapped socket waits, a plug is its knob: a second cable goes in beside the first)
      if armed != nil, c.all.indices.contains(i) { landed = (c.all[i].row, p) }
      held = (i, p)
    case .source(let r, let n):
      forget()
      pull = Pull(from: source(r, n), depth: 0.4, at: p, old: nil)
    case .knob(let n):
      guard let key = row(n) else { break }
      if armed != nil { landed = (key, p) }
      let mine = c.into(end, module).filter { c.all[$0].row == key }
      guard let i = mine.first(where: { $0 == picked }) ?? mine.first else {
        picked = nil
        break
      }
      turning = (i, c.all[i].depth, p.y, false)
    case nil: forget()
    }
    return true
  }
  mutating func move(_ p: BackPlan.Spot, _ c: inout Cables) {
    if let l = landed, hypot(p.x - l.at.x, p.y - l.at.y) > 12 { (landed, armed) = (nil, nil) }
    if let h = held, hypot(p.x - h.at.x, p.y - h.at.y) > 14, c.all.indices.contains(h.cable) {
      let old = c.all[h.cable]
      c.pull(h.cable)
      (held, landed) = (nil, nil)
      forget()
      pull = Pull(from: old.from, depth: old.depth, at: p, old: old, moved: true)
    } else if var q = pull {
      if hypot(p.x - q.at.x, p.y - q.at.y) > 12 { q.moved = true }
      if q.moved { q.at = p }
      pull = q
    } else if var t = turning {
      if !t.moved, abs(t.y - p.y) > 5 { t.moved = true }
      turning = t
      guard t.moved else { return }
      (picked, armed, landed) = (t.cable, nil, nil)
      let v = t.from + (t.y - p.y) / 150
      c.change(t.cable) { $0.depth = abs(v) < 0.03 ? 0 : min(1, max(-1, v)) }
    }
  }
  /// `onto`: the row of the knob under the finger. `lost`: the touch was taken away, so all is as it was. False: there was no room.
  mutating func up(onto: String?, lost: Bool = false, _ c: inout Cables) -> Bool {
    defer { (pull, turning, held, landed) = (nil, nil, nil, nil) }
    if let l = landed, let f = armed {
      guard !lost else { return true }
      armed = nil
      return put(f, l.row, 0.4, &c)
    } else if lost, let t = turning, t.moved {
      c.change(t.cable) { $0.depth = t.from }
    } else if let q = pull {
      if lost {
        if let o = q.old { c.put(o) }
      } else if let key = onto, q.moved {
        return put(q.from, key, q.depth, &c)
      } else if !q.moved { armed = q.from }
    } else if let i = held?.cable ?? (turning?.moved == false ? turning?.cable : nil), !lost { picked = picked == i ? nil : i }
    return true
  }
  private mutating func put(_ f: Cables.From, _ row: String, _ depth: Double, _ c: inout Cables) -> Bool {
    guard c.put(Cables.One(from: f, to: end, module: module, row: row, depth: depth)) else {
      full = true
      return false
    }
    picked = c.all.count - 1
    return true
  }
  /// The picked cable out of its knob.
  mutating func pullOut(_ c: inout Cables) {
    if let i = picked { c.pull(i) }
    picked = nil
  }
}
