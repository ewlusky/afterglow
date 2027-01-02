// The look of both apps – keys to play on the glass, and what lights on them: the notes a LUMI, a loop or an arp plays.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here. The keys of the scale are lit as the pads are, and home has a cream bar at its foot; or each has the
// colour its note has in the land of the sound (LandLight.swift). Rows of them stand over each other, whole octaves, so that the
// same note is always in the same column. Points, from the keyboard's top left.

import Foundation

struct KeyBoard: Equatable {
  /// Its lowest key, a white one; how many white keys there are.
  var low = 48
  var whites = 14
  var ink = Ink.sky
  /// How each key looks, from the lowest on.
  var tiles: [PadTile] = []
  /// How many rows of them, the lowest at the foot; each goes on where the one under it ends. (More than one: `whites` is whole octaves.)
  var rows = 1
  var colours = KeyColours.player
  var names = KeyNames.none
  /// The home note, 0 ... 11.
  var home = 0
  /// A finger plays a chord: the notes that sound are shown as one, by name, and where else they lie.
  var chords = false

  /// What is between two rows, points.
  static let between = 5.0
  /// The notes of a row.
  private var span: Int { 12 * (whites / 7) }
  /// How many notes a key lies over the row at the foot's key in its column.
  private func lift(_ note: Int) -> Int { rows > 1 && span > 0 ? min(rows - 1, max(0, (note - low) / span)) * span : 0 }

  static let pattern = [0, 2, 4, 5, 7, 9, 11]
  static func isWhite(_ note: Int) -> Bool { pattern.contains(((note % 12) + 12) % 12) }

  /// The white keys' notes, in the row at the foot.
  var white: [Int] {
    var out: [Int] = [], n = low
    while out.count < whites {
      if KeyBoard.isWhite(n) { out.append(n) }
      n += 1
    }
    return out
  }
  /// The highest key: a black one, when it is on the last white key's right shoulder, is not there.
  var high: Int { (white.last ?? low) + (rows > 1 ? (rows - 1) * span : 0) }

  /// The pitch under a place across the keyboard, in semitones: a key's middle is its note, and between two middles it
  /// is between their notes, so a finger that slides to a key sounds it. In the row that `note` is in.
  func pitch(atX x: Double, width: Double, from note: Int) -> Double { pitch(atX: x, width: width) + Double(lift(note)) }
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

  /// How high one row is in a keyboard so high.
  func row(height: Double) -> Double { (height - Double(rows - 1) * KeyBoard.between) / Double(max(1, rows)) }

  /// The keys in a keyboard so wide and high, the top row first and in each row the white ones.
  func keys(width: Double, height: Double) -> [Key] {
    let w = width / Double(max(1, whites)), bw = w * 0.6, all = white, tall = row(height: height)
    var out: [Key] = []
    for r in (0..<max(1, rows)).reversed() {
      let y = height - Double(r + 1) * tall - Double(r) * KeyBoard.between, up = r * span
      for (i, n) in all.enumerated() { out.append(Key(note: n + up, x: Double(i) * w, y: y, w: w, h: tall, black: false)) }
      for (i, n) in all.enumerated() where i + 1 < all.count && all[i + 1] == n + 2 {
        out.append(Key(note: n + 1 + up, x: Double(i + 1) * w - bw / 2, y: y, w: bw, h: tall * 0.6, black: true))
      }
    }
    return out
  }

  /// The key under a place: a black one lies over the white ones.
  func key(atX x: Double, y: Double, width: Double, height: Double) -> Key? {
    let all = keys(width: width, height: height)
    return all.last { x >= $0.x && x < $0.x + $0.w && y >= $0.y && y < $0.y + $0.h }
  }
}

/// What is written on the keys.
enum KeyNames: String, Codable, CaseIterable {
  /// Nothing; each C with its octave; every note.
  case none, homes, all
}

enum KeyLight {
  /// The lights of the halftone stand so far apart, points.
  static let pitch = 6.6
  static let room = 5200

