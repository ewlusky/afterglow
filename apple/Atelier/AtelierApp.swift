// ATELIER for the iPad – the app, and what its screens are made from.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// The stage: a keyboard with a pad on either side, each an instrument of its own, played, mixed and looped together. Each
// seat is a ROLI instrument when one is connected and sits there, else a surface on the screen. Who sits where, the mixer
// and the sounds are GlowKit's (GlowStage), tested there; AtelierModel here is what the screens ask of it, of the library
// (the zips in the app's folder: any of their sounds goes onto a track), of Core MIDI and of the audio session.
// StageDesk.swift stands between it and the screens; StageFrame.swift is where they start.

import SwiftUI
import UIKit
import GlowKit
import GlowCore

@main
struct AtelierApp: App {
  @StateObject private var model = AtelierModel()

#if DEBUG
  init() { Posed.fresh("ATELIER_SHOT") }
#endif

  var body: some Scene {
    WindowGroup {
      Root()
        .environmentObject(model)
        .environmentObject(model.live)
        .environmentObject(model.takes)
        .preferredColorScheme(.dark)
        .onOpenURL { model.add([$0]) }             // (a zip opened with ATELIER from Files or another app)
    }
  }
}

/// The screens. (A debug build asked for a picture of them on their side, where nothing turns the iPad, draws them turned
/// inside the upright screen: AtelierModel.shot.)
struct Root: View {
  var body: some View {
#if DEBUG
    if AtelierModel.shotTurned {
      Turned { StageFrame() }
    } else {
      StageFrame()
    }
#else
    StageFrame()
#endif
  }
}

#if DEBUG
/// A screen laid out as wide as the iPad is tall, and turned a quarter to fit the upright screen.
struct Turned<Content: View>: View {
  @ViewBuilder let content: () -> Content

  var body: some View {
    GeometryReader { g in
      content()
        .frame(width: g.size.height, height: g.size.width)
        .rotationEffect(.degrees(90))
        .position(x: g.size.width / 2, y: g.size.height / 2)
    }
  }
}
#endif

struct Fact: Identifiable, Equatable {
  let id: String
  let value: String
}

/// A pad of a grid on the screen: the note it plays and its colour (0xRRGGBB).
struct Pad: Equatable {
  let note: Int
  let fill: UInt32
}

/// A sound a track can be given: a built-in one, or one of a pack that the engine holds. `id` is the engine's number.
struct Choice: Identifiable, Equatable {
  let id: Int
  let name: String
}

/// What moves all the time on the stage (the meters, the pads that sound, the loops' hands), apart from the model: only
/// the few views that show it are made again thirty times a second, and a menu that is open stays open.
final class StageLive: ObservableObject {
  @Published var now = GlowStage.Live()
}

final class AtelierModel: ObservableObject {
  static let tracks = GlowStage.tracks

  @Published var status = "Starting the sound"
  @Published var sounds: [Choice] = []
  /// The stage as it stands (GlowStage.Picture.still): the tracks with their sounds, mixer and loops, and who plays each.
  @Published var picture = GlowStage.Picture()
  let live = StageLive()
  /// The track the sheet looks at: a pack's sound goes onto it, and the sheet's grid plays it.
  @Published var track = 0
  @Published var sound = 0
  @Published var grid: [[Pad]] = []          // rows of pads, the highest row first
  @Published var facts: [Fact] = []
  @Published var sources: [GlowMIDI.Source] = []
  @Published var packs: [GlowPack] = []
  @Published var unread: [GlowLibrary.Unread] = []
  /// Every pack there is, turned on or not, as their page shows them (Look/Packs.swift).
  @Published private(set) var cards: [PackCard] = []
  /// The sounds of the packs that are on, by the shelf each pack says they stand on, and what it says of each.
  private(set) var shelved: [Shelf: [GlowPackSound]] = [:]
  private(set) var lines: [String: PackLine] = [:]
  /// Zips are on their way into the folder.
  @Published private(set) var adding = false
  /// The library's effects, curves and modulators.
  @Published var modules: [GlowModule] = []
  /// The ids of the pack sounds the engine holds.
  @Published var held: Set<String> = []
  /// The id of the pack sound that is being decoded, its name, and the place it is for (`place(_:)`; -1: none).
  @Published var loading: String?
  private(set) var loadingName = ""
  /// The sounds that wait until the one being decoded is done, one a place at most.
  private var asked: [Asked] = []
  /// The one being decoded.
  private var decoding: Asked?
  /// The places whose sound of the last launch is on its way back (`restore`).
  @Published private(set) var returning: Set<Int> = []
  /// What the library last had to say: a zip that is no pack, a sound that could not be made ready.
  @Published var note = ""
  /// The room dense from its first moment (GS_ROOM_DENSE): off is the room as it was, on the one to be judged by ear.
  /// One room for the whole stage.
  @Published var smoothRoom = false {
    didSet { engine?.set(GS_ROOM_DENSE, 0, smoothRoom ? 1 : 0) }
  }

  /// The chord pad: what it is, what it says, and where it is shown (`place(of:)`).
  private(set) var quads: GlowQuads?
  let quadWords = QuadWords()
  @Published private(set) var turned: Set<Int> = []
  private static let quadsKept = "stage.chordpad.v1"
  /// What moves knobs in place of playing notes: one for each player's pad, and one for those that sit nowhere.
  private(set) var steers: [GlowSteer] = []
  /// The places that have Steer behind their notes and not the chord pad (the song's).
  @Published private(set) var steering: Set<Int> = []
  /// Whose HOLD is on; and who keeps knobs away from where they stand with nobody touching it.
  @Published private(set) var steerKeeps: Set<Int> = []
  @Published private(set) var steerHolds: Set<Int> = []
  /// Something changed on one of them (the desk wakes its pictures).
  var steered: ((GlowSteer) -> Void)?
  private static let steersKept = "stage.steer.v1"

