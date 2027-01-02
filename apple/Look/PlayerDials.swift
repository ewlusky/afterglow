// The look of both apps – how one instrument plays (its knobs, chords and arp) and how an effect stands: read from the engine
// and put on it, and in the words a screen says them with.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift, KitTests/LookTests.swift).

import Foundation
import GlowKit
import GlowCore

/// An instrument's knobs, chords and arp.
struct PlayerDials: Equatable, Codable {
  /// Of the sound the fingers play: its second one, when that is up (GlowStage.flip).
  var knobs = [0.5, 0.5, 0.5]
  var chords = false
  /// 0: the key's own chord on every note; else major, minor ... (g_chord_type_name).
  var type = 0
  /// How many notes: 0 a fifth, 1 a triad, 2 a seventh ... (g_chord_cplx_name).
  var shape = 1
  /// Downwards -100 ... 100 upwards, 0 all at once.
  var strum = 0
  var bass = false
  /// 0 as played, 1 the nearest turn of the chord, 2 four voices led.
  var voicing = 1
  /// How far a chord slides into the next, 0 ... 100.
  var slide = 0
  /// Pressing into a chord adds its seventh, harder its ninth. (nil: a song from before there was this)
  var lean: Bool? = false
  var arp = false
  var rhythm = 9
  /// 0: the rhythm's own; else up, down ... (g_arp_pat_name).
  var order = 0
  /// 0 ... 100, 50: the rhythm as it is.
  var busy = 50
  var octaves = 1
  /// Notes stay when the hand leaves.
  var stays = false
}

extension PlayerDials {
  /// As the engine has them.
  init(reading engine: GlowEngine, track t: Int) {
    self.init()
    func number<W: BinaryInteger>(_ what: W) -> Int { Int(engine.get(what, t)) }
    knobs = (0..<3).map { Double(engine.get(GS_NOW_MACRO, t | $0 << 2)) }
    chords = number(GS_CH_ON) != 0
    type = number(GS_CH_TYPE)
    shape = number(GS_CH_CPLX)
    strum = number(GS_CH_STRUM)
    bass = number(GS_CH_BASS) != 0
    voicing = number(GS_CH_INVERT)
    slide = number(GS_CH_SLIDE)
    lean = number(GS_CH_LEAN) != 0
    arp = number(GS_ARP_ON) != 0
    rhythm = number(GS_ARP_PRESET)
    order = number(GS_ARP_PATTERN)
    busy = number(GS_ARP_DENSITY)
    octaves = number(GS_ARP_OCTAVES)
    stays = number(GS_ARP_LATCH) != 0
  }

  /// Onto the engine: all of it, or only what is not as it was.
  func put(on engine: GlowEngine, track t: Int, over o: PlayerDials? = nil) {
    func set<W: BinaryInteger, V: Equatable>(_ what: W, _ v: V, _ was: V?, _ told: Float) { if v != was { engine.set(what, t, told) } }
    func flag(_ b: Bool) -> Float { b ? 1 : 0 }
    for i in 0..<3 where knobs[i] != o?.knobs[i] { engine.set(GS_NOW_MACRO, t | i << 2, Float(knobs[i])) }
    set(GS_CH_ON, chords, o?.chords, flag(chords))
    set(GS_CH_TYPE, type, o?.type, Float(type))
    set(GS_CH_CPLX, shape, o?.shape, Float(shape))
    set(GS_CH_STRUM, strum, o?.strum, Float(strum))
    set(GS_CH_BASS, bass, o?.bass, flag(bass))
    set(GS_CH_INVERT, voicing, o?.voicing, Float(voicing))
    set(GS_CH_SLIDE, slide, o?.slide, Float(slide))
    set(GS_CH_LEAN, lean ?? false, o.map { $0.lean ?? false }, flag(lean ?? false))
    set(GS_ARP_ON, arp, o?.arp, flag(arp))
    set(GS_ARP_PRESET, rhythm, o?.rhythm, Float(rhythm))
    set(GS_ARP_PATTERN, order, o?.order, Float(order))
    set(GS_ARP_DENSITY, busy, o?.busy, Float(busy))
    set(GS_ARP_OCTAVES, octaves, o?.octaves, Float(octaves))
    set(GS_ARP_LATCH, stays, o?.stays, flag(stays))
  }
}

