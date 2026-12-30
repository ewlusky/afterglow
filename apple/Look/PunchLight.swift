// The look of both apps – the punch-ins (app/ag_punch.h): sixteen pads that do something to all that plays while they are
// held. What each is called and does, where it stands, how far a finger leans into it, and the strings on it: at rest they
// lie the way the pad bends time, under a finger they ring with the music.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift).

import Foundation
import GlowKit

enum Punch {
  static let side = 4, count = 16
  /// The last four are the Effects page's four cards.
  static let effects = 12, gate = 10
  /// The first of them as a kit's note.
  static let note = 36

  struct Pad {
    /// As the engine calls it; of the four effects: what stands here until the engine says which it is.
    let name: String
    /// Its two colours, from its foot on the left to its head on the right.
    let foot: RGB
    let head: RGB
    /// What each of its four steps does.
    let steps: [String]
    init(_ name: String, _ head: UInt32, _ foot: UInt32, _ steps: [String]) { (self.name, self.head, self.foot, self.steps) = (name, RGB(head), RGB(foot), steps) }
  }

  private static let more = ["a little of it", "more of it", "more still", "all of it"]
  /// The lowest row first, as the engine counts them.
  static let pads: [Pad] = [
    Pad("ROLL", 0xFF8A3C, 0xC2324E, ["eighths", "sixteenths", "32nds", "64ths"]),
    Pad("TRIPLET", 0xFFB13C, 0xD6472F, ["eighth triplets", "sixteenth triplets", "32nd triplets", "as fast as it goes"]),
    Pad("GALLOP", 0xFF6F45, 0xA72A62, ["a gallop", "three, three, two", "a faster gallop", "three, three, two, faster"]),
    Pad("BUILD", 0xFFD04A, 0xE0602B, ["eight beats, slow to fast", "starts at eighths", "starts at sixteenths", "the top at once"]),
    Pad("STOP", 0xFF5376, 0x8A1F6B, ["brakes over two beats", "over a beat", "over half a beat", "at once"]),
    Pad("REVERSE", 0xFF62AD, 0x8B2A9B, ["a beat backwards", "half a beat", "a sixteenth", "a 32nd"]),
    Pad("SCRATCH", 0xE65FDC, 0x6A2BB0, ["once a beat", "twice", "three times", "four times"]),
    Pad("HALF", 0xB970FF, 0x4A35C4, ["catches up each bar", "each half bar", "each beat", "each half beat"]),
    Pad("SHUFFLE", 0x55B4FF, 0x3A45D0, ["now and then", "more often", "from further back too", "nearly all the time"]),
    Pad("GLITCH", 0x3FE0E6, 0x2766D2, ["now and then", "more often", "faster", "nearly all the time"]),
    Pad("GATE", 0x4FE3AE, 0x17808F, ["even sixteenths", "three, three, two", "ten of sixteen", "32nds"]),
    Pad("FREEZE", 0xB4D6FF, 0x5A5FD8, ["slows to a third", "slower", "slower still", "stands still"]),
    Pad("FX 1", 0xFFE45C, 0xD1842A, more), Pad("FX 2", 0xF7EF6E, 0x8A9C2C, more),
    Pad("FX 3", 0xFFD25C, 0xB8552F, more), Pad("FX 4", 0xFFF0A0, 0xB86F7E, more)
  ]

  /// Which of a pad's steps a finger that leans in so far is at (app/ag_punch.h, without the hold at each edge).
  static func step(_ lean: Double) -> Int { [0.22, 0.5, 0.8].filter { lean > $0 }.count }

  /// The pad that the words on the screen are about: the one that plays, else the highest that is held; nil: none is.
  static func spoken(_ p: GlowStage.Punches) -> (pad: Int, step: Int)? {
    if p.now >= 0, p.now < effects, p.held(p.now) { return (p.now, min(3, max(0, p.step))) }
    // (GATE goes on top of the others: its step is told while none of them plays)
    return (0..<count).last { p.held($0) }.map { ($0, $0 == gate && p.now < 0 ? min(3, max(0, p.step)) : 0) }
  }

  // MARK: where they stand