  private let host = GlowHost()
  /// What is heard, as a sound file (Look/TakeViews.swift).
  private(set) lazy var takes = Takes(host) { [weak self] in self?.note = $0 }
  private let library = GlowLibrary()
  private lazy var keeper = PackKeeper(library)
  private var rack = PackRack()
  private var slots: GlowSlots?
  /// What a person turned on a module's sound, by its id (the desk keeps it).
  var synthKnobs: ((String) -> [String: Double])?
  /// A hand on the copy of a module that plays a sound, while a slot has it.
  func hand(_ sound: String) -> GlowHand? { places?.hand(sound) ?? (slots?.held ?? []).compactMap { $0 }.first { $0.id == sound }?.hand }
  /// One of its knobs, now; all of every module's, as the desk has them.
  func turn(_ sound: String, row: Int, to v: Double) { hand(sound)?.turn(row, v) }
  func wearSynthKnobs() {
    for case let h? in slots?.held ?? [] { h.hand?.wear(synthKnobs?(h.id) ?? [:]) }
    places?.wearKnobs()
  }
  /// The effects' own places (Chains.swift), as they should stand now. (A module this version has not is left out, and stays in the song.)
  private var places: GlowPlaces?
  func wear(_ chains: EffectChains) {
    places?.wear((0..<EffectChains.places).map { p in
      chains[p].flatMap { o in GlowLibrary.sound(o.sound, of: [], []).map { GlowPlaces.Want(key: o.key, sound: $0, on: !o.off) } }
    })
  }
  /// The cables that go into a module's copy, by its name: a sound's id, or an effect's key (the desk keeps them).
  var wired: ((String) -> [GlowWire])?
  func wire() {
    for case let h? in slots?.held ?? [] { h.hand?.wire(wired?(h.id) ?? []) }
    places?.wire()
  }
  /// The slot that has a sound.
  func slot(of sound: String) -> Int? { (slots?.held ?? []).firstIndex { $0?.id == sound } }
  private var builtIn: [Choice] = []
  private var watching: [NSObjectProtocol] = []
  /// The output and buffer length the notes' waits are being counted for (`readFacts`).
  private var countedOver = ""
  private var midi: GlowMIDI?
  private(set) var engine: GlowEngine?
  private(set) var stage: GlowStage?
  private var frames: Timer?
  private var slow: Timer?
  private var seen = true
  private var wantsFacts = false
  /// The pack sounds the tracks had when the app was last open, by place: still to be decoded and put back.
  private var owed: [Int: String] = [:]
  private var owedTold = false
  private var libraryRead = false
  @Published private var taken: [Int: Taken] = [:]
  /// How often a person gave each place a sound: one that was decoded meanwhile learns whether it is still wanted.
  /// (by place and letter: what is picked in one letter leaves a sound that is on its way to another one alone)
  private var picks = [Int: Int]()

  init() {
    // (under a test the app starts nothing: tests make their own engines and their own MIDI)
    if ProcessInfo.processInfo.environment["XCTestConfigurationFilePath"] != nil {
      status = "Under test"
      return
    }
    // The stage's engine has three views: the screens' own, and one for each of two Lightpads, so that each of them
    // shows the grid of its own track.
    GlowAudioUnit.views = 3
    host.start { [weak self] result in
      guard let self = self else { return }
      switch result {
      case .failure(let error):
        self.status = "No sound yet. Trying again. (\(error.localizedDescription))"
      case .success(let engine):
        self.begin(engine)
      }
    }
  }

  deinit {
    frames?.invalidate()
    slow?.invalidate()
    watching.forEach { NotificationCenter.default.removeObserver($0) }
  }

  private func begin(_ engine: GlowEngine) {
    self.engine = engine
    status = "Playing"
    builtIn = (0..<engine.builtinCount).map { Choice(id: $0, name: engine.soundName($0)) }
    sounds = builtIn
    let stage = GlowStage(engine: engine)
    self.stage = stage
    owe()
    let slots = GlowSlots(engine: engine)
    slots.tracks = AtelierModel.tracks
    slots.onChange = { [weak self] in                   // (iOS was short of memory: sounds no track plays have left)
      self?.readHeld()
      self?.note = "Memory was short: the sounds no track plays were let go"
    }
    slots.turned = { [weak self] id in self?.synthKnobs?(id) ?? [:] }
    // (a sound that some letter of the loops has stays, though nobody plays it now)
    slots.also = { [weak self] in self?.stage.map { $0.jams.sounds($0) } ?? [] }
    self.slots = slots
    let places = GlowPlaces(engine: engine)
    places.turned = { [weak self] key in self?.synthKnobs?(key) ?? [:] }
    places.wired = { [weak self] key in self?.wired?(key) ?? [] }
    places.onFailure = { [weak self] name, error in self?.note = "\(name): \(error.localizedDescription)" }
    self.places = places
    // (the app was ended while one was being made. What the loops have to say comes after it, and stays)
    takes.rescue()
    // (the loops come back stopped: they play on the sounds the stage has, at the tempo the desk sets)
    host.keepLoops { [weak self] in self?.note = $0 }
    choose(track: 0)
    lookAtLibrary()
    let center = NotificationCenter.default
    // (zips may have come into the folder while the app was away: through the Files app, or over a cable; and
    // nobody sees the stage while it is away, so its picture is not read then)
    watching.append(center.addObserver(forName: UIApplication.didBecomeActiveNotification, object: nil, queue: .main) { [weak self] _ in
      self?.lookAtLibrary()
      self?.watch(true)
    })
    watching.append(center.addObserver(forName: UIApplication.didEnterBackgroundNotification, object: nil, queue: .main) { [weak self] _ in
      self?.watch(false)
    })
    let midi = GlowMIDI(engine: engine)
    midi?.tracks = AtelierModel.tracks
    beginQuads(engine)
    midi?.quads = quads
    beginSteer(engine)
    midi?.steers = steers
    // what the stage decides an instrument plays goes to the instrument's port and to its own lights
    stage.seat = { [weak self] source, track, selected in
      self?.midi?.play(source, track: track, selected: selected)
      self?.lay(source, at: track ?? -1)
    }
    midi?.onChange = { [weak self] in self?.readSources() }
    // (a tap ends its take; else it goes to the player's other sound, or, without one, to the chord pad; from the chord pad always
    // back. A pad that has Steer goes there and back: the sounds change on the glass then. Held, it is REC. One that has not told which it is can only record)
    midi?.onSideOf = { [weak self] source in
      guard let self = self, let stage = self.stage else { return }
      let place = self.place(of: source)
      guard stage.sideTap(source, turned: self.alters(place)) else { return }
      let t = place >= 0 ? place : stage.selected
      if stage.hasSecond(t), !self.turned.contains(place), !self.steering.contains(place) { self.flip(track: t) } else { self.turnOver(place) }
    }
    midi?.onSide = { [weak self] in
      guard let self = self, let stage = self.stage, stage.laying >= 0 else { return }
      stage.record(track: stage.laying)
    }
    midi?.onHoldOf = { [weak self] source in
      guard let self = self, let stage = self.stage else { return }
      if let s = source { stage.sideButton(s, turned: self.alters(self.place(of: s))) } else { stage.record(track: stage.selected) }
    }
    self.midi = midi
    readSources()
    // (in the background the sound stays awake while somebody can still play it: GlowHost)
    host.instrumentConnected = { [weak self] in !(self?.sources.isEmpty ?? true) }
    host.onChange = { [weak self] in self?.readFacts() }
    watch(true)
#if DEBUG
    shot()
#endif
  }

