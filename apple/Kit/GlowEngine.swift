// GlowKit – AFTERGLOW's engine for Swift.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// A thin face on GlowCore (Core/include/glowcore.h, which says which thread may call what). Everything here is for the
// screens' thread, the main thread, except `midi` and `post` on a port other than `.screen`, which belong to that
// port's one thread. The audio thread never comes through this file: it runs glow_au_render (AU/glow_au.m).
// Nothing here is Apple's: this file, GlowSources.swift and GlowStage.swift are compiled and tested on Linux too
// (KitTests/linux.sh).

import Foundation
import GlowCore

/// Where an event comes from. Each port has a queue of its own to the audio thread; one thread at a time sends on it.
public enum GlowPort: Int32 {
  case screen = 0, midi = 1, pad = 2, aux = 3
}

public final class GlowEngine {
  /// GlowCore's engine: the same from `init` to `deinit`, for everyone who holds it (an Audio Unit, Core MIDI's
  /// sources, an instrument's driver), also through `reopen`.
  public let raw: OpaquePointer
  public private(set) var sampleRate: Double
  /// How often it started again at another rate (`reopen`), with no loops.
  public private(set) var reopens = 0
  /// Frames the engine makes at a time (32 in the apps; a test asks for 128 to compare with a page's blocks).
  public let quantum: Int
  /// The views it was opened with: the screens' own, and one more for every Lightpad that is to show a track of its
  /// own (glowcore.h glow_open_views).
  public let views: Int
  private var picture: [Float]

  /// Nil when every engine of this build is open already, or the sample rate is none. `views`: 1 for an app that
  /// shows one track at a time; a stage of several instruments asks for one more for each Lightpad (1 ... 4).
  public init?(sampleRate: Double = 48_000, quantum: Int = 0, views: Int = 1) {
    var cfg = glow_config(sample_rate: Float(sampleRate), quantum: Int32(quantum), snap_frames: 0)
    guard let g = glow_open_views(&cfg, Int32(views)) else { return nil }
    raw = g
    self.views = Int(glow_views(g))
    self.sampleRate = sampleRate
    self.quantum = Int(glow_quantum(g))
    picture = [Float](repeating: 0, count: Int(glow_snap_len(g)))
  }

  deinit { glow_close(raw) }

  /// The build has one engine more than an app plays. Whoever borrows it for a moment, on any thread, holds this lock as
  /// long as the engine is open: a pack's synth voice is played on it, unheard, for its level (GlowLibrary.prepare),
  /// and the screens measure a sound's picture on it.
  public static let spare = NSLock()

  /// The engine at another sample rate, where it is: its settings and its loops start again, the sounds in its slots
  /// stay. Only while nothing renders and no other thread sends to it (an Audio Unit before its render resources are
  /// allocated). False for a rate that is none: the engine is as it was.
  func reopen(sampleRate rate: Double) -> Bool {
    var cfg = glow_config(sample_rate: Float(rate), quantum: Int32(quantum), snap_frames: 0)
    guard glow_reopen(raw, &cfg) != 0 else { return false }
    sampleRate = rate
    reopens += 1
    return true
  }

  // MARK: settings (ipad/core/glue.h's GS_*)

  public func set<W: BinaryInteger>(_ what: W, _ a: Int = 0, _ v: Float) { glow_set(raw, Int32(what), Int32(a), v) }
  public func get<W: BinaryInteger>(_ what: W, _ a: Int = 0) -> Float { glow_get(raw, Int32(what), Int32(a)) }

  // MARK: the FX mask (AG_HUB, ADR-001 Slice 3)

  /// The FX pad's whole-pad mask (GS_FX_MASK, 55): one bit a track, 1 = that track's dry goes through the shared effects
  /// and the FX pad, 0 = its dry after them. 15 (all through) as it comes; only the four tracks' bits are kept.
  public var fxMask: Int {
    get { Int(self.get(GS_FX_MASK)) & 0xF }
    set { self.set(GS_FX_MASK, 0, Float(max(0, min(0xF, newValue)))) }
  }

