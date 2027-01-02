// GlowKit – what a module's own files say of it (modules/CONTRACT.md: module.json and sounds.json), as far as an instrument in
// the list of sounds goes. Nothing of Apple's here: it is tested on Linux too (KitTests/InstrumentTests.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation
import GlowCore

/// A module that a player can have: an instrument with sounds of its own (kind "sound"), or an effect with its settings (kind
/// "effect"), built into the app.
public struct GlowInstrument {
  public struct Row: Decodable {
    public let key: String
    public let name: String
    public let def: Double, min: Double, max: Double
    public let unit: String
    public let curve: String?
    public let choices: [String]?
    public let main: Bool?
    /// Whole numbers only.
    public var steps: Bool { ["bool", "enum", "count"].contains(unit) }
    public var isLog: Bool { curve == "log" }

    /// A value it can have: inside its range, and whole where it counts.
    public func held(_ v: Double) -> Double {
      let v = v >= min ? Swift.min(v, max) : min            // (and what is no number)
      return steps ? (v + 0.5).rounded(.down) : v
    }
    /// How far along its travel a value is, 0 ... 1, and the value there.
    public func travel(_ v: Double) -> Double {
      guard max > min else { return 0 }
      let v = held(v)
      return isLog && min > 0 ? log(v / min) / log(max / min) : (v - min) / (max - min)
    }
    public func value(at p: Double) -> Double {
      let p = p >= 0 ? Swift.min(p, 1) : 0
      return held(isLog && min > 0 ? min * pow(max / min, p) : min + (max - min) * p)
    }
    /// A value as a player reads it.
    public func says(_ v: Double) -> String { Row.written(held(v), unit: unit, choices: choices) }
    /// A value of that unit as a player reads it, whatever row it is of, or of none (a number on a face its module draws).
    public static func written(_ v: Double, unit: String, choices: [String]? = nil) -> String {
      func short(_ v: Double, _ places: Int) -> String {
        let s = String(format: "%.\(places)f", v)
        return s.contains(".") ? String(s.reversed().drop { $0 == "0" }.drop { $0 == "." }.reversed()) : s
      }
      func signed(_ v: Double, _ places: Int) -> String { (short(v, places) == "-0" ? "0" : (v > 0 && short(v, places) != "0" ? "+" : "") + short(v, places)) }
      func time(_ s: Double) -> String { s < 1 ? short(s * 1000, s < 0.01 ? 1 : 0) + " ms" : short(s, 2) + " s" }
      switch unit {
      case "norm": return short(v * 100, 0)
      case "pan": return abs(v) < 0.005 ? "mid" : (v < 0 ? "L " : "R ") + short(abs(v) * 100, 0)
      case "gain": return v <= 0.0001 ? "off" : signed(20 * log10(v), 1) + " dB"
      case "s": return time(v)
      case "ms": return time(v / 1000)
      case "hz": return v < 1000 ? short(v, v < 10 ? 2 : 0) + " Hz" : short(v / 1000, 2) + " kHz"
      case "db": return signed(v, 1) + " dB"
      case "semis": return signed(v, 2)
      case "deg": return short(v, 0) + "°"
      case "percent": return short(v, 0) + " %"
      case "bool": return v > 0.5 ? "On" : "Off"
      case "enum":
        let i = Int(v)
        return choices.flatMap { $0.indices.contains(i) ? $0[i] : nil } ?? short(v, 0)
      case "count": return short(v, 0)
      default: return short(v, 2)
      }
    }
  }
  /// The standard pages a module gives its knobs.
  public struct Page: Equatable {
    public let name: String
    public let controls: [Control]
    public init(name: String, controls: [Control]) { (self.name, self.controls) = (name, controls) }
  }
  public struct Control: Equatable {
    public enum Kind: Equatable { case knob, toggle, choice, steps }
    public let kind: Kind
    /// One, but for steps.
    public let rows: [Int]
    /// The part of the page it stands in: "Shape".
    public let part: String
    public init(kind: Kind, rows: [Int], part: String) { (self.kind, self.rows, self.part) = (kind, rows, part) }
  }
  /// A front of its own: a drawing 1000 wide, with things placed on it in their order.
  public struct Face {
    public let height: Double
    /// The picture behind it all, as `module.json` names it: "art/face.svg".
    public let art: String?
    public let items: [Item]
    /// The module draws it itself (modules/agm.h, GlowDrawn): then nothing is listed in `items`.
    public let draws: Draws?
    /// How wide the narrowest control is, of 1000. (0: it has none)
    public var least: Double { items.filter { $0.isControl }.map { Swift.min($0.w, $0.h) }.min() ?? 0 }
  }
  /// What a face that the module draws may name in its list: pictures as `module.json` names them ("art/reel.svg"), and words.
  public struct Draws: Equatable {
    public let pictures: [String], words: [String]
  }
  public struct Item {
    public enum What: String { case knob, toggle = "switch", choice, envelope, steps, field, pad, text, value, picture, curve }
    public let what: What
    public let x: Double, y: Double, w: Double, h: Double
    /// One; for a field across and up; for an envelope or steps all of them.
    public let rows: [Int]
    /// arc, cap, dot, bar, or none.
    public let style: String
    public let text: String, size: Double, colour: UInt32?
    public let file: String
    /// What moves a picture: a number of `view`, or the knob in `rows` (then `at` is the one value at which it has moved, for a
    /// lamp beside a choice); how, and how far.
    public let by: Int?, at: Double?, move: String, to: Double
    /// The numbers a curve goes through.
    public let from: Int, count: Int
    /// How the curve is drawn (line, fill, mirror, bars, dots, ring), how thick, and whether it shines.
    public let draw: String, line: Double, glow: Bool
    /// Added to what lies behind it, as light is.
    public let adds: Bool
    /// left, center or right; letters of its own, else the look's.
    public let align: String, letters: String
    /// The key a pad plays.
    public let note: Int
    /// A knob for which a finger going left is more.
    public let flip: Bool
    public var isControl: Bool { ![.text, .value, .picture, .curve].contains(what) }
    /// How much one sees of a picture that has moved this far. (`to` may lie outside 0 to 1: it is gone, or whole, before the end)
    public func seen(_ p: Double) -> Double { Swift.min(1, Swift.max(0, move == "fade" ? 1 + (to - 1) * p : move == "show" ? to * p : 1)) }
    /// How far a picture has moved, 0 to 1, with a knob at this value.
    public func moved(_ row: Row, _ value: Double) -> Double { at.map { Swift.abs(value - $0) < 0.5 ? 1 : 0 } ?? row.travel(value) }
  }
  /// What the app's own store of drawings (Atelier/ModuleArt.xcassets, by tools/modules.py) calls an .svg of a module's.
  public static func drawing(_ id: String, _ file: String) -> String {
    String((id + "_" + file.replacingOccurrences(of: ".svg", with: "")).map { $0.isASCII && ($0.isLetter || $0.isNumber) ? $0 : "_" })
  }

