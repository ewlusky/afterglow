// AFTERGLOW for the iPhone – the app's state: the engine, the song, the tracks' sounds, the loops, a person's packs and
// instruments. The screens show it and call it; it is the iPad page (ipad/afterglow/afterglow.js) in Swift.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import AVFoundation
import ImageIO
import SwiftUI
import UIKit
import GlowKit
import GlowCore

/// A built-in sound, as the browser lists it.
struct BuiltIn: Identifiable, Equatable {
  let id: Int
  let name: String
  let category: Int
  let isKit: Bool
  let colours: [RGB]
  /// What its macros do, or (a kit) the first of its pads.
  let about: String
}

/// What a track shows of its sound.
struct TrackLook: Equatable {
  var name = ""
  /// Its category, or its pack and category (one's own), or LOADING.
  var detail = ""
  var colours: [RGB] = [Palette.unknown, Palette.unknown]
  var macros = ["MACRO 1", "MACRO 2", "MACRO 3"]
  var isKit = false
  var loading = false
  var mine = false

  /// The track's own colour: half way between its sound's two.
  var colour: RGB { colours[0].mix(colours.count > 1 ? colours[1] : colours[0], 0.5) }
}

/// The grid of the track on view, as the screen paints it and a Lightpad shows it.
struct GridLook: Equatable {
  var side = 5
  var kit = false
  /// Row 0 at the bottom: `notes[row * side + column]`.
  var notes: [Int] = Array(repeating: -1, count: 25)
  var fills: [RGB] = Array(repeating: Palette.panel, count: 25)
  /// A kit's pads: what each is.
  var labels: [String] = []
}

/// A loop slot of a track: whether it holds a loop, and how many bars it goes round in.
struct LoopSlot: Equatable {
  let filled: Bool
  let bars: Int
}

/// A track's loop slots (always 12, as NOISE had a sound's), the one it plays (nil: that slot is empty) and the one
/// waiting for the bar line.
struct TrackLoops: Equatable {
  static let slots = 12
  let slots: [LoopSlot]
  let playing: Int?
  let queued: Int?
  static let none = TrackLoops(slots: Array(repeating: LoopSlot(filled: false, bars: 0), count: TrackLoops.slots), playing: nil, queued: nil)
}

/// A short message over the screen (the player's, or the app's).
struct Toast: Equatable, Identifiable {
  let id: Int
  let text: String
}

/// What changes every picture: read by the grid and the loop squares as they draw, never published to SwiftUI.
final class Live {
  var snap = Snap()
  /// Each cell of the grid lit by what plays (0 ... 1), and the light's colour.
  var glow: [Float] = Array(repeating: 0, count: 25)
  var glowColour = RGB.white
  /// The tracks' meters, falling back slowly.
  var meters: [Float] = [0, 0, 0, 0]
  /// Called when the grid's light changed (the grid wakes to draw it).
  var onGlow: (() -> Void)?
  /// Called on every beat of the clock.
  var onBeat: (() -> Void)?
}

final class Afterglow: ObservableObject {
  static let tracks = Song.tracks

  @Published private(set) var status = "Starting the sound"
  @Published private(set) var ready = false
  @Published private(set) var song: Song
  @Published private(set) var looks: [TrackLook] = Array(repeating: TrackLook(), count: Afterglow.tracks)
  @Published private(set) var grid = GridLook()
  @Published private(set) var transport = Transport()
  @Published private(set) var toast: Toast?
  @Published var showMixer = false {
    didSet { if showMixer != oldValue { onRelease?() } }
  }
  /// The sheet over the screen, if any.
  enum Sheet: Int, Identifiable {
    case sounds, instruments
    var id: Int { rawValue }
  }
  @Published var sheet: Sheet?
  /// Each track's loop slots. (For now the engine has one loop a track: it is slot 0, the other 11 stay empty.)
  @Published private(set) var loops: [TrackLoops] = Array(repeating: .none, count: Afterglow.tracks)
  /// The room dense from its first moment (GS_ROOM_DENSE): off is the room as it was, on the one to be judged by ear
  /// (a trial until Evan picks one: not kept with the song).
  @Published var smoothRoom = false {
    didSet { engine?.set(GS_ROOM_DENSE, 0, smoothRoom ? 1 : 0) }
  }

  /// What is heard, as a sound file (Look/TakeViews.swift).
  private(set) lazy var takes = Takes(host) { [weak self] in self?.say($0) }

  // the library
  @Published private(set) var packs: [GlowPack] = [] { didSet { libraryAge += 1 } }
  /// Another number whenever `packs` is another: what was made ready from them is out of date then.
  private(set) var libraryAge = 0
  /// Every pack there is, turned on or not, as the packs' page shows them (Packs.swift), and who of the four plays a stand-in
  /// because the pack of its sound is gone.
  @Published private(set) var cards: [PackCard] = []
  @Published private(set) var wanting: [(player: Int, sound: String, pack: String)] = []
  private(set) var rack = PackRack()
  /// The sounds of the packs that are on, by the shelf each pack says they stand on, and what it says of each.
  private(set) var shelved: [Shelf: [GlowPackSound]] = [:]
  private(set) var lines: [String: PackLine] = [:]
  @Published private(set) var unread: [GlowLibrary.Unread] = []
  /// The library's effects, curves and modulators.
  @Published private(set) var modules: [GlowModule] = []
  @Published private(set) var libraryNote = ""
  @Published private(set) var adding = false

  // instruments, and what the device reports
  @Published private(set) var sources: [GlowMIDI.Source] = []
  @Published private(set) var facts: [(String, String)] = []

  private(set) var builtIns: [BuiltIn] = []
  private(set) var categories: [String] = []
  private(set) var keyNames: [String] = (0..<12).map { "\($0)" }
  private(set) var scaleNames: [String] = ["MAJOR"]
  /// The scales in the order the menu lists them (each still known by its number, as a saved song keeps it).
  private(set) var scaleMenu: [Int] = [0]
  private(set) var clickNames: [String] = ["RECORDING", "ALWAYS", "COUNT-IN", "OFF"]
  let live = Live()
  /// The grid lets every finger go (the track or its sound changed, the mixer came up).
  var onRelease: (() -> Void)?

  private let host = GlowHost()
  private let library = GlowLibrary()
  /// Which packs are on: the device keeps it, not a song.
  private static let onKey = "packs.on"
  private let covers = NSCache<NSString, UIImage>()
  /// iOS's leave to go on adding for a moment when the app is left.
  private var addingPass = UIBackgroundTaskIdentifier.invalid
  /// What is being brought back for the tracks: the newest asks for it all, if one did.
  private var bringing = (count: 0, all: false)
  private var taster: AVAudioPlayer?, tasting = 0
  private let store = SongStore()
  private var places: GlowPlaces?
  private var slots: GlowSlots?
  private var midi: GlowMIDI?
  private(set) var engine: GlowEngine?
  private var defaults: [Int] = [0, 1, 2, 3]
  private var voices = 0
  private var fxSlots = 0
  private var ticker: CADisplayLink?
  private var watching: [NSObjectProtocol] = []
  private var sayCount = -1
  private var foundCount = 0
  private var toastCount = 0
  private var toastHide: DispatchWorkItem?
  /// One's own sounds on the tracks: the one that plays (its library entry), and the one on its way.
  private var mineNow: [GlowPackSound?] = Array(repeating: nil, count: Afterglow.tracks)
  private var mineWait: [GlowPackSound?] = Array(repeating: nil, count: Afterglow.tracks)
  private var loads = Array(repeating: 0, count: Afterglow.tracks)
  private var libraryRead = false
  private var factsWanted = false
  private var worstLoad = 0.0                          // (the worst block from the last look at the page to the end of this one)