  /// The tracks' pack sounds have to come back, once the library is read.
  private func owe() {
    owed = [:]
    owedTold = false
    guard let stage = stage else { return }
    for p in 0..<2 * AtelierModel.tracks {
      let id = stage.pack(p & 3, second: p > 3)
      if !id.isEmpty { owed[p] = id }
    }
  }

  // MARK: another song (Look/SongKeeper.swift says when)

  /// What the open song has of the stage. (A sound that was picked and is still on its way is the song's already.)
  var stageNow: GlowStage.Kept? {
    guard var now = stage?.kept else { return nil }
    for a in comingHere {
      guard a.second else { now.packs[a.track] = a.sound.id; continue }
      var all = now.seconds ?? [GlowStage.Second?](repeating: nil, count: AtelierModel.tracks), s = all[a.track] ?? GlowStage.Second(sound: -1, level: now.levels[a.track], pan: now.pans[a.track])
      (s.sound, s.pack) = (-1, a.sound.id)
      if a.done != nil { s.knobs = [0.5, 0.5, 0.5] }
      all[a.track] = s
      now.seconds = all
    }
    return now
  }
  /// The tracks whose knobs go back to where they were made once their new sound is there.
  /// What its letters have, the same way.
  func soon(_ book: JamBook) -> JamBook {
    var book = book
    for a in coming { if let all = book.sounds { book.sounds = GlowJams.coming(a.sound.id, a.track, in: a.letter, second: a.second, fresh: a.done != nil, all) } }
    return book
  }
  var freshSoon: [Int] { comingHere.filter { $0.done != nil && !$0.second }.map { $0.track } }
  var stageNew: GlowStage.Kept? { stage?.fresh }

  /// The loops as their file has them, once it has them all; nil when they could not all be kept.
  func keepLoops(_ done: @escaping (Data?) -> Void) {
    guard let loops = host.loops else { return done(nil) }
    loops.flush { [weak loops] in done(loops?.whole) }
  }
  /// The desk has put the key on the engine (GlowHost says why it has to).
  func loopsFollowKey() { host.loopsFollowKey() }
  /// The same as keepLoops, if it is so now.
  var loopsKept: Data? { host.loops?.whole }

  /// Another song in place of this one: its loops, stopped, then its players (`next`, asked for once the loops are in).
  /// `done(false)`: its loops could not be put in, or there are newer ones here than `old`, which were put away; nothing has
  /// changed.
  func wear(loops: Data, old: Data?, _ next: @escaping () -> GlowStage.Kept, _ done: @escaping (Bool) -> Void) {
    guard let kept = host.loops else { return done(false) }
    kept.replace(with: loops, old: old) { [weak self] ok in
      guard let self = self, ok, let stage = self.stage else { return done(false) }
      let next = next()
      for (k, n) in self.picks { self.picks[k] = n + 1 }        // (a sound still on its way was the other song's)
      self.asked = []
      self.loading = nil
      self.returning = []
      self.taken = [:]
      stage.wear(next)
      self.owe()
      self.choose(track: self.track)
      self.bringMine()
      self.frame()
      done(true)
    }
  }

  // MARK: the chord pad

  private func beginQuads(_ engine: GlowEngine) {
    let kept = UserDefaults.standard.dictionary(forKey: AtelierModel.quadsKept) ?? [:]
    // (it alters the keys' chords, whoever plays them; the third effect a song comes with is the one that repeats)
    let q = GlowQuads(engine: engine, track: GlowStage.Seat.keys.rawValue, slot: kept["slot"] as? Int ?? 2)
    q?.turn = kept["turn"] as? Int ?? 0
    q?.wide = kept["wide"] as? Int ?? 0
    turned = Set((kept["places"] as? [Int] ?? []).filter { $0 >= -1 && $0 < AtelierModel.tracks })
    quads = q
    if let q = q { quadWords.read(q.state) }
  }

  func keepQuads() {
    guard let q = quads else { return }
    UserDefaults.standard.set(["slot": q.slot, "turn": q.turn, "wide": q.wide, "places": turned.sorted()] as [String: Any], forKey: AtelierModel.quadsKept)
  }

  /// Where an instrument is turned over: its seat, or -1 for those that sit in none.
  private func place(of source: GlowSource) -> Int { stage?.seats[source.id]?.rawValue ?? -1 }