  /// Four by four in a view of any shape, row 0 at the bottom. Points from the top left.
  struct Board: Equatable {
    let width: Double
    let height: Double
    let gap: Double
    init(width: Double, height: Double) {
      self.width = max(1, width)
      self.height = max(1, height)
      gap = min(self.width, self.height) < 420 ? 6 : 10
    }
    var cell: (w: Double, h: Double) { (max(1, (width - 3 * gap) / 4), max(1, (height - 3 * gap) / 4)) }
    func corner(_ p: Int) -> (x: Double, y: Double) {
      let c = cell
      return (Double(p % 4) * (c.w + gap), Double(3 - p / 4) * (c.h + gap))
    }
    func middle(_ p: Int) -> (x: Double, y: Double) { (corner(p).x + cell.w / 2, corner(p).y + cell.h / 2) }
    /// The pad under a place (a finger between two plays the nearer one).
    func pad(_ x: Double, _ y: Double) -> Int? {
      guard x >= 0, y >= 0, x <= width, y <= height else { return nil }
      let c = min(3, Int((x + gap / 2) / (cell.w + gap))), r = min(3, Int((y + gap / 2) / (cell.h + gap)))
      return (3 - r) * 4 + c
    }
    /// How high the letters of a name are, and the strip they stand on.
    var letters: Double { max(11, min(19, cell.w * 0.125, cell.h * 0.19)) }
    var strip: Double { letters * 1.6 }

    /// How far a finger leans in, 0 ... 1: how far it slid up from where it landed (a pad's height is all the way, and
    /// never more than a thumb reaches), or how hard a Pencil presses.
    func lean(up: Double, force: Double) -> Double {
      let slid = (up - 6) / min(150, max(64, cell.h * 1.05)), pressed = (force - 0.3) / 0.65
      return min(1, max(0, slid, pressed))
    }
  }

  // MARK: the strings

  private static func saw(_ x: Double) -> Double { x - x.rounded(.down) }
  private static func hit(_ x: Double) -> Double { exp(-5 * x) }
  private static func chance(_ n: Double) -> Double { saw(sin(n * 127.1 + 11.7) * 43758.5453) }
  private static let gates = [0xFFFF, 0x4949, 0x5B5B, 0xFFFF]

  /// How high a pad's strings stand at a place `x` across it (0 ... 1) in one of its steps: a bar of what it does to a sound
  /// that goes on. `deal`: the dice's; `time`: seconds, for the one that moves.
  static func shape(_ pad: Int, _ x: Double, step z: Int, deal: Int = 0, time: Double = 0) -> Double {
    let d = Double(deal), s = Double(z)
    switch pad {
    case 0: return hit(saw(x * [2, 4, 8, 16][z]))
    case 1: return hit(saw(x * [3, 6, 12, 18][z]))
    case 2:
      let k = z > 1 ? 2.0 : 1, at = Int(x * 8 * k), on: [Bool] = z & 1 == 1 ? [true, false, false, true, false, false, true, false] : [true, false, true, true, true, false, true, true]
      var b = at
      while b > 0, !on[b % 8] { b -= 1 }
      return hit(max(0, x * 8 * k - Double(b)) / 2)
    case 3:
      let q = min(1, x + s * 0.25), n = q < 0.25 ? 4.0 : q < 0.5 ? 8 : q < 0.75 ? 16 : 32
      return hit(saw(x * n)) * (0.35 + 0.65 * q)
    case 4:
      let long = [1, 0.7, 0.45, 0.25][z], m = max(0, 1 - x / long)
      return m * (0.5 + 0.5 * sin(38 * (1 - m * m * m) * long))
    case 5: return hit(1 - saw(x * [1, 2, 4, 8][z]))
    case 6:
      let turns: Double = [1, 1.5, 2, 3][z], hand: Double = sin(2 * Double.pi * x * turns)
      return 0.5 + 0.5 * sin(16 * hand)
    case 7:
      let y = saw(x * [1, 1, 2, 4][z])
      return exp(-1.6 * y) * (0.55 + 0.45 * cos(9 * y))
    case 8:
      let at = (x * 8).rounded(.down), moved: Bool = chance(at + d * 9) < 0.35 + s * 0.2
      let other: Double = (chance(at * 3 + d) * 8).rounded(.down), loud: Double = chance((moved ? other : at) * 5 + 2)
      return hit(saw(x * 8)) * (0.35 + 0.65 * loud)
    case 9:
      let at = (x * 8).rounded(.down), r = chance(at * 7 + d * 3), y = saw(x * 8), times: Double = 2 + (r * 20).rounded(.down)
      if r < 0.3 + s * 0.15 { return hit(saw(y * times)) }
      return r < 0.55 ? hit(1 - y) : hit(y) * 0.7
    case 10:
      let q = x * [8, 16, 16, 16][z], at = Int(q), uneven = z == 1 || z == 2
      let open = (gates[z] >> (at & 15)) & 1 == 1
      return open && saw(q) < (uneven ? 0.9 : 0.58) ? 0.8 : 0
    case 11:
      let slow = 1 - s / 3
      let a: Double = sin(x * 21 + time * 0.9 * slow), b: Double = sin(x * 34 - time * 0.5 * slow)
      return 0.5 + 0.22 * a + 0.16 * b
    case 12:
      let c = 0.42 + s * 0.1, over = x - c
      guard over >= 0 else { return 0.5 }
      let off = over - 0.05, bump: Double = 0.5 * exp(-300 * off * off), falls: Double = min(0.5, over * 1.6)
      return max(0, min(1, 0.5 + bump - falls))
    case 13: return hit(saw(x * 5)) * pow(0.7, (x * 5).rounded(.down))
    case 14:
      let n = [14.0, 9, 6, 4][z]
      let held: Double = (x * n).rounded(.down) / n, stairs: Double = (sin(held * 7) * 3).rounded() / 3
      return 0.5 + 0.5 * stairs
    default: return exp(-2.2 * x) * (0.55 + 0.45 * chance((x * 60).rounded(.down)))
    }
  }

