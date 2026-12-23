// The look of both apps – a loop as a ring of dots round its instrument: the place on the ring is the time, a dot's size
// is how loud the instrument is there, white-hot is now. And a loop as a tile: its notes, time from left to right.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation

/// What an instrument plays round its loop, heard as it is played: the engine tells the screens where the loop is, how
/// loud the instrument is and which notes sound, not what the loop holds.
struct LoopEar: Equatable {
  struct Step: Equatable {
    var level = 0.0
    /// Each note that sounded, by how loud.
    var notes: [Int: Double] = [:]

    mutating func add(_ level: Double, _ sounds: [Int: Double]) {
      self.level = max(self.level, level)
      for (n, v) in sounds { notes[n] = max(notes[n] ?? 0, v) }
    }
  }
  static let steps = 32
  /// Steps a bar while the first take is laid (its length is not known until it closes).
  static let perBar = 8
  private(set) var ring = [Step](repeating: Step(), count: LoopEar.steps)
  private var take: [Step] = []
  private var last = -1
  private var now = Step()

  var levels: [Double] { ring.map { $0.level } }

  init() {}
  /// A loop heard before.
  init(ring: [Step]) { if ring.count == LoopEar.steps { self.ring = ring } }

  mutating func forget() { self = LoopEar() }

  static func loud(_ peak: Double) -> Double { min(1, sqrt(max(0, peak)) * 1.15) }

  /// The first take is so many bars in.
  mutating func lay(bars: Double, peak: Double, notes: [Int: Double] = [:]) {
    let k = max(0, Int(bars * Double(LoopEar.perBar)))
    guard k < 64 * LoopEar.perBar else { return }
    while take.count <= k { take.append(Step()) }
    take[k].add(LoopEar.loud(peak), notes)
  }

  /// The take so far on a ring that is `bars` bars round: its newest turn.
  func laid(over bars: Int) -> [Step] {
    let round = max(1, bars) * LoopEar.perBar, from = take.isEmpty ? 0 : (take.count - 1) / round * round
    return LoopEar.spread((0..<round).map { from + $0 < take.count ? take[from + $0] : Step() })
  }

  /// It closed as a loop of so many bars. `from`: where in the loop (0 ..< 1) the take began: a later loop goes with the
  /// bars that run already, and may have been begun in the middle of one.
  mutating func close(bars: Int, from: Double = 0) {
    let round = max(1, bars) * LoopEar.perBar, start = Int((from * Double(round)).rounded())
    var told = [Step](repeating: Step(), count: round)
    for i in 0..<min(round, take.count) { told[((i + start) % round + round) % round] = take[i] }
    ring = LoopEar.spread(told)
    take = []
    last = -1
  }

  /// The loop goes round: what is heard at a place of it (0 ..< 1). What changed shows within a turn or two.
  mutating func hear(place: Double, peak: Double, notes: [Int: Double] = [:]) {
    let k = min(LoopEar.steps - 1, max(0, Int(place * Double(LoopEar.steps))))
    if k != last {
      if last >= 0 {
        // (a short loop may pass a step between two pictures: it is given what was heard just before)
        var i = last
        while i != k {
          let was = ring[i].level
          ring[i] = now
          if was >= 0.02 { ring[i].level = was * 0.6 + now.level * 0.4 }
          i = (i + 1) % LoopEar.steps
          if (k - last + LoopEar.steps) % LoopEar.steps > 3 { break }     // (it jumped: another start, not a missed step)
        }
      }
      last = k
      now = Step()
    }
    now.add(LoopEar.loud(peak), notes)
  }

  /// Any number of steps told in the ring's.
  private static func spread(_ v: [Step]) -> [Step] {
    (0..<steps).map { i in
      let a = i * v.count / steps, b = max(a + 1, (i + 1) * v.count / steps)
      var s = Step()
      for x in v[a..<min(b, v.count)] { s.add(x.level, x.notes) }
      return s
    }
  }
}

/// How far a take is, between two pictures of the engine: they tell its bar and nothing finer. (The clock's own beat is of
/// the bars that run already, not of a take begun in the middle of one.)
struct TakeClock {
  private var bar = 0, at = 0.0, runs = false

  /// `bar`: the take's, from 1. -> bars since it began.
  mutating func laid(records: Bool, bar now: Int, clock: Double, tempo: Double) -> Double {
    if records != runs || now != bar {
      bar = now
      at = clock
      runs = records
    }
    return records ? Double(max(0, now - 1)) + min(1, max(0, clock - at) * tempo / 240) : 0
  }
}

