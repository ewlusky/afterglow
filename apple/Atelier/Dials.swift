// ATELIER for the iPad – every setting the stage itself does not keep: each player's knobs, chords and arp, the four
// effects, and what is one for the whole mix. The engine holds them; this is how they are read, set and kept.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift).

import Foundation
import GlowKit
import GlowCore

struct Dials: Equatable, Codable {
  static let cards = 4

  struct Track: Equatable, Codable {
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

  /// An effect's card.
  struct Card: Equatable, Codable {
    var kind = 0
    var x = 0.5
    var y = 0.5
    var z = 0.5
    /// It is on without a finger.
    var stays = false
  }

  var tracks = [Track](repeating: Track(), count: GlowStage.tracks)
  var slots = [Card](repeating: Card(), count: Dials.cards)
  var key = 0
  var scale = 1
  var volume = 0.8
  var tone = 0.5
  var space = 0.5
  var tempo = 100.0
  var click = 0

  init() {}

  /// As the engine has them.
  init(reading engine: GlowEngine) {
    func number<W: BinaryInteger>(_ what: W, _ a: Int = 0) -> Int { Int(engine.get(what, a)) }
    func real<W: BinaryInteger>(_ what: W, _ a: Int = 0) -> Double { Double(engine.get(what, a)) }
    for t in tracks.indices {
      tracks[t].knobs = (0..<3).map { real(GS_MACRO, t | $0 << 2) }
      tracks[t].chords = number(GS_CH_ON, t) != 0
      tracks[t].type = number(GS_CH_TYPE, t)
      tracks[t].shape = number(GS_CH_CPLX, t)
      tracks[t].strum = number(GS_CH_STRUM, t)
      tracks[t].bass = number(GS_CH_BASS, t) != 0
      tracks[t].voicing = number(GS_CH_INVERT, t)
      tracks[t].slide = number(GS_CH_SLIDE, t)
      tracks[t].arp = number(GS_ARP_ON, t) != 0
      tracks[t].rhythm = number(GS_ARP_PRESET, t)
      tracks[t].order = number(GS_ARP_PATTERN, t)
      tracks[t].busy = number(GS_ARP_DENSITY, t)
      tracks[t].octaves = number(GS_ARP_OCTAVES, t)
      tracks[t].stays = number(GS_ARP_LATCH, t) != 0
    }
    for i in slots.indices {
      slots[i] = Card(kind: number(GS_FX_KIND, i), x: real(GS_FX_X, i), y: real(GS_FX_Y, i), z: real(GS_FX_Z, i), stays: number(GS_FX_LATCH, i) != 0)
    }
    key = number(GS_KEY)
    scale = number(GS_SCALE)
    volume = real(GS_VOLUME)
    tone = real(GS_TONE)
    space = real(GS_SPACE)
    tempo = real(GS_TEMPO)
    click = number(GS_CLICK)
  }

  /// Onto the engine: all of it, or only what is not as it was.
  func put(on engine: GlowEngine, over old: Dials? = nil) {
    func set<W: BinaryInteger, V: Equatable>(_ what: W, _ a: Int, _ v: V, _ was: V?, _ told: Float) { if v != was { engine.set(what, a, told) } }
    func flag(_ b: Bool) -> Float { b ? 1 : 0 }
    for (t, n) in tracks.prefix(GlowStage.tracks).enumerated() {
      let o = old?.tracks[t]
      for i in 0..<3 { set(GS_MACRO, t | i << 2, n.knobs[i], o?.knobs[i], Float(n.knobs[i])) }
      set(GS_CH_ON, t, n.chords, o?.chords, flag(n.chords))
      set(GS_CH_TYPE, t, n.type, o?.type, Float(n.type))
      set(GS_CH_CPLX, t, n.shape, o?.shape, Float(n.shape))
      set(GS_CH_STRUM, t, n.strum, o?.strum, Float(n.strum))
      set(GS_CH_BASS, t, n.bass, o?.bass, flag(n.bass))
      set(GS_CH_INVERT, t, n.voicing, o?.voicing, Float(n.voicing))
      set(GS_CH_SLIDE, t, n.slide, o?.slide, Float(n.slide))
      set(GS_ARP_ON, t, n.arp, o?.arp, flag(n.arp))
      set(GS_ARP_PRESET, t, n.rhythm, o?.rhythm, Float(n.rhythm))
      set(GS_ARP_PATTERN, t, n.order, o?.order, Float(n.order))
      set(GS_ARP_DENSITY, t, n.busy, o?.busy, Float(n.busy))
      set(GS_ARP_OCTAVES, t, n.octaves, o?.octaves, Float(n.octaves))
      set(GS_ARP_LATCH, t, n.stays, o?.stays, flag(n.stays))
    }
    for (i, n) in slots.prefix(Dials.cards).enumerated() {
      let o = old?.slots[i], new = n.kind != o?.kind
      // (an effect comes with knobs of its own: what is wanted of them is set after it, always)
      if new { engine.set(GS_FX_KIND, i, Float(n.kind)) }
      if new || n.x != o?.x { engine.set(GS_FX_X, i, Float(n.x)) }
      if new || n.y != o?.y { engine.set(GS_FX_Y, i, Float(n.y)) }
      if new || n.z != o?.z { engine.set(GS_FX_Z, i, Float(n.z)) }
      set(GS_FX_LATCH, i, n.stays, o?.stays, flag(n.stays))
    }
    set(GS_KEY, 0, key, old?.key, Float(key))
    set(GS_SCALE, 0, scale, old?.scale, Float(scale))
    set(GS_VOLUME, 0, volume, old?.volume, Float(volume))
    set(GS_TONE, 0, tone, old?.tone, Float(tone))
    set(GS_SPACE, 0, space, old?.space, Float(space))
    set(GS_TEMPO, 0, tempo, old?.tempo, Float(tempo))
    set(GS_CLICK, 0, click, old?.click, Float(click))
  }

  // MARK: kept between launches

  private static let name = "desk.dials.v1"

  /// What was kept; nil: nothing was, or it is not sane.
  static func kept(in store: UserDefaults) -> Dials? {
    guard let data = store.data(forKey: name), let d = try? JSONDecoder().decode(Dials.self, from: data) else { return nil }
    guard d.tracks.count == GlowStage.tracks, d.slots.count == cards, d.tracks.allSatisfy({ $0.knobs.count == 3 }) else { return nil }
    return d
  }

  func keep(in store: UserDefaults) {
    if let data = try? JSONEncoder().encode(self) { store.set(data, forKey: Dials.name) }
  }

  /// The four effects a new stage comes with, one of each kind that can sound at once: something that bites, something
  /// that moves, repeats, and a room.
  static let first = [7, 3, 10, 13]
}

/// The effects, as the page says them.
enum Effects {
  static let count = 14
  /// Effects of one family share a place in the engine: only the one touched last is heard.
  static func shares(_ a: Int, _ b: Int, _ engine: GlowEngine) -> Bool { family(a, engine) == family(b, engine) }
  static func family(_ kind: Int, _ engine: GlowEngine) -> Int { Int(glow_names_of(engine.raw).pointee.g_fx_family(Int32(kind))) }
  static func name(_ kind: Int, _ engine: GlowEngine) -> String { said(glow_names_of(engine.raw).pointee.g_fx_name(Int32(kind))) }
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