  /// The shapes of the sixteen as they were drawn last: they are worked out again only when one of them changes.
  struct Strings {
    private struct Key: Equatable {
      var step = -1
      var deal = 0
      var points = 0
    }
    private var keys = [Key](repeating: Key(), count: Punch.count)
    private var lines = [[Double]](repeating: [], count: Punch.count)

    mutating func line(_ pad: Int, step: Int, deal: Int, points: Int, time: Double) -> [Double] {
      let k = Key(step: step, deal: deal, points: points), moves = pad == 11 && time > 0
      if k != keys[pad] || moves {
        // (not quite to the end, where the next bar's first hit would stand)
        lines[pad] = (0...points).map { Punch.shape(pad, 0.9995 * Double($0) / Double(points), step: step, deal: deal, time: time) }
        keys[pad] = moves ? Key() : k
      }
      return lines[pad]
    }
  }

  // MARK: drawing

  struct Scene {
    var width = 1000.0
    var height = 460.0
    /// How strongly each is lit, 0 ... 1; the step of one that is held; which are (a bit each).
    var lit = [Double](repeating: 0, count: Punch.count)
    var step = [Int](repeating: 0, count: Punch.count)
    var held = 0
    /// How loud the music is, 0 ... 1: the strings swing that far.
    var loud = 0.0
    var deal = 0
    var time = 0.0
    var calm = false
  }

  static let most = (strings: 5, points: 96)
  /// The most shapes a picture comes to.
  static let room = count * (6 + most.strings * most.points)
  /// What the pads are dark against.
  static let night = RGB(0x251732)