  /// Its own colours, each 0xRRGGBB: behind all, behind the controls, its words, and the two that shine.
  public struct Colours: Equatable { public let back: UInt32, panel: UInt32, ink: UInt32, accent: UInt32, glow: UInt32 }
  public struct Sound {
    public let name: String
    public let family: String
    public let tags: [String]
    /// A value for every row, in their order.
    public let knobs: [Double]
  }
  /// Something it gives that can move a knob elsewhere, in the order the engine has them.
  public struct Gives: Equatable {
    public let key: String, name: String
    /// It goes from -1 to 1, not from 0.
    public let both: Bool
  }
  private struct Port: Decodable { let key: String?, name: String?, kind: String, dir: String, min: Double? }
  private struct Look: Decodable { let colors: [String: String]?, knob: String?, letters: String?, face: Drawn? }
  private struct Drawn: Decodable {
    struct One: Decodable {
      let what: String, x: Double, y: Double, w: Double, h: Double
      let row: String?, rows: [String]?, across: String?, up: String?, style: String?
      let text: String?, size: Double?, color: String?, file: String?, by: Int?, move: String?, to: Double?, view: [Int]?
      let at: Double?, draw: String?, line: Double?, glow: Bool?, blend: String?, align: String?, letters: String?, note: Int?, name: String?, flip: Bool?
      enum CodingKeys: String, CodingKey { case what = "as", x, y, w, h, row, rows, across = "x_row", up = "y_row", style, text, size, color, file, by, move, to, view, at, draw, line, glow, blend, align, letters, note, name, flip }
    }
    struct Own: Decodable { let pictures: [String]?, words: [String]? }
    let height: Double, art: String?, items: [One]?, draw: Own?
  }
  private struct File: Decodable {
    let id: String, kind: String, family: String, name: String, about: String
    let rows: [Row], ports: [Port]
    let look: Look?
    let faces: Faces?
  }
  private struct Faces: Decodable {
    struct Item: Decodable {
      let what: String, row: String?, rows: [String]?
      enum CodingKeys: String, CodingKey { case what = "as", row, rows }
    }
    struct Section: Decodable { let name: String?, items: [Item] }
    struct One: Decodable { let name: String, sections: [Section] }
    let panel: [One]?
  }
  private struct Sounds: Decodable {
    struct One: Decodable { let name: String, family: String?, tags: [String]?, knobs: [String: Double]? }
    let sounds: [One]
  }