  /// It shows the chord pad, which alters what the keys play.
  private func alters(_ place: Int) -> Bool { turned.contains(place) && !steering.contains(place) }
  /// What a Lightpad has behind its notes, and which of the two it shows.
  private func lay(_ source: GlowSource, at place: Int) {
    let hand = AtelierModel.hand(of: place)
    midi?.steer(source, by: steering.contains(place) && steers.indices.contains(hand) ? steers[hand] : nil)
    midi?.turn(source, on: turned.contains(place))
  }

  /// The pad at a seat shows the chord pad (or Steer) in place of its own, or its own again: a Lightpad, and the glass.
  func turnOver(_ place: Int) {
    turned.formSymmetricDifference([place])
    for s in sources where self.place(of: s) == place { lay(s, at: place) }
    // (a chord that was held would ring on with nothing in sight to end it)
    endHold()
    keepQuads()
  }

  /// HOLD is over when the chord pad is nowhere to be seen: not on the glass, and on no Lightpad (it was unplugged).
  private func endHold() {
    guard let q = quads, q.hold else { return }
    let glass = turned.contains { $0 >= 0 && $0 != GlowStage.Seat.keys.rawValue && alters($0) }
    if !glass, !sources.contains(where: { $0.kind == .lightpad && alters(place(of: $0)) }) { q.hold = false }
  }

  // MARK: Steer

  static func hand(of place: Int) -> Int { place < 0 ? GlowSteer.hands - 1 : place }

  private func beginSteer(_ engine: GlowEngine) {
    steers = (0..<GlowSteer.hands).compactMap { GlowSteer(engine: engine, hand: $0) }
    for s in steers { s.onChange = { [weak self, weak s] in self?.readSteers(s) } }
    steering = Set((UserDefaults.standard.array(forKey: AtelierModel.steersKept) as? [Int] ?? []).filter { $0 >= -1 && $0 < AtelierModel.tracks })
  }
  private func readSteers(_ one: GlowSteer?) {
    let keeps = Set(steers.indices.filter { steers[$0].hold }), holds = Set(steers.indices.filter { steers[$0].state.holds })
    if keeps != steerKeeps { steerKeeps = keeps }
    if holds != steerHolds { steerHolds = holds }
    if let s = one { steered?(s) }
  }
  func letSteerGo() { for s in steers { s.letGo() } }

  /// These places have Steer behind their notes, the others the chord pad.
  func put(steers places: Set<Int>) {
    let old = steering
    steering = places
    UserDefaults.standard.set(places.sorted(), forKey: AtelierModel.steersKept)
    // (HOLD goes too: Steer put there again would keep knobs that nobody asked it to keep)
    for p in old.subtracting(places) where steers.indices.contains(AtelierModel.hand(of: p)) {
      steers[AtelierModel.hand(of: p)].hold = false
      steers[AtelierModel.hand(of: p)].letGo()
    }
    for s in sources where old.contains(place(of: s)) != places.contains(place(of: s)) { lay(s, at: place(of: s)) }
    endHold()
  }

  // MARK: the stage

  /// A pad of a seat's surface on the screen, touched or let go.
  func touch(track: Int, finger: Int, note: Int, on: Bool) {
    guard let stage = stage, let seat = GlowStage.Seat(rawValue: track) else { return }
    stage.touch(seat, finger: finger, note: note, on: on)
  }

  /// `second`: of its second sound, or of its first; nil: of the one that is up.
  func setLevel(_ level: Double, track: Int, second: Bool? = nil) {
    stage?.setLevel(Float(level), track: track, second: second)
    frame()
  }

  /// A track between the two speakers: -1 left, 0 the middle, 1 right.
  func setPan(_ pan: Double, track: Int, second: Bool? = nil) {
    stage?.setPan(Float(pan), track: track, second: second)
    frame()
  }

  func setMuted(_ on: Bool, track: Int) {
    stage?.setMuted(on, track: track)
    frame()
  }

  /// A seat's surface on the screen as a touch layout (GlowStage.surface(of:)): a view gives it fingers and draws its
  /// tiles; the stage keeps it on its seat's track and in its layout. Nil until the sound has started.
  func surface(of seat: GlowStage.Seat) -> GlowTouch? { stage?.surface(of: seat) }

  /// The touch layout of a seat's surface (GlowTouch's number); nil: the one that suits the seat's sound.
  func setLayout(_ layout: Int?, seat: GlowStage.Seat) {
    stage?.setLayout(layout, seat: seat)
    frame()
  }

  /// A track's sound when it is a person's own (GlowPackSound.id); nil: a built-in one, also while the person's own is
  /// still on its way back after a launch.
  func packSound(track: Int) -> String? {
    guard let stage = stage, let engine = engine, !engine.isOwn(sound: Int(engine.get(GS_NOW_SOUND, track))) else { return nil }
    let id = stage.pack(track, second: stage.isUp(track))
    guard !id.isEmpty else { return nil }
    return id
  }

  /// The ids of the pack sounds it has, in both its places: that of the one that is up comes first.
  func packSounds(track: Int) -> [String] {
    guard let stage = stage, let engine = engine else { return [] }
    let up = stage.isUp(track)
    return [up, !up].compactMap { second in
      let n = Int(engine.get(second ? GS_TWO_SOUND : GS_SOUND, track)), id = stage.pack(track, second: second)
      return n < 0 || engine.isOwn(sound: n) || id.isEmpty ? nil : id
    }
  }

  /// A finger of the screen's own on a punch-in leans in so far, 0 ... 1; nil: it left (GlowStage.punch).
  func punch(_ pad: Int, _ lean: Double?) { stage?.punch(pad, lean: lean) }

  // A player has two places for a sound (GlowStage.Second), and is at one of them: that is the one a sound goes to.