  /// The track the screens' grid shows.
  public func view(track: Int) { glow_view(raw, Int32(track)) }
  /// Another track is played from now on, and shown (the player's PE_SELECT, app/ag_play.h).
  public func select(track: Int) {
    glow_post(raw, GlowPort.screen.rawValue, 0, Int32(HubPE.select), Int32(track), 0)
    glow_view(raw, Int32(track))
  }

  // MARK: several instruments at once

  /// A source of MIDI plays a track of its own from now on, whichever track is selected: a keyboard with a Lightpad
  /// either side, each its own instrument. nil: the selected track again, as every source starts.
  public func source(_ from: Int32, track: Int?) { glow_source_track(raw, from, Int32(track ?? -1)) }
  /// The track another view of the engine shows (0 is the screens' own, `view(track:)`): the Lightpad whose driver
  /// is in that view shows its grid.
  public func view(_ view: Int, track: Int) { glow_view_at(raw, Int32(view), Int32(track)) }
  /// Numbers for surfaces on the screen that are instruments of their own, beside the screen's (`screenSource`):
  /// GlowMIDI gives the instruments the numbers below these.
  public static let surfaceSources: Range<Int32> = (Int32(GLOW_SOURCES) - 3)..<Int32(GLOW_SOURCES)

  // MARK: how long a note waits (glowcore.h glow_waits)

  /// What a source of MIDI comes over: what a cable brings is counted apart from what Bluetooth brings.
  public enum Link: Int32 {
    case other = 0, cable = 1, bluetooth = 2
  }

  /// How long the note-ons of one link waited: from the time their source put on them (Core MIDI's stamp) to the
  /// time the frames they first sound in were due out. What the hardware adds after that (the audio session's
  /// output latency) is not in it: `said(outputMs:)` adds it.
  public struct Waits: Equatable {
    /// Note-ons counted.
    public let notes: Int
    /// Note-ons that came with no time, and so were not counted.
    public let bare: Int
    /// Of the counted, those that waited longer than `limitMs`.
    public let over: Int
    /// (To an eighth of a millisecond; a wait of 64 ms or more counts as 64 ms here.)
    public let medianMs: Double
    public let worstMs: Double
    /// The aim: a note that comes by cable sounds within this.
    public static let limitMs = Double(GLOW_WAIT_LIMIT_US) / 1000

    public init(notes: Int, bare: Int, over: Int, medianMs: Double, worstMs: Double) {
      self.notes = notes
      self.bare = bare
      self.over = over
      self.medianMs = medianMs
      self.worstMs = worstMs
    }

    /// In words, with what the output adds after the engine (iOS's own figure for it).
    public func said(outputMs: Double) -> String {
      guard notes > 0 else { return bare > 0 ? "no note with a time yet (\(bare) without)" : "no note yet" }
      func ms(_ v: Double) -> String { String(format: "%.1f", v) }
      var text = "median \(ms(medianMs)) ms, worst \(ms(worstMs)) ms, \(over) of \(notes) over \(Int(Waits.limitMs)) ms"
      text += "; with the output's \(ms(outputMs)) ms: median \(ms(medianMs + outputMs)) ms, worst \(ms(worstMs + outputMs)) ms"
      if bare > 0 { text += " (\(bare) more came without a time)" }
      return text
    }
  }

  /// The link a source comes over (a source starts as `.other`, and is it again once it went and came).
  public func source(_ from: Int32, link: Link) { glow_source_link(raw, from, link.rawValue) }

  public func waits(_ link: Link) -> Waits {
    var w = glow_waits()
    glow_waits_read(raw, link.rawValue, &w)
    return Waits(notes: Int(w.notes), bare: Int(w.bare), over: Int(w.over), medianMs: Double(w.median_us) / 1000, worstMs: Double(w.worst_us) / 1000)
  }

  /// The counting starts anew (another output, another buffer length).
  public func resetWaits() { glow_waits_reset(raw) }

