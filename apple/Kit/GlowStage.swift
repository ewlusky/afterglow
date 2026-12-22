// GlowKit – the stage: a keyboard with a Lightpad on either side, each an instrument of its own, played, mixed and
// looped together.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Three seats in a row, as the instruments lie on a table: the left pad, the keys, the right pad. A seat is a track of
// the engine (its first three), and whatever sits in a seat plays that track, whichever track is selected, and shows
// it on its own lights (Core/glowcore.c glow_source_track; a Lightpad's driver in a view of its own). The fourth
// track is the extra one: it is the selected track as a stage starts, so every instrument that has no seat plays it.
// A seat that has no instrument is played on the screen's own surface for it, which is a source of MIDI like any
// other. This class decides who sits where and remembers it, keeps the mixer and what is on each track, gives the
// loops their buttons, and reads the engine's picture for the screen.
//
// What cannot be done yet: blocks that are snapped together come in through one port, so all of them play one track
// (GlowSource.shared) until each block is given channels of its own. Each instrument on its own cable or its own
// Bluetooth connection has a seat of its own today.
//
// Nothing here is Apple's: this file is compiled and tested where there is no iPad as well. Main thread only.

import Foundation
import GlowCore

public final class GlowStage {
  /// The seats, in the order they lie. A seat's number is its track's.
  public enum Seat: Int, CaseIterable {
    case left = 0, keys = 1, right = 2

    public var title: String {
      switch self {
      case .left: return "LEFT PAD"
      case .keys: return "KEYS"
      case .right: return "RIGHT PAD"
      }
    }
  }

  public static let tracks = 4
  /// The track that has no seat: what the screens call it.
  public static let extra = "EXTRA"

  /// A track's loop (app/ag_play.h AGL_*).
  public enum LoopState: Int {
    /// None.
    case empty = 0
    /// REC came: the count-in runs.
    case armed = 1
    /// Its first take is being laid.
    case recording = 2
    case playing = 3
    /// A layer is being laid over it.
    case layering = 4
  }

  public struct Loop: Equatable {
    public var state = LoopState.empty
    public var bars = 0
    public var layers = 0
    /// How far round it is, 0 ..< 1.
    public var position = 0.0
  }

  /// A track as the stage shows it.
  public struct Strip: Equatable, Identifiable {
    public var id: Int { track }
    public let track: Int
    /// Its seat's name, or EXTRA.
    public var title = ""
    /// The engine's number of its sound, and what the engine calls it.
    public var sound = 0
    public var name = ""
    public var kit = false
    /// The sound's first colour, 0xRRGGBB.
    public var colour: UInt32 = 0
    public var level: Float = 0.8
    public var muted = false
    /// How loud it is now, 0 ... 1.
    public var peak: Float = 0
    public var loop = Loop()
    /// Its grid as a Lightpad shows it: `side` pads a side, `fills[row * side + column]` (row 0 at the bottom, each
    /// 0xRRGGBB) and the note each pad plays.
    public var side = 0
    public var fills: [UInt32] = []
    public var notes: [Int] = []
    /// The notes of it that sound now.
    public var sounding: [Int] = []
    /// Who sits here; for the fourth track, who has no seat.
    public var instruments: [GlowSource] = []
  }

  public struct Picture: Equatable {
    public var strips: [Strip] = []
    public var selected = 0
    /// The loops' clock runs, and its beat (1 ... 4).
    public var playing = false
    public var beat = 0
    /// Beats of count-in still to go before a recording.
    public var countIn = 0
    /// The track being laid, -1: none.
    public var recording = -1
    public var tempo = 100.0
    public var click = 0
    /// What the player last said, for a few seconds.
    public var said = ""

    public init() {}

    /// What of it moves all the time, for the few views that must follow it.
    public var live: Live {
      Live(peaks: strips.map { $0.peak }, sounding: strips.map { $0.sounding }, positions: strips.map { $0.loop.position }, beat: beat, countIn: countIn)
    }

    /// The same picture without what moves all the time: it changes when a person or an instrument did something,
    /// so a screen made from it is not made again thirty times a second.
    public var still: Picture {
      var p = self
      p.beat = 0
      p.countIn = 0
      for i in p.strips.indices {
        p.strips[i].peak = 0
        p.strips[i].sounding = []
        p.strips[i].loop.position = 0
      }
      return p
    }
  }