/// How one of the four effects stands.
struct EffectDial: Equatable, Codable {
  var kind = 0
  var x = 0.5
  var y = 0.5
  var z = 0.5
  /// It is on without a finger.
  var stays = false
  /// The one player it works on, 0 ... 3. (nil: everything, as in a song from before there was this)
  var to: Int?
}

extension EffectDial {
  init(reading engine: GlowEngine, card i: Int) {
    func real<W: BinaryInteger>(_ what: W) -> Double { Double(engine.get(what, i)) }
    self.init(kind: Int(engine.get(GS_FX_KIND, i)), x: real(GS_FX_X), y: real(GS_FX_Y), z: real(GS_FX_Z), stays: engine.get(GS_FX_LATCH, i) != 0)
    let player = Int(engine.get(GS_FX_TO, i))
    to = player > 0 ? player - 1 : nil
  }

  func put(on engine: GlowEngine, card i: Int, over o: EffectDial? = nil) {
    let new = kind != o?.kind
    // (an effect comes with knobs of its own: what is wanted of them is set after it, always)
    if new { engine.set(GS_FX_KIND, i, Float(kind)) }
    if o == nil || to != o?.to { engine.set(GS_FX_TO, i, Float(to.map { $0 + 1 } ?? 0)) }
    if new || x != o?.x { engine.set(GS_FX_X, i, Float(x)) }
    if new || y != o?.y { engine.set(GS_FX_Y, i, Float(y)) }
    if new || z != o?.z { engine.set(GS_FX_Z, i, Float(z)) }
    if stays != o?.stays { engine.set(GS_FX_LATCH, i, stays ? 1 : 0) }
  }
}

extension Array where Element == EffectDial {
  /// Two cards that take turns: of one family (`shares`), and for the same player or both for everything.
  func turns(_ a: Int, _ b: Int, shares: (Int, Int) -> Bool) -> Bool { a != b && self[a].to == self[b].to && shares(self[a].kind, self[b].kind) }

  /// An effect is left on, or it is there only for a finger again. Of one family only one can be heard (`shares`): one that
  /// is left on takes the place of another that was, so that no card says "Left on" and is silent.
  mutating func leave(_ card: Int, on: Bool, shares: (Int, Int) -> Bool) {
    guard indices.contains(card) else { return }
    self[card].stays = on
    guard on else { return }
    for i in indices where turns(i, card, shares: shares) { self[i].stays = false }
  }
}

/// The effects, as the page says them.
enum Effects {
  static let count = 14
  /// The four a new song comes with, one of each kind that can sound at once: something that bites, something that moves,
  /// repeats, and a room.
  static let first = [7, 3, 10, 13]
  /// Effects of one family share a place in the engine: only the one touched last is heard. (Each player has places of its own.)
  static func shares(_ a: Int, _ b: Int, _ engine: GlowEngine) -> Bool { family(a, engine) == family(b, engine) }
  static func family(_ kind: Int, _ engine: GlowEngine) -> Int { Int(glow_names_of(engine.raw).pointee.g_fx_family(Int32(kind))) }
  static func name(_ kind: Int, _ engine: GlowEngine) -> String { said(glow_names_of(engine.raw).pointee.g_fx_name(Int32(kind))) }
  static func colour(_ kind: Int, _ engine: GlowEngine) -> RGB { RGB(glow_names_of(engine.raw).pointee.g_fx_col(Int32(kind), 0) & 0xFFFFFF) }
  /// The word for across, for up, and for its third knob.
  static func knob(_ kind: Int, _ i: Int, _ engine: GlowEngine) -> String {
    let s = said(glow_names_of(engine.raw).pointee.g_fx_macro(Int32(kind), Int32(i)))
    return s == "RES/TIME" ? "TIME" : s
  }
  private static func said(_ s: UnsafePointer<CChar>?) -> String { s.map { String(cString: $0) } ?? "" }
  private static let does = [
    "Takes the highs away, or the lows", "Takes the highs away", "Takes the lows away", "Opens and shuts in time",
    "Crushes, then darkens", "Crushes, then thins", "Warms and thickens", "Fills in and flattens",
    "Two moving copies, wide", "Wavers like a worn tape", "Repeats that keep building", "Breaks it up and scatters it",
    "Stops the tape, again and again", "A room, opened wide"
  ]
  static func says(_ kind: Int) -> String { kind >= 0 && kind < does.count ? does[kind] : "" }
}