  /// The place it is at, as a number: the track, or that | 4 for its second.
  private func place(_ track: Int) -> Int { track | (stage?.atSecond[track] ?? false ? 4 : 0) }
  /// To its other sound, or to the place that is said.
  func flip(track: Int, toSecond: Bool? = nil) {
    guard let stage = stage, track >= 0, track < AtelierModel.tracks else { return }
    stage.flip(track: track, toSecond: toSecond)
    if track == self.track { choose(track: track) }
    frame()
  }
  /// Its second place is empty again.
  func takeOutSecond(track: Int) {
    guard let stage = stage, track >= 0, track < AtelierModel.tracks else { return }
    taken[track] = stage.second(track).map { Taken(second: $0, letter: stage.jams.at[track]) }
    picked(track | 4)
    owed[track | 4] = nil
    stage.takeOutSecond(track: track)
    if track == self.track { choose(track: track) }
    frame()
  }
  /// A second sound that was taken out, and the letter it was taken out in: there it can come back, until another song.
  struct Taken {
    let second: GlowStage.Second
    let letter: Int
  }
  func canPutBack(_ track: Int) -> Bool {
    guard let stage = stage, let t = taken[track] else { return false }
    return t.letter == stage.jams.at[track] && !stage.hasSecond(track)
  }
  func putBackSecond(track: Int) {
    guard canPutBack(track), let stage = stage, let t = taken[track] else { return }
    taken[track] = nil
    picked(track | 4)
    stage.putBack(t.second, track: track)
    if !t.second.pack.isEmpty {
      owed[track | 4] = t.second.pack
      bringMine()
    }
    frame()
  }
  /// A sound is on its way to its second place, in the letter it is at.
  func isComingSecond(_ track: Int) -> Bool { comingHere.contains { $0.place == track | 4 } }
  /// A sound is on its way to where the track is.
  func isLoading(_ track: Int) -> Bool { soonOn(track) != nil }
  /// The id of that sound.
  func soonOn(_ track: Int) -> String? { comingHere.last { $0.place == place(track) }?.sound.id }
  func isReturning(_ track: Int) -> Bool { returning.contains(place(track)) }
  /// The knobs of its first sound, and all of its second, whichever is up.
  func firstKnobs(_ track: Int) -> [Double]? { engine.map { e in (0..<3).map { Double(e.get(GS_MACRO, track | $0 << 2)) } } }

  /// A person gives a track a sound: the engine's number of a built-in one, or of a pack's that the engine holds.
  func setSound(_ number: Int, track: Int) {
    guard track >= 0, track < AtelierModel.tracks else { return }
    picked(place(track))
    put(number, track: track, second: stage?.atSecond[track] ?? false)
  }

  /// The same at one of its two places, whichever it is at (the wiring table).
  func setSound(_ number: Int, track: Int, second: Bool) {
    guard track >= 0, track < AtelierModel.tracks else { return }
    picked(track | (second ? 4 : 0))
    put(number, track: track, second: second)
  }
  /// Its second sound comes up into its first place: as loud as it was there, where it stood between the speakers, its
  /// knobs where they were turned to. false, and nothing is done: it has none, or a pack's that is still on its way.
  /// (The second place keeps it too: `takeOutSecond` empties that.)
  func promoteSecond(track: Int) -> Bool {
    guard let stage = stage, let engine = engine, track >= 0, track < AtelierModel.tracks, let s = stage.second(track) else { return false }
    let number = Int(engine.get(GS_TWO_SOUND, track))
    guard number >= 0 else { return false }
    picked(track)
    put(number, track: track, second: false)
    stage.setLevel(s.level, track: track, second: false)
    stage.setPan(s.pan, track: track, second: false)
    for i in 0..<3 where s.knobs.indices.contains(i) { engine.set(GS_MACRO, track | i << 2, s.knobs[i]) }
    frame()
    return true
  }

  private func put(_ number: Int, track: Int, second: Bool) {
    guard let stage = stage else { return }
    let pack = (slots?.held ?? []).compactMap { $0 }.first { $0.sound == number }?.id ?? ""
    stage.setSound(number, track: track, pack: pack, second: second)
    owed[track | (second ? 4 : 0)] = nil
    if track == self.track { choose(track: track) }
    frame()
    stack()
  }

  func record(track: Int) { stage?.record(track: track) }
  /// REC from one button for the whole stage: for the loop that is being laid, else for whoever played last. Which
  /// track that is now, for the button's words: `live.now.recordTrack`.
  func record() { stage?.record() }
  func undo(track: Int) { stage?.undo(track: track) }
  func undo() { stage?.undo() }
  func redo() { stage?.redo() }
  func stay() { stage?.stay() }
  func clear(track: Int) { stage?.clear(track: track) }
  /// One of a track's twelve loops goes, the one it plays or one that waits in another slot.
  func clear(track: Int, slot: Int) { stage?.clear(track: track, slot: slot) }
  func clearAll() { stage?.clearAll() }
  func transport(play: Bool) { stage?.transport(play: play) }
  /// A track's twelve loops (each strip's `slots`): one of them in on the next bar line, the same slot on every
  /// track, and "Keep that", which makes a loop of what was just played and says which slot it goes to. How long
  /// until a queued one comes in: `live.now.beatsToSwitch`.
  func queue(track: Int, slot: Int, again: Bool = true) { stage?.queue(track: track, slot: slot, again: again) }
  func queueSet(_ slot: Int) { stage?.queueSet(slot) }
  @discardableResult
  func keep(track: Int, bars: Int? = nil) -> Int? { stage?.keep(track: track, bars: bars) }

  // The Drums generator (ADR-001 Slice 1b): the groove's settings, its transport and fill, and writing it as a loop.
  func groove() -> HubDrums? { stage?.groove() }
  func setGroove(_ drums: HubDrums) { stage?.setGroove(drums) }
  @discardableResult
  func startGroove(track: Int) -> Bool {
    let plays = stage?.startGroove(track: track) ?? false
    if !plays, stage?.isUp(track) ?? false { note = "The drummer plays a player’s first sound: put the drums there" }
    return plays
  }
  func stopGroove() { stage?.stopGroove() }
  func grooveFill(_ on: Bool) { stage?.setFill(on) }
  @discardableResult
  func writeGroove(track: Int, bars: Int) -> Int? { stage?.write(track: track, bars: bars) }