  // MARK: who played last (glowcore.h glow_played)

  /// The track of the note that came last from an instrument or from a surface on the screen, and how many such
  /// notes there were so far; nil before the first. A person's notes only: what the engine plays by itself (a loop
  /// that goes round, an arp, a phrase) does not count.
  public var played: (track: Int, notes: Int)? {
    var notes: UInt32 = 0
    let track = glow_played(raw, &notes)
    return track < 0 ? nil : (Int(track), Int(notes))
  }

  // MARK: notes and the player's events

  /// A MIDI message. `pad`: every channel is a finger (a pad, the screen); else a keyboard (channel 1 keys, 2 to 16
  /// fingers). `whenNs` 0 plays at once. False when the port's queue was full (never the screen's). `from`: whose
  /// fingers these are, so that a finger on the screen and one on an instrument never bend each other's notes though
  /// both are on channel 2 (glow_midi_from): the screen's own unless said; GlowMIDI numbers the instruments.
  @discardableResult
  public func midi(_ port: GlowPort = .screen, from: Int32 = GlowEngine.screenSource, whenNs: UInt64 = 0, pad: Bool, _ status: Int, _ d1: Int, _ d2: Int) -> Bool {
    glow_midi_from(raw, port.rawValue, from, whenNs, pad ? 1 : 0, Int32(status), Int32(d1), Int32(d2)) != 0
  }
  /// The screen's number among the sources of MIDI; the instruments' are 2 and up.
  public static let screenSource: Int32 = 1

  /// One of the player's events (app/ag_play.h PE_*).
  @discardableResult
  public func post(_ port: GlowPort = .screen, whenNs: UInt64 = 0, _ event: Int, _ a: Int, _ b: Int) -> Bool {
    glow_post(raw, port.rawValue, whenNs, Int32(event), Int32(a), Int32(b)) != 0
  }

  /// Every note held on an instrument or on the screen lets go (the player's PE_LINK_LOST); the loops play on. For
  /// when the sound is about to stop for a while: nothing hangs when it comes back.
  public func letGo() { glow_post(raw, GlowPort.screen.rawValue, 0, Int32(HubPE.linkLost), 0, 0) }

  /// What waited for room in the screen's queue goes on its way.
  public func pump() { glow_pump(raw) }
  /// The audio thread has taken everything sent so far.
  public var idle: Bool { glow_idle(raw) != 0 }

  // MARK: for the screens

  /// The newest picture of what plays (ipad/core/glue.c g_snap has its layout), or nil when there is none newer.
  public func snapshot() -> [Float]? {
    let n = Int32(picture.count)
    let got = picture.withUnsafeMutableBufferPointer { p -> Int32 in
      guard let base = p.baseAddress else { return 0 }
      return glow_snapshot(raw, base, n)
    }
    return got != 0 ? picture : nil
  }

  /// The steps the three layers of a track's arp are at, by the newest picture that was asked for (`snapshot`); empty: it
  /// does not play.
  public func arpSteps(track t: Int) -> [Int] {
    guard t >= 0, t < 4, Int(picture[12]) >> t & 1 != 0 else { return [] }
    return (0..<3).map { Int(picture[16 + (t * 3 + $0) * 8 + 6]) }
  }

  public var stats: glow_stats {
    var s = glow_stats()
    glow_stats_read(raw, &s)
    return s
  }

  /// Seconds since the engine last gave the host a frame that could be heard (counted in frames given: it stands
  /// still while the host asks for none).
  public var quietSeconds: Double { Double(stats.quiet) / sampleRate }

  // MARK: all that is heard, for a sound file (GlowTake)

  /// From the next frames on, what the host gets waits to be read, without the loops' click; or no more. False: no memory.
  @discardableResult
  func hear(_ on: Bool) -> Bool { glow_heard(raw, on ? 1 : 0) != 0 }
  /// The next of it: how many frames were there.
  func heard(_ l: UnsafeMutablePointer<Float>, _ r: UnsafeMutablePointer<Float>, _ cap: Int) -> Int { Int(glow_heard_read(raw, l, r, Int32(cap))) }