  /// What moves all the time (Picture.live), a value for each track.
  public struct Live: Equatable {
    public var peaks: [Float] = []
    public var sounding: [[Int]] = []
    /// How far round each loop is, 0 ..< 1.
    public var positions: [Double] = []
    public var beat = 0
    public var countIn = 0

    public init() {}
    init(peaks: [Float], sounding: [[Int]], positions: [Double], beat: Int, countIn: Int) {
      self.peaks = peaks
      self.sounding = sounding
      self.positions = positions
      self.beat = beat
      self.countIn = countIn
    }
  }

  public let engine: GlowEngine
  /// Called for every instrument when it is decided what it plays: the track of its seat, or nil for the selected
  /// one; and which track is selected now. An app gives GlowMIDI's `play` here.
  public var seat: ((GlowSource, Int?, Int) -> Void)?
  /// The instruments that are there, as `update` was last told, and where each sits (in no seat: not in here).
  public private(set) var sources: [GlowSource] = []
  public private(set) var seats: [Int32: Seat] = [:]
  /// The track every instrument without a seat plays: the extra one, until `select` says another.
  public private(set) var selected = GlowStage.tracks - 1
  public private(set) var levels: [Float]
  public private(set) var muted: [Bool]
  /// A track's sound when it is a pack's: the pack sound's id (GlowPackSound.id), "" for a built-in one. The app
  /// that has the library decodes these after a launch and gives each to `setSound` again.
  public private(set) var packSounds: [String]

  private let keep: UserDefaults?
  /// Where a person put an instrument (a seat's number, or -1 for none), and where one was put when it first came,
  /// each by `GlowSource.key`.
  private var chosen: [String: Int]
  private var found: [String: Int]
  private var builtIn: [Int]
  private let voices: Int
  private let effects: Int
  private var snap: [Float] = []
  private var saidCount = -1
  private var saidText = ""
  private var saidAt = Date.distantPast

  private enum Keys {
    static let chosen = "stage.chosen.v1"
    static let found = "stage.found.v1"
    static let levels = "stage.levels.v1"
    static let muted = "stage.muted.v1"
    static let sounds = "stage.sounds.v1"
    static let packs = "stage.packs.v1"
  }

  /// The player's events (app/ag_play.h PE_*).
  private enum Event {
    static let trackOff = 7, record = 10, undo = 11, clear = 12, clearAll = 13, transport = 14
  }

  /// `keep`: where the seats, the mixer and the sounds are kept between launches; nil keeps nothing.
  public init(engine: GlowEngine, keep: UserDefaults? = .standard) {
    self.engine = engine
    self.keep = keep
    let n = GlowStage.tracks
    voices = Int(engine.get(GS_N_VOICES))
    effects = Int(engine.get(GS_N_FX_SLOTS))
    chosen = GlowStage.numbers(keep?.dictionary(forKey: Keys.chosen))
    found = GlowStage.numbers(keep?.dictionary(forKey: Keys.found))
    let keptLevels = (keep?.array(forKey: Keys.levels) ?? []).compactMap { GlowStage.real($0) }
    let keptMuted = (keep?.array(forKey: Keys.muted) ?? []).compactMap { GlowStage.number($0) }
    let keptSounds = (keep?.array(forKey: Keys.sounds) ?? []).compactMap { GlowStage.number($0) }
    let keptPacks = (keep?.array(forKey: Keys.packs) ?? []).compactMap { $0 as? String }
    levels = (0..<n).map { $0 < keptLevels.count ? Float(max(0, min(1, keptLevels[$0]))) : 0.8 }
    muted = (0..<n).map { $0 < keptMuted.count ? keptMuted[$0] != 0 : false }
    packSounds = (0..<n).map { $0 < keptPacks.count ? keptPacks[$0] : "" }
    // The engine comes with keys, a pad, a bass and a kit on its four tracks. On a stage the kit is the left pad's,
    // the keys are the keys', the bass the right pad's, and the pad sound is on the fourth.
    let own = (0..<n).map { Int(engine.get(GS_SOUND, $0)) }
    let seated = [own[3], own[0], own[2], own[1]]
    let count = engine.builtinCount
    builtIn = (0..<n).map { $0 < keptSounds.count && keptSounds[$0] >= 0 && keptSounds[$0] < count ? keptSounds[$0] : seated[$0] }
    for track in 0..<n {
      engine.set(GS_SOUND, track, Float(builtIn[track]))
      engine.set(GS_LEVEL, track, levels[track])
      engine.set(GS_MUTE, track, muted[track] ? 1 : 0)
    }
    for seat in Seat.allCases { engine.source(GlowStage.surface(seat), track: seat.rawValue) }
    engine.select(track: selected)
  }