  func setTempo(_ beats: Double) {
    stage?.setTempo(beats)
    frame()
  }

  func setClick(_ mode: Int) {
    stage?.setClick(mode)
    frame()
  }

  /// The two pads change places.
  func swapPads() {
    stage?.swapPads()
    frame()
  }

  /// An instrument into a seat, or into none: it then plays the extra track.
  func move(_ source: GlowMIDI.Source, to seat: GlowStage.Seat?) {
    stage?.move(source, to: seat)
    frame()
  }

  func rescan() {
    midi?.rescan()
    readSources()
  }

  private func readSources() {
    sources = midi?.sources ?? []
    stage?.update(sources)
    endHold()
    frame()
  }

  /// While the app can be seen the stage's picture is read thirty times a second; the facts four times, while the
  /// sheet that shows them is open.
  private func watch(_ on: Bool) {
    seen = on
    frames?.invalidate()
    frames = nil
    if on {
      let timer = Timer(timeInterval: 1.0 / 30, repeats: true) { [weak self] _ in self?.frame() }
      RunLoop.main.add(timer, forMode: .common)
      frames = timer
      frame()
    }
    watchFacts(wantsFacts)
  }

  /// The sheet with the facts came or went.
  func watchFacts(_ on: Bool) {
    wantsFacts = on
    slow?.invalidate()
    slow = nil
    guard on && seen else { return }
    let timer = Timer(timeInterval: 0.25, repeats: true) { [weak self] _ in self?.readFacts() }
    RunLoop.main.add(timer, forMode: .common)
    slow = timer
    readFacts()
  }

  /// The stage's newest picture: what stands is published when it changed, what moves goes to the views that show it.
  private func frame() {
    guard let stage = stage else { return }
    let all = stage.picture()
    let still = all.still
    if still != picture {
      picture = still
      fetchJams()
    }
    let now = all.live
    if now != live.now { live.now = now }
  }

  // MARK: the sheet: a track's sound, a person's own sounds

  /// The track the sheet looks at.
  func choose(track index: Int) {
    guard let engine = engine else { return }
    track = max(0, min(AtelierModel.tracks - 1, index))
    sound = Int(engine.get(GS_NOW_SOUND, track))
    readGrid()
  }

  /// A sound onto the track the sheet looks at.
  func choose(sound index: Int) { setSound(index, track: track) }

  /// The folder of zips read again.
  func lookAtLibrary() {
    if library.wanted == nil { _ = keeper.readOn() }
    library.refresh { [weak self] in
      guard let self = self else { return }
      // (the first time there is anything to turn: every pack was on until now, and stays so)
      if self.library.wanted == nil { self.keeper.allOn() }
      self.readLibrary()
    }
  }

  /// Zips from the Files app's picker, or one opened with ATELIER: copied into the folder and read.
  func add(_ urls: [URL]) {
    guard !urls.isEmpty, !adding else { return }
    adding = true
    keeper.add(urls, says: { [weak self] in self?.note = $0 }) { [weak self] problems in
      guard let self = self else { return }
      self.adding = false
      self.note = problems.joined(separator: "\n")
      self.readLibrary()
    }
  }

  /// A pack on, or off again: its sounds leave the shelves, its file stays. Who plays one of them keeps it.
  func turn(pack id: String, on: Bool) {
    guard let card = cards.first(where: { $0.id == id }), !card.plain else { return }
    if on { library.wanted?.insert(id) } else { library.wanted?.remove(id) }
    keeper.keepOn()
    rack.moving.insert(id)
    stack()
    library.refresh { [weak self] in
      guard let self = self else { return }
      self.rack.moving.remove(id)
      self.readLibrary()
    }
  }

  /// A zip leaves the folder, with every pack in it. What the engine holds of it plays on.
  func remove(_ card: PackCard) {
    do {
      try library.remove(file: card.file)
      note = ""
    } catch {
      note = "\(card.file): \(error.localizedDescription)"
    }
    if !card.plain {
      library.wanted?.remove(card.id)
      keeper.keepOn()
    }
    readLibrary()
  }

  /// One of them by its id, with what was put into it, its pack turned on or not.
  func mine(_ id: String) -> GlowPackSound? { library.sound(id) }
  func cover(_ id: String, side: Int, done: @escaping (UIImage?) -> Void) { keeper.cover(id, side: side, done: done) }
  func hear(pack id: String, sound: String, done: ((String?) -> Void)?) { keeper.hear(pack: id, sound: sound, done: done) }
  func hush() { keeper.hush() }

  /// What the packs' page shows, after anything of it changed.
  private func stack() {
    rack.players = (0..<AtelierModel.tracks).map { packSound(track: $0).map { GlowPackSound.base(of: $0) } }
    let new = rack.cards
    if cards != new { cards = new }
  }