/// How a chord of the wheel is played by a player. A loop keeps the note that was touched, not the chord that came of it: it
/// is played again through the player's chords as they stand. So what is laid into a loop has to be what those make.
enum ChordWay: Equatable {
  /// Its root: the player's own chords make this very one.
  case own
  /// Its root, with the chords set to this kind (g_chord_type_name) and size for the one note.
  case set(type: Int, shape: Int)
  /// Its notes, each by itself: the chords rest meanwhile (no strum, no voicing).
  case notes
  /// Not now: the loop would play another chord than the one that was heard.
  case cannot

  /// The chord as it stands on the wheel: one turned or built by hand is no chord of the engine's.
  static func of(_ spot: ChordWheel.Spot, track: Int, _ d: PlayerDials, laying: Bool, _ engine: GlowEngine) -> ChordWay {
    guard spot.byHand else { return of(spot.kind, root: spot.root, track: track, d, laying: laying, engine) }
    return laying && d.chords ? .cannot : .notes
  }

  /// `laying`: a loop of this player is being laid, or counted in.
  static func of(_ kind: ChordWheel.Kind, root: Int, track: Int, _ d: PlayerDials, laying: Bool, _ engine: GlowEngine) -> ChordWay {
    if laying && !d.chords { return .notes }
    switch kind {
    case .more, .made: return laying ? .cannot : .notes
    default: break
    }
    let over = third(root, track: track, d, engine), four = kind.notes.count > 3
    var same = over.map { ($0.third ?? kind.notes[1]) == kind.notes[1] && $0.fifth == kind.notes[2] } ?? false
    // (one of four notes is that very chord: a player that makes three, or five, makes another)
    if same && four { same = d.shape == 2 && seventh(root, track: track, d, engine) == kind.notes[3] }
    if laying { return same ? .own : .cannot }
    // (a player set to fifths still says which chord it is when the wheel is tapped)
    if same && d.shape != 0 { return .own }
    let size = max(1, d.shape), key = Int(engine.get(GS_KEY)), scale = (0..<12).filter { engine.inScale(note: 60 + key + $0) }
    let from = ((root - key) % 12 + 12) % 12, chromatic = scale.count == 12
    let step = chromatic ? nil : ChordWheel.parent(scale).firstIndex(of: from)
    // (the key's own chord on this note: made as such, its seventh and what comes over it are the key's too)
    if let i = step, i < 7, ChordWheel.steps(scale)[i].kind == kind { return .set(type: 0, shape: size) }
    switch kind {
    case .major: return .set(type: 1, shape: size)
    case .minor: return .set(type: 2, shape: size)
    case .diminished: return .set(type: 3, shape: size)
    case .augmented: return .set(type: 5, shape: size)
    case .sus2: return .set(type: 6, shape: size)
    case .sus4: return .set(type: 7, shape: size)
    case .majorSeven: return .set(type: 1, shape: 2)
    case .minorSeven: return .set(type: 2, shape: 2)
    case .seven:
      // (no kind of the engine's is a dominant seventh: it makes one only on a note outside the key, and where the key has
      // one itself)
      if chromatic { return .notes }
      guard let i = step else { return .set(type: 0, shape: 2) }
      return i < 7 && ChordWheel.seventh(scale, i) == [0, 4, 7, 10] ? .set(type: 0, shape: 2) : .notes
    case .other, .more, .made: return .notes
    }
  }

  /// The seventh that a player set to sevenths puts over a root; nil: not known.
  private static func seventh(_ root: Int, track: Int, _ d: PlayerDials, _ engine: GlowEngine) -> Int? {
    if d.type > 0 { return d.type == 1 ? 11 : d.type == 3 ? 9 : 10 }
    let key = Int(engine.get(GS_KEY)), scale = (0..<12).filter { engine.inScale(note: 60 + key + $0) }
    if scale.count == 12 { return 11 }
    guard let i = ChordWheel.parent(scale).firstIndex(of: ((root - key) % 12 + 12) % 12) else { return 10 }
    return ChordWheel.seventh(scale, i)[3]
  }

