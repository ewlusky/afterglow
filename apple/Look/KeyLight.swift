// The look of both apps – keys to play on the glass, and what lights on them: the notes a LUMI, a loop or an arp plays.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here. The keys of the scale are lit as the pads are, and home has a cream bar at its foot. Points, from
// the keyboard's top left.

import Foundation

struct KeyBoard: Equatable {
  /// Its lowest key, a white one; how many white keys there are.
  var low = 48
  var whites = 14
  var ink = Ink.sky
  /// How each key looks, from the lowest on.
  var tiles: [PadTile] = []

  static let pattern = [0, 2, 4, 5, 7, 9, 11]
  static func isWhite(_ note: Int) -> Bool { pattern.contains(((note % 12) + 12) % 12) }

  /// The white keys' notes.
  var white: [Int] {
    var out: [Int] = [], n = low
    while out.count < whites {
      if KeyBoard.isWhite(n) { out.append(n) }
      n += 1
    }
    return out
  }
  /// The highest key: a black one, when it is on the last white key's right shoulder, is not there.
  var high: Int { white.last ?? low }

  /// The pitch under a place across the keyboard, in semitones: a key's middle is its note, and between two middles it
  /// is between their notes, so a finger that slides to a key sounds it.
  func pitch(atX x: Double, width: Double) -> Double {
    let w = width / Double(max(1, whites)), u = x / w - 0.5, i = Int(floor(u)), all = white
    // (beyond the ends the octaves go on)
    func note(_ k: Int) -> Double {
      let n = all.count, o = Int(floor(Double(k) / 7)), j = k - 7 * o
      return k >= 0 && k < n ? Double(all[k]) : j < n ? Double(all[j] + 12 * o) : Double(all[n - 1])
    }
    return note(i) + (note(i + 1) - note(i)) * (u - Double(i))
  }

  struct Key: Equatable {
    let note: Int
    let x: Double, y: Double, w: Double, h: Double
    let black: Bool
    var middle: Double { x + w / 2 }
  }

  /// The keys in a keyboard so wide and high, the white ones first.
  func keys(width: Double, height: Double) -> [Key] {
    let w = width / Double(max(1, whites)), bw = w * 0.6, all = white
    var out = all.enumerated().map { i, n in Key(note: n, x: Double(i) * w, y: 0, w: w, h: height, black: false) }
    for (i, n) in all.enumerated() where i + 1 < all.count && all[i + 1] == n + 2 {
      out.append(Key(note: n + 1, x: Double(i + 1) * w - bw / 2, y: 0, w: bw, h: height * 0.6, black: true))
    }
    return out
  }

  /// The key under a place: a black one lies over the white ones.
  func key(atX x: Double, y: Double, width: Double, height: Double) -> Key? {
    let all = keys(width: width, height: height)
    return all.last { x >= $0.x && x < $0.x + $0.w && y >= $0.y && y < $0.y + $0.h }
  }
}

enum KeyLight {
  /// The lights of the halftone stand so far apart, points.
  static let pitch = 6.6
  static let room = 5200

  /// `lit`: the notes that sound, by how loud (0 ... 1). `held`: those a finger on the glass holds.
  static func draw(_ b: KeyBoard, width: Double, height: Double, touches: [PadTouch], rings: [PadRing], lit: [Int: Double], held: Set<Int>, calm: Bool = false,
                   at o: (x: Double, y: Double), in list: inout LightList) {
    let ink = b.ink, keys = b.keys(width: width, height: height)
    var lights = touches
    for k in keys {
      let i = k.note - b.low, t = i < b.tiles.count ? b.tiles[i] : PadTile(kind: .scale, strength: 0.3), face = t.face(ink)
      let on = held.contains(k.note) ? 1 : min(1, lit[k.note] ?? 0), gap = k.black ? 0 : max(2, k.w * 0.07)
      let x = o.x + k.x + gap / 2, w = k.w - gap, inside = t.kind != .outside && t.kind != .none
      if k.black {
        // (a rim of the ground, so that it stands off the white keys)
        list.box(x: x - 2, y: o.y, width: w + 4, height: k.h + 2, corner: 6, Ink.ground)
        list.box(x: x, y: o.y, width: w, height: k.h, corner: 5, (inside ? ink.rest.darker(0.78) : Ink.raised.darker(0.9)).mix(ink.main, on), lift: PadLamp.lift, rim: PadLamp.rim)
      } else {
        // (outside the scale a white key is grey, not dark: the keys still read as a piano's)
        list.box(x: x, y: o.y, width: w, height: k.h, corner: 7, (inside ? face.fill : Ink.edge.mix(.white, 0.06)).mix(ink.main, on), lift: PadLamp.lift)
      }
      let cy = o.y + k.h - max(14, k.w * 0.62), q = k.black ? k.w * 1.1 : k.w
      if on < 0.5 {
        list.glow(o.x + k.middle, cy, q * 0.46, face.light, alpha: face.glow)
        if t.kind == .home { list.box(x: x + w * 0.2, y: o.y + k.h - (k.black ? 8 : 9), width: w * 0.6, height: 4, corner: 2, Ink.cream) }
      }
      // what sounds without a finger here: a column of light that stands as high as it is loud
      if on > 0.03, !held.contains(k.note) {
        for s in 0..<4 {
          let up = Double(s) * (8 + 14 * on)
          lights.append(PadTouch(x: k.middle, y: k.h - max(14, k.w * 0.62) - up, press: 0, age: 1, weight: (0.5 + 0.5 * on) * (1 - 0.2 * Double(s))))
        }
      }
    }
    let z = min(1, (width / Double(max(1, b.whites))) / 62)
    PadLight.light(lights, rings, columns: Int(width / pitch), rows: Int(height / pitch), pitch: pitch, z: z, ink: ink, calm: calm, at: o, in: &list)
  }
}