  /// A sound of a pack onto the track the sheet looks at, where it is: decoded if the engine does not hold it yet. `done` is told
  /// the track, and whether it was its second place, once the sound is on it (not when it could not be made ready, or another was picked meanwhile).
  /// While another is being decoded it waits its turn: the last one asked for on a track is the one that track gets.
  func play(_ sound: GlowPackSound, done: ((Int, Bool) -> Void)? = nil) { play(sound, at: place(track), done: done) }
  /// The same onto a place that is said: a track, or that | 4 for its second (the wiring table).
  func play(_ sound: GlowPackSound, at place: Int, done: ((Int, Bool) -> Void)? = nil) {
    guard slots != nil, place >= 0, place < 2 * AtelierModel.tracks, !comingHere.contains(where: { $0.place == place && $0.sound.id == sound.id }) else { return }
    let pick = picked(place)
    let next = Asked(sound: sound, place: place, letter: stage?.jams.at[place & 3] ?? -1, pick: pick, done: done), busy = decoding != nil
    show(next)
    guard busy else { return load(next) }
    asked.removeAll { $0.spot == next.spot }
    asked.append(next)
  }
  /// The sounds on their way that are still wanted, one a place at most.
  private var coming: [Asked] { ([decoding].compactMap { $0 } + asked).filter { picks[$0.spot] == $0.pick } }
  /// Something was picked for a place in the letter it is at: what was still on its way there is not wanted any more.
  @discardableResult
  private func picked(_ place: Int) -> Int {
    let spot = AtelierModel.spot(place, stage?.jams.at[place & 3] ?? -1), n = (picks[spot] ?? 0) + 1
    picks[spot] = n
    return n
  }
  private static func spot(_ place: Int, _ letter: Int) -> Int { place | (letter + 1) << 3 }
  /// Those for the letter its player is at; one for another letter goes there.
  private var comingHere: [Asked] { coming.filter { isHere($0) } }
  private func isHere(_ a: Asked) -> Bool { a.letter < 0 || a.letter == stage?.jams.at[a.track] }
  private struct Asked {
    let sound: GlowPackSound
    let place: Int
    /// The letter of the loops its player was at (GlowJams.at).
    let letter: Int
    let pick: Int
    let done: ((Int, Bool) -> Void)?
    var track: Int { place & 3 }
    var second: Bool { place > 3 }
    var spot: Int { AtelierModel.spot(place, letter) }
  }
  private func show(_ a: Asked) {
    loadingName = a.sound.name
    loading = a.sound.id
    note = ""
  }
  private func load(_ a: Asked) {
    guard let slots = slots else { return }
    let sound = a.sound
    decoding = a
    slots.load(sound) { [weak self] result in
      guard let self = self else { return }
      self.decoding = nil
      // (one whose track was given something else meanwhile is not read at all)
      self.asked.removeAll { self.picks[$0.spot] != $0.pick }
      let next = self.asked.isEmpty ? nil : self.asked.removeFirst()
      if let next = next { self.show(next) } else { self.loading = nil }
      defer { if let next = next { self.load(next) } }
      switch result {
      case .failure(let error):
        self.note = "\(sound.name): \(error.localizedDescription)"
      case .success(let number):
        self.readHeld()
        guard self.picks[a.spot] == a.pick else { return }
        if !self.isHere(a), let stage = self.stage {
          stage.jams.give(number, pack: sound.id, a.track, in: a.letter, second: a.second, fresh: a.done != nil, stage)
          return self.frame()
        }
        self.put(number, track: a.track, second: a.second)
        a.done?(a.track, a.second)
      }
    }
  }

  private func readLibrary() {
    // (first: who is told of new packs finds what goes with them)
    lines = keeper.read(into: &rack)
    shelved = keeper.shelved(lines)
    packs = library.packs
    unread = library.unread
    modules = library.modules
    libraryRead = true
    stack()
    jamsAsked = []
    bringMine()
  }

  /// The pack sounds the song has come back, those of a pack that is off too: it is read for them, and stays off.
  private func bringMine() {
    guard libraryRead else { return }
    let played = stage.map { s in (0..<2 * AtelierModel.tracks).map { s.pack($0 & 3, second: $0 > 3) } + s.jams.packs(s) } ?? []
    keeper.lend(for: (played + owed.values).filter { !$0.isEmpty }) { [weak self] in
      self?.restore()
      self?.fetchJams()
    }
  }

  /// The pack sounds the tracks had when the app was last open are decoded again and put back, each onto its track
  /// (a track plays its built-in sound meanwhile). One whose zip has left the folder is told of once, and comes back when
  /// the zip does.
  private func restore() {
    guard let slots = slots, let stage = stage, !owed.isEmpty else { return }
    var gone = 0
    for (place, id) in owed.sorted(by: { $0.key < $1.key }) {
      guard let sound = library.sound(id) else {
        gone += 1
        continue
      }
      owed[place] = nil
      returning.insert(place)
      slots.load(sound) { [weak self] result in
        guard let self = self else { return }
        self.returning.remove(place)
        // (a person may have given the track another sound while this one was decoded: theirs stays)
        guard stage.pack(place & 3, second: place > 3) == id else { return }
        switch result {
        case .failure(let error): self.note = "\(sound.name) could not be put back: \(error.localizedDescription)"
        case .success(let number):
          self.readHeld()
          self.put(number, track: place & 3, second: place > 3)
        }
      }
    }
    if gone > 0, !owedTold {
      owedTold = true
      note = gone == 1 ? "A sound’s pack is gone. A built-in one plays instead." : "The packs of \(gone) sounds are gone. Built-in ones play instead."
    }
  }

  /// The pack sounds that players have in letters of the loops (GlowJams): decoded once each, and there when their letter comes in.
  func fetchJams() {
    guard libraryRead, let slots = slots, let stage = stage else { return }
    for id in stage.jams.packs(stage) where !jamsAsked.contains(id) {
      jamsAsked.insert(id)
      guard let sound = library.sound(id) else { continue }
      slots.load(sound) { [weak self] result in
        guard let self = self, case .success(let number) = result else { return }
        self.jamsAsked.remove(id)
        self.readHeld()
        stage.jams.arrived(id, as: number, stage)
      }
    }
  }
  private var jamsAsked: Set<String> = []

  /// How much memory the sounds take, in a sentence.
  var memoryWords: String {
    guard let s = slots else { return "" }
    let mb = 1_048_576, left = GlowSlots.left()
    return "The sounds take \(s.bytes / mb) MB of \(s.limit / mb) MB." + (left > 0 ? " iPadOS leaves the app \(left / mb) MB more." : "")
  }

  /// What the slots hold, for the sound pickers and the library's ticks.
  private func readHeld() {
    let all = (slots?.held ?? []).compactMap { $0 }
    held = Set(all.map { $0.id })
    sounds = builtIn + all.map { Choice(id: $0.sound, name: $0.name) }
  }

  /// A pad of the sheet's own grid: it plays the track the sheet looks at.
  func note(on: Bool, note: Int, finger: Int) {
    if GlowStage.Seat(rawValue: track) != nil {
      touch(track: track, finger: finger, note: note, on: on)
    } else {
      // (the extra track is the selected one: the screen's own notes play it)
      engine?.midi(.screen, pad: true, (on ? 0x90 : 0x80) | (finger & 15), note, on ? 100 : 0)
    }
  }