  /// `lit`: the notes that sound, by how loud (0 ... 1). `held`: those a finger on the glass holds.
  static func draw(_ b: KeyBoard, width: Double, height: Double, touches: [PadTouch], rings: [PadRing], lit: [Int: Double], held: Set<Int>, calm: Bool = false,
                   at o: (x: Double, y: Double), in list: inout LightList) {
    if b.colours != .player, !b.tiles.contains(where: { $0.isDrum }) { return colours(b, width: width, height: height, touches: touches, lit: lit, held: held, at: o, in: &list) }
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
  /// The notes of a chord that is shown as one: what sounds while a finger holds a key.
  static func chord(_ b: KeyBoard, lit: [Int: Double], held: Set<Int>) -> Set<Int> {
    guard b.chords, !held.isEmpty || !lit.isEmpty else { return [] }
    let all = Set(lit.filter { $0.value > 0.06 }.keys).union(held)
    return all.count > 1 ? all : []
  }

  /// Every key in its note's own colour: a key of the scale full, any other grey.
  private static func colours(_ b: KeyBoard, width: Double, height: Double, touches: [PadTouch], lit: [Int: Double], held: Set<Int>,
                              at o: (x: Double, y: Double), in list: inout LightList) {
    let ground = RGB(0x0C0620), one = chord(b, lit: lit, held: held), tones = Set(one.map { ($0 % 12 + 12) % 12 })
    for k in b.keys(width: width, height: height) {
      guard k.note < 128 else { continue }
      let i = k.note - b.low, t = i >= 0 && i < b.tiles.count ? b.tiles[i] : PadTile(kind: .scale), inside = t.kind != .outside && t.kind != .none
      let c = b.colours.colour(k.note, home: b.home) ?? b.ink.main, on = held.contains(k.note), other = on ? 0 : min(1, lit[k.note] ?? 0)
      let x = o.x + k.x + 1.5, y = o.y + k.y, w = k.w - 3, h = k.h - (k.black ? 0 : 1), dark = k.black ? RGB(0x080414) : RGB(0x180E32)
      let low = inside ? dark.mix(c, 0.8) : k.black ? RGB(0x140C2C) : RGB(0x54428A), high = inside ? dark.mix(c, k.black ? 0.46 : 0.3) : k.black ? dark : RGB(0x2E2058)
      let light = on ? 1 : 0.8 * other, flame = c.mix(.white, on ? 0.3 : 0.25), cut = min(9, k.w * 0.2)
      // (its rim: the ground's round a black key, and light while it sounds)
      let rim = on || other > 0.05 ? c.mix(.white, 0.8) : inside ? dark.mix(c.mix(.white, 0.18), 0.85) : dark.mix(c, 0.28), edge = on ? 2.5 : 1.2
      if k.black { list.box(x: x - 2.5, y: y, width: w + 5, height: h + 2.5, corner: 4, ground) }
      list.box(x: x, y: y, width: w, height: h, corner: 3, rim)
      list.tile(x: x + edge, y: y + edge, width: w - 2 * edge, height: h - 2 * edge, corner: 2, foot: low.mix(flame, light), head: high.mix(flame, light))
      if tones.contains((k.note % 12 + 12) % 12) {
        let sounds = one.contains(k.note), q = sounds ? 4.0 : 2
        for (bx, by, bw, bh) in [(x, y, w, q), (x, y + h - q, w, q), (x, y, q, h), (x + w - q, y, q, h)] { list.box(x: bx, y: by, width: bw, height: bh, corner: 1, LandColour.cream, alpha: sounds ? 1 : 0.6) }
        if sounds, !on { list.box(x: x, y: y + h * 0.68, width: w, height: h * 0.32, corner: 2, LandColour.cream) }
      }
      // (one corner is cut, as on the touches' cells)
      if !k.black {
        let m = cut * 0.5 + 0.35
        list.string(x + w - cut + m, y + h + m, x + w + m, y + h - cut + m, line: cut * 1.42 + 1, ground)
      }
      if t.kind == .home, !(one.contains(k.note) && !on) { list.box(x: x + w * 0.3, y: y + h - 7, width: w * 0.4, height: 3, corner: 1.5, on ? LandColour.night : LandColour.cream) }
    }
    for f in touches {
      let tall = b.row(height: height), n = b.key(atX: f.x, y: f.y, width: width, height: height)?.note ?? b.low
      let c = b.colours.colour(n, home: b.home) ?? b.ink.main, r = tall * (0.34 + 0.5 * f.press)
      for s in f.trail { list.glow(o.x + s.x, o.y + s.y, r * 0.5, c, alpha: 0.35 * f.weight * max(0, 1 - s.age / 0.5)) }
      list.glow(o.x + f.x, o.y + f.y, r * 1.15, c, alpha: 0.6 * f.weight)
      list.glow(o.x + f.x, o.y + f.y, r * 0.8, .white, alpha: 0.95 * f.weight)
    }
  }
}