  init() {
    song = Song(defaults: [0, 1, 2, 3])
    // (the tests run inside the app: there it starts nothing, they make their own engines and their own MIDI)
    if ProcessInfo.processInfo.environment["XCTestConfigurationFilePath"] != nil {
      status = "Under test"
      return
    }
    host.start { [weak self] result in
      guard let self = self else { return }
      switch result {
      case .failure(let error): self.status = "No sound yet. Trying again. (\(error.localizedDescription))"
      case .success(let engine): self.begin(engine)
      }
    }
  }

  deinit {
    ticker?.invalidate()
    watching.forEach { NotificationCenter.default.removeObserver($0) }
  }

  // MARK: starting

  private func begin(_ engine: GlowEngine) {
    self.engine = engine
    voices = Int(engine.get(GS_N_VOICES, 0))
    fxSlots = Int(engine.get(GS_N_FX_SLOTS, 0))
    defaults = (0..<Afterglow.tracks).map { Int(engine.get(GS_SOUND, $0)) }
    builtIns = (0..<engine.builtinCount).map { s in
      let kit = engine.soundIsKit(s)
      let about = kit
        ? (0..<16).map { engine.kitPadName(s, pad: $0) }.filter { !$0.isEmpty }.prefix(5).joined(separator: " · ")
        : (0..<3).map { engine.macroName(s, $0) }.filter { !$0.isEmpty }.joined(separator: " · ")
      return BuiltIn(id: s, name: engine.soundName(s), category: engine.soundCategory(s), isKit: kit,
                     colours: [RGB(engine.soundColour(s, 0)), RGB(engine.soundColour(s, 1))], about: about)
    }
    categories = (0..<GlowEngine.categoryCount).map { engine.categoryName($0) }
    keyNames = (0..<12).map { engine.keyName($0) }
    scaleNames = (0..<engine.scaleCount).map { engine.scaleName($0) }
    scaleMenu = engine.scaleMenu.filter { $0 >= 0 && $0 < scaleNames.count }
    if scaleMenu.isEmpty { scaleMenu = Array(0..<scaleNames.count) }
    clickNames = (0..<GlowEngine.clickCount).map { engine.clickName($0) }

    var song = store.load() ?? Song(defaults: defaults)
    song.tidy(sounds: builtIns.count, scales: scaleNames.count, defaults: defaults)
    self.song = song
    applyAll()

    let slots = GlowSlots(engine: engine)
    slots.tracks = Afterglow.tracks
    slots.turned = { [weak self] in self?.song.turned[GlowPackSound.base(of: $0)] ?? [:] }
    slots.onChange = { [weak self] in self?.say("Memory was short: sounds no track plays were let go") }
    self.slots = slots
    let places = GlowPlaces(engine: engine)
    places.turned = { [weak self] in self?.song.turned[$0] ?? [:] }
    places.onFailure = { [weak self] name, error in self?.say("\(name): \(error.localizedDescription)") }
    self.places = places
    wearStrips()

    let midi = GlowMIDI(engine: engine)
    midi?.tracks = Afterglow.tracks
    midi?.onChange = { [weak self] in self?.sources = self?.midi?.sources ?? [] }
    midi?.onSide = { [weak self] in
      guard let self = self else { return }
      self.select((self.song.selected + 1) % Afterglow.tracks)      // the Lightpad's side button: the next track
    }
    self.midi = midi
    sources = midi?.sources ?? []
    // (in the background the sound stays awake while somebody can still play it: GlowHost)
    host.instrumentConnected = { [weak self] in !(self?.sources.isEmpty ?? true) }
    host.onChange = { [weak self] in self?.readFacts() }

    // (the app was ended while one was being made)
    takes.rescue()

    // (the loops come back stopped: they play on the tracks' sounds and at the tempo that were just put back)
    host.keepLoops { [weak self] in self?.say($0) }
    host.loopsFollowKey()

    let center = NotificationCenter.default
    // (zips may have come into the folder while the app was away: through the Files app, or over a cable)
    watching.append(center.addObserver(forName: UIApplication.didBecomeActiveNotification, object: nil, queue: .main) { [weak self] _ in
      self?.lookAtLibrary()
      self?.ticker?.isPaused = false
    })
    watching.append(center.addObserver(forName: UIApplication.didEnterBackgroundNotification, object: nil, queue: .main) { [weak self] _ in
      guard let self = self else { return }
      self.store.flush(self.song)
      self.ticker?.isPaused = true
      self.onRelease?()
    })

    let link = CADisplayLink(target: Ticker(self), selector: #selector(Ticker.tick))
    link.preferredFrameRateRange = CAFrameRateRange(minimum: 30, maximum: 60, preferred: 60)
    link.add(to: .main, forMode: .common)
    ticker = link

    ready = true
    status = "Playing"
    lookAtLibrary()
#if DEBUG
    shot()
#endif
  }

#if DEBUG
  /// For the pictures CI takes of the screens (.github/workflows/screens.yml, by hand): the state to show, named by the launch's
  /// environment (AFTERGLOW_SHOT). Not in a release build.
  private func shot() {
    guard let what = ProcessInfo.processInfo.environment["AFTERGLOW_SHOT"] else { return }
    switch what {
    case "play": phrase(true)
    case "mix": showMixer = true
    case "sounds", "found": sheet = .sounds
    case "instruments": sheet = .instruments
    case "kit":
      if let kit = builtIns.first(where: { $0.isKit }) {
        choose(builtIn: kit.id, track: 3)
        select(3)
      }
    default: break
    }
  }
#endif

  /// Every setting of the song to the engine (both its copies), and the track on view.
  private func applyAll() {
    guard let engine = engine else { return }
    for t in 0..<Afterglow.tracks {
      let tr = song.tracks[t]
      engine.set(GS_SOUND, t, Float(tr.sound))
      for i in 0..<3 { engine.set(GS_MACRO, t | (i << 2), Float(tr.macros[i])) }
      engine.set(GS_LEVEL, t, Float(tr.level))
      engine.set(GS_MUTE, t, tr.mute ? 1 : 0)
      engine.set(GS_TR_OCT, t, Float(tr.octave))
      engine.set(GS_CH_ON, t, tr.chords ? 1 : 0)
      engine.set(GS_ARP_ON, t, tr.arp ? 1 : 0)
    }
    engine.set(GS_KEY, 0, Float(song.key))
    engine.set(GS_SCALE, 0, Float(song.scale))
    engine.set(GS_TEMPO, 0, Float(song.tempo))
    engine.set(GS_VOLUME, 0, Float(song.volume))
    // (room for four players: a fader moves its own alone, and nobody pushes the rest away: glowcore.h)
    engine.set(GS_MIX_DB, 0, Float(GLOW_APPS_MIX_DB))
    engine.set(GS_PAD_NOTES, 0, song.hide ? 1 : 0)
    engine.set(GS_CLICK, 0, Float(song.click))
    // (every voice there is: four players with pads and long tails need more than the 24 an engine begins with)
    engine.set(GS_VOICE_LIMIT, 0, engine.get(GS_N_VOICES, 0))
    engine.set(GS_ROOM_DENSE, 0, smoothRoom ? 1 : 0)
    wearStrips()
    shaped = Array(repeating: [], count: Afterglow.tracks)        // (all of them: it may be an engine that was told nothing)
    wearKnobs()
    engine.select(track: song.selected)
    for t in 0..<Afterglow.tracks { readLook(t) }
    readGrid()
  }

  // MARK: another song (Look/SongKeeper.swift says when)

  /// The loops as their file has them, once it has them all; nil when they could not all be kept.
  func keepLoops(_ done: @escaping (Data?) -> Void) {
    guard let loops = host.loops else { return done(nil) }
    loops.flush { [weak loops] in done(loops?.whole) }
  }
  /// The same, if it is so now.
  var loopsKept: Data? { host.loops?.whole }
  func newSong() -> Song {
    var new = Song(defaults: defaults)
    // (how loud this device is, and when the click sounds, are the player's, not the song's)
    (new.volume, new.click) = (song.volume, song.click)
    return new
  }

  /// Another song in place of this one: its loops, stopped, then its settings and sounds (`next`, asked for once the loops are
  /// in). `done(false)`: its loops could not be put in, or there are newer ones here than `old`, which were put away; nothing
  /// has changed.
  func wear(loops: Data, old: Data?, _ next: @escaping () -> Song, _ done: @escaping (Bool) -> Void) {
    guard let kept = host.loops else { return done(false) }
    if transport.phrase { phrase(false) }
    onRelease?()
    kept.replace(with: loops, old: old) { [weak self] ok in
      guard let self = self, ok, let engine = self.engine else { return done(false) }
      var next = next()
      self.sustain(false)
      engine.post(.screen, PE.groove, 0, 0)
      engine.letGo()
      for t in 0..<Afterglow.tracks {
        engine.post(.screen, PE.trackOff, t, 0)
        self.loads[t] += 1                             // (a sound still on its way was the other song's)
        self.mineNow[t] = nil
        self.mineWait[t] = nil
      }
      next.tidy(sounds: self.builtIns.count, scales: self.scaleNames.count, defaults: self.defaults)
      self.song = next
      self.store.flush(next)
      self.applyAll()
      if self.libraryRead { self.bringMine(all: true) }
      done(true)
    }
  }

  private func change(_ edit: (inout Song) -> Void) {
    edit(&song)
    store.save(song)
  }

  // MARK: what plays (the display's own pace, up to 60 times a second)

  fileprivate func tick() {
    guard let engine = engine else { return }
    engine.pump()
    guard let raw = engine.snapshot(), let s = Snap(raw, voices: voices, fxSlots: fxSlots) else { return }
    let beats = s.beat != live.snap.beat || s.bar != live.snap.bar
    live.snap = s
    let t = Transport(s)
    if t != transport { transport = t }
    let l = (0..<Afterglow.tracks).map { t -> TrackLoops in
      let slots = s.slotBars[t].map { LoopSlot(filled: $0 > 0, bars: $0) }
      let p = s.slot[t], q = s.queued[t]
      return TrackLoops(slots: slots, playing: p >= 0 && p < slots.count && slots[p].filled ? p : nil,
                        queued: q >= 0 && q < slots.count ? q : nil)
    }
    if l != loops { loops = l }
    for i in 0..<Afterglow.tracks { live.meters[i] = max(s.peak[i], live.meters[i] * 0.8) }
    if s.sayCount != sayCount {
      if sayCount >= 0 { say(Say.text(code: s.say, arg: s.sayArg), for: GlowStage.stays(s.say)) }
      sayCount = s.sayCount
    }
    // (the player set the speed itself: the settings, and what is kept of them, follow)
    if s.foundCount != foundCount {
      if s.foundCount > 0, s.foundTempo > 0 { setTempo(Int(s.foundTempo.rounded())) }
      foundCount = s.foundCount
    }
    // the grid: the notes of the track on view light their pads (a loop's and the arp's too: follow the light)
    let g = grid, sel = song.selected
    var glow = [Float](repeating: 0, count: g.side * g.side)
    for v in s.voices where v.track == sel {
      for shift in [0, -12, 12, -24, 24] {
        let cells = g.notes.indices.filter { g.notes[$0] == v.note + shift }
        if cells.isEmpty { continue }
        let k = min(1, 0.35 + v.amp * 2.5)
        for c in cells { glow[c] = max(glow[c], k) }
        break
      }
    }
    if glow != live.glow {
      live.glow = glow
      live.glowColour = looks[sel].colour.mix(.white, 0.6)
      live.onGlow?()
    }
    if beats { live.onBeat?() }
  }

  // MARK: the tracks

  func select(_ t: Int) {
    guard let engine = engine, t != song.selected, t >= 0, t < Afterglow.tracks else { return }
    onRelease?()
    change { $0.selected = t }
    engine.select(track: t)
    readGrid()
  }

  func setMacro(_ t: Int, _ i: Int, _ v: Double) {
    let v = min(1, max(0, v))
    change { $0.tracks[t].macros[i] = v }
    engine?.set(GS_MACRO, t | (i << 2), Float(v))
  }

  func setLevel(_ t: Int, _ v: Double) {
    let v = min(1, max(0, v))
    change { $0.tracks[t].level = v }
    engine?.set(GS_LEVEL, t, Float(v))
  }

  func toggleMute(_ t: Int) {
    change { $0.tracks[t].mute.toggle() }
    engine?.set(GS_MUTE, t, song.tracks[t].mute ? 1 : 0)
  }

  func octave(_ d: Int) {
    let t = song.selected
    guard !looks[t].isKit else { return }
    change { $0.tracks[t].octave = min(2, max(-2, $0.tracks[t].octave + d)) }
    engine?.set(GS_TR_OCT, t, Float(song.tracks[t].octave))
    readGrid()
  }

  func toggleChords() {
    let t = song.selected
    change { $0.tracks[t].chords.toggle() }
    engine?.set(GS_CH_ON, t, song.tracks[t].chords ? 1 : 0)
  }

  func toggleArp() {
    let t = song.selected
    change { $0.tracks[t].arp.toggle() }
    engine?.set(GS_ARP_ON, t, song.tracks[t].arp ? 1 : 0)
  }

  func toggleHide() {
    change { $0.hide.toggle() }
    engine?.set(GS_PAD_NOTES, 0, song.hide ? 1 : 0)
    readGrid()
  }

  func sustain(_ on: Bool) { engine?.post(.screen, PE.sustain, on ? 1 : 0, 0) }

  // MARK: the song

  func setKey(_ k: Int) {
    change { $0.key = ((k % 12) + 12) % 12 }
    engine?.set(GS_KEY, 0, Float(song.key))
    readGrid()
  }

  func setScale(_ s: Int) {
    guard s >= 0, s < scaleNames.count else { return }
    change { $0.scale = s }
    engine?.set(GS_SCALE, 0, Float(s))
    readGrid()
  }

  func setTempo(_ bpm: Int) {
    change { $0.tempo = min(240, max(40, bpm)) }
    engine?.set(GS_TEMPO, 0, Float(song.tempo))
  }

  func setVolume(_ v: Double) {
    change { $0.volume = min(1, max(0, v)) }
    engine?.set(GS_VOLUME, 0, Float(song.volume))
  }

  func setClick(_ c: Int) {
    change { $0.click = min(3, max(0, c)) }
    engine?.set(GS_CLICK, 0, Float(song.click))
  }

  // MARK: the loop slots (12 a track; REC lays into the one that plays; keep comes next)

  /// Beats until the queued loops switch, nil when nothing is queued (or the clock is stopped: then they switch at
  /// once). It changes every picture: read it while drawing, as the loop squares read how far round they are.
  var beatsToSwitch: Double? {
    let b = live.snap.toSwitch
    return b >= 0 ? b : nil
  }

  /// The track's slot starts at the next bar line, from its own first bar (the clock stopped: at once). An empty slot
  /// makes the track quiet there, ready for REC. The slot it plays calls the switch off, and so does the queued one
  /// asked again (a tap on it); `again: false` leaves it asked (a slot the app means, whatever was asked before). The
  /// engine judges "again" in the order the asks come, so two taps before the next picture are two taps.
  func queue(_ track: Int, slot: Int, again: Bool = true) {
    guard let engine = engine, track >= 0, track < Afterglow.tracks, slot >= 0, slot < TrackLoops.slots else { return }
    engine.post(.screen, PE.queue, track, again ? 128 + slot : slot)
  }

  /// A slot's loop goes: the one the track plays (as CLEAR) or one that waits.
  func clear(_ track: Int, slot: Int) {
    guard let engine = engine, track >= 0, track < Afterglow.tracks, slot >= 0, slot < TrackLoops.slots else { return }
    engine.post(.screen, PE.clearSlot, track, slot)
  }

  /// The same slot on every track, on one bar line; a track whose slot is empty keeps playing what it has.
  func queueSet(_ slot: Int) {
    guard let engine = engine, slot >= 0, slot < TrackLoops.slots else { return }
    engine.post(.screen, PE.queueSet, slot, 0)
  }

  /// "Keep that": the phrase just played on the track (since its last rest of a bar or more; never what was kept or laid
  /// by REC before) becomes a loop: from the bar line before its first touch (the clock stopped: that touch is beat
  /// one), as many bars as it takes or as asked (1, 2, 4, 8; with loops already, the first one's multiples). It goes into
  /// the slot that plays if that is empty, and plays on at once (the clock starts if it was stopped), else into the
  /// next empty slot, where it waits. UNDO takes it back. The slot it will go to, or nil when every slot is full (the
  /// engine says so, and says "NOTHING PLAYED" when there was nothing to keep).
  @discardableResult
  func keep(_ track: Int, bars: Int? = nil) -> Int? {
    guard let engine = engine, track >= 0, track < Afterglow.tracks else { return nil }
    let slots = loops[track].slots, c = live.snap.slot[track]
    guard c >= 0, c < slots.count else { return nil }
    var slot: Int? = slots[c].filled ? nil : c
    if slot == nil {
      for d in 1..<slots.count where !slots[(c + d) % slots.count].filled { slot = (c + d) % slots.count; break }
    }
    engine.post(.screen, PE.keep, track, max(0, min(64, bars ?? 0)))   // (the engine allows up to 8 times the first loop)
    return slot
  }

  // MARK: the loops and the transport (the FM-1's buttons)

  /// PLAY: the loops stop, or play from the top; with no loop, the sound's own phrase plays (or stops).
  func play() { engine?.post(.screen, PE.btnPlay, 1, 0) }

  /// REC, for the track on view: a loop is laid (a bar of clicks first), closed, or a layer laid over it. It counts from
  /// the moment the finger is down, however long it stays. (The FM-1's one button also takes a layer off when it is held;
  /// here Undo does that.) While another track's take is being laid, that one closes on its bar (a layer on the next bar
  /// line) and this one's begins there; asked again, it is not handed over after all (a count-in is this track's instead).
  func rec(track t: Int? = nil) {
    guard let engine = engine else { return }
    let t = t ?? song.selected
    if t != song.selected { select(t) }
    engine.post(.screen, PE.rec, t, song.length)
  }

  /// How many bars the next loop gets (0: as many as it is played). One that is being recorded, or counted in, gets them too.
  func setLength(_ bars: Int) {
    guard LoopLength.all.contains(bars) else { return }
    if bars != song.length { change { $0.length = bars } }
    if transport.recording >= 0 { engine?.post(.screen, PE.rec, transport.recording, 128 + bars) }
  }

  /// The last change to the loops is taken back, whichever instrument's it was: one laid, kept, taken off or cleared (all
  /// of them, too). What is being laid is called off.
  func undo() { engine?.post(.screen, PE.step, 0, 0) }
  /// What Undo took back last is done again.
  func redo() { engine?.post(.screen, PE.step, 1, 0) }
  /// Right after a Keep that which found the player's speed: the speed there was before, and the loop on its bars.
  func stay() { engine?.post(.screen, PE.stay, 0, 0) }
  /// The last layer of a track's loop comes off.
  func takeOff(_ t: Int) { engine?.post(.screen, PE.undo, t, 0) }
  func clear(_ t: Int) { engine?.post(.screen, PE.clear, t, 0) }
  func clearAll() { engine?.post(.screen, PE.clearAll, 0, 0) }

  /// The phrase of the track on view, round and round (the sound heard without a pad), or no more.
  func phrase(_ on: Bool) { engine?.post(.screen, PE.demo, on ? 1 : 0, 0) }

  // MARK: the grid

  /// A note from the screen's grid: every finger a channel of its own, as a Lightpad sends them (MPE).
  func screen(_ status: Int, _ d1: Int, _ d2: Int) {
    _ = engine?.midi(.screen, pad: true, status, d1, d2)
  }

  private func readGrid() {
    guard let engine = engine else { return }
    let t = song.selected
    let g = engine.grid()
    var look = GridLook()
    look.side = g.side
    look.kit = g.kit
    look.notes = (0..<(g.side * g.side)).map { engine.gridNote(track: t, column: $0 % g.side, row: $0 / g.side) }
    look.fills = g.fills.map { RGB($0) }
    if g.kit {
      let s = Int(engine.get(GS_SOUND, t))
      look.labels = (0..<(g.side * g.side)).map { engine.kitPadName(s, pad: $0) }
    }
    if look != grid { grid = look }
    live.glow = Array(repeating: 0, count: g.side * g.side)
    live.onGlow?()
  }

  // MARK: sounds

  /// What a track shows of the sound it has.
  private func readLook(_ t: Int) {
    guard let engine = engine else { return }
    var look = TrackLook()
    if let s = mineWait[t] {
      look.name = s.name
      look.detail = "LOADING…"
      look.colours = s.colours.count >= 2 ? [RGB(s.colours[0]), RGB(s.colours[1])] : [Palette.unknown, Palette.unknown]
      look.isKit = s.isKit
      look.loading = true
      look.mine = true
    } else {
      let n = Int(engine.get(GS_SOUND, t))
      look.name = engine.soundName(n)
      look.colours = [RGB(engine.soundColour(n, 0)), RGB(engine.soundColour(n, 1))]
      look.isKit = engine.soundIsKit(n)
      let cat = n < builtIns.count ? builtIns[n].category : (mineNow[t]?.category ?? 0)
      let word = look.isKit ? "KIT" : (cat >= 0 && cat < categories.count ? categories[cat] : "")
      if let s = mineNow[t] {
        // (the engine has names in capitals: as the list of sounds writes it)
        look.name = s.name
        look.mine = true
        look.detail = s.pack + " · " + word
        if s.colours.count >= 2 { look.colours = [RGB(s.colours[0]), RGB(s.colours[1])] }
      } else {
        look.detail = word
      }
      let names = (0..<3).map { engine.macroName(n, $0) }
      if names.allSatisfy({ !$0.isEmpty }) {
        look.macros = names
      } else {
        look.macros = look.isKit ? ["TONE", "PUNCH", "LENGTH"] : ["TONE", "SWELL", "RELEASE"]
      }
    }
    if looks[t] != look { looks[t] = look }
  }

  /// A built-in sound on a track.
  func choose(builtIn id: Int, track t: Int? = nil) {
    let t = t ?? song.selected
    guard id >= 0, id < builtIns.count else { return }
    loads[t] += 1
    mineNow[t] = nil
    mineWait[t] = nil
    change {
      $0.tracks[t].mine = nil
      $0.tracks[t].missing = nil
      $0.tracks[t].sound = id
    }
    stack()
    use(t, number: id, keepMacros: false)
  }

  /// What kind of sound a track plays (GlowEngine.soundCategory).
  func category(_ t: Int) -> Int {
    let n = song.tracks[t].sound
    return song.tracks[t].mine != nil ? mineNow[t]?.category ?? 0 : builtIns.indices.contains(n) ? builtIns[n].category : 0
  }

  /// ◀ ▶: the next sound for the track on view (one's own: the next of them; a synth's: the synths').
  func step(_ d: Int) {
    let t = song.selected
    if let mine = song.tracks[t].mine.map({ GlowPackSound.base(of: $0) }) {
      let all = GlowPackSound.isInstrument(mine) ? synths.flatMap { $0.sounds } : mySounds
      guard !all.isEmpty else { return }
      let i = all.firstIndex { $0.id == mine } ?? -1
      choose(mine: all[((i + d) % all.count + all.count) % all.count])
      return
    }
    let n = builtIns.count
    guard n > 0 else { return }
    choose(builtIn: ((song.tracks[t].sound + d) % n + n) % n)
  }

  /// A sound on a track, now that the engine has it.
  private func use(_ t: Int, number: Int, keepMacros: Bool) {
    guard let engine = engine else { return }
    followSound(t)
    if t == song.selected { onRelease?() }
    if !keepMacros { change { $0.tracks[t].macros = [0.5, 0.5, 0.5] } }
    engine.set(GS_SOUND, t, Float(number))
    for i in 0..<3 { engine.set(GS_MACRO, t | (i << 2), Float(song.tracks[t].macros[i])) }
    wearShape(t)
    engine.post(.screen, PE.trackOff, t, 0)
    readLook(t)
    if t == song.selected { readGrid() }
  }

  // MARK: the synths that are built in (modules/)

  /// Each with its sounds. (Atelier has the same ones.)
  let synths = GlowLibrary.instruments.filter { !($0.sounds.first?.isEffect ?? true) }

  // MARK: every knob of a sound

  /// What a sound is called in what the song keeps of it: one of a synth or a pack by its id, a built-in one by its name.
  private func kept(_ t: Int) -> String? {
    if let id = song.tracks[t].mine { return GlowPackSound.base(of: id) }
    let n = song.tracks[t].sound
    return builtIns.indices.contains(n) ? SoundShelf.own(builtIns[n].name) : nil
  }
  /// Which of the knobs that every sound has do something on a track's: 1 turned down, 2 turned up.
  private func ways(_ t: Int, _ k: Int) -> Int {
    guard let engine = engine else { return 0 }
    return Int(engine.get(GS_SHAPE_HAS, Int(engine.get(GS_SOUND, t)) | (k << 8)))
  }
  /// What the song gives a sound that nothing was turned on. With strips it has a room and an echo of its own, and sends nothing to
  /// those that all four share, until somebody turns that up. A harder strike does more to the engine's own sounds and to a pack's
  /// recordings; a synth, and a preset of one, has its own way with it.
  private func made(_ t: Int) -> [String: Double] {
    var all: [String: Double] = song.strips == nil ? [:] : ["shape.echo": -1, "shape.room": -1]
    let id = song.tracks[t].mine
    if song.strike != 0, id.map({ !GlowPackSound.isInstrument($0) && !(mine($0)?.isTropic ?? true) }) ?? true { all["shape.strike"] = song.strike }
    return all
  }
  /// What the engine was last told of them: only what is another is said again.
  private var shaped = [[Float]](repeating: [], count: Afterglow.tracks)
  /// The knobs that every sound has as they stand on a track's, in the engine's order: what was turned, else what the song gives it.
  func shape(_ t: Int) -> [Float] {
    let turned = kept(t).flatMap { song.turned[$0] } ?? [:], made = self.made(t)
    return (0..<ShapeKnobs.count).map { k in Float(ShapeKnobs.key(k).flatMap { turned[$0] ?? made[$0] } ?? 0) }
  }
  private func wearShape(_ t: Int) {
    guard let engine = engine else { return }
    let new = shape(t)
    for k in new.indices where shaped[t].count != new.count || shaped[t][k] != new[k] { engine.set(GS_SHAPE, t | (k << 2), new[k]) }
    shaped[t] = new
  }

  /// The synth that plays on a track; nil: a built-in sound or one of a pack.
  func synth(_ t: Int) -> GlowInstrument? { synthSound(t)?.instrument?.of }
  private func synthSound(_ t: Int) -> GlowPackSound? {
    guard let id = song.tracks[t].mine, GlowPackSound.isInstrument(id) else { return nil }
    return mine(id)
  }

  /// All its knobs, as they stand.
  func knobs(_ t: Int) -> [SoundKnobs.Page] {
    guard let sound = kept(t) else { return [] }
    let turned = song.turned[sound] ?? [:], own = synthSound(t)?.instrument
    return (own.map { SoundKnobs.pages($0.of, sound: $0.sound, turned: turned) } ?? []) + ShapeKnobs.pages(turned: turned, made: made(t)) { ways(t, $0) }
  }
  /// One of them, now. (It is the sound's: two tracks that play one sound have it turned on both.)
  func turn(_ t: Int, _ key: String, to p: Double) {
    guard let sound = kept(t) else { return }
    var new = song.turned[sound] ?? [:]
    if let k = ShapeKnobs.number(key) {
      new = ShapeKnobs.turn(key, to: p, ways: ways(t, k), turned: new, made: made(t))
    } else if let i = synthSound(t)?.instrument {
      new = SoundKnobs.turn(key, to: p, i.of, sound: i.sound, turned: new)
    }
    change { $0.turned[sound] = new.isEmpty ? nil : new }
    wearKnobs()
  }
  func straighten(_ t: Int) {
    guard let sound = kept(t) else { return }
    change { $0.turned[sound] = nil }
    wearKnobs()
  }
  /// The copies in the slots stand as the song says.
  private func wearKnobs() {
    for t in 0..<Afterglow.tracks { wearShape(t) }
    for case let h? in slots?.held ?? [] { h.hand?.wear(song.turned[GlowPackSound.base(of: h.id)] ?? [:]) }
  }

  // MARK: what a player's sound goes through (Strip.swift)

  /// The effects there are, for a strip: each with its sounds.
  let effects = GlowLibrary.instruments.filter { $0.sounds.first?.isEffect ?? false }
  private static let effectSounds = Dictionary(GlowLibrary.instruments.flatMap { $0.sounds }.filter { $0.isEffect }.map { ($0.id, $0) }, uniquingKeysWith: { a, _ in a })

  /// What kind of strip suits a player's sound.
  private func kind(_ t: Int) -> PlayerStrip.Kind {
    let track = song.tracks[t]
    guard let id = (track.mine ?? track.missing).map({ GlowPackSound.base(of: $0) }) else {
      guard builtIns.indices.contains(track.sound) else { return .middle }
      return PlayerStrip.Kind(Shelf.own(builtIns[track.sound].name, category: builtIns[track.sound].category))
    }
    let s = mine(id)
    if let i = s?.instrument { return PlayerStrip.Kind(Shelf.synth(i.of.id, category: s?.category ?? 0)) }
    // (a sound whose pack is gone: nobody knows, and it stays as it is)
    guard let shelf = rack.line(of: id)?.shelf ?? s.map({ Shelf(category: $0.category) }) else { return song.strips?[t].kind ?? .middle }
    return PlayerStrip.Kind(shelf)
  }
  /// The strip that goes with the sound, where no hand changed it.
  private func followSound(_ t: Int) {
    guard let strip = song.strips?[t], !strip.own, strip.kind != kind(t) else { return }
    let k = kind(t)
    change { $0.setStrip(t, k) }
    wearStrips()
  }
  private func wearStrips() {
    guard let places = places else { return }
    places.wear((0..<Afterglow.tracks).flatMap { t in
      (0..<GlowPlaces.chain).map { n -> GlowPlaces.Want? in
        guard let strip = song.strips?[t], strip.effects.indices.contains(n), let e = strip.effects[n], let s = Afterglow.effectSounds[e.sound] else { return nil }
        return GlowPlaces.Want(key: PlayerStrip.key(t, n, e.sound), sound: s, on: !e.off)
      }
    })
    places.wearKnobs()
  }

  /// Every player with a strip of its own, or all in the one room they shared before there were any.
  func setStrips(_ on: Bool) {
    guard on != (song.strips != nil) else { return }
    let kinds = (0..<Afterglow.tracks).map { kind($0) }
    change { $0.setStrips(on ? kinds : nil) }
    wearStrips()
    wearKnobs()
  }
  /// As it is made for the sound the player has.
  func straightenStrip(_ t: Int) {
    let k = kind(t)
    change { $0.setStrip(t, k) }
    wearStrips()
  }
  func pass(_ t: Int, effect n: Int, _ off: Bool) {
    change { $0.strips?[t].pass(n, off) }
    wearStrips()
  }
  /// Another effect in one place of a player's strip, as its maker set it; nil: none there.
  func put(_ t: Int, effect n: Int, _ sound: String?) {
    change {
      if let was = $0.strips?[t].effects[n] { $0.turned[PlayerStrip.key(t, n, was.sound)] = nil }
      $0.strips?[t].put(sound, at: n)
    }
    wearStrips()
  }
  /// The knobs of each effect in a player's strip, one page an effect; nil where there is none.
  func stripKnobs(_ t: Int) -> [(name: String, on: Bool, knobs: [SoundKnob])?] {
    guard let strip = song.strips?[t] else { return [] }
    return strip.effects.enumerated().map { n, e -> (name: String, on: Bool, knobs: [SoundKnob])? in
      guard let e = e, let s = Afterglow.effectSounds[e.sound], let i = s.instrument else { return nil }
      return (i.of.name, !e.off, SoundKnobs.pages(i.of, sound: i.sound, turned: song.turned[PlayerStrip.key(t, n, e.sound)] ?? [:]).flatMap { $0.knobs })
    }
  }
  func turn(_ t: Int, effect n: Int, _ key: String, to p: Double) {
    guard let e = song.strips?[t].effects[n], let i = Afterglow.effectSounds[e.sound]?.instrument else { return }
    let name = PlayerStrip.key(t, n, e.sound), new = SoundKnobs.turn(key, to: p, i.of, sound: i.sound, turned: song.turned[name] ?? [:])
    change {
      $0.turned[name] = new.isEmpty ? nil : new
      $0.strips?[t].own = true
    }
    places?.wearKnobs()
  }

  /// Every sound of the library, by pack and name.
  var mySounds: [GlowPackSound] {
    packs.flatMap { $0.sounds }.sorted { ($0.pack, $0.name) < ($1.pack, $1.name) }
  }

  /// One of them by its id, with what was put into it.
  func mine(_ id: String) -> GlowPackSound? { library.sound(id) }

  /// One of a person's own sounds on a track: decoded, put in the engine, played.
  func choose(mine s: GlowPackSound, track t: Int? = nil, quiet: Bool = false, keepMacros: Bool = false) {
    guard let slots = slots else { return }
    let t = t ?? song.selected
    loads[t] += 1
    let my = loads[t], stand = standIn(s.id)
    change {
      $0.tracks[t].mine = s.id
      $0.tracks[t].missing = nil
      if let n = stand { $0.tracks[t].sound = n }
    }
    stack()
    mineWait[t] = s
    readLook(t)
    slots.load(s) { [weak self] result in
      guard let self = self, self.loads[t] == my else { return }   // (another sound was chosen meanwhile)
      self.mineWait[t] = nil
      switch result {
      case .success(let number):
        self.mineNow[t] = s
        self.use(t, number: number, keepMacros: keepMacros)
      case .failure(let error):
        // (what was put into it does not go in: the sound it had plays on)
        if !s.modules.isEmpty, let was = self.mineNow[t], was.base == s.base {
          self.change { $0.tracks[t].mine = was.id }
          self.readLook(t)
          if !quiet { self.say(error.localizedDescription) }
          return
        }
        self.mineNow[t] = nil
        self.change {
          $0.tracks[t].mine = nil
          if keepMacros { $0.tracks[t].missing = s.id }            // (it was on its way back: it is not forgotten)
        }
        self.engine?.set(GS_SOUND, t, Float(self.song.tracks[t].sound))
        self.wearShape(t)
        self.readLook(t)
        if t == self.song.selected { self.readGrid() }
        if !quiet { self.say("\(s.name) could not load. \(s.says(error))") }
      }
    }
  }

  /// The sound a track plays, as the browser marks it.
  func plays(builtIn id: Int, track t: Int) -> Bool { song.tracks[t].mine == nil && song.tracks[t].sound == id }
  func plays(mine id: String, track t: Int) -> Bool { song.tracks[t].mine.map { GlowPackSound.base(of: $0) == id } ?? false }

  // MARK: the library (the app's Documents folder of zips)

  func lookAtLibrary() {
    if library.wanted == nil { library.wanted = Set(UserDefaults.standard.stringArray(forKey: Afterglow.onKey) ?? []) }
    library.refresh { [weak self] in self?.readLibrary() }
  }

  /// A pack on, or off again: its sounds leave the shelves and the memory, its file stays. A player that has one of them keeps it.
  func turn(pack id: String, on: Bool) {
    guard let card = cards.first(where: { $0.id == id }), !card.plain else { return }
    if on { library.wanted?.insert(id) } else { library.wanted?.remove(id) }
    keepWanted()
    rack.moving.insert(id)
    stack()
    library.refresh { [weak self] in
      guard let self = self else { return }
      self.rack.moving.remove(id)
      self.readLibrary()
      if !on { self.letGo { GlowPackFile.pack(of: $0) == id } }
    }
  }
  private func keepWanted() { UserDefaults.standard.set((library.wanted ?? []).sorted(), forKey: Afterglow.onKey) }
  /// Sounds that no track plays leave the engine's slots.
  private func letGo(_ which: (String) -> Bool) {
    guard let slots = slots else { return }
    let played = Set(song.tracks.compactMap { $0.mine.map { GlowPackSound.base(of: $0) } })
    for (k, held) in slots.held.enumerated() {
      guard let id = held.map({ GlowPackSound.base(of: $0.id) }), which(id), !played.contains(id) else { continue }
      slots.drop(slot: k)
    }
  }

  /// A pack's file out of the folder for good. Who played a sound of it gets a built-in one of its kind, and the song goes on
  /// knowing the real one: it is back when the pack is.
  func remove(pack id: String) {
    guard let card = cards.first(where: { $0.id == id }) else { return }
    if card.plain {
      if let p = packs.first(where: { $0.file == card.file }) { remove(p) }
      return
    }
    for t in 0..<Afterglow.tracks {
      guard let sound = song.tracks[t].mine, GlowPackFile.pack(of: sound) == id else { continue }
      choose(builtIn: song.tracks[t].sound, track: t)
      change { $0.tracks[t].missing = sound }
    }
    do {
      try library.remove(file: card.file)
      libraryNote = ""
    } catch {
      libraryNote = "\(card.name): \(error.localizedDescription)"
    }
    library.wanted?.remove(id)
    keepWanted()
    letGo { GlowPackFile.pack(of: $0) == id }
    readLibrary()
  }

  /// A pack's picture, as many pixels wide as asked: made small off the main thread, and kept for the next time.
  func cover(_ id: String, side: Int, done: @escaping (UIImage?) -> Void) {
    guard let card = cards.first(where: { $0.id == id }), let picture = card.picture else { return done(nil) }
    let key = "\(id) \(picture) \(side)" as NSString
    if let kept = covers.object(forKey: key) { return done(kept) }
    library.cover(id) { [weak self] data in
      DispatchQueue.global(qos: .userInitiated).async {
        let image = data.flatMap { CGImageSourceCreateWithData($0 as CFData, nil) }.flatMap {
          CGImageSourceCreateThumbnailAtIndex($0, 0, [kCGImageSourceCreateThumbnailFromImageAlways: true, kCGImageSourceCreateThumbnailWithTransform: true, kCGImageSourceThumbnailMaxPixelSize: side] as [CFString: Any] as CFDictionary)
        }.map { UIImage(cgImage: $0) }
        DispatchQueue.main.async {
          if let image = image { self?.covers.setObject(image, forKey: key) }
          done(image)
        }
      }
    }
  }

  /// One sound of a pack, heard as it is, whether the pack is on or not: made on an engine of its own, so that nothing of the song
  /// changes, and let go again. `done` with what is wrong, nil once it sounds.
  func hear(pack id: String, sound: String, done: ((String?) -> Void)? = nil) {
    taster?.stop()
    taster = nil
    tasting += 1
    let my = tasting
    library.lend(id) { [weak self] why in
      guard let self = self, self.tasting == my else { return }
      guard why == nil, let s = self.mine(sound) else {
        done?(why ?? "It is not in the pack.")
        return
      }
      DispatchQueue.global(qos: .userInitiated).async {
        let made = Result { () throws -> Data in
          let ready = try GlowLibrary.prepare(s)
          return try GlowEngine.spare.withLock {
            guard let engine = GlowEngine(sampleRate: 48_000), engine.put(ready, slot: 0) else { throw GlowLibrary.Failure("There is no room to play it now.") }
            return GlowEngine.wav(engine.taste(of: engine.builtinCount), sampleRate: 48_000)
          }
        }
        DispatchQueue.main.async {
          guard self.tasting == my else { return }
          switch made {
          case .failure(let error): done?(error.localizedDescription)
          case .success(let wav):
            self.taster = try? AVAudioPlayer(data: wav)
            self.taster?.play()
            done?(nil)
          }
        }
      }
    }
  }
  func hush() {
    tasting += 1
    taster?.stop()
    taster = nil
  }

  /// Zips from the Files app's picker, or one opened with AFTERGLOW: copied into the folder and read.
  func add(_ urls: [URL]) {
    guard !urls.isEmpty, !adding else { return }
    adding = true
    // (they may have to come down from a cloud first: the screen stays on, and who leaves the app for a moment does not stop it)
    UIApplication.shared.isIdleTimerDisabled = true
    addingPass = UIApplication.shared.beginBackgroundTask { [weak self] in self?.endAddingPass() }
    library.add(urls, each: { [weak self] n, file in
      self?.libraryNote = PackRack.says(adding: file, n, of: urls.count)
    }) { [weak self] problems in
      UIApplication.shared.isIdleTimerDisabled = false
      guard let self = self else { return }
      self.endAddingPass()
      self.adding = false
      self.libraryNote = problems.joined(separator: "\n")
      self.keepWanted()
      self.readLibrary()
    }
  }

  private func endAddingPass() {
    if addingPass != .invalid { UIApplication.shared.endBackgroundTask(addingPass) }
    addingPass = .invalid
  }

  /// A zip leaves the folder, with every pack in it. A track that played one of its sounds goes back to its own.
  func remove(_ pack: GlowPack) {
    let gone = Set(packs.filter { $0.file == pack.file }.flatMap { $0.sounds.map { $0.id } })
    for t in 0..<Afterglow.tracks where song.tracks[t].mine.map({ gone.contains(GlowPackSound.base(of: $0)) }) ?? false {
      choose(builtIn: defaults[t], track: t)
    }
    do {
      try library.remove(file: pack.file)
      libraryNote = ""
    } catch {
      libraryNote = "\(pack.file): \(error.localizedDescription)"
    }
    if let slots = slots {
      for (k, held) in slots.held.enumerated() where held.map({ gone.contains(GlowPackSound.base(of: $0.id)) }) ?? false { slots.drop(slot: k) }
    }
    readLibrary()
  }

  private func readLibrary() {
    // (first: who is told of new packs finds what goes with them)
    rack.here = library.cards.map { PackRack.Here(pack: $0.pack, file: $0.file, bytes: $0.bytes, isOpen: $0.isOpen, why: $0.why, picture: $0.picture, colours: $0.colours) }
    rack.on = library.wanted ?? []
    let own = library.packs.filter { $0.id.hasPrefix(GlowPackFile.shelf) }
    rack.plain = Dictionary(grouping: library.packs.filter { !$0.id.hasPrefix(GlowPackFile.shelf) }) { $0.file }.sorted { $0.key < $1.key }.map { file, packs in
      PackRack.Plain(file: file, bytes: library.bytes(of: file), sounds: packs.flatMap { $0.sounds }.map {
        PackLine(id: $0.id, name: $0.name, engine: $0.isTropic ? "Equator2" : "", shelf: Shelf(category: $0.category), tags: [], shape: nil)
      })
    }
    lines = Dictionary(rack.here.filter { $0.isOpen }.flatMap { $0.pack.sounds.map(PackRack.line) }.map { ($0.id, $0) }, uniquingKeysWith: { a, _ in a })
    shelved = Dictionary(grouping: own.flatMap { $0.sounds }) { lines[$0.id]?.shelf ?? Shelf(category: $0.category) }
    packs = library.packs
    unread = library.unread
    modules = library.modules
    bringMine(all: !libraryRead)
    libraryRead = true
  }

  /// What the packs' page shows, after anything of it changed.
  private func stack() {
    rack.players = song.tracks.map { ($0.mine ?? $0.missing).map { GlowPackSound.base(of: $0) } }
    let new = rack.cards
    if cards != new { cards = new }
    let lack = song.tracks.enumerated().compactMap { t, track -> (player: Int, sound: String, pack: String)? in
      guard let id = track.missing else { return nil }
      return (t, rack.line(of: id)?.name ?? GlowPackFile.sound(in: id), rack.name(of: id))
    }
    if wanting.map({ "\($0)" }) != lack.map({ "\($0)" }) { wanting = lack }
  }

  /// The built-in sound that plays in the place of a pack's when that is not there: the first of its shelf.
  private func standIn(_ id: String) -> Int? {
    guard let shelf = rack.line(of: id)?.shelf else { return nil }
    return builtIns.first { Shelf.own($0.name, category: $0.category) == shelf }?.id
  }

  /// Each track's own sound back, as it was left (with its macros): all of them, when the app or a song opens, and once a
  /// pack that was missing is there again. A pack that is off is read for it, and stays off.
  private func bringMine(all: Bool) {
    bringing = (bringing.count + 1, bringing.all || all)
    let my = bringing.count, every = bringing.all
    let here = Set(library.cards.filter { !$0.isOpen }.map { $0.pack.id })
    let off = Set(song.tracks.compactMap { ($0.mine ?? $0.missing).flatMap { mine($0) == nil ? GlowPackFile.pack(of: $0) : nil } }).intersection(here)
    let read = DispatchGroup()
    for p in off {
      read.enter()
      library.lend(p) { _ in read.leave() }
    }
    guard !off.isEmpty else { return bringThem(all: every) }
    read.notify(queue: .main) { [weak self] in
      guard let self = self, self.bringing.count == my else { return }
      self.bringThem(all: every)
    }
  }
  private func bringThem(all: Bool) {
    bringing.all = false
    var gone = 0
    for t in 0..<Afterglow.tracks {
      guard let id = (all ? song.tracks[t].mine : nil) ?? song.tracks[t].missing else { continue }
      if let s = mine(id) {
        choose(mine: s, track: t, quiet: true, keepMacros: true)
      } else {
        gone += 1
        if song.tracks[t].mine == id {
          change {
            $0.tracks[t].mine = nil
            $0.tracks[t].missing = id
          }
        }
      }
    }
    stack()
    if gone > 0, all {
      say(gone == 1 ? "A sound’s pack is gone. A built-in one plays instead." : "The packs of \(gone) sounds are gone. Built-in ones play instead.")
    }
  }

  // MARK: instruments and the device

  func rescan() {
    midi?.rescan()
    sources = midi?.sources ?? []
  }

  /// The facts are read while somebody looks at them.
  func watchFacts(_ on: Bool) {
    factsWanted = on
    worstLoad = 0
    if on { readFacts() }
  }

  func readFacts() {
    guard factsWanted, let engine = engine else { return }
    engine.pump()
    let r = host.report
    let s = engine.stats
    let load = GlowAudioUnit.engineLoad(), late = GlowAudioUnit.engineLate()
    worstLoad = max(worstLoad, load.worst)
    facts = [
      ("Sound", r.asleep ? "asleep" : r.running ? "running" : "stopped"),
      ("Output", r.route.isEmpty ? "none" : r.route),
      ("Hardware", "\(Int(r.sampleRate)) Hz, \(r.bufferFrames) frames (" + String(format: "%.1f", r.bufferMs) + " ms)"),
      ("Output latency", String(format: "%.1f ms", r.outputLatencyMs)),
      ("Engine", "\(Int(engine.sampleRate)) Hz, \(engine.quantum) frames at a time"),
      ("Longest block asked", "\(s.longest) frames"),
      ("Engine load", "\(Int((load.now * 100).rounded())) % of its time, \(Int((worstLoad * 100).rounded())) % at worst"),
      ("Blocks too late", late == 0 ? "none since the app opened" : "\(late) since the app opened"),
      ("Events played", "\(s.events)"),
      ("Events dropped", "\(s.dropped)"),
      ("Your sounds", "\(engine.soundBytes / 1_048_576) MB held, room for \((slots?.limit ?? 0) / 1_048_576) MB")
    ]
  }

  // MARK: messages

  func say(_ text: String, for seconds: Double = 3.5) {
    guard !text.isEmpty else { return }
    toastCount += 1
    toast = Toast(id: toastCount, text: text)
    toastHide?.cancel()
    let hide = DispatchWorkItem { [weak self] in self?.toast = nil }
    toastHide = hide
    DispatchQueue.main.asyncAfter(deadline: .now() + seconds, execute: hide)
  }

  func dismissToast() {
    toastHide?.cancel()
    toast = nil
  }
}

/// The display link holds its target strongly: this holds the model weakly, so that the model can go.
private final class Ticker: NSObject {
  weak var app: Afterglow?
  init(_ app: Afterglow) { self.app = app }
  @objc func tick() { app?.tick() }
}