  private func readGrid() {
    guard let engine = engine else { return }
    let g = engine.grid(track: track)
    var rows: [[Pad]] = []
    for row in stride(from: g.side - 1, through: 0, by: -1) {
      rows.append((0..<g.side).map { Pad(note: g.notes[row * g.side + $0], fill: g.fills[row * g.side + $0]) })
    }
    if rows != grid { grid = rows }
  }

  private func readFacts() {
    guard let engine = engine else { return }
    engine.pump()
    let r = host.report
    let s = engine.stats
    // (how long notes wait is counted for one output and one buffer length at a time)
    let heardOver = r.route + " \(r.bufferFrames) \(Int(r.sampleRate))"
    if heardOver != countedOver {
      if !countedOver.isEmpty { engine.resetWaits() }
      countedOver = heardOver
    }
    var now = [
      Fact(id: "Sound", value: r.asleep ? "asleep" : r.running ? "running" : "stopped"),
      Fact(id: "Output", value: r.route.isEmpty ? "none" : r.route),
      Fact(id: "Hardware", value: "\(Int(r.sampleRate)) Hz, \(r.bufferFrames) frames (" + String(format: "%.1f", r.bufferMs) + " ms)"),
      Fact(id: "Output latency", value: String(format: "%.1f ms", r.outputLatencyMs)),
      Fact(id: "Engine", value: "\(Int(engine.sampleRate)) Hz, \(engine.quantum) frames at a time, \(engine.views) views"),
      Fact(id: "Longest block asked", value: "\(s.longest) frames"),
      Fact(id: "Blocks", value: "\(s.blocks)"),
      Fact(id: "Events played", value: "\(s.events)"),
      Fact(id: "Events dropped", value: "\(s.dropped)"),
      Fact(id: "Your sounds", value: "\(engine.soundBytes / 1_048_576) MB held, room for \((slots?.limit ?? 0) / 1_048_576) MB")
    ]
    // from a note's own time (Core MIDI's stamp) to its sound: the engine's part counted, the output's as iOS tells it
    now.append(Fact(id: "Note to sound, by cable", value: engine.waits(.cable).said(outputMs: r.outputLatencyMs)))
    now.append(Fact(id: "Note to sound, by Bluetooth", value: engine.waits(.bluetooth).said(outputMs: r.outputLatencyMs)))
    let other = engine.waits(.other)
    if other.notes > 0 { now.append(Fact(id: "Note to sound, other MIDI", value: other.said(outputMs: r.outputLatencyMs))) }
    for (i, line) in (midi?.drivers ?? []).enumerated() { now.append(Fact(id: "MIDI source \(i + 1)", value: line)) }
    if now != facts { facts = now }
  }

#if DEBUG
  // MARK: for a picture of the stage where nobody can touch it

  /// A picture was asked for whose name ends in "-turned" (see `shot`).
  static let shotTurned = ProcessInfo.processInfo.environment["ATELIER_SHOT"]?.hasSuffix("-turned") ?? false

  /// CI photographs the stage in a simulator (.github/workflows/screens.yml): ATELIER_SHOT in the launch's environment
  /// names the state to show. "seated": made-up instruments in the three seats, a loop going round under the left
  /// pad, a chord held at the keys. A name that ends in "-wide" asks iOS to turn the iPad on its side; one that ends
  /// in "-turned" draws the stage as it is on its side inside the upright screen (`Turned`), for where iOS turns
  /// nothing. Not in a release build.
  private func shot() {
    guard let what = ProcessInfo.processInfo.environment["ATELIER_SHOT"], let stage = stage else { return }
    func after(_ seconds: Double, _ work: @escaping () -> Void) { DispatchQueue.main.asyncAfter(deadline: .now() + seconds, execute: work) }
    if what.hasSuffix("-wide") { after(0.3) { Device.turnWide() } }
    guard what.hasPrefix("seated") else { return }
    midi?.onChange = nil                                // (the made-up list stays)
    sources = [
      GlowSource(id: 9001, name: "Lightpad BLOCK", kind: .lightpad, shows: .lit, detail: "our grid", port: 20, serial: "LPMMADEUP0000001"),
      GlowSource(id: 9002, name: "LUMI Keys BLOCK", kind: .lumi, shows: .lit, detail: "LKB", port: 21, serial: "LKBMADEUP0000001"),
      GlowSource(id: 9003, name: "Lightpad BLOCK 2", kind: .lightpad, shows: .wait, detail: "loading our grid", port: 22, serial: "LPMMADEUP0000002")
    ]
    stage.update(sources)
    stage.setClick(3)                                   // (no count-in: the loop is laid at once)
    stage.setTempo(120)                                 // (a bar in two seconds)
    let drums = stage.picture().strips[0].notes
    let keys = stage.picture().strips[1].notes
    guard drums.count >= 4, keys.count >= 12 else { return }
    after(1.0) { stage.record(track: 0) }
    for hit in 0..<4 {
      after(1.1 + 0.5 * Double(hit)) { stage.touch(.left, finger: 1, note: drums[hit], on: true) }
      after(1.3 + 0.5 * Double(hit)) { stage.touch(.left, finger: 1, note: drums[hit], on: false) }
    }
    after(2.9) { stage.record(track: 0) }               // (it closes on its bar)
    after(3.4) {
      for (finger, pad) in [0, 7, 9].enumerated() { stage.touch(.keys, finger: 2 + finger, note: keys[pad], on: true) }
    }
    // (the chords' page holds a chord of its own: what sounds there is that one and nothing else)
    if what.split(separator: "-").contains("chords") {
      after(3.5) {
        for (finger, pad) in [0, 7, 9].enumerated() { stage.touch(.keys, finger: 2 + finger, note: keys[pad], on: false) }
      }
    }
  }
#endif
}

extension AtelierModel: PackHost {}