  // MARK: who sits where

  /// The instruments that are there now (GlowMIDI's list, whenever it changes). One that is new is given a seat,
  /// and every one is told what it plays.
  public func update(_ list: [GlowSource]) {
    sources = list
    let was = found
    seats = GlowStage.place(list, chosen: chosen, found: &found)
    if found != was { keep?.set(found, forKey: Keys.found) }
    for source in list { seat?(source, seats[source.id]?.rawValue, selected) }
  }

  /// A person puts an instrument in a seat, or in none (it then plays the selected track). Blocks that share its
  /// port go with it: they cannot be told apart yet.
  public func move(_ source: GlowSource, to seat: Seat?) {
    let lead = GlowStage.lead(of: source.port, in: sources) ?? source
    chosen[lead.key] = seat?.rawValue ?? -1
    found[lead.key] = nil
    keepSeats()
    update(sources)
  }

  /// The two pads change places: what sits left sits right from now on, also what is not here at the moment.
  public func swapPads() {
    func other(_ seat: Int) -> Int { seat == Seat.left.rawValue ? Seat.right.rawValue : seat == Seat.right.rawValue ? Seat.left.rawValue : seat }
    chosen = chosen.mapValues(other)
    found = found.mapValues(other)
    keepSeats()
    update(sources)
  }

  private func keepSeats() {
    keep?.set(chosen, forKey: Keys.chosen)
    keep?.set(found, forKey: Keys.found)
  }

  /// Of the instruments on one port, the one that decides where they all sit: its LUMI, else its first Lightpad,
  /// else the first.
  static func lead(of port: Int32, in sources: [GlowSource]) -> GlowSource? {
    let blocks = sources.filter { $0.port == port }
    return blocks.first { $0.kind == .lumi } ?? blocks.first { $0.kind == .lightpad } ?? blocks.first
  }

  /// Where each instrument sits (in no seat: not in the answer). What a person chose holds. A Lightpad that was
  /// placed before keeps its seat unless another one has it by now. A new LUMI sits at the keys, a new Lightpad in
  /// the pad seat that is free, the left one first, and that is remembered in `found`; anything else plays the
  /// selected track until a person gives it a seat. Blocks that share a port sit where their lead sits.
  public static func place(_ sources: [GlowSource], chosen: [String: Int], found: inout [String: Int]) -> [Int32: Seat] {
    var ports: [Int32] = []
    for source in sources where !ports.contains(source.port) { ports.append(source.port) }
    var leads: [Int32: GlowSource] = [:]
    for port in ports { leads[port] = lead(of: port, in: sources) }
    var decided: [Int32: Int] = [:]
    var taken = Set<Int>()               // the pad seats that a Lightpad has
    func pad(_ seat: Int) -> Bool { seat == Seat.left.rawValue || seat == Seat.right.rawValue }
    for port in ports {
      guard let lead = leads[port], let seat = chosen[lead.key] else { continue }
      decided[port] = seat
      if lead.kind == .lightpad && pad(seat) { taken.insert(seat) }
    }
    for port in ports where decided[port] == nil {
      guard let lead = leads[port], lead.kind == .lightpad, let seat = found[lead.key], pad(seat), !taken.contains(seat) else { continue }
      decided[port] = seat
      taken.insert(seat)
    }
    for port in ports where decided[port] == nil {
      guard let lead = leads[port] else { continue }
      switch lead.kind {
      case .lumi:
        decided[port] = Seat.keys.rawValue
      case .lightpad:
        if let free = [Seat.left.rawValue, Seat.right.rawValue].first(where: { !taken.contains($0) }) {
          decided[port] = free
          taken.insert(free)
          found[lead.key] = free
        }
      case .surface, .keyboard:
        break
      }
    }
    var seats: [Int32: Seat] = [:]
    for source in sources {
      if let number = decided[source.port], let seat = Seat(rawValue: number) { seats[source.id] = seat }
    }
    return seats
  }

  /// Another track is selected: the one the screen's own notes play, and every instrument that has no seat.
  public func select(track: Int) {
    selected = max(0, min(GlowStage.tracks - 1, track))
    engine.select(track: selected)
    for source in sources where seats[source.id] == nil { seat?(source, nil, selected) }
  }

