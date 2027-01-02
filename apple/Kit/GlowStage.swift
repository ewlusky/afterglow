// GlowKit – the stage: a keyboard with a Lightpad on either side, each an instrument of its own, played, mixed and
// looped together.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Three seats in a row, as the instruments lie on a table: the left pad, the keys, the right pad. A seat is a track of
// the engine (its first three), and whatever sits in a seat plays that track, whichever track is selected, and shows
// it on its own lights (Core/glowcore.c glow_source_track; a Lightpad's driver in a view of its own). The fourth
// track is the extra one: it is the selected track as a stage starts, so every instrument that has no seat plays it.
// A seat that has no instrument is played on the screen's own surface for it, which is a source of MIDI like any
// other: as a grid of pads that are on or off (`touch`), or as a touch layout whose every finger glides, presses and
// slides (`surface(of:)`). This class decides who sits where and remembers it, keeps the mixer and what is on each
// track, gives the loops their buttons (one for each track, or one for the whole stage that means whoever played
// last), and reads the engine's picture for the screen.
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
  /// How loud each player starts, the left pad first. At one level for all, the keys were heard 3 dB over the kit note for
  /// note and 5 dB with chords (BS.1770, a touch of medium strength), the fourth player's chords 4 dB over it. The level's
  /// law is its square: the keys start 3.9 dB lower than the kit and the bass, the fourth 2.8 dB.
  public static let start: [Float] = [0.8, 0.64, 0.8, 0.68]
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
    /// The bar it is in: of a loop that goes round 1 ... `bars`, of a first take that is being laid 1 and up. 0: it
    /// has none, or the clock stands.
    public var bar = 0
    /// A first take, once REC has said that it is to close: the bars it will have. It runs on to that bar line.
    /// 0: REC has not come yet (`closesNow` says what it would be, `closesAlone` where it ends left alone).
    public var closesAt = 0
    /// A first take: the bars it would have if REC came now. The stage's first loop closes on the bar line nearest
    /// to where REC comes (1 ... 8), every later one on the first loop's bars or 2, 4 or 8 times as many, the
    /// nearest; a take that is already past that closes at once. Equal to `closesAt` once REC has come. 0: no
    /// first take is being laid here. (It moves on with the take, once a bar at most, so it stays in the picture
    /// that stands.)
    public var closesNow = 0
    /// A first take left alone closes by itself at the end of this bar: 8 when it is the stage's first loop, else
    /// eight times the first loop's bars. 0: no first take is being laid here.
    public var closesAlone = 0

    /// Bars still to come after the one it is in before a first take closes; nil while that is not decided, and
    /// for anything but a first take.
    public var barsLeft: Int? { barsLeft(in: bar) }
    /// The same when the bar it is in is known from elsewhere: a still picture's loops have no bar (`Picture.still`),
    /// the live one has them (`Live.bars`).
    public func barsLeft(in bar: Int) -> Int? { state == .recording && closesAt > 0 ? max(0, closesAt - bar) : nil }
  }

  /// REC came for one track while another one's loop was being laid: the engine hands over. What is being laid
  /// closes as REC closes it (a first take on its bar line, `closing`'s `Loop.closesAt`; a layer on the next bar
  /// line), and the take of the track that asked begins there, with no second press. REC once more for the track
  /// that asked calls the hand-over off. (A count-in is not handed over: it moves to the track that asked at once.)
  public struct Next: Equatable {
    /// The track that is being laid.
    public let closing: Int
    /// The track REC was pressed for: its take begins where `closing`'s closes.
    public let asked: Int
    /// What is being laid on `closing`: a first take (`recording`) or a layer (`layering`).
    public let was: LoopState
    /// Always false. (Before the engine handed over by itself, REC had to be pressed again once `closing` had
    /// closed, and this said that it had. Now the picture's `next` is nil from that moment: the other take runs.)
    public var closed = false

    public init(closing: Int, asked: Int, was: LoopState, closed: Bool = false) {
      self.closing = closing
      self.asked = asked
      self.was = was
      self.closed = closed
    }
  }

  /// A track keeps this many loops and plays one of them at a time (the engine's slots).
  public static let slots = 12

  /// A track's loop slots.
  public struct Slots: Equatable {
    /// Each slot's bars, `GlowStage.slots` of them; 0: the slot is empty. (The one the track is at has its bars
    /// once its first take has closed.)
    public var bars = [Int](repeating: 0, count: GlowStage.slots)
    /// The slot the track is at: REC lays into it, and the strip's `loop` is its loop.
    public var at = 0
    /// The slot that comes in on the next bar line (`GlowStage.queue`); nil: none waits. (On a track that is being
    /// laid it waits longer: `Strip.switchWaits`.)
    public var queued: Int?

    public init() {}

    /// The slot holds a loop.
    public func filled(_ slot: Int) -> Bool { slot >= 0 && slot < bars.count && bars[slot] > 0 }
    /// The slot whose loop the track plays; nil: the one it is at is empty.
    public var playing: Int? { filled(at) ? at : nil }
    /// Where "Keep that" puts a loop (`GlowStage.keep`): the slot the track is at when that is empty, else the next
    /// empty one after it, round the twelve; nil: every slot is full.
    public var free: Int? {
      guard at >= 0, at < bars.count else { return nil }
      if !filled(at) { return at }
      for d in 1..<bars.count where !filled((at + d) % bars.count) { return (at + d) % bars.count }
      return nil
    }
  }

  /// The punch-ins (app/ag_punch.h), whoever holds them: a finger on the screen, an instrument, or a loop.
  public struct Punches: Equatable {
    /// Bit p: pad p is held (0 ... 15, the lowest row first).
    public var down = 0
    /// Of the first twelve, the one that plays; -1: none.
    public var now = -1
    /// How far that one is leaned into, 0 ... 3.
    public var step = 0

    public init(down: Int = 0, now: Int = -1, step: Int = 0) { (self.down, self.now, self.step) = (down, now, step) }
    public func held(_ pad: Int) -> Bool { down >> pad & 1 == 1 }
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
    /// Where it is between the two speakers: -1 left, 0 the middle, 1 right.
    public var pan: Float = 0
    public var muted = false
    /// How loud it is now, 0 ... 1.
    public var peak: Float = 0
    public var loop = Loop()
    /// Its twelve loops: which one it is at (`loop` is that one), which comes in next, how long each is.
    public var slots = Slots()
    /// The queued slot waits for more than the bar line: the track is being laid (or counted in), and its slot comes
    /// in on the first bar line after that has closed. `Picture.beatsToSwitch` does not count for it.
    public var switchWaits: Bool {
      slots.queued != nil && (loop.state == .armed || loop.state == .recording || loop.state == .layering)
    }
    /// Its grid as a Lightpad shows it: `side` pads a side, `fills[row * side + column]` (row 0 at the bottom, each
    /// 0xRRGGBB) and the note each pad plays.
    public var side = 0
    public var fills: [UInt32] = []
    public var notes: [Int] = []
    /// The notes of it that sound now, and how loud each is (0 ... 1 and a little more).
    public var sounding: [Int] = []
    public var loud: [Int: Float] = [:]
    /// The steps its arp's three layers are at; empty: it does not play.
    public var arp: [Int] = []
    /// Who sits here; for the fourth track, who has no seat. Each says its battery when it is a block that told.
    public var instruments: [GlowSource] = []
    /// The touch layout its surface on the screen shows (GlowTouch's number: `GlowTouch.name`); -1 until that
    /// surface has been asked for (`surface(of:)`), and for the fourth track.
    public var layout = -1
    /// It has a second sound; the fingers play that one now, and `sound`, `name`, `kit`, `colour`, `level` and `pan` are its.
    public var hasSecond = false
    public var second = false
    /// A person is at the second place, which is empty yet when `hasSecond` is not so.
    public var atSecond = false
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
    /// The bar the loops' clock is in: the longest loop's, or that of the first take being laid. 0: no loop yet.
    public var bar = 0
    /// The track of the note a person played last, on an instrument or on the screen; -1: nobody has played yet.
    /// (What the engine plays by itself, a loop that goes round or an arp, is nobody's.)
    public var playedLast = -1
    /// REC was pressed for one track while another is being laid, and the engine hands over when that one closes;
    /// nil when no hand-over waits.
    public var next: Next?
    /// The first loop's bars: every loop goes round in that many, or 2, 4 or 8 times as many. 0: no loop yet.
    public var firstBars = 0
    /// Beats until the slots that are queued come in, on the clock's next bar line (4 ... 0); nil: none is queued
    /// that goes on that line (a track that is being laid keeps its slot until that has closed:
    /// `Strip.switchWaits`), a count-in runs, or the clock stands (a slot then comes in at once). It moves all the
    /// time: `Live.beatsToSwitch`.
    public var beatsToSwitch: Double?
    public var tempo = 100.0
    public var click = 0
    /// What the player last said, for a few seconds.
    public var said = ""
    /// The same as the player said it (app/ag_play.h SAY_*): the message's number and its argument. 0: nothing new.
    public var saidCode = 0
    public var saidArgument = 0
    /// The last change to the loops, on any track, can be undone (`GlowStage.undo()`); the last one undone can be done
    /// again (`redo()`).
    public var canUndo = false
    public var canRedo = false
    /// Right after a "Keep that" which found the player's own speed and set the tempo to it: the tempo there was before,
    /// which `stay()` goes back to. 0: there is none to go back to.
    public var tempoBefore = 0.0
    /// How much of the loops' memory is used, 0 ... 100.
    public var memory = 0
    /// The hold pedal is down.
    public var hold = false
    /// The Drums generator (the groove) plays; its FILL is held.
    public var grooveOn = false
    public var grooveFill = false
    /// The punch-ins that are held. They change with every finger: `Live.punches`.
    public var punches = Punches()
    /// The loops by letter, and the arrangement (GlowLoops.swift).
    public var letters = GlowLetters()

    public init() {}

    /// The track one REC button for the whole stage means now: the one being laid (REC closes it), else the one a
    /// person played last, else the selected one. (A still picture does not know who played last: `Live.recordTrack`.)
    public var recordTrack: Int { GlowStage.recordTrack(recording: recording, playedLast: playedLast, selected: selected) }

    /// What of it moves all the time, for the few views that must follow it.
    public var live: Live {
      Live(peaks: strips.map { $0.peak }, sounding: strips.map { $0.sounding }, loud: strips.map { $0.loud }, arps: strips.map { $0.arp }, positions: strips.map { $0.loop.position },
           bars: strips.map { $0.loop.bar }, beat: beat, countIn: countIn, bar: bar, playedLast: playedLast, recordTrack: recordTrack,
           beatsToSwitch: beatsToSwitch, punches: punches, letters: letters)
    }

    /// The same picture without what moves all the time: it changes when a person or an instrument did something,
    /// so a screen made from it is not made again thirty times a second. (Who played last is left out of it too,
    /// and with it the track one REC button means: with three people playing they change at every note. The bars
    /// the loops are in are left out as well; `Loop.barsLeft(in:)` takes the live one. So are the beats to a switch
    /// of slots: that one is queued is in each strip's `slots`. And so are the punch-ins.)
    public var still: Picture {
      var p = self
      p.beat = 0
      p.countIn = 0
      p.bar = 0
      p.beatsToSwitch = nil
      p.playedLast = -1
      p.punches = Punches()
      p.letters = letters.still
      for i in p.strips.indices {
        p.strips[i].peak = 0
        p.strips[i].sounding = []
        p.strips[i].loud = [:]
        p.strips[i].arp = []
        p.strips[i].loop.position = 0
        p.strips[i].loop.bar = 0
      }
      return p
    }
  }

  /// What moves all the time (Picture.live), a value for each track.
  public struct Live: Equatable {
    public var peaks: [Float] = []
    public var sounding: [[Int]] = []
    /// The same notes by how loud they are (Strip.loud).
    public var loud: [[Int: Float]] = []
    /// The steps each track's arp is at (Strip.arp).
    public var arps: [[Int]] = []
    /// How far round each loop is, 0 ..< 1.
    public var positions: [Double] = []
    /// The bar each loop is in (Loop.bar).
    public var bars: [Int] = []
    public var beat = 0
    public var countIn = 0
    /// The bar the loops' clock is in (Picture.bar).
    public var bar = 0
    /// The track of the note a person played last, -1: nobody yet (Picture.playedLast).
    public var playedLast = -1
    /// The track one REC button for the whole stage means now (Picture.recordTrack); -1 before the first picture.
    public var recordTrack = -1
    /// Beats until the slots that are queued come in (Picture.beatsToSwitch); nil: none is, or the clock stands.
    public var beatsToSwitch: Double?
    public var punches = Punches()
    /// The letters, with where the one that plays is and the beats to the next.
    public var letters = GlowLetters()

    public init() {}
    init(peaks: [Float], sounding: [[Int]], loud: [[Int: Float]], arps: [[Int]], positions: [Double], bars: [Int], beat: Int, countIn: Int, bar: Int, playedLast: Int, recordTrack: Int,
         beatsToSwitch: Double?, punches: Punches, letters: GlowLetters) {
      self.peaks = peaks
      self.sounding = sounding
      self.loud = loud
      self.arps = arps
      self.positions = positions
      self.bars = bars
      self.beat = beat
      self.countIn = countIn
      self.bar = bar
      self.playedLast = playedLast
      self.recordTrack = recordTrack
      self.beatsToSwitch = beatsToSwitch
      self.punches = punches
      self.letters = letters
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
  /// Where each track is between the two speakers: -1 left, 0 the middle, 1 right.
  public private(set) var pans: [Float]
  public private(set) var muted: [Bool]
  /// The touch layout a person chose for each seat's surface on the screen (GlowTouch's number), -1: the one that
  /// suits the seat's sound.
  public private(set) var layouts: [Int]
  /// A track's sound when it is a pack's: the pack sound's id (GlowPackSound.id), "" for a built-in one. The app
  /// that has the library decodes these after a launch and gives each to `setSound` again.
  public private(set) var packSounds: [String]

  /// A player's second sound, beside its first: with knobs, a level and a place between the speakers of its own. What the fingers
  /// hold and what the loops play stays with the sound it began in.
  public struct Second: Codable, Equatable {
    /// A built-in sound's number; -1: it is a pack's, by its id.
    public var sound: Int
    public var pack: String
    public var level: Float
    public var pan: Float
    public var knobs: [Float]
    public init(sound: Int, pack: String = "", level: Float = 0.8, pan: Float = 0, knobs: [Float] = [0.5, 0.5, 0.5]) {
      (self.sound, self.pack, self.level, self.pan, self.knobs) = (sound, pack, level, pan, knobs)
    }
    func sane(_ engine: GlowEngine) -> Bool {
      (pack.isEmpty ? engine.isOwn(sound: sound) : sound == -1) && knobs.count == 3 && (knobs + [level, pan]).allSatisfy { $0.isFinite && abs($0) <= 1 }
    }
  }
  /// Each player's second sound by its number or its pack's id; the engine has the rest of it.
  private var seconds = [(sound: Int, pack: String)?](repeating: nil, count: GlowStage.tracks)
  /// The place each player is at: true, the second.
  public private(set) var atSecond = [Bool](repeating: false, count: GlowStage.tracks)

  /// What each player has in each letter of the loops (GlowLoops.swift).
  public let jams = GlowJams()

  private let keep: UserDefaults?
  /// Where a person put an instrument (a seat's number, or -1 for none), and where one was put when it first came,
  /// each by `GlowSource.key`.
  private var chosen: [String: Int]
  private var found: [String: Int]
  private var builtIn: [Int]
  /// The sounds a stage comes with.
  private let first: [Int]
  private let voices: Int
  private let effects: Int
  private var snap: [Float] = []
  private var saidCount = -1
  private var saidText = ""
  private var saidNow = (code: 0, argument: 0)
  private var saidAt = Date.distantPast
  private var foundCount = 0
  /// The track being laid and every track's slots, as the newest picture had them.
  public private(set) var laying = -1
  private var slotsNow = [Slots](repeating: Slots(), count: GlowStage.tracks)
  /// The first loop's bars in the last picture; 0: there is none.
  private var firstNow = 0
  /// The seats' surfaces on the screen as touch layouts, each made when it is first asked for.
  private var glass = [GlowTouch?](repeating: nil, count: Seat.allCases.count)

  private enum Keys {
    static let chosen = "stage.chosen.v1"
    static let found = "stage.found.v1"
    static let levels = "stage.levels.v1"
    static let pans = "stage.pans.v1"
    static let layouts = "stage.layouts.v1"
    static let muted = "stage.muted.v1"
    static let sounds = "stage.sounds.v1"
    static let packs = "stage.packs.v1"
    static let seconds = "stage.seconds.v1"
  }

  /// The player's events (app/ag_play.h PE_*): the numbers are generated (apple/tools/hubgen.py -> GlowHub.gen.swift).
  private enum Event {
    static let sustain = HubPE.sustain, trackOff = HubPE.trackOff, record = HubPE.rec, undo = HubPE.undo
    static let clear = HubPE.clear, clearAll = HubPE.clearAll, transport = HubPE.transport
    /// (the loop slots: a track's slot in on the next bar line, one slot on every track, "Keep that", a slot's
    /// loop gone)
    static let queue = HubPE.queue, queueSet = HubPE.queueSet, keep = HubPE.keep, clearSlot = HubPE.clearSlot
    /// (the last change to the loops undone, 0, or done again, 1; the tempo there was before a keep set it)
    static let step = HubPE.step, stay = HubPE.stay
    /// (the Drums generator: the groove plays, 0 or 1; its FILL while held, 1 or 0)
    static let groove = HubPE.groove, fill = HubPE.fill
    /// (a finger of the screen's own on a punch-in)
    static let punch = HubPE.punch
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
    let keptPans = (keep?.array(forKey: Keys.pans) ?? []).compactMap { GlowStage.real($0) }
    let keptLayouts = (keep?.array(forKey: Keys.layouts) ?? []).compactMap { GlowStage.number($0) }
    let keptMuted = (keep?.array(forKey: Keys.muted) ?? []).compactMap { GlowStage.number($0) }
    let keptSounds = (keep?.array(forKey: Keys.sounds) ?? []).compactMap { GlowStage.number($0) }
    let keptPacks = (keep?.array(forKey: Keys.packs) ?? []).compactMap { $0 as? String }
    levels = (0..<n).map { $0 < keptLevels.count ? Float(max(0, min(1, keptLevels[$0]))) : GlowStage.start[$0] }
    pans = (0..<n).map { $0 < keptPans.count ? Float(max(-1, min(1, keptPans[$0]))) : 0 }
    layouts = Seat.allCases.map { $0.rawValue < keptLayouts.count && keptLayouts[$0.rawValue] < GlowTouch.count ? max(-1, keptLayouts[$0.rawValue]) : -1 }
    muted = (0..<n).map { $0 < keptMuted.count ? keptMuted[$0] != 0 : false }
    packSounds = (0..<n).map { $0 < keptPacks.count ? keptPacks[$0] : "" }
    // The engine comes with keys, a pad, a bass and a kit on its four tracks. On a stage the kit is the left pad's,
    // the keys are the keys', the bass the right pad's, and the pad sound is on the fourth.
    let own = (0..<n).map { Int(engine.get(GS_SOUND, $0)) }
    let seated = [own[3], own[0], own[2], own[1]]
    first = seated
    builtIn = (0..<n).map { $0 < keptSounds.count && engine.isOwn(sound: keptSounds[$0]) ? keptSounds[$0] : seated[$0] }
    for track in 0..<n {
      engine.set(GS_SOUND, track, Float(builtIn[track]))
      engine.set(GS_LEVEL, track, levels[track])
      engine.set(GS_PAN, track, pans[track])
      engine.set(GS_MUTE, track, muted[track] ? 1 : 0)
    }
    let keptSeconds = keep?.data(forKey: Keys.seconds).flatMap { try? JSONDecoder().decode([Second?].self, from: $0) } ?? []
    for track in 0..<n { put(second: track < keptSeconds.count ? keptSeconds[track] : nil, track: track) }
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

  /// REC for the loop of the track that a Lightpad plays, its seat's or, in no seat, the selected one; of a pad that is
  /// turned over to the chord pad, the loop of the keys, whose chords it alters.
  public func sideButton(_ source: GlowSource, turned: Bool = false) { record(track: takes(source, turned)) }

  private func takes(_ source: GlowSource, _ turned: Bool) -> Int { turned ? Seat.keys.rawValue : seats[source.id]?.rawValue ?? selected }

  /// A tap on it, where holding it is REC: it ends the take of the track it plays or alters. True: there is none, and the
  /// pad is to turn over.
  public func sideTap(_ source: GlowSource, turned: Bool) -> Bool {
    guard laying >= 0, laying == takes(source, turned) || laying == takes(source, false) else { return true }
    record(track: laying)
    return false
  }

  // MARK: the screen's own surfaces

  /// A seat's surface on the screen is a source of MIDI of its own: its number.
  public static func surface(_ seat: Seat) -> Int32 { GlowEngine.surfaceSources.lowerBound + Int32(seat.rawValue) }

  /// A pad of a seat's surface touched or let go. `finger`: a number for the touch (0 ... 15) that is the same
  /// when it lets go; `strike` 1 ... 127.
  public func touch(_ seat: Seat, finger: Int, note: Int, on: Bool, strike: Int = 100) {
    engine.midi(.screen, from: GlowStage.surface(seat), pad: true, (on ? 0x90 : 0x80) | (finger & 15), note & 127, on ? max(1, min(127, strike)) : 0)
  }

  /// A seat's surface on the screen as a touch layout (GlowTouch: keys, a harp, a bass neck, ribbons, chord columns,
  /// a square, drums): every finger a note of its own that glides, presses and slides, on the seat's track whichever
  /// track is selected. Made when it is first asked for and the same one from then on; nil when there is no memory
  /// for it. The stage keeps it on its seat's track and in its layout with every picture, so a view only gives it
  /// fingers (`finger`) and draws its tiles (`picture`). A seat is played through this or through `touch`, not
  /// through both at once: the two are one source of MIDI.
  public func surface(of seat: Seat) -> GlowTouch? {
    if let made = glass[seat.rawValue] { return made }
    guard let made = GlowTouch(engine: engine, source: GlowStage.surface(seat)) else { return nil }
    made.follow(track: seat.rawValue, layout: layouts[seat.rawValue] < 0 ? nil : layouts[seat.rawValue])
    glass[seat.rawValue] = made
    return made
  }

  /// The touch layout of a seat's surface (GlowTouch's number, 0 ..< GlowTouch.count); nil: the one that suits the
  /// seat's sound. A kit always has the drums. Fingers that are down go on with what they landed on.
  public func setLayout(_ layout: Int?, seat: Seat) {
    layouts[seat.rawValue] = layout.map { max(0, min(GlowTouch.count - 1, $0)) } ?? -1
    keep?.set(layouts, forKey: Keys.layouts)
  }

  /// A finger of the screen's own on a punch-in (0 ... 15, the lowest row first) leans in so far, 0 ... 1; nil: it left. It
  /// works on all that plays and is no player's, so no loop records it: the notes of a player whose sound is
  /// `GlowEngine.punchIns` are for that.
  public func punch(_ pad: Int, lean: Double?) {
    guard pad >= 0 && pad < 16 else { return }
    engine.post(.screen, Event.punch, pad, lean.map { 1 + Int((max(0, min(1, $0)) * 1000).rounded()) } ?? 0)
  }

  // MARK: the mixer and the sounds

  /// `second`: of its second sound, or of its first; nil: of the one that is up.
  public func setLevel(_ level: Float, track: Int, second: Bool? = nil) {
    guard track >= 0 && track < GlowStage.tracks else { return }
    if second ?? isUp(track) {
      engine.set(GS_TWO_LEVEL, track, max(0, min(1, level)))
      return keepSeconds()
    }
    levels[track] = max(0, min(1, level))
    engine.set(GS_LEVEL, track, levels[track])
    keep?.set(levels.map { Double($0) }, forKey: Keys.levels)
  }

  /// A track between the two speakers: -1 left, 0 the middle, 1 right.
  public func setPan(_ pan: Float, track: Int, second: Bool? = nil) {
    guard track >= 0 && track < GlowStage.tracks else { return }
    if second ?? isUp(track) {
      engine.set(GS_TWO_PAN, track, max(-1, min(1, pan)))
      return keepSeconds()
    }
    pans[track] = max(-1, min(1, pan))
    engine.set(GS_PAN, track, pans[track])
    keep?.set(pans.map { Double($0) }, forKey: Keys.pans)
  }

  public func setMuted(_ on: Bool, track: Int) {
    guard track >= 0 && track < GlowStage.tracks else { return }
    muted[track] = on
    engine.set(GS_MUTE, track, on ? 1 : 0)
    keep?.set(muted.map { $0 ? 1 : 0 }, forKey: Keys.muted)
  }

  /// A sound onto a track (the engine's number for it); the notes the track holds let go, as on the pages. `pack`:
  /// the pack sound's id when it is a person's own, so that it can be found again after a launch. `second`: in its second place,
  /// where one that comes new is as loud as the first and stands where that does.
  public func setSound(_ sound: Int, track: Int, pack: String = "", second: Bool = false) {
    guard track >= 0 && track < GlowStage.tracks else { return }
    if second {
      if seconds[track] == nil {
        engine.set(GS_TWO_LEVEL, track, levels[track])
        engine.set(GS_TWO_PAN, track, pans[track])
        for i in 0..<3 { engine.set(GS_TWO_MACRO, track | i << 2, 0.5) }
      }
      seconds[track] = engine.isOwn(sound: sound) ? (sound: sound, pack: "") : (sound: -1, pack: pack)
      engine.set(GS_TWO_SOUND, track, Float(sound))
      engine.post(.screen, Event.trackOff, track | 4, 0)
      return keepSeconds()
    }
    engine.set(GS_SOUND, track, Float(sound))
    engine.post(.screen, Event.trackOff, track, 0)
    if engine.isOwn(sound: sound) {
      builtIn[track] = sound
      packSounds[track] = ""
    } else {
      packSounds[track] = pack
      // (what plays until the library has the pack's again has to be a sound)
      if builtIn[track] == GlowEngine.punchIns { builtIn[track] = first[track] }
    }
    keepSounds()
  }

  // MARK: a player's second sound

  /// The fingers play its second sound now. (Not while that is a pack's which is still on its way.)
  public func isUp(_ track: Int) -> Bool { atSecond[track] && engine.get(GS_TWO_SOUND, track) >= 0 }
  /// It has one, though it may be on its way.
  public func hasSecond(_ track: Int) -> Bool { track >= 0 && track < GlowStage.tracks && seconds[track] != nil }
  /// The id of the pack sound in one of its places, "" for none.
  public func pack(_ track: Int, second: Bool) -> String { second ? seconds[track]?.pack ?? "" : packSounds[track] }
  public func second(_ t: Int) -> Second? {
    seconds[t].map { s in
      Second(sound: s.sound, pack: s.pack, level: engine.get(GS_TWO_LEVEL, t), pan: engine.get(GS_TWO_PAN, t), knobs: (0..<3).map { engine.get(GS_TWO_MACRO, t | $0 << 2) })
    }
  }

  /// To its other place, or to the one that is said. Notes that are held, and what the loops play, go on as they are.
  public func flip(track: Int, toSecond: Bool? = nil) {
    guard track >= 0 && track < GlowStage.tracks else { return }
    atSecond[track] = toSecond ?? !atSecond[track]
    engine.set(GS_TWO, track, atSecond[track] ? 1 : 0)
  }

  /// One that was taken out, back into the place it left (a pack's: its slot is the app's to fill, as after a launch).
  public func putBack(_ s: Second, track: Int) {
    guard track >= 0 && track < GlowStage.tracks, !hasSecond(track) else { return }
    put(second: s, track: track)
    keepSeconds()
  }
  /// Its second place is empty again. What its loops had there plays in the first sound.
  public func takeOutSecond(track: Int) {
    guard hasSecond(track) else { return }
    flip(track: track, toSecond: false)
    put(second: nil, track: track)
    keepSeconds()
  }

  /// A pack's plays once the app gives it to `setSound`.
  private func put(second s: Second?, track t: Int) {
    let s = s.flatMap { $0.sane(engine) ? $0 : nil }
    seconds[t] = s.map { (sound: $0.sound, pack: $0.pack) }
    if let s = s {
      engine.set(GS_TWO_LEVEL, t, max(0, s.level))
      engine.set(GS_TWO_PAN, t, s.pan)
      for i in 0..<3 { engine.set(GS_TWO_MACRO, t | i << 2, max(0, s.knobs[i])) }
    }
    engine.set(GS_TWO_SOUND, t, Float(s?.sound ?? -1))
    engine.post(.screen, Event.trackOff, t | 4, 0)
  }

  /// What the second sounds are like is kept: also for whoever turned one's knobs on the engine.
  public func keepSeconds() {
    guard let keep = keep else { return }
    let all = (0..<GlowStage.tracks).map { second($0) }
    if all.allSatisfy({ $0 == nil }) { keep.removeObject(forKey: Keys.seconds) } else if let data = try? JSONEncoder().encode(all) { keep.set(data, forKey: Keys.seconds) }
  }

  // MARK: a song's players

  /// What a song keeps of a stage: each track's sound and its place in the mixer. (Who sits where is not the song's.)
  public struct Kept: Codable, Equatable {
    /// The built-in sounds by the engine's numbers, and the pack sounds' ids over them, "" for none (`packSounds`).
    public var sounds: [Int]
    public var packs: [String]
    public var levels: [Float]
    public var pans: [Float]
    public var muted: [Bool]
    /// The second sounds; nil: no player has one, as in a song from before there were any.
    public var seconds: [Second?]?

    init(sounds: [Int], packs: [String], levels: [Float], pans: [Float], muted: [Bool], seconds: [Second?]? = nil) {
      (self.sounds, self.packs, self.levels, self.pans, self.muted, self.seconds) = (sounds, packs, levels, pans, muted, seconds)
    }

    /// (without its sounds it is none; anything else that is missing is as in a new song: `wear`)
    public init(from decoder: Decoder) throws {
      let c = try decoder.container(keyedBy: CodingKeys.self)
      sounds = try c.decode([Int].self, forKey: .sounds)
      packs = try c.decodeIfPresent([String].self, forKey: .packs) ?? []
      levels = try c.decodeIfPresent([Float].self, forKey: .levels) ?? []
      pans = try c.decodeIfPresent([Float].self, forKey: .pans) ?? []
      muted = try c.decodeIfPresent([Bool].self, forKey: .muted) ?? []
      seconds = try? c.decodeIfPresent([Second?].self, forKey: .seconds)
    }

    private enum CodingKeys: String, CodingKey { case sounds, packs, levels, pans, muted, seconds }
  }

  /// What a song has of this stage now.
  public var kept: Kept {
    let two = (0..<GlowStage.tracks).map { second($0) }
    return Kept(sounds: builtIn, packs: packSounds, levels: levels, pans: pans, muted: muted, seconds: two.allSatisfy { $0 == nil } ? nil : two)
  }

  /// What a new song has: a stage as it comes.
  public var fresh: Kept {
    let n = GlowStage.tracks
    return Kept(sounds: first, packs: [String](repeating: "", count: n), levels: GlowStage.start, pans: [Float](repeating: 0, count: n), muted: [Bool](repeating: false, count: n))
  }

  /// Another song's players in place of these: every note lets go, and what makes no sense is as in a new song. A track whose
  /// sound is a pack's plays its built-in one until the app gives it to `setSound`, as after a launch.
  public func wear(_ song: Kept) {
    let new = fresh, n = GlowStage.tracks
    func each<T>(_ all: [T], _ other: [T], _ fits: (T) -> Bool = { _ in true }) -> [T] { (0..<n).map { $0 < all.count && fits(all[$0]) ? all[$0] : other[$0] } }
    builtIn = each(song.sounds, new.sounds) { engine.isOwn(sound: $0) }
    packSounds = each(song.packs, new.packs)
    engine.post(.screen, Event.sustain, 0, 0)
    engine.letGo()
    for track in 0..<n {
      engine.set(GS_SOUND, track, Float(builtIn[track]))
      engine.post(.screen, Event.trackOff, track, 0)
      // (it opens at the first)
      flip(track: track, toSecond: false)
      put(second: song.seconds.flatMap { track < $0.count ? $0[track] : nil }, track: track)
    }
    keepSounds()
    keepSeconds()
    for (track, level) in each(song.levels, new.levels, { $0.isFinite }).enumerated() { setLevel(level, track: track, second: false) }
    for (track, pan) in each(song.pans, new.pans, { $0.isFinite }).enumerated() { setPan(pan, track: track, second: false) }
    for (track, on) in each(song.muted, new.muted).enumerated() { setMuted(on, track: track) }
  }

  /// A player is at another letter of the loops: its sound and its place in the mixer are what it has there. (The engine has them
  /// already: GlowJams.)
  func wears(_ t: Int, sound: Int, pack: String, level: Float, pan: Float, second: (sound: Int, pack: String)?) {
    (builtIn[t], packSounds[t], levels[t], pans[t], seconds[t]) = (sound, pack, level, pan, second)
    keepSounds()
    keepSeconds()
    keep?.set(levels.map { Double($0) }, forKey: Keys.levels)
    keep?.set(pans.map { Double($0) }, forKey: Keys.pans)
  }
  func has(_ t: Int) -> (sound: Int, pack: String, second: (sound: Int, pack: String)?) { (builtIn[t], packSounds[t], seconds[t]) }

  private func keepSounds() {
    keep?.set(builtIn, forKey: Keys.sounds)
    keep?.set(packSounds, forKey: Keys.packs)
  }

  // MARK: the loops

  /// REC for a track: its loop is laid (after a bar of count-in, unless the click is off), or a layer over it; for
  /// the track that is being laid, that closes (a first take on its bar line). The engine lays one loop at a time,
  /// so REC for another track than the one being laid hands over: the one that runs closes as REC closes it (a
  /// layer on the next bar line) and this track's take begins there, by itself (`Picture.next` while that waits).
  /// REC once more for this track before then calls the hand-over off. A count-in moves to this track at once.
  public func record(track: Int) {
    engine.post(.screen, Event.record, max(0, min(GlowStage.tracks - 1, track)), 0)
  }

  /// The track one REC button for the whole stage means: the one being laid (REC closes it), else the one a person
  /// played last, else the selected one.
  public static func recordTrack(recording: Int, playedLast: Int, selected: Int) -> Int {
    recording >= 0 ? recording : playedLast >= 0 ? playedLast : selected
  }

  /// REC from one button for the whole stage: for the track being laid, else for the one a person played last (as
  /// the engine has it at this moment), else for the selected one. The track it was for.
  @discardableResult
  public func record() -> Int {
    let t = GlowStage.recordTrack(recording: laying, playedLast: engine.played?.track ?? -1, selected: selected)
    record(track: t)
    return t
  }

  /// What was laid last on the track is taken back: the layer being laid is called off, else the last layer goes,
  /// or, right after "Keep that", what was kept (its touches can then be kept again).
  public func undo(track: Int) { engine.post(.screen, Event.undo, track, 0) }
  /// The last change to the loops is taken back, whichever track and slot it was in: a loop or a layer that was laid or
  /// kept goes, one that was taken off or cleared comes back (all of them, after `clearAll`). What is being laid is
  /// called off first. As many changes as the engine remembers, one after another (`Picture.canUndo`).
  public func undo() { engine.post(.screen, Event.step, 0, 0) }
  /// What `undo()` took back last is done again (`Picture.canRedo`). A new change to the loops forgets it.
  public func redo() { engine.post(.screen, Event.step, 1, 0) }
  /// Right after a "Keep that" which set the tempo to the player's own speed (`Picture.tempoBefore`): the tempo there was
  /// before, and the loop on its bars.
  public func stay() { engine.post(.screen, Event.stay, 0, 0) }
  /// The loop a track plays goes: the one in the slot it is at. Its other slots stay as they are.
  public func clear(track: Int) { engine.post(.screen, Event.clear, track, 0) }
  /// One of a track's loops goes, wherever it is: the one in the slot the track is at (as `clear(track:)`), or one
  /// that waits in another slot, which the track need not go to first. A switch that was queued to it is called off.
  public func clear(track: Int, slot: Int) {
    guard track >= 0, track < GlowStage.tracks, slot >= 0, slot < GlowStage.slots else { return }
    engine.post(.screen, Event.clearSlot, track, slot)
  }
  /// Every loop goes, in every slot of every track.
  public func clearAll() { engine.post(.screen, Event.clearAll, 0, 0) }
  /// The loops play from the top, or stop.
  public func transport(play: Bool) { engine.post(.screen, Event.transport, play ? 1 : 0, 0) }

  /// One of a track's twelve loops comes in on the clock's next bar line, from its own first bar, and the one that
  /// played waits in its slot as it is; with the clock standing it comes in at once (and what is queued when the
  /// loops are stopped comes in then). An empty slot makes the track quiet there, ready for REC. The slot the track
  /// is at calls the switch off, and so does the queued one asked for again: a finger's tap on it. The engine
  /// judges "again", in the order the asks come, so two taps before the next picture is taken are two taps.
  /// `again: false`: the slot is asked for plainly and stays asked for however often, for a screen that means
  /// that slot whatever was asked before. A track that is being laid keeps its slot until that has closed, and goes
  /// on the first bar line after it (`Strip.switchWaits`).
  public func queue(track: Int, slot: Int, again: Bool = true) {
    guard track >= 0, track < GlowStage.tracks, slot >= 0, slot < GlowStage.slots else { return }
    engine.post(.screen, Event.queue, track, again ? 128 + slot : slot)
  }

  /// The same slot on every track that has a loop in it, on one bar line: a set of loops, a part of a song. A track
  /// whose slot of that number is empty plays on with what it has; one that is there already stays, and a switch
  /// that waited on it is called off.
  public func queueSet(_ slot: Int) {
    guard slot >= 0, slot < GlowStage.slots else { return }
    engine.post(.screen, Event.queueSet, slot, 0)
  }

  /// "Keep that": the phrase just played on the track becomes a loop, though REC was never pressed. The phrase is
  /// what was played since the track's last rest of a bar or more, never what was kept or laid by REC before. It
  /// starts on the bar line before its first touch (the clock standing: that touch is beat one) and goes round in
  /// as many bars as it takes, or as asked: 1, 2, 4 or 8, and with loops already the first loop's bars or 2, 4 or
  /// 8 times as many; a longer one keeps its last bars. It goes into the slot the track is at when that is empty,
  /// and plays on at once, in time (the clock starts if it stood); else into the next empty slot, where it waits
  /// (`queue`). With no loop at all and the clock standing, the tempo becomes the speed it was played at, when that can be
  /// told (`Picture.tempoBefore`, `stay`). `undo` takes it back. A track that is being laid keeps nothing: REC has what is played on it.
  /// The slot it goes to, as the newest picture has the slots (`Slots.free`); nil: every slot is full, or the track
  /// is being laid. The engine says what came of it (`Picture.said`): kept in which slot and how many bars, every
  /// slot full, or nothing played.
  @discardableResult
  public func keep(track: Int, bars: Int? = nil) -> Int? {
    guard track >= 0, track < GlowStage.tracks else { return nil }
    engine.post(.screen, Event.keep, track, max(0, min(64, bars ?? 0)))   // (at most eight times a first loop of eight)
    return laying == track ? nil : slotsNow[track].free
  }
  public func setTempo(_ beats: Double) { engine.set(GS_TEMPO, 0, Float(max(40, min(240, beats)))) }
  /// When the loops' click sounds (GS_CLICK: recording, always, the count-in only, off).
  public func setClick(_ mode: Int) { engine.set(GS_CLICK, 0, Float(mode)) }

  /// The FX pad's whole-pad mask (GS_FX_MASK, AG_HUB, ADR-001 D8): one bit a track, 1 = that track's dry goes through the
  /// shared effects and the FX pad, 0 = its dry after them. 15 (all through) as it comes; only the four tracks' bits are kept.
  public var fxMask: Int {
    get { engine.fxMask }
    set { engine.fxMask = newValue }
  }

  // MARK: the Drums generator (the groove; AG_HUB, ADR-001 Slice 1)

  /// The groove's settings as the engine has them (GS_GV_*).
  public func groove() -> HubDrums {
    var d = HubDrums()
    d.track = max(0, min(GlowStage.tracks - 1, Int(engine.get(GS_GV_TRACK))))
    d.style = Int(engine.get(GS_GV_STYLE))
    for g in 0..<HubDrums.groups { d.density[g] = Double(engine.get(GS_GV_DENS, g)) }
    d.swing = Double(engine.get(GS_GV_SWING))
    d.vary = Double(engine.get(GS_GV_VARY))
    d.lanes = UInt32(max(0, engine.get(GS_GV_LANES))) & 0xFFFF
    return d
  }

  /// Sets the groove's style, four faders, swing, vary and lanes (GS_GV_*): the screens' copy has them at once, the
  /// audio thread before its next 32 frames.
  public func setGroove(_ d: HubDrums) {
    let styles = max(1, Int(engine.get(GS_N_GROOVE_STYLES)))
    engine.set(GS_GV_TRACK, 0, Float(max(0, min(GlowStage.tracks - 1, d.track))))
    engine.set(GS_GV_STYLE, 0, Float(max(0, min(styles - 1, d.style))))
    for g in 0..<HubDrums.groups {
      engine.set(GS_GV_DENS, g, Float(max(0, min(1, g < d.density.count ? d.density[g] : 0))))
    }
    engine.set(GS_GV_SWING, 0, Float(max(0, min(1, d.swing))))
    engine.set(GS_GV_VARY, 0, Float(max(0, min(1, d.vary))))
    engine.set(GS_GV_LANES, 0, Float(d.lanes & 0xFFFF))
  }

  /// A kit track's pads as parts (GS_PARTS_ON and each pad's role from its name), so that the groove can play it.
  /// The screens' copy has them at once: glow_groove_notes reads that one.
  public func prepareDrums(track: Int) {
    guard track >= 0, track < GlowStage.tracks else { return }
    let sound = Int(engine.get(GS_SOUND, track))
    guard engine.soundIsKit(sound) else { return }
    engine.set(GS_PARTS_ON, track, 1)
    for pad in 0..<HubDrums.pads {
      let role = HubDrums.role(forPadName: engine.kitPadName(sound, pad: pad), pad: pad)
      engine.set(GS_PART_ROLE, track | (pad << 2), Float(role.rawValue))
    }
  }

  /// The groove plays the kit track's parts from the top (PE_GROOVE 1: the clock starts, or the groove joins it).
  /// The track's parts are made ready first. False: that track's sound is not a kit.
  @discardableResult
  public func startGroove(track: Int) -> Bool {
    guard track >= 0, track < GlowStage.tracks else { return false }
    guard engine.soundIsKit(Int(engine.get(GS_SOUND, track))) else { return false }
    prepareDrums(track: track)
    engine.set(GS_GV_TRACK, 0, Float(track))
    engine.post(.screen, Event.groove, 1, 0)
    return true
  }

  /// The groove stops (PE_GROOVE 0); the loops on the clock play on.
  public func stopGroove() { engine.post(.screen, Event.groove, 0, 0) }

  /// The groove's fill while held (PE_FILL).
  public func setFill(_ on: Bool) { engine.post(.screen, Event.fill, on ? 1 : 0, 0) }

  /// Writes the groove's notes over `bars` bars into the track's next free slot, as one undo step (SAY_WRITTEN says
  /// which; SAY_SLOTS_FULL if every slot is full): the slot the track is at when it is empty, and the groove stops in
  /// the block the loop starts; else the next empty slot, where it waits. The slot written; nil: none (being laid,
  /// no kit, nothing played, more notes than a loop holds, or the engine busy).
  @discardableResult
  public func write(track: Int, bars: Int) -> Int? {
    guard track >= 0, track < GlowStage.tracks, bars >= 1, bars <= 64, laying != track else { return nil }
    // (every loop is one, two, four or eight times as long as the first one: any other length is no loop here)
    guard firstNow == 0 || [1, 2, 4, 8].contains(where: { bars == firstNow * $0 }) else { return nil }
    guard engine.soundIsKit(Int(engine.get(GS_SOUND, track))) else { return nil }
    prepareDrums(track: track)
    // (the notes are asked for this track; a groove that plays another player's kit goes on doing that)
    let before = engine.get(GS_GV_TRACK)
    engine.set(GS_GV_TRACK, 0, Float(track))
    defer { if before != Float(track) { engine.set(GS_GV_TRACK, 0, before) } }
    guard let notes = engine.grooveNotes(bars: bars) else { return nil }
    let at = slotsNow[track].at
    let free = slotsNow[track].free
    let slot = free ?? at
    let live: Int32 = free != nil && free! == at ? 1 : 0      // (the live slot when empty: the groove hands over)
    let sent = engine.putLoop(track: track, slot: slot, bars: bars, notes: notes, flags: live)
    return free != nil && sent == 1 ? slot : nil
  }

  // MARK: for the screen

  /// The engine's newest picture of what plays (ipad/core/glue.c g_snap), for whoever draws more often than `picture` is asked for.
  @discardableResult
  public func look() -> [Float] {
    if let newer = engine.snapshot() { snap = newer }
    return snap
  }

  /// Where each player's five touches go; an empty list: as its sound was made.
  public var ways = [[GlowWay]](repeating: [], count: GlowStage.tracks) { didSet { if ways != oldValue { send() } } }
  /// What the engine was told of them last, for each player its knobs.
  private var sent = [[Float]](repeating: [], count: GlowStage.tracks)
  /// A touch that moves another knob moves it as the hand goes: what the hands do now is put onto the sounds.
  private func send() {
    for t in 0..<GlowStage.tracks where !ways[t].isEmpty || !sent[t].isEmpty {
      let now = GlowLand.adds(ways[t], hand: GlowLand.hand(of: snap, track: t).touches)
      for k in now.indices where sent[t].isEmpty ? now[k] != 0 : now[k] != sent[t][k] { engine.set(GS_SHAPE, t | k << 2, now[k]) }
      sent[t] = ways[t].isEmpty ? [] : now
    }
  }

  /// What the screen shows now, read from the engine and its newest picture of what plays.
  public func picture() -> Picture {
    engine.pump()
    look()
    send()
    var p = Picture()
    p.selected = selected
    p.tempo = Double(engine.get(GS_TEMPO))
    p.click = Int(engine.get(GS_CLICK))
    let n = GlowStage.tracks
    var strips = (0..<n).map { Strip(track: $0) }
    for t in 0..<n {
      let sound = Int(engine.get(GS_NOW_SOUND, t)), up = isUp(t)
      let grid = engine.grid(track: t)
      strips[t].title = Seat(rawValue: t)?.title ?? GlowStage.extra
      strips[t].sound = sound
      strips[t].name = engine.soundName(sound)
      strips[t].kit = grid.kit
      strips[t].colour = engine.soundColour(sound, 0)
      strips[t].level = up ? engine.get(GS_TWO_LEVEL, t) : levels[t]
      strips[t].pan = up ? engine.get(GS_TWO_PAN, t) : pans[t]
      (strips[t].hasSecond, strips[t].second, strips[t].atSecond) = (hasSecond(t), up, atSecond[t])
      strips[t].muted = muted[t]
      strips[t].side = grid.side
      strips[t].fills = grid.fills
      strips[t].notes = grid.notes
    }
    for source in sources {
      let t = seats[source.id]?.rawValue ?? n - 1
      strips[t].instruments.append(source)
    }
    // (the seats' surfaces that are touch layouts: each on its track, in its layout, with the pedal as it is)
    let hold: Bool? = snap.count > 4 ? snap[4] != 0 : nil
    for seat in Seat.allCases {
      guard let touch = glass[seat.rawValue] else { continue }
      let chosen = layouts[seat.rawValue]
      strips[seat.rawValue].layout = touch.follow(track: seat.rawValue, layout: chosen < 0 ? nil : chosen, hold: hold)
    }
    p.playedLast = engine.played?.track ?? -1
    // The engine's picture (ipad/core/glue.c g_snap; ipad/core/engine.js readSnap reads it the same way): sixteen
    // numbers, eight a voice, two an effect, three places of the arp, five meters, then the tracks' peaks, the
    // clock and the loops.
    var o = 16 + voices * 8
    if snap.count >= o + effects * 2 + 52 {
      for v in 0..<voices {
        let at = 16 + v * 8
        let t = Int(snap[at]), note = Int(snap[at + 1])
        guard t >= 0 && t < n && note >= 0 && snap[at + 5] > 0.01 else { continue }
        if !strips[t].sounding.contains(note) { strips[t].sounding.append(note) }
        strips[t].loud[note] = max(strips[t].loud[note] ?? 0, snap[at + 5])
      }
      let arps = Int(snap[12])
      for t in 0..<n where arps >> t & 1 != 0 && voices >= n * 3 { strips[t].arp = (0..<3).map { Int(snap[16 + (t * 3 + $0) * 8 + 6]) } }
      p.hold = snap[4] != 0
      o += effects * 2 + 3 + 5
      for t in 0..<n { strips[t].peak = max(0, min(1, snap[o + t])) }
      p.playing = snap[o + 9] != 0
      p.grooveOn = snap[o + 5] != 0
      p.grooveFill = snap[o + 8] != 0
      p.beat = Int(snap[o + 10])
      p.countIn = Int(snap[o + 12])
      p.bar = Int(snap[o + 13])
      o += 14
      p.recording = Int(snap[o])
      let closesAt = Int(snap[o + 1])
      p.memory = Int(snap[o + 2])
      let code = Int(snap[o + 4]), argument = Int(snap[o + 5]), count = Int(snap[o + 6])
      if count != saidCount {
        if saidCount >= 0 {
          saidText = GlowStage.said(code, argument)
          saidNow = (code, argument)
          saidAt = Date()
        }
        saidCount = count
      }
      o += 7
      for t in 0..<n {
        var loop = Loop(state: LoopState(rawValue: Int(snap[o + t * 4])) ?? .empty, bars: Int(snap[o + t * 4 + 1]),
                        layers: Int(snap[o + t * 4 + 2]), position: Double(snap[o + t * 4 + 3]) / 256)
        if loop.state == .recording {                   // (a first take: the clock's bar is its own, 1 and up)
          loop.bar = p.bar
          loop.closesAt = t == p.recording ? closesAt : 0
        } else if loop.bars > 0 && p.playing {
          loop.bar = min(loop.bars, Int(loop.position * Double(loop.bars)) + 1)
        }
        strips[t].loop = loop
      }
      laying = p.recording
      // The loop slots' numbers, past that tail (glue.c, native). Fourteen a track: the slot it is at, the one
      // queued (-1: none) and each slot's bars. Then nine: the beats to the switch (-1: none waits), the first
      // loop's bars, the bars the take being laid would close on, the track REC was handed to; Undo and Redo would
      // do something; the tempo the player itself set last, how often it did, and the one before a keep set it.
      let each = 2 + GlowStage.slots
      let past = 16 + voices * 8 + effects * 2 + 52 + n * each
      if snap.count >= past + 9 {
        p.canUndo = snap[past + 4] != 0
        p.canRedo = snap[past + 5] != 0
        p.tempoBefore = Double(snap[past + 8])
        // (the player set the tempo itself: the settings, which the screens read and keep, follow)
        let found = Int(snap[past + 7])
        if found != foundCount {
          if found > 0, snap[past + 6] > 0 {
            setTempo(Double(snap[past + 6]))
            p.tempo = Double(engine.get(GS_TEMPO))
          }
          foundCount = found
        }
        for t in 0..<n {
          let at = past - (n - t) * each
          let queued = Int(snap[at + 1])
          strips[t].slots.at = max(0, min(GlowStage.slots - 1, Int(snap[at])))
          strips[t].slots.queued = queued >= 0 && queued < GlowStage.slots ? queued : nil
          strips[t].slots.bars = (0..<GlowStage.slots).map { max(0, Int(snap[at + 2 + $0])) }
        }
        // (the engine counts no beats for a slot queued on the track being laid: it does not go on that line)
        p.beatsToSwitch = snap[past] >= 0 ? Double(snap[past]) : nil
        // (the punch-ins stand after those nine: the pads that are held, the one that plays, how far it is leaned into)
        if snap.count >= past + 12 { p.punches = Punches(down: Int(snap[past + 9]), now: Int(snap[past + 10]), step: Int(snap[past + 11])) }
        p.letters = GlowLetters(snap, from: past + 13) ?? GlowLetters()
        let first = Int(snap[past + 1]), take = Int(snap[past + 2]), to = Int(snap[past + 3])
        p.firstBars = first
        firstNow = first
        if p.recording >= 0 && p.recording < n {
          let was = strips[p.recording].loop.state
          if was == .recording {
            strips[p.recording].loop.closesNow = take
            strips[p.recording].loop.closesAlone = engine.get(GS_LOOPS_LETTERS) != 0 ? GlowLetters.longest : first > 0 ? 8 * first : 8
          }
          if to >= 0 && to < n && to != p.recording && (was == .recording || was == .layering) {
            p.next = Next(closing: p.recording, asked: to, was: was)
          }
        }
      } else {                                         // (an engine with one loop a track: it is the first slot's)
        for t in 0..<n { strips[t].slots.bars[0] = strips[t].loop.bars }
      }
      slotsNow = strips.map { $0.slots }
      // (a player that went to another letter has other sounds and levels there: the picture once more, with them)
      if jams.follow(slotsNow, self) { return picture() }
    }
    for t in 0..<n { strips[t].sounding.sort() }
    p.strips = strips
    if Date().timeIntervalSince(saidAt) < GlowStage.stays(saidNow.code) {
      p.said = saidText
      p.saidCode = saidNow.code
      p.saidArgument = saidNow.argument
    }
    return p
  }

  /// How long a message of the player's is on the screen, in seconds: longer when a way back stands beside it (a loop
  /// kept or gone, a step back).
  public static func stays(_ code: Int) -> Double { [12, 13, 23, 25].contains(code) ? 8 : 3.5 }

  /// `Picture.next` in words, with the seats' names: what closes where, and whose take begins there.
  public static func said(_ next: Next) -> String {
    func name(_ track: Int) -> String { Seat(rawValue: track)?.title ?? GlowStage.extra }
    let then = ": then " + name(next.asked) + " is laid"
    return name(next.closing) + (next.was == .layering ? " layer closes on the bar line" : " closes on its bar line") + then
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
    case 5: return who + (n > 0 ? "CLOSES AT " + bars(n) : "CLOSES ON THE BAR LINE")   // (a layer handed over)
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
    // ("Keep that", which no screen of the stage asks for yet: the track, its slot times 16, its bars times 256, and
    // times 65536 the tempo when it set that)
    case 23: return who + "KEPT IN SLOT \((argument >> 4 & 15) + 1) · " + bars(argument >> 8 & 255)
    case 24: return who + "EVERY SLOT FULL"
    case 25: return who + (argument >> 8 & 1 != 0 ? "DONE AGAIN" : "UNDONE")
    case 26: return who + "WRITTEN IN SLOT \((argument >> 4 & 15) + 1) · " + bars(argument >> 8 & 255)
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