  // MARK: a person's own sounds (the engine's slots; Kit/GlowLibrary.swift makes the sounds, puts one into a slot
  // (`put`, there) and GlowSlots keeps count)

  /// The built-in sounds are 0 ..< builtinCount; slot k's sound is builtinCount + k.
  public var builtinCount: Int { Int(names.g_builtin_count()) }
  public var slotCount: Int { Int(names.g_slots()) }

  /// The punch-ins as a track's sound (app/ag_engine.h AG_SOUND_PUNCH): a kit of sixteen that do something to all that plays.
  /// It has a number of its own, past every other one, and `soundCount` does not count it.
  public static let punchIns = 1000
  /// The engine's own sounds, which a stage and a song name by their numbers: the built-in ones, and the punch-ins.
  public var ownSounds: [Int] { Array(0..<builtinCount) + [GlowEngine.punchIns] }
  public func isOwn(sound: Int) -> Bool { sound == GlowEngine.punchIns || (sound >= 0 && sound < builtinCount) }

  public enum SlotState: Int32 {
    case empty = 0
    /// The audio thread has not taken its sound yet.
    case coming = 1
    case plays = 2
  }

  public func slotState(_ slot: Int) -> SlotState { SlotState(rawValue: glow_slot(raw, Int32(slot))) ?? .empty }
  /// The samples' bytes of the sound last put in a slot.
  public func slotBytes(_ slot: Int) -> Int { Int(glow_slot_bytes(raw, Int32(slot))) }

  /// A slot emptied.
  @discardableResult
  public func clear(slot: Int) -> Bool { glow_clear(raw, Int32(slot)) != 0 }

  /// The samples' bytes of every sound the engine has not freed: what its slots hold, and what left a slot but the
  /// audio thread has not let go of yet (it does with its next frames).
  public var soundBytes: Int { Int(glow_sounds_bytes(raw)) }

  // MARK: names and the grid (the screens' copy of the engine)

  private var names: glow_names { glow_names_of(raw).pointee }
  private func text(_ p: UnsafePointer<CChar>?) -> String { p.map { String(cString: $0) } ?? "" }

  public var soundCount: Int { Int(names.g_sound_count()) }
  public func soundName(_ sound: Int) -> String { text(names.g_sound_name(Int32(sound))) }
  public func soundIsKit(_ sound: Int) -> Bool { names.g_sound_is_kit(Int32(sound)) != 0 }
  /// It plays one note at a time: a chord comes out of it only through the arp.
  public func soundIsMono(_ sound: Int) -> Bool { names.g_sound_mono(Int32(sound)) != 0 }
  /// A sound's two colours (i: 0 or 1), 0xRRGGBB.
  public func soundColour(_ sound: Int, _ i: Int) -> UInt32 { UInt32(names.g_sound_col(Int32(sound), Int32(i))) & 0xFF_FFFF }
  /// The side of the grid of the track on view: 5 for a melodic sound, 4 for a kit.
  public var gridSide: Int { Int(names.g_grid_n()) }
  public func gridNote(track: Int, column: Int, row: Int) -> Int { Int(names.g_grid_note(Int32(track), Int32(column), Int32(row))) }
  public func isRoot(note: Int) -> Bool { names.g_is_root(Int32(note)) != 0 }
  /// The note is in the key's scale (the grid paints the others dark; they still play).
  public func inScale(note: Int) -> Bool { names.g_in_scale(Int32(note)) != 0 }