enum RingLight {
  enum State: Equatable {
    /// No loop; `asks` (0 ... 1) lights it softly: this is where the next one goes.
    case empty(asks: Double)
    case stopped
    case plays(at: Double)
    /// It goes round and a layer is laid over it.
    case adds(at: Double)
    /// Being laid: how far round it is (nil: open, its length is not known yet).
    case records(at: Double?, pulse: Double)
    case waits(pulse: Double)
  }

  /// `flash` 1 ... 0: the loop has just been made. `grain`: how many dots tell a step of the loop: a large ring is told in
  /// smaller dots, not in larger ones.
  static func draw(_ state: State, levels: [Double], in list: inout LightList, x: Double, y: Double, radius: Double, ink: Ink,
                   muted: Bool = false, flash: Double = 0, grain: Int = 1) {
    let g = max(1, grain), n = LoopEar.steps * g, k = radius / 39.6 / pow(Double(g), 0.9)
    let r1 = radius + 5 * radius / 39.6 * flash * sin(flash * .pi)
    for j in 0..<n {
      let turn = Double(j) / Double(n), th = turn * 2 * .pi, i = j / g, between = Double(j % g) / Double(g)
      let px = x + r1 * sin(th), py = y - r1 * cos(th), here = i < levels.count ? levels[i] : 0
      let level = between == 0 || levels.isEmpty ? here : here + (levels[(i + 1) % levels.count] - here) * between
      let beat = j % (8 * g) == 0, half = j % (4 * g) == 0
      var r = 0.0, c = RGB.white
      switch state {
      case .empty(let asks):
        r = beat ? 2 : half ? 1.5 : 1
        c = half ? RGB(0x6B6474) : RGB(0x4A4552)
        if asks > 0 {
          c = c.mix(ink.main, asks)
          r += 1.1 * asks
        }
      case .waits(let pulse):
        r = beat ? 2.4 : 1.4
        c = RGB(0xA0584E).mix(Ink.red, pulse)
      case .records(let at, let pulse):
        if let at = at {
          let laid = turn <= at
          r = laid ? 1.3 + 2.4 * level : 0.9
          c = laid ? (at - turn < 0.035 ? RGB(0xFFE3DC) : Ink.red) : RGB(0xA0584E)
          if laid && at - turn < 0.12 { list.glow(px, py, 9 * k, Ink.red, alpha: 0.35) }
        } else {
          r = 1.4 + 1.2 * pulse
          c = Ink.red
        }
      case .stopped:
        r = 0.8 + 2.9 * max(0.1, level)
        c = muted ? ink.deep.mix(ink.rest, 0.35) : ink.rest
      case .plays(let at), .adds(let at):
        let adds = state == .adds(at: at)
        r = 0.8 + 2.9 * max(0.1, level)
        if muted {
          c = ink.deep.mix(ink.rest, 0.35)
        } else {
          let z = (at - turn + 1).truncatingRemainder(dividingBy: 1)
          let head = adds ? RGB(0xFFE3DC) : ink.hot, tail = adds ? Ink.red : ink.hot
          c = z < 0.04 ? head : z < 0.2 ? tail.mix(ink.main, z / 0.2) : ink.main
          if z < 0.04 { r = max(r * 1.25, adds ? 2.4 : 0) }
          if z < 0.2 { list.glow(px, py, 9 * k, adds ? Ink.red : ink.main, alpha: 0.4 * (1 - z / 0.2)) }
        }
        if flash > 0 {
          c = ink.main.mix(ink.high, flash)
          r += 1.4 * flash
        }
      }
      list.dot(px, py, r * k, c)
    }
  }
}

enum TileLight {
  static let columns = 16
  /// A tile as wide as a whole row tells every step.
  static let wide = LoopEar.steps
  static let rows = 8
  enum State: Equatable {
    case empty(selected: Bool)
    case stopped
    case muted
    case plays(at: Double)
    case adds(at: Double)
    case records(at: Double)
    case waits(count: Int)
    /// A loop that its instrument is not at.
    case rests
    /// It comes in on the next bar line, 0 ... 1 of the way there; `lays`: it is recorded there.
    case comes(Double, lays: Bool)
  }