  /// A Lightpad's side button (GlowMIDI's `onSideOf`): REC for the loop of the track that pad plays, its seat's or,
  /// in no seat, the selected one. (Without a stage the button is the next track; a stage has seats for that.)
  public func sideButton(_ source: GlowSource) {
    record(track: seats[source.id]?.rawValue ?? selected)
  }

  // MARK: the screen's own surfaces

  /// A seat's surface on the screen is a source of MIDI of its own: its number.
  public static func surface(_ seat: Seat) -> Int32 { GlowEngine.surfaceSources.lowerBound + Int32(seat.rawValue) }

  /// A pad of a seat's surface touched or let go. `finger`: a number for the touch (0 ... 15) that is the same
  /// when it lets go; `strike` 1 ... 127.
  public func touch(_ seat: Seat, finger: Int, note: Int, on: Bool, strike: Int = 100) {
    engine.midi(.screen, from: GlowStage.surface(seat), pad: true, (on ? 0x90 : 0x80) | (finger & 15), note & 127, on ? max(1, min(127, strike)) : 0)
  }

  // MARK: the mixer and the sounds

  public func setLevel(_ level: Float, track: Int) {
    guard track >= 0 && track < GlowStage.tracks else { return }
    levels[track] = max(0, min(1, level))
    engine.set(GS_LEVEL, track, levels[track])
    keep?.set(levels.map { Double($0) }, forKey: Keys.levels)
  }

  public func setMuted(_ on: Bool, track: Int) {
    guard track >= 0 && track < GlowStage.tracks else { return }
    muted[track] = on
    engine.set(GS_MUTE, track, on ? 1 : 0)
    keep?.set(muted.map { $0 ? 1 : 0 }, forKey: Keys.muted)
  }

  /// A sound onto a track (the engine's number for it); the notes the track holds let go, as on the pages. `pack`:
  /// the pack sound's id when it is a person's own, so that it can be found again after a launch.
  public func setSound(_ sound: Int, track: Int, pack: String = "") {
    guard track >= 0 && track < GlowStage.tracks else { return }
    engine.set(GS_SOUND, track, Float(sound))
    engine.post(.screen, Event.trackOff, track, 0)
    if sound >= 0 && sound < engine.builtinCount {
      builtIn[track] = sound
      packSounds[track] = ""
    } else {
      packSounds[track] = pack
    }
    keep?.set(builtIn, forKey: Keys.sounds)
    keep?.set(packSounds, forKey: Keys.packs)
  }

  // MARK: the loops

  /// REC for a track: its loop is laid (after a bar of count-in, unless the click is off), or a layer over it; a
  /// recording that runs, on any track, closes instead.
  public func record(track: Int) { engine.post(.screen, Event.record, track, 0) }
  /// The layer being laid is called off, or the last one taken off.
  public func undo(track: Int) { engine.post(.screen, Event.undo, track, 0) }
  /// A track's loop goes.
  public func clear(track: Int) { engine.post(.screen, Event.clear, track, 0) }
  public func clearAll() { engine.post(.screen, Event.clearAll, 0, 0) }
  /// The loops play from the top, or stop.
  public func transport(play: Bool) { engine.post(.screen, Event.transport, play ? 1 : 0, 0) }
  public func setTempo(_ beats: Double) { engine.set(GS_TEMPO, 0, Float(max(40, min(240, beats)))) }
  /// When the loops' click sounds (GS_CLICK: recording, always, the count-in only, off).
  public func setClick(_ mode: Int) { engine.set(GS_CLICK, 0, Float(mode)) }

  // MARK: for the screen