  /// The third (nil: it plays none) and the fifth that a player's chords put over a root, in semitones; nil: not known.
  static func third(_ root: Int, track: Int, _ d: PlayerDials, _ engine: GlowEngine) -> (third: Int?, fifth: Int)? {
    // (app/ag_mods.h SHAPE: the kinds that are the same on every note, and what a note outside the key gets)
    let kinds = [(4, 7), (4, 7), (3, 7), (3, 6), (3, 6), (4, 8), (2, 7), (5, 7)]
    let fixed = kinds[min(kinds.count - 1, max(0, d.type))], key = Int(engine.get(GS_KEY))
    let bare: (third: Int?, fifth: Int) = (d.shape == 0 ? nil : fixed.0, fixed.1)
    if d.type > 0 { return bare }
    let size = (0..<12).filter { engine.inScale(note: 60 + key + $0) }.count
    if size == 12 { return bare }                      // (chromatic: major on every note)
    let names = glow_names_of(engine.raw).pointee
    for degree in 0..<7 {
      let n = Int(names.g_degree_chord(Int32(track), Int32(degree)))
      guard n > 1, Int(names.g_degree_root()) == ((root % 12) + 12) % 12 else { continue }
      let ivs = Int(names.g_degree_ivs())
      return n > 2 ? (ivs >> 5 & 31, ivs >> 10 & 31) : (nil, ivs >> 5 & 31)
    }
    return size > 7 ? nil : bare                       // (an eighth note of a scale is not told of)
  }
}

extension ChordWay {
  /// The notes of a chord that is played note by note: the low note is an octave under its lowest.
  static func notes(_ spot: ChordWheel.Spot, _ now: PlayerDials) -> [Int] {
    (now.bass ? spot.voiced.prefix(1).map { $0 - 12 } : []) + spot.voiced
  }

  /// A chord of the wheel onto a track: the engine is set so that `strike` with these notes makes it, and back. (What is
  /// set and the notes reach the sound in the order they are given.) `now`: the track's settings as they stay.
  func play(_ spot: ChordWheel.Spot, on engine: GlowEngine, track t: Int, _ now: PlayerDials, strike: ([Int]) -> Void) {
    let note = ChordWheel.note(spot.root, from: ChordWheel.base)
    switch self {
    case .cannot: return
    case .notes:
      ChordWay.bare(on: engine, track: t, now) { strike(ChordWay.notes(spot, now)) }
      return
    case .own: break
    case .set(let type, let shape):
      engine.set(GS_CH_TYPE, t, Float(type))
      engine.set(GS_CH_CPLX, t, Float(shape))
    }
    engine.set(GS_CH_ON, t, 1)
    strike([note])
    engine.set(GS_CH_ON, t, now.chords ? 1 : 0)
    if self != .own {
      engine.set(GS_CH_TYPE, t, Float(now.type))
      engine.set(GS_CH_CPLX, t, Float(now.shape))
    }
  }

  /// What is struck meanwhile is played as it is: the player's own chords rest.
  static func bare(on engine: GlowEngine, track t: Int, _ now: PlayerDials, strike: () -> Void) {
    if now.chords { engine.set(GS_CH_ON, t, 0) }
    strike()
    if now.chords { engine.set(GS_CH_ON, t, 1) }
  }

  /// What a chord over a root is called after the root's name: "m", "°", "+", "sus4" ... (ChordWay.third's answer).
  static func sign(_ over: (third: Int?, fifth: Int)) -> String {
    switch (over.third, over.fifth) {
    case (nil, _): return "5"
    case (3, 6): return "°"
    case (3, _): return "m"
    case (4, 8): return "+"
    case (2, _): return "sus2"
    case (5, _): return "sus4"
    default: return ""
    }
  }
}

extension ChordStrings {
  /// One string by itself: the player's chords rest for this one note.
  static func play(_ note: Int, on engine: GlowEngine, track t: Int, _ now: PlayerDials, strike: ([Int]) -> Void) {
    ChordWay.bare(on: engine, track: t, now) { strike([note]) }
  }
}

/// What fingers hold on the app's own small pads, on the wheel and on the rings: each note on a channel of its own, as MPE
/// has it, and let go on the track it was struck on, whoever stands in front by then.
struct Strikes {
  /// A MIDI message for a track: status, data 1, data 2, the track.
  typealias Send = (Int, Int, Int, Int) -> Void
  private struct Held {
    let track: Int
    /// They are all that sounds: the engine made no chord of them.
    let bare: Bool
    var notes: [(channel: Int, note: Int)] = []
  }
  private var held: [Int: Held] = [:]
  var isEmpty: Bool { held.isEmpty }