  static func draw(_ s: Scene, _ strings: inout Strings, in list: inout LightList) {
    let board = Board(width: s.width, height: s.height), (w, h) = board.cell, corner = min(20, min(w, h) * 0.17)
    // (a small pad has fewer strings, and thinner ones)
    let n = h < 100 ? 4 : most.strings, fine: Double = min(1, max(0.5, h / 130)), points = min(most.points, max(48, Int(w / 1.6)))
    for p in 0..<count {
      let pad = pads[p], at = board.corner(p), on = min(1, max(0, s.lit[p])), held = s.held >> p & 1 == 1, z = held ? min(3, max(0, s.step[p])) : 0
      let foot = night.mix(pad.foot, 0.56 + 0.44 * on), head = night.mix(pad.head, 0.58 + 0.42 * on), ground = foot.mix(head, 0.5)
      list.tile(x: at.x, y: at.y, width: w, height: h, corner: corner, foot: foot, head: head)
      let top = at.y + h * 0.1, body = h * 0.84 - board.strip, line = strings.line(p, step: z, deal: s.deal, points: points, time: held && !s.calm ? s.time : 0)
      for i in 0..<n {
        let k = Double(i) / Double(n - 1), y: Double = top + body * (0.36 + 0.64 * k), high: Double = body * (0.34 + 0.06 * on) * (0.55 + 0.45 * k)
        // (they swing as far as the music is loud, the ones in front the least)
        let far: Double = (1.5 + s.loud * h * 0.05) * (1 - 0.4 * k), ring: Double = s.calm ? 0 : on * far, beat: Double = s.time * (46 + 9 * Double(i))
        let shine: Double = (0.34 + 0.6 * k) * (0.75 + 0.25 * on), light = on > 0.3 ? RGB(0xFFF6E6) : pad.head.mix(.white, 0.25)
        let c = ground.mix(light, shine), thick: Double = (1.2 + 1.3 * k + on) * fine
        var was = (x: 0.0, y: 0.0)
        for j in 0...points {
          let x = Double(j) / Double(points), way: Double = beat + x * (5 + 2 * Double(i))
          let swing: Double = ring > 0 ? sin(Double.pi * x) * ring * sin(way) : 0, to: Double = y - line[j] * high + swing
          let now = (x: at.x + 2 + x * (w - 4), y: min(at.y + h - 2, max(at.y + 2, to)))
          if j > 0 { list.string(was.x, was.y, now.x, now.y, line: thick, c) }
          was = now
        }
      }
      // its name stands on a strip of its own at the foot
      let f = board.letters
      list.box(x: at.x + 5, y: at.y + h - board.strip - 5, width: w - 10, height: board.strip, corner: min(corner - 3, board.strip / 2), night.mix(pad.foot, 0.28))
      // how far it is leaned into
      for i in 0..<4 {
        let tall: Double = f * (0.3 + 0.18 * Double(i)), left: Double = at.x + w - 11 - Double(4 - i) * f * 0.42
        list.box(x: left, y: at.y + 9 + f * 0.84 - tall, width: f * 0.26, height: tall, corner: 1.5, RGB(0xFFF6E6), alpha: held && i <= z ? 1 : 0.32)
      }
    }
  }

  /// A picture for the sounds' list and the players' faces, where every other sound shows what was measured of it: it has no
  /// sound of its own. A hit that comes again and again, faster and faster.
  static let picture: SoundPicture = {
    var ink = [Float](repeating: 0, count: SoundPicture.count)
    for ear in 0..<2 { for b in 0..<SoundPicture.bands { for t in 0..<SoundPicture.times {
      let hits: Double = shape(3, Double(t) / Double(SoundPicture.times - 1), step: 0), wave: Double = cos(Double(b) * 0.9 + Double(ear))
      let v: Double = hits * (0.55 + 0.45 * wave)
      ink[(ear * SoundPicture.bands + b) * SoundPicture.times + t] = Float(max(0, v))
    } } }
    return SoundPicture(ink)!
  }()
}

/// The fingers on the punch-ins, as the engine is told of them: the screen's own, which are heard and nothing more, or notes
/// of the player whose sound they are, which its loop records. A finger stays what it came down as.
struct PunchHands {
  /// A MIDI message for a track: status, data 1, data 2, the track.
  typealias Send = (Int, Int, Int, Int) -> Void
  private struct Held {
    let track: Int?
    let channel: Int
    var lean: Int
  }
  private var held: [Int: Held] = [:]
  func holds(_ pad: Int) -> Bool { held[pad] != nil }

  /// A finger on a pad leans in so far, 0 ... 1; nil: it left. `track`: the player it plays when it lands, nil: none.
  mutating func touch(_ pad: Int, _ lean: Double?, track: Int?, own: (Int, Double?) -> Void, send: Send) {
    guard (0..<Punch.count).contains(pad) else { return }
    guard let lean = lean else {
      guard let h = held.removeValue(forKey: pad) else { return }
      if let t = h.track { send(0x80 | h.channel, Punch.note + pad, 64, t) } else { own(pad, nil) }
      return
    }
    let q = Int((min(1, max(0, lean)) * 127).rounded())
    if let h = held[pad] {
      guard q != h.lean else { return }
      held[pad]?.lean = q
      if let t = h.track { send(0xD0 | h.channel, q, 0, t) } else { own(pad, Double(q) / 127) }
      return
    }
    // (each on a channel of its own, as MPE has it: pressure is a channel's)
    let ch = (1...15).first { c in !held.values.contains { $0.channel == c && $0.track == track } } ?? 15
    held[pad] = Held(track: track, channel: ch, lean: q)
    guard let t = track else { return own(pad, Double(q) / 127) }
    send(0xE0 | ch, 0, 64, t)
    send(0xB0 | ch, 74, 64, t)
    send(0xD0 | ch, q, 0, t)
    send(0x90 | ch, Punch.note + pad, 100, t)
  }
}