  /// What the screen shows now, read from the engine and its newest picture of what plays.
  public func picture() -> Picture {
    engine.pump()
    if let newer = engine.snapshot() { snap = newer }
    var p = Picture()
    p.selected = selected
    p.tempo = Double(engine.get(GS_TEMPO))
    p.click = Int(engine.get(GS_CLICK))
    let n = GlowStage.tracks
    var strips = (0..<n).map { Strip(track: $0) }
    for t in 0..<n {
      let sound = Int(engine.get(GS_SOUND, t))
      let grid = engine.grid(track: t)
      strips[t].title = Seat(rawValue: t)?.title ?? GlowStage.extra
      strips[t].sound = sound
      strips[t].name = engine.soundName(sound)
      strips[t].kit = grid.kit
      strips[t].colour = engine.soundColour(sound, 0)
      strips[t].level = levels[t]
      strips[t].muted = muted[t]
      strips[t].side = grid.side
      strips[t].fills = grid.fills
      strips[t].notes = grid.notes
    }
    for source in sources {
      let t = seats[source.id]?.rawValue ?? n - 1
      strips[t].instruments.append(source)
    }
    // The engine's picture (ipad/core/glue.c g_snap; ipad/core/engine.js readSnap reads it the same way): sixteen
    // numbers, eight a voice, two an effect, three places of the arp, five meters, then the tracks' peaks, the
    // clock and the loops.
    var o = 16 + voices * 8
    if snap.count >= o + effects * 2 + 52 {
      for v in 0..<voices {
        let at = 16 + v * 8
        let t = Int(snap[at]), note = Int(snap[at + 1])
        if t >= 0 && t < n && note >= 0 && snap[at + 5] > 0.01 && !strips[t].sounding.contains(note) { strips[t].sounding.append(note) }
      }
      o += effects * 2 + 3 + 5
      for t in 0..<n { strips[t].peak = max(0, min(1, snap[o + t])) }
      p.playing = snap[o + 9] != 0
      p.beat = Int(snap[o + 10])
      p.countIn = Int(snap[o + 12])
      o += 14
      p.recording = Int(snap[o])
      let code = Int(snap[o + 4]), argument = Int(snap[o + 5]), count = Int(snap[o + 6])
      if count != saidCount {
        if saidCount >= 0 {
          saidText = GlowStage.said(code, argument)
          saidAt = Date()
        }
        saidCount = count
      }
      o += 7
      for t in 0..<n {
        strips[t].loop = Loop(state: LoopState(rawValue: Int(snap[o + t * 4])) ?? .empty, bars: Int(snap[o + t * 4 + 1]),
                              layers: Int(snap[o + t * 4 + 2]), position: Double(snap[o + t * 4 + 3]) / 256)
      }
    }
    for t in 0..<n { strips[t].sounding.sort() }
    p.strips = strips
    p.said = Date().timeIntervalSince(saidAt) < 3.5 ? saidText : ""
    return p
  }

  /// The player's message in words (app/ag_play.h SAY_*), as the pages put it, with a seat's name for its track.
  static func said(_ code: Int, _ argument: Int) -> String {
    let t = argument & 3, n = argument >> 4
    let who = (Seat(rawValue: t)?.title ?? GlowStage.extra) + " · "
    func bars(_ n: Int) -> String { "\(n) BAR" + (n == 1 ? "" : "S") }
    switch code {
    case 2: return "SUSTAIN " + (argument != 0 ? "ON" : "OFF")
    case 3: return who + "COUNT-IN"
    case 4: return who + "RECORDING"
    case 5: return who + "CLOSES AT " + bars(n)
    case 6: return who + "LOOP " + bars(n)
    case 7: return who + "LAYER \(n) RECORDING"
    case 8: return who + "\(n) LAYER" + (n == 1 ? "" : "S")
    case 9: return who + (n != 0 ? "LAYER OFF" : "LOOP OFF")
    case 10: return who + "NOTHING TO UNDO"
    case 11: return who + "CALLED OFF"
    case 12: return who + "LOOP CLEARED"
    case 13: return "ALL LOOPS CLEARED"
    case 14: return who + "LOOP MEMORY FULL"
    case 15: return who + "8 LAYERS: FULL"
    case 16: return "LOOPS PLAY"
    case 17: return "LOOPS STOP"
    case 18: return who + "NO LOOP YET"
    case 19: return who + "NOTHING PLAYED"
    case 21: return argument != 0 ? "THE PHRASE PLAYS" : "THE PHRASE STOPS"
    case 22: return "NO LOOPS"
    default: return ""
    }
  }

  // MARK: what is kept

  private static func number(_ any: Any) -> Int? {
    if let n = any as? Int { return n }
    if let n = any as? NSNumber { return n.intValue }
    return nil
  }

  private static func real(_ any: Any) -> Double? {
    if let n = any as? Double { return n }
    if let n = any as? NSNumber { return n.doubleValue }
    return nil
  }

  private static func numbers(_ kept: [String: Any]?) -> [String: Int] {
    var out: [String: Int] = [:]
    for (key, value) in kept ?? [:] {
      if let n = number(value) { out[key] = n }
    }
    return out
  }
}