  /// "atelier.syn.example": never changes.
  public let id: String
  public let name: String
  public let about: String
  public let rows: [Row]
  public let sounds: [Sound]
  /// Its two colours, each 0xRRGGBB.
  public let colours: [UInt32]
  /// All five, when it has a look of its own.
  public let look: Colours?
  /// plain, round, serif, mono, wide or narrow.
  public let letters: String
  public let face: Face?
  /// Every knob is on one of them.
  public let pages: [Page]
  public let gives: [Gives]
  let soundIn: Int, soundOut: Int
  var controlOut: Int { gives.count }
  /// It makes no sound of its own: it changes what another player, or everything, plays (GS_FX_AIM).
  public let isEffect: Bool

  /// Nil: it is neither an instrument nor an effect, or its files do not read.
  public init?(module: Data, sounds list: Data) {
    let d = JSONDecoder()
    guard let m = try? d.decode(File.self, from: module), let l = try? d.decode(Sounds.self, from: list), ["sound", "effect"].contains(m.kind), !l.sounds.isEmpty else { return nil }
    func ports(_ kind: String, _ dir: String) -> Int { m.ports.filter { $0.kind == kind && $0.dir == dir }.count }
    guard ports("notes", "in") > 0 || m.kind == "effect", ports("sound", "in") > 0 || m.kind == "sound", ports("sound", "out") > 0 else { return nil }
    isEffect = m.kind == "effect"
    (id, name, about, rows) = (m.id, m.name, m.about, m.rows)
    (soundIn, soundOut) = (ports("sound", "in"), ports("sound", "out"))
    gives = m.ports.filter { $0.kind == "control" && $0.dir == "out" }.map { Gives(key: $0.key ?? "", name: $0.name ?? $0.key ?? "", both: ($0.min ?? 0) < 0) }
    sounds = l.sounds.map { s in
      Sound(name: s.name, family: s.family ?? m.family, tags: s.tags ?? [], knobs: m.rows.map { s.knobs?[$0.key] ?? $0.def })
    }
    func colour(_ k: String, _ or: UInt32) -> UInt32 { (m.look?.colors?[k]).flatMap { UInt32($0.dropFirst(), radix: 16) } ?? or }
    colours = [colour("accent", 0x5AA9E6), colour("glow", 0xE6C35A)]
    look = m.look?.colors.map { _ in Colours(back: colour("back", 0x0D1922), panel: colour("panel", 0x1A2E3B), ink: colour("ink", 0xF2F8FB), accent: colour("accent", 0x5AA9E6), glow: colour("glow", 0xE6C35A)) }
    pages = GlowInstrument.pages(m.faces?.panel ?? [], m.rows)
    let letters = m.look?.letters ?? "plain"
    self.letters = letters
    let style = m.look?.knob ?? "arc"
    face = m.look?.face.flatMap { (f: Drawn) -> Face? in
      f.height > 0 ? Face(height: f.height, art: f.art, items: (f.draw == nil ? f.items ?? [] : []).compactMap { (i: Drawn.One) -> Item? in
        let keys = (i.row.map { [$0] } ?? []) + (i.rows ?? []) + [i.across, i.up].compactMap { $0 }, rows = keys.compactMap { k in m.rows.firstIndex { $0.key == k } }
        guard let what = Item.What(rawValue: i.what), i.w > 0, i.h > 0 else { return nil }
        let v = i.view ?? [], count = v.count == 2 ? v[1] : 0
        let it = Item(what: what, x: i.x, y: i.y, w: i.w, h: i.h, rows: rows, style: i.style ?? style, text: i.text ?? i.name ?? "", size: i.size ?? 24,
                      colour: i.color.flatMap { UInt32($0.dropFirst(), radix: 16) }, file: i.file ?? "", by: i.by, at: i.at, move: i.move ?? "", to: i.to ?? 0, from: count > 0 ? v[0] : 0, count: count,
                      draw: i.draw ?? "line", line: i.line ?? 4, glow: i.glow ?? false, adds: i.blend == "add", align: i.align ?? "left", letters: i.letters ?? letters, note: min(127, max(0, i.note ?? 60)), flip: i.flip ?? false)
        return rows.count < (what == .field ? 2 : what == .pad || what == .text || what == .picture || what == .curve ? 0 : 1) ? nil : it
      }, draws: f.draw.map { Draws(pictures: $0.pictures ?? [], words: $0.words ?? []) }) : nil
    }
  }