  mutating func down(_ finger: Int, _ notes: [Int], track t: Int, press: Int, velocity: Int, bare: Bool = false, send: Send) {
    up(finger, send: send)
    held[finger] = Held(track: t, bare: bare)
    add(finger, notes, press: press, velocity: velocity, send: send)
  }

  /// More notes under a finger that is down.
  mutating func add(_ finger: Int, _ notes: [Int], press: Int, velocity: Int, send: Send) {
    guard var h = held[finger] else { return }
    let t = h.track
    var free = Set(1...14)
    for o in held.values where o.track == t { for n in o.notes { free.remove(n.channel) } }
    for n in notes where n >= 0 && n < 128 {
      guard let ch = free.min() else { break }
      free.remove(ch)
      h.notes.append((ch, n))
      send(0xE0 | ch, 0, 64, t)
      send(0xB0 | ch, 74, 64, t)
      send(0xD0 | ch, press, 0, t)
      send(0x90 | ch, n, velocity, t)
    }
    held[finger] = h
  }

  /// A finger's chord becomes another: what is in both sounds on, and only the rest ends or begins.
  mutating func change(_ finger: Int, to notes: [Int], track t: Int, press: Int, velocity: Int, send: Send) {
    guard var h = held[finger], h.track == t, h.bare else { return down(finger, notes, track: t, press: press, velocity: velocity, bare: true, send: send) }
    for n in h.notes where !notes.contains(n.note) { send(0x80 | n.channel, n.note, 64, t) }
    h.notes.removeAll { !notes.contains($0.note) }
    held[finger] = h
    add(finger, notes.filter { n in !h.notes.contains { $0.note == n } }, press: press, velocity: velocity, send: send)
  }

  /// When each note of a strummed chord comes, seconds after the first: as the engine strums its own (app/ag_play.h
  /// AGC_STRUM_MS: 120 at the most from one to the next).
  static func strummed(_ notes: [Int], _ strum: Int) -> [(note: Int, after: Double)] {
    let gap = Double(min(100, abs(strum))) / 100 * 0.12
    return (strum >= 0 ? notes.sorted() : notes.sorted().reversed()).enumerated().map { ($1, gap * Double($0)) }
  }

  mutating func up(_ finger: Int, send: Send) {
    guard let h = held.removeValue(forKey: finger) else { return }
    for n in h.notes { send(0x80 | n.channel, n.note, 64, h.track) }
  }

  mutating func allUp(send: Send) { for finger in Array(held.keys) { up(finger, send: send) } }
}

/// The words of a chord's and an arp's settings, in the order of the engine's numbers.
enum HandWords {
  static let shapes = ["Fifth", "Triad", "Seventh", "Ninth", "Eleventh", "Harder is fuller"]
  static let kinds = ["The key’s own", "Major", "Minor", "Diminished", "Half diminished", "Augmented", "Suspended second", "Suspended fourth"]
  static let voicings = ["As played", "Nearest", "Four voices"]
  /// Strums by their number (-100 ... 100).
  static let strums = [(0, "Off"), (30, "Quick, upwards"), (70, "Slow, upwards"), (-30, "Quick, downwards"), (-70, "Slow, downwards")]
  static func strum(_ v: Int) -> String { v == 0 ? "Off" : (abs(v) < 50 ? "Quick " : "Slow ") + (v > 0 ? "up" : "down") }
  static func slide(_ v: Int) -> String { v == 0 ? "At once" : v < 50 ? "Slides a little" : "Slides" }

  static let rhythms = ["Sixteenths", "Triplets", "Two parts, sixteenths", "Two parts, dotted", "Two parts, one after the other", "Two parts, falling", "Three parts", "My triplets",
                        "Triplet march", "Wonky"]
  static let orders = ["The rhythm’s own", "Up", "Down", "Up and down", "Down and up", "Up twice, down", "Down twice, up", "As played", "Any", "Shuffled"]
  /// The same in a pill's width.
  static let rhythm = ["Sixteenths", "Triplets", "Two, sixteenths", "Two, dotted", "Two, in turn", "Two, falling", "Three parts", "My triplets", "Triplet march", "Wonky"]
  static let order = ["Its own", "Up", "Down", "Up, down", "Down, up", "Up, up, down", "Down, down, up", "As played", "Any", "Shuffled"]
  static func of(_ words: [String], _ i: Int) -> String { words[min(words.count - 1, max(0, i))] }
}