  /// The tile's own ground.
  static func ground(_ state: State, ink: Ink) -> RGB {
    switch state {
    case .empty: return Ink.ground.mix(.white, 0.115)
    case .plays, .adds: return ink.rest
    case .records: return RGB(0x5E1410)
    case .stopped, .muted, .waits: return Ink.board.mix(ink.deep, 0.75)
    case .rests, .comes: return Ink.board.mix(ink.deep, 0.45)
    }
  }

  /// A loop's notes: along is time, up is higher, a dot's size is how loud. `foot`: points at its foot that words need.
  /// `bars`: how long it is, for a loop that nobody has heard yet.
  static func draw(_ state: State, _ ring: [LoopEar.Step], in list: inout LightList, x: Double, y: Double, width w: Double, height h: Double, ink: Ink,
                   columns: Int = TileLight.columns, foot: Double = 0, bars: Int = 0) {
    list.box(x: x, y: y, width: w, height: h, corner: min(16, h / 3), ground(state, ink: ink))
    if case .comes(let near, let lays) = state {
      // (it opens from its middle, and is the whole tile when the bar line is there)
      let k = 0.12 + 0.88 * min(1, max(0, near))
      list.box(x: x + w * (1 - k) / 2, y: y + h * (1 - k) / 2, width: w * k, height: h * k, corner: min(16, h / 3) * k, lays ? RGB(0x8E1F18) : ink.rest)
      if lays { return list.dot(x + w / 2, y + h / 2, 5, .white) }
    }
    if case .empty(let selected) = state {
      let c = selected ? ink.main : RGB(0x77707F), cx = x + w / 2, cy = y + h / 2
      if selected {
        list.box(x: cx - 9, y: cy - 1.5, width: 18, height: 3, corner: 1.5, c)
        list.box(x: cx - 1.5, y: cy - 9, width: 3, height: 18, corner: 1.5, c)
      } else {
        list.dot(cx, cy, 3, c)
      }
      return
    }
    let pad = 9.0, iw = w - 2 * pad, ih = h - 2 * pad - 2 - foot, px = iw / Double(columns), py = ih / Double(rows)
    var head: Double?, quiet = false, red = false
    switch state {
    case .plays(let at), .adds(let at): head = at
    case .records(let at):
      head = at
      red = true
    default: quiet = true
    }
    let used = ring.flatMap { $0.notes.keys }
    if used.isEmpty, bars > 0, head == nil {
      let n = min(8, bars), step = min(9, iw / Double(n))
      for i in 0..<n { list.dot(x + w / 2 + (Double(i) - Double(n - 1) / 2) * step, y + h / 2, 2, ink.main) }
      return
    }
    let low = used.min() ?? 0, span = max(rows - 1, (used.max() ?? 0) - low)
    for c in 0..<columns {
      let a = c * ring.count / columns, b = max(a + 1, (c + 1) * ring.count / columns)
      guard b <= ring.count else { break }
      var cells = [Double](repeating: 0, count: rows)
      for s in ring[a..<b] { for (n, v) in s.notes {
        let r = Int((Double(n - low) / Double(span) * Double(rows - 1)).rounded())
        cells[r] = max(cells[r], v)
      } }
      let u = (Double(c) + 0.5) / Double(columns)
      for (r, v) in cells.enumerated() where v > 0.04 {
        var col = quiet ? ink.rest.mix(ink.main, state == .rests ? 0.65 : 0.5) : red ? RGB(0xFFB3A6) : Ink.cream
        if let head = head, !red {
          let z = (head - u + 1).truncatingRemainder(dividingBy: 1)
          if z < 0.09 { col = .white } else if u > head { col = ink.rest.mix(Ink.cream, 0.55) }
        }
        list.dot(x + pad + px * (Double(c) + 0.5), y + pad + 1 + ih - py * (Double(r) + 0.5), min(px, py) * 0.56 * max(0.45, min(1, v)), col)
      }
    }
    if let head = head {
      for q in 1..<4 { list.box(x: x + pad + iw * Double(q) / 4 - 1, y: y + h - 6, width: 2, height: 5, corner: 0, Ink.cream, alpha: 0.5) }
      list.box(x: x + pad + iw * head - 1.5, y: y, width: 3, height: h, corner: 0, .white)
    }
    if red || state == head.map({ .adds(at: $0) }) {
      list.dot(x + w - 15, y + 15, 8, .white)
      list.dot(x + w - 15, y + 15, 4.5, Ink.red)
    }
  }
}