  private static func pages(_ given: [Faces.One], _ rows: [Row]) -> [Page] {
    func control(_ r: Int, _ part: String) -> Control { Control(kind: rows[r].unit == "bool" ? .toggle : rows[r].unit == "enum" ? .choice : .knob, rows: [r], part: part) }
    var all = given.map { p in
      Page(name: p.name, controls: p.sections.flatMap { s in
        s.items.flatMap { i -> [Control] in
          let r = ((i.row.map { [$0] } ?? []) + (i.rows ?? [])).compactMap { k in rows.firstIndex { $0.key == k } }, part = s.name ?? ""
          // (an envelope is its knobs, side by side)
          return i.what == "steps" && !r.isEmpty ? [Control(kind: .steps, rows: r, part: part)] : r.map { control($0, part) }
        }
      })
    }.filter { !$0.controls.isEmpty }
    let there = Set(all.flatMap { $0.controls.flatMap { $0.rows } }), rest = rows.indices.filter { !there.contains($0) }
    if !rest.isEmpty { all.append(Page(name: all.isEmpty ? "All" : "More", controls: rest.map { control($0, "") })) }
    return all
  }

  /// The knobs that a track's own three move: the first of its best ones that turn smoothly. (-1: none)
  public var macros: [Int] {
    let some = rows.indices.filter { rows[$0].main == true && !rows[$0].steps }.prefix(3)
    return Array(some) + Array(repeating: -1, count: 3 - some.count)
  }

  /// The engine's category that a family of the browser's belongs to.
  public static func category(of family: String) -> Int {
    switch family {
    case "pluck": return Int(GLOW_CAT_PLUCK)
    case "bass": return Int(GLOW_CAT_BASS)
    case "lead", "winds", "voice": return Int(GLOW_CAT_LEAD)
    case "pad", "strings": return Int(GLOW_CAT_PAD)
    case "drums": return Int(GLOW_CAT_DRUMS)
    case "loops", "texture", "dynamics", "tone", "space", "echo", "motion", "dirt": return Int(GLOW_CAT_FX)
    default: return Int(GLOW_CAT_KEYS)
    }
  }
}

/// A cable's end at a copy of a module: from which of the engine's lanes (glowcore.h, GLOW_LANE_*), to which row, and how far
/// it moves it (-1 ... 1 of its travel).
public struct GlowWire: Equatable {
  public let lane: Int, row: Int, depth: Double
  public init(lane: Int, row: Int, depth: Double) { (self.lane, self.row, self.depth) = (lane, row, depth) }
}