  /// A sound's category (0 ..< categoryCount) and its name (KEYS, PLUCK, BASS ...).
  public func soundCategory(_ sound: Int) -> Int { Int(names.g_sound_cat(Int32(sound))) }
  public static let categoryCount = 7
  public func categoryName(_ category: Int) -> String { text(names.g_cat_name(Int32(category))) }
  /// The name of a sound's macro i (0, 1, 2): what its three knobs do.
  public func macroName(_ sound: Int, _ i: Int) -> String { text(names.g_sound_macro(Int32(sound), Int32(i))) }
  /// What a kit's pad is (0 ..< 16, row 0 at the bottom): KICK, SNARE ...
  public func kitPadName(_ sound: Int, pad: Int) -> String { text(names.g_kit_pad(Int32(sound), Int32(pad))) }
  /// The twelve keys' names (0: C) and the scales'.
  public func keyName(_ key: Int) -> String { text(names.g_key_name(Int32(key))) }
  public var scaleCount: Int { Int(names.g_scale_count()) }
  public func scaleName(_ scale: Int) -> String { text(names.g_scale_name(Int32(scale))) }
  /// The loops' click: when it sounds (GS_CLICK 0 ..< 4).
  public static let clickCount = 4
  public func clickName(_ i: Int) -> String { text(names.g_click_name(Int32(i))) }

  // MARK: the Drums generator (AG_HUB, ADR-001 Slice 1)

  /// The groove's styles (GS_N_GROOVE_STYLES of them).
  public var grooveStyleCount: Int { Int(get(GS_N_GROOVE_STYLES)) }
  public func grooveStyleName(_ i: Int) -> String { text(names.g_groove_style_name(Int32(i))) }

  /// The notes the groove would play over `bars` bars from its top, as the screens' copy has its settings
  /// (glow_groove_notes): nil when there are none, more than `HubDrums.maxNotes`, or for bad bars.
  public func grooveNotes(bars: Int) -> [glow_note]? {
    let count = Int(glow_groove_notes(raw, Int32(bars), nil, 0))
    guard count > 0, count <= HubDrums.maxNotes else { return nil }
    var notes = [glow_note](repeating: glow_note(on: 0, len: 0, note: 0, vel: 0, pad: 0, flags: 0), count: count)
    let got = notes.withUnsafeMutableBufferPointer { buf in
      glow_groove_notes(raw, Int32(bars), buf.baseAddress, Int32(buf.count))
    }
    return Int(got) == count ? notes : nil
  }

  /// A written loop into a track's slot for the audio thread's next 32 frames (glow_loop_put): 1 sent, 0 busy (four
  /// in flight) or no room, -1 bad arguments. `flags` 1 (GLOW_LOOP_HANDOVER): the groove on that track stops in the
  /// block the loop starts.
  @discardableResult
  public func putLoop(track: Int, slot: Int, bars: Int, notes: [glow_note], flags: Int32) -> Int32 {
    notes.withUnsafeBufferPointer { buf in
      glow_loop_put(raw, Int32(track), Int32(slot), Int32(bars), buf.baseAddress, Int32(buf.count), flags)
    }
  }

  /// The grid of the track on view as the screens paint it and a Lightpad shows it (Core/include/glow_roli.h
  /// glow_grid): `side` pads a side, `fills[row * side + column]` with row 0 at the bottom, each 0xRRGGBB.
  public func grid() -> (side: Int, kit: Bool, fills: [UInt32]) {
    var fills = [UInt32](repeating: 0, count: 25)
    var kit: Int32 = 0
    let side = Int(glow_grid(raw, &fills, &kit))
    return (side, kit != 0, Array(fills.prefix(side * side)))
  }

  /// The grid of any track, whichever is on view, and the note each pad plays (`notes` as `fills`): for a screen
  /// that shows several tracks at once.
  public func grid(track: Int) -> (side: Int, kit: Bool, fills: [UInt32], notes: [Int]) {
    var fills = [UInt32](repeating: 0, count: 25)
    var notes = [Int32](repeating: 0, count: 25)
    var kit: Int32 = 0
    let side = Int(glow_grid_of(raw, Int32(track), &fills, &notes, &kit))
    return (side, kit != 0, Array(fills.prefix(side * side)), notes.prefix(side * side).map { Int($0) })
  }
}
