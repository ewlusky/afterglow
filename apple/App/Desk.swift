// AFTERGLOW for the iPhone – what the screens need beyond the model: the line that says what to do, the notes a hand
// holds, where each loop is, the sounds' pictures, and "Show me", the app's own finger.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import Combine
import UIKit
import GlowKit
import GlowCore

final class Desk: ObservableObject {
  @Published private(set) var line = Line(small: "")
  /// The way back, while the line tells of a change to the loops.
  @Published private(set) var offer: LineOffer?
  /// What the hand holds: a note, a chord, a drum.
  @Published private(set) var read = ""
  /// What each tab says of its loop.
  @Published fileprivate(set) var states = ["", "", "", ""]
  /// "Show me" is under way.
  @Published private(set) var shows = false
  /// The phrase that is being learned (it is under way with "Show me", on the same clock).
  @Published private(set) var learning: Learning?
  /// The sound whose touches were shown last: its phrase is what comes next.
  @Published private var shown: SoundKey?
  private var learns: (key: SoundKey, notes: [Int])?
  private var stepRang = 0.0
  // when the step that is waited for began, and whether its pad sounded a moment ago and was struck since
  private var stepAt = 0.0
  private var (rang, fresh) = (false, false)
  /// Something is heard: the light in the faders moves.
  @Published fileprivate(set) var sounds = false

  /// What stands where the pads are.
  @Published var page = DeskPage.pads { didSet { if page != oldValue { left(oldValue) } } }
  /// Every instrument's chords and arp, and the four effects, as the engine has them.
  @Published fileprivate(set) var extras = Extras()
  /// The shapes a person gave the chords, and the place of the one that was touched last.
  @Published fileprivate(set) var book = ChordBook.kept(in: .standard) ?? ChordBook()
  @Published fileprivate(set) var chosen: Int?
  fileprivate var pressed: Set<Int> = []
  let strings = StringsRinging()
  private let strum = ChordStrum()
  private var trying: DispatchWorkItem?
  /// The sounds that are loved, and those a person stayed with.
  @Published fileprivate(set) var finds = SoundShelf.kept(in: .standard) ?? SoundShelf()
  func shelve(_ change: (inout SoundShelf) -> Void) {
    change(&finds)
    finds.keep(in: .standard)
  }
  private var scaleRun = 0
  /// The line has nothing to say but what the chords are: the shapes may stand there.
  @Published private(set) var shapes = false
  /// The effect in front, those a finger is on, and what each makes of the instrument in front, measured.
  @Published var card = 2
  @Published fileprivate(set) var touched: Set<Int> = []
  @Published fileprivate(set) var answers: [SoundPictures.Answer] = []
  /// The notes of the instrument in front that sound, while the wheel is up.
  @Published fileprivate(set) var notes: [Int] = []

  let pictures = SoundPictures()
  /// What each instrument plays now and has played round its loop (Look/FaceLife.swift), stepped by the strip.
  fileprivate(set) var faces = [FaceLife](repeating: FaceLife(), count: Afterglow.tracks)

  /// Plays a touch away from the pads, for the page that shows what it adds.
  let player = HandPlayer()

  weak var app: Afterglow?
  weak var pads: PadSurface?
  weak var strip: StripSurface?
  weak var tiles: TileSurface?
  weak var answer: AnswerSurface?
  weak var rings: ArpSurface?

  // the loops that wait, and the empty place that is to be recorded in; the one each instrument is at
  fileprivate var shelf = LoopShelf(tracks: Afterglow.tracks)
  @Published fileprivate var at = [Int](repeating: 0, count: Afterglow.tracks)
  fileprivate var beats = 0

  // where the drummer sits while it plays: the track, the kit it was told of, and whether it was heard to begin
  fileprivate var seat: (track: Int, kit: Beat.Kit, plays: Bool)?
  // what fingers hold on the wheel and on the rings
  fileprivate var struck = Strikes()
  // the phrase was started so that an effect is heard on something
  fileprivate var started = false
  fileprivate var kept: DispatchWorkItem?
  fileprivate var measured = 0
  fileprivate var later: DispatchWorkItem?

  private var watching: Set<AnyCancellable> = []
  private var showLine: Line?
  private var showTimer: CADisplayLink?
  private var showAt = 0.0
  private var showKit = false
  private var hit = -1
  // the count-in's beat: when the count last changed
  private var count = 0
  private var countAt = 0.0
  // the notes heard of a person so far, and those of them since there was a loop
  private var heard = 0
  private var played = 0
  /// The player's message the toast on show stands for.
  private var said: (id: Int, code: Int, arg: Int)?

  func follow(_ app: Afterglow) {
    guard self.app == nil else { return }
    self.app = app
    app.objectWillChange.sink { TouchLog.say("app says") }.store(in: &watching)
    objectWillChange.sink { TouchLog.say("desk says") }.store(in: &watching)
    player.emit = { [weak app] status, d1, d2 in app?.screen(status, d1, d2) }
    app.live.onGlow = { [weak self] in
      self?.listen()
      self?.pads?.wake()
      self?.strip?.wake()
    }
    // (the lit surfaces, and the line's words, go by the clock; the screens round them do not)
    app.live.onBeat = { [weak self] in self?.speak() }
    app.onRelease = { [weak self] in
      self?.stopShowing()
      self?.pads?.releaseAll()
      self?.letGo()
    }
    if let engine = app.engine { extras = Extras.begin(engine, .standard) }
    NotificationCenter.default.publisher(for: UIApplication.didEnterBackgroundNotification).sink { [weak self] _ in self?.rest() }.store(in: &watching)
    // (@Published tells before it changes: the words are made a moment later, once for all that changed together)
    app.objectWillChange.receive(on: DispatchQueue.main).sink { [weak self] in self?.speak() }.store(in: &watching)
    pictures.objectWillChange.receive(on: DispatchQueue.main).sink { [weak self] in self?.strip?.wake() }.store(in: &watching)
    // (a person's own sound put back at the start is known before the library is read, and has no picture until then)
    app.$packs.receive(on: DispatchQueue.main).sink { [weak self, weak app] _ in
      guard let self = self, let app = app else { return }
      for t in 0..<Afterglow.tracks { if let id = app.song.tracks[t].mine, let s = app.mine(id) { self.pictures.want(s) } }
    }.store(in: &watching)
    pictures.start()
    speak()
  }

  /// The notes a person played while there was no loop (the app's own finger's are not theirs).
  private func listen() {
    guard let app = app, let all = app.engine?.played?.notes else { return }
    let new = max(0, all - heard), had = played
    heard = all
    if app.transport.loops.contains(where: { $0.state != .empty }) { played = 0 } else if !shows { played += new }
    if (had >= LoopTalk.someNotes) != (played >= LoopTalk.someNotes) { speak() }
  }

  func names(_ app: Afterglow) -> [String] { app.looks.map { Said.name($0.name) } }

  fileprivate func speak() {
    guard let app = app else { return }
    // (a take is the player's own: the app's finger is not recorded)
    if shows, app.transport.recording >= 0 { return stopShowing() }
    strip?.wake()
    tiles?.wake()
    rings?.wake()
    if shelf.lays != nil { pads?.wake() }
    read(app)
    follow(kit: app)
    var m = Guide.Moment()
    m.page = app.showMixer ? .pads : page
    m.mixer = app.showMixer
    m.transport = app.transport
    m.selected = app.song.selected
    m.next = app.live.snap.next
    m.slots = app.live.snap.slot
    let sets = app.live.snap.sets, turning = Parts.turning(sets)
    m.rows = Parts.rows(sets)
    if beats > 0, let t = turning.first, let row = sets[t].queued {
      m.comes = Guide.Comes(track: turning.count > 1 ? nil : t, row: turning.allSatisfy { sets[$0].queued == row } ? row : nil, beats: beats, lays: turning.count == 1 && shelf.lays == t)
    }
    m.names = names(app)
    let look = app.looks[app.song.selected], tr = app.song.tracks[app.song.selected]
    m.isKit = look.isKit
    m.home = Said.key(app.keyNames[app.song.key])
    m.key = TopBar.key(app)
    m.chords = tr.chords
    m.inKey = book.inKey
    m.arp = tr.arp
    m.single = single(app)
    m.connected = !app.sources.isEmpty
    m.left = extras.cards[card].stays
    m.twin = twin(card).map { effect($0) }
    m.played = played >= LoopTalk.someNotes
    if let toast = app.toast {
      let s = app.live.snap
      if said?.id != toast.id { said = toast.text == Say.text(code: s.say, arg: s.sayArg) ? (toast.id, s.say, s.sayArg) : nil }
      if let said = said { m.said = (said.code, said.arg) } else { m.note = toast.text }
    }
    if look.loading && m.note == nil { m.note = "\(m.names[m.selected]) is on its way." }
    let made = showLine ?? Guide.line(m)
    if made != line { line = made }
    let back = showLine == nil ? Guide.offer(m) : nil
    if back != offer { offer = back }
    let free = m.page == .chords && !m.isKit && !m.single && made == Guide.chords(m)
    if free != shapes { shapes = free }
  }

  // MARK: what the pads are told

  /// The pads for the instrument on view.
  func board(_ app: Afterglow) -> PadBoard {
    let g = app.grid
    var b = PadBoard()
    b.side = g.side
    b.notes = g.notes
    b.ink = Ink.track(app.song.selected)
    let key = app.song.key
    let minor = app.engine.map { !$0.inScale(note: 60 + key + 4) && $0.inScale(note: 60 + key + 3) } ?? false
    b.tiles = g.notes.indices.map { i in
      let note = g.notes[i]
      if g.kit {
        let name = i < g.labels.count ? g.labels[i] : ""
        return PadTile(kind: note < 0 ? .none : .drum(PadTile.weight(ofDrum: name)), label: name)
      }
      guard note >= 0, let engine = app.engine else { return PadTile() }
      let home = engine.isRoot(note: note)
      return PadTile(kind: home ? .home : engine.inScale(note: note) ? .scale : .outside, strength: Home.strength(note - key, minor: minor))
    }
    return b
  }

  /// Beats to go before a loop is laid, and how far into this one it is.
  func counting() -> (count: Int, beat: Double) {
    guard let app = app else { return (0, 0) }
    // (a place in the rows that is to be recorded in counts in as a take does)
    let now = CACurrentMediaTime(), c = shelf.lays != nil ? beats : app.live.snap.count
    if c != count {
      count = c
      countAt = now
    }
    return (c, min(1, (now - countAt) * Double(app.song.tempo) / 60))
  }

  /// The notes the fingers hold, as they changed.
  func held(_ notes: [Int], glide: Double) {
    guard let app = app else { return }
    func name(_ n: Int) -> String { Said.key(app.keyNames[((n % 12) + 12) % 12]) }
    var s = ""
    if let last = notes.last {
      if app.grid.kit {
        let i = app.grid.notes.firstIndex(of: last)
        s = i.map { $0 < app.grid.labels.count ? Said.name(app.grid.labels[$0]) : "" } ?? ""
      } else if app.song.tracks[app.song.selected].chords, let engine = app.engine, !single(app) {
        let t = app.song.selected
        s = name(last) + (ChordWay.third(last, track: t, extras.tracks[t], engine).map { ChordWay.sign($0) } ?? "")
      } else if notes.count > 1 {
        s = notes.suffix(4).map(name).joined(separator: " ")
      } else {
        s = name(last) + (abs(glide) > 0.12 ? (glide > 0 ? " +" : " −") + String(format: "%.1f", abs(glide)) : "")
      }
    }
    if s != read { read = s }
    // (a person's own finger: their turn)
    if !notes.isEmpty, shows, pads?.played ?? false {
      if learning == nil { stopShowing() } else if learning?.listens ?? false { turn() }
    }
  }

  // MARK: "Show me"

  /// The app's own finger plays the sound on the pads, a line for each touch: lean in, slide, glide, let go. A kit: a
  /// bar of a beat.
  func show() {
    if shows {
      stopShowing()
      return
    }
    guard let app = app, let pads = pads, app.transport.recording < 0, !pads.played else { return }
    if app.transport.phrase { app.phrase(false) }
    shows = true
    shown = StripSurface.key(app, app.song.selected)
    showKit = app.grid.kit
    hit = -1
    showAt = CACurrentMediaTime()
    let link = CADisplayLink(target: ShowTicker(self), selector: #selector(ShowTicker.tick))
    link.add(to: .main, forMode: .common)
    showTimer = link
  }

  func stopShowing() {
    guard shows else { return }
    showTimer?.invalidate()
    showTimer = nil
    shows = false
    showLine = nil
    if learning != nil { learning = nil }
    learns = nil
    pads?.guide = nil
    pads?.show(nil, press: 0)
    speak()
  }

  fileprivate func showStep() {
    guard let app = app, let pads = pads else { return stopShowing() }
    if learning != nil { return learnStep() }
    let t = CACurrentMediaTime() - showAt
    if showKit {
      guard let k = ShowMe.kit(t) else { return stopShowing() }
      tell(k.big, k.small)
      if hit != k.hit {
        pads.show(nil, press: 0)
        hit = k.hit
      }
      pads.show(k.down ? CGPoint(x: (Double(k.pad % 4) + 0.5) / 4, y: (3.5 - Double(k.pad / 4)) / 4) : nil, press: 0.55)
      return
    }
    // (on the home note nearest the middle)
    let n = app.grid.side, mid = Desk.home(app), side = Double(max(1, n))
    guard let s = ShowMe.note(t, right: mid % n < n - 1) else { return stopShowing() }
    tell(s.big, s.small)
    let x = Double(mid % n) + 0.5, y = side - 0.5 - Double(mid / n)
    pads.show(s.finger.map { CGPoint(x: (x + $0.right) / side, y: (y - $0.up) / side) }, press: CGFloat(s.finger?.press ?? 0))
  }

  private func tell(_ big: String, _ small: String) {
    let l = Line(big: big, small: small, tone: .strong)
    if l != showLine {
      showLine = l
      speak()
    }
  }

  // MARK: "Learn"

  /// What the button beside the sound's name does: show its touches, and then teach its phrase.
  func teaches(_ app: Afterglow) -> Bool { !shows && shown == StripSurface.key(app, app.song.selected) }

  /// The sound's own phrase: the app's finger plays it once, then the light waits at each of its notes for the person.
  func learn() {
    guard let app = app, let pads = pads, app.transport.recording < 0, !pads.played, !shows else { return }
    let t = app.song.selected, key = StripSurface.key(app, t)
    shown = nil
    guard let lesson = Lesson.of(app.looks[t].name, category: app.category(t), side: app.grid.side, notes: app.grid.notes, kit: app.grid.kit,
                                 home: { app.engine?.isRoot(note: $0) ?? false }, scale: { app.engine?.inScale(note: $0) ?? false }) else { return }
    if app.transport.phrase { app.phrase(false) }
    learning = Learning(lesson: lesson)
    learns = (key, app.grid.notes)
    shows = true
    hit = -1
    showAt = CACurrentMediaTime() + 0.5
    pads.guide = { [weak self] size, at, now, list in
      if let l = self?.learning { LessonLight.draw(l, size: size, at: at, time: now, calm: UIAccessibility.isReduceMotionEnabled, in: &list) }
    }
    let link = CADisplayLink(target: ShowTicker(self), selector: #selector(ShowTicker.tick))
    link.add(to: .main, forMode: .common)
    showTimer = link
  }

  /// It was heard: now it is the person's.
  private func turn() {
    guard var l = learning, l.listens else { return }
    l.listens = false
    l.step = 0
    learning = l
    hit = -1
    (rang, fresh) = (true, false)
    stepAt = CACurrentMediaTime() - 0.1
    pads?.show(nil, press: 0)
  }

  private func learnStep() {
    guard let app = app, let pads = pads, var l = learning, let of = learns, of.key == StripSurface.key(app, app.song.selected), of.notes == app.grid.notes else { return stopShowing() }
    let now = CACurrentMediaTime()
    if l.listens {
      tell("Its own phrase", "Listen once. Then it is your turn.")
      let beat = (now - showAt) * min(126, max(66, Double(app.song.tempo))) / 60
      if beat < 0 { return }
      guard let f = l.lesson.finger(beat) else { return turn() }
      if f.step != hit {
        pads.show(nil, press: 0)
        hit = f.step
      }
      if l.step != f.step {
        l.step = f.step
        learning = l
      }
      pads.show(f.down ? CGPoint(x: f.at.x, y: f.at.y) : nil, press: CGFloat(f.press))
      return
    }
    if l.done {
      tell("That was it", "Play it again your own way.")
      if now - stepAt > 2.6 { stopShowing() }
      return
    }
    let s = l.lesson.steps[l.step]
    tell("Your turn", Lesson.says(s.touch))
    // (a finger on the glass that landed since this step began; or, without one and without a loop of the track's,
    // whoever plays that pad from outside)
    let glow = s.pad < app.live.glow.count && app.live.glow[s.pad] > 0.08, hand = pads.hand(on: s.pad).flatMap { $0.since >= stepAt ? $0 : nil }
    var did = false
    if let h = hand {
      did = l.lesson.played(l.step, Lesson.Hand(press: h.press, right: h.right, up: h.up, held: now - h.since))
    } else if !pads.played, glow, fresh || !rang, app.loops[app.song.selected].playing == nil {
      if !fresh { (fresh, stepRang) = (true, now) }
      did = l.lesson.played(l.step, Lesson.Hand(held: now - stepRang, away: true))
    }
    rang = glow
    if !glow { fresh = false }
    guard did else { return }
    l.step += 1
    learning = l
    stepAt = now
    // (the same pad again is a new touch)
    (rang, fresh) = (true, false)
  }

  /// The pad of a home note, the nearest to the middle.
  private static func home(_ app: Afterglow) -> Int {
    let n = app.grid.side, c = Double(n - 1) / 2
    let homes = app.grid.notes.indices.filter { app.grid.notes[$0] >= 0 && (app.engine?.isRoot(note: app.grid.notes[$0]) ?? false) }
    func far(_ i: Int) -> Double { hypot(Double(i % n) - c, Double(i / n) - c) }
    return homes.min { far($0) < far($1) } ?? (n * n) / 2
  }
}

// MARK: chords, the arp and the effects
extension Desk {
  /// The engine has them: what a screen shows is always read from it.
  fileprivate func read(_ app: Afterglow) {
    guard let engine = app.engine else { return }
    let now = Extras(reading: engine)
    if now != extras { extras = now }
  }

  private func keepSoon() {
    kept?.cancel()
    let w = DispatchWorkItem { [weak self] in self?.extras.keep(in: .standard) }
    kept = w
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.6, execute: w)
  }

  /// The app leaves the screen: what was turned a moment ago is kept now, and nothing a finger started stays.
  fileprivate func rest() {
    kept?.cancel()
    if app?.engine != nil { extras.keep(in: .standard) }
    letGo()
    for i in touched { touch(card: i, nil) }
  }

  /// Another song's chords, arp and effects, and the shapes of its chords; its own settings are on the engine already.
  func wear(_ song: Extras, _ shapes: ChordBook) {
    guard let app = app, let engine = app.engine else { return }
    kept?.cancel()
    strings.silence()
    letGo()
    standUp()
    page = .pads
    app.showMixer = false
    extras = Extras.wear(song, engine)
    extras.keep(in: .standard)
    book = shapes
    book.keep(in: .standard)
    chosen = nil
    shelf = LoopShelf(tracks: Afterglow.tracks)
    faces = [FaceLife](repeating: FaceLife(), count: Afterglow.tracks)
    speak()
  }

  /// Another page: nothing the last one started plays on.
  fileprivate func left(_ old: DeskPage) {
    stopShowing()
    letGo()
    for i in touched { touch(card: i, nil) }
    if started, old == .effects, app?.transport.phrase ?? false { app?.phrase(false) }
    started = false
    if !notes.isEmpty { notes = [] }
    speak()
  }

  /// The instrument in front plays its chords or its arp another way. (Whether they are on is the song's: App/Model.swift.)
  func turn(_ change: (inout PlayerDials) -> Void) {
    guard let app = app, let engine = app.engine else { return }
    let t = app.song.selected, old = extras.tracks[t]
    var d = old
    change(&d)
    d.song(from: old)
    guard d != old else { return }
    d.put(on: engine, track: t, over: old)
    read(app)
    keepSoon()
    speak()
  }

  /// No chord is heard from the instrument in front: its sound plays one note at a time, and no arp plays them in turn.
  func single(_ app: Afterglow) -> Bool {
    let t = app.song.selected
    guard let engine = app.engine, !app.song.tracks[t].arp, !app.looks[t].loading else { return false }
    return engine.soundIsMono(Int(engine.get(GS_SOUND, t)))
  }

  // the beat

  var beat: Beat { extras.beat ?? Beat() }

  /// The drummer plays the kit in front.
  func beating(_ app: Afterglow) -> Bool { app.transport.groove && seat?.track == app.song.selected }

  func kit(_ app: Afterglow) -> Beat.Kit { kit(app, app.song.selected) }
  private func kit(_ app: Afterglow, _ t: Int) -> Beat.Kit {
    guard let engine = app.engine else { return Beat.Kit([]) }
    let sound = Int(engine.get(GS_SOUND, t))
    return Beat.Kit((0..<16).map { engine.kitPadName(sound, pad: $0) })
  }

  /// The beat is played another way.
  func turnBeat(_ change: (inout Beat) -> Void) {
    guard let app = app, let engine = app.engine else { return }
    var b = beat
    change(&b)
    b.put(on: engine)
    read(app)
    keepSoon()
  }

  /// The drummer starts on the kit in front, with the loops when they play; or stops, and the loops play on.
  func startBeat(_ on: Bool) {
    guard let app = app, let engine = app.engine else { return }
    if on {
      if app.transport.phrase { app.phrase(false) }
      sit(app, app.song.selected)
    }
    engine.post(.screen, PE.groove, on ? 1 : 0, 0)
    speak()
  }

  func fill(_ on: Bool) { app?.engine?.post(.screen, PE.fill, on ? 1 : 0, 0) }

  /// A finger on a colour's pad.
  func drum(_ g: Beat.Group, on: Bool) {
    guard on else { return lift(300 + g.rawValue) }
    guard let app = app, let pad = kit(app).pad(g) else { return }
    if app.transport.phrase { app.phrase(false) }
    struck.down(300 + g.rawValue, [36 + pad], track: app.song.selected, press: 45, velocity: 104) { a, b, c, _ in app.screen(a, b, c) }
  }

  private func sit(_ app: Afterglow, _ t: Int) {
    guard let engine = app.engine else { return }
    if let old = seat, old.track != t { engine.set(GS_PARTS_ON, old.track, 0) }
    let k = kit(app, t)
    seat = (t, k, false)
    Beat.seat(k, track: t, on: engine)
  }

  /// The kit is as it was before the drummer came: with its parts known, a closed hat cuts an open one on kits that do not
  /// have that themselves, and the loops on it would sound otherwise after the next launch.
  private func standUp() {
    if let s = seat { app?.engine?.set(GS_PARTS_ON, s.track, 0) }
    seat = nil
  }

  /// The drummer stopped, by its own button or with the loops. Or another sound came to its track: another kit, whose drums
  /// are elsewhere, or no kit, and it stops.
  fileprivate func follow(kit app: Afterglow) {
    guard let engine = app.engine else { return }
    // (it begins a moment after it was asked to)
    if app.transport.groove { seat?.plays = true }
    if let s = seat {
      if s.plays, !app.transport.groove {
        standUp()
      } else if engine.soundIsKit(Int(engine.get(GS_SOUND, s.track))) {
        // (by its drums: another pack's kit can come under the same number)
        if kit(app, s.track) != s.kit { sit(app, s.track) }
      } else {
        engine.post(.screen, PE.groove, 0, 0)
        standUp()
      }
    }
    if page == .beat, !app.looks[app.song.selected].isKit { page = .pads }
  }

  // the wheel and the rings

  func wheel(_ app: Afterglow) -> ChordWheel {
    let key = app.song.key
    return ChordWheel(key: key, scale: app.engine.map { engine in (0..<12).filter { engine.inScale(note: 60 + key + $0) } } ?? [],
                      shapes: book.tracks[app.song.selected], hands: book.hands[app.song.selected], inKey: book.inKey)
  }

  /// The chord touched last is changed, for this instrument alone. While a finger holds it, it changes as it sounds; else it
  /// is heard for a moment.
  func edit(_ e: ChordEdit) {
    guard let app = app, let spot = tuned(wheel(app)) else { return }
    strings.silence()
    guard book.edit(e, spot, track: app.song.selected) else { return }
    chosen = spot.place
    book.keep(in: .standard)
    if let now = tuned(wheel(app)) { hear(now) }
  }

  private func hear(_ spot: ChordWheel.Spot) {
    guard let app = app, let engine = app.engine, way(spot) != .cannot else { return }
    let t = app.song.selected, d = extras.tracks[t], held = pressed.contains(spot.id), finger = held ? 100 + spot.id : 99
    // (nothing goes into a loop that nobody holds)
    if !held && app.transport.recording == t { return }
    strum.stop(finger)
    ChordWay.bare(on: engine, track: t, d) {
      struck.change(finger, to: ChordWay.notes(spot, d), track: t, press: 45, velocity: 88) { a, b, c, _ in app.screen(a, b, c) }
    }
    guard !held else { return }
    trying?.cancel()
    let w = DispatchWorkItem { [weak self] in self?.lift(99) }
    trying = w
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.8, execute: w)
  }

  /// The piano under the chords, or what else stands there.
  func turnPiano() {
    strings.silence()
    book.piano.toggle()
    book.keep(in: .standard)
  }

  /// The circle, or the chords of the key.
  func turnWheel() {
    letGo()
    chosen = nil
    book.inKey.toggle()
    book.keep(in: .standard)
    speak()
  }

  /// The chord the strings are tuned to: the one touched last, or the key's home.
  func tuned(_ wheel: ChordWheel) -> ChordWheel.Spot? { wheel.spots.first { $0.place == chosen } ?? wheel.spots.first { $0.home } ?? wheel.spots.first }

  /// Why the strings rest: a loop plays a note again through the player's chords, and an arp plays what is held in its own time.
  var stringsRest: String? {
    guard let app = app else { return nil }
    let t = app.song.selected, laying = app.transport.recording == t
    if extras.tracks[t].arp { return "Turn the arp off to strum" }
    return laying && extras.tracks[t].chords ? "Turn chords off to record the strings" : nil
  }

  /// A string is plucked, that hard, or the finger has left it (nil).
  func string(_ i: Int, _ velocity: Int?) {
    guard let hard = velocity else { return strings.up(i) }
    guard stringsRest == nil, let app = app, let engine = app.engine, let spot = tuned(wheel(app)) else { return }
    let notes = ChordStrings.notes(spot)
    guard notes.indices.contains(i) else { return }
    if app.transport.phrase { app.phrase(false) }
    let t = app.song.selected
    strings.lift = { [weak self] in self?.lift(200 + $0) }
    strings.down(i, hard) {
      ChordStrings.play(notes[i], on: engine, track: t, extras.tracks[t]) { notes in
        struck.down(200 + i, notes, track: t, press: 45, velocity: hard) { a, b, c, _ in app.screen(a, b, c) }
      }
    }
  }

  /// How a chord of the wheel is played now.
  func way(_ spot: ChordWheel.Spot) -> ChordWay {
    guard let app = app, let engine = app.engine else { return .cannot }
    let t = app.song.selected
    return ChordWay.of(spot, track: t, extras.tracks[t], laying: app.transport.recording == t, engine)
  }

  /// A chord of the wheel goes down or comes up.
  func chord(_ spot: ChordWheel.Spot, on: Bool) {
    guard on else {
      pressed.remove(spot.id)
      return lift(100 + spot.id)
    }
    guard let app = app, let engine = app.engine else { return }
    pressed.insert(spot.id)
    if page == .chords, chosen != spot.place {
      strings.silence()
      chosen = spot.place
    }
    if app.transport.phrase { app.phrase(false) }
    let t = app.song.selected
    lift(99)
    let way = self.way(spot), d = extras.tracks[t], finger = 100 + spot.id
    way.play(spot, on: engine, track: t, d) { notes in
      let now = way == .notes && !d.arp ? strum.start(finger, notes, strum: d.strum) { [weak self] n in
        ChordStrings.play(n, on: engine, track: t, d) { self?.struck.add(finger, $0, press: 45, velocity: 88) { a, b, c, _ in app.screen(a, b, c) } }
      } : notes
      struck.down(finger, now, track: t, press: 45, velocity: 88, bare: way == .notes) { a, b, c, _ in app.screen(a, b, c) }
    }
  }

  /// A finger on the rings holds the key's home chord.
  func ring(on: Bool) {
    guard let app = app, let home = wheel(app).spots.first(where: { $0.home }) else { return }
    chord(home, on: on)
  }

  private func lift(_ finger: Int) {
    strum.stop(finger)
    struck.up(finger) { [weak app] a, b, c, _ in app?.screen(a, b, c) }
  }
  fileprivate func letGo() {
    pressed = []
    strings.silence()
    strum.stopAll()
    struck.allUp { [weak app] a, b, c, _ in app?.screen(a, b, c) }
  }

  // the effects

  /// An effect's name.
  func effect(_ i: Int) -> String { app?.engine.map { Said.name(Effects.name(extras.cards[i].kind, $0)) } ?? "" }

  /// Another card's effect of the same family: they share their place in the engine, and the one touched last is heard.
  func twin(_ i: Int) -> Int? {
    guard let engine = app?.engine else { return nil }
    return extras.cards.indices.first { extras.cards.turns($0, i) { Effects.shares($0, $1, engine) } }
  }

  private func turnCards(_ change: (inout [EffectDial]) -> Void) {
    guard let app = app, let engine = app.engine else { return }
    let old = extras
    var new = old
    change(&new.cards)
    guard new != old else { return }
    new.put(on: engine, over: old)
    read(app)
    keepSoon()
    speak()
  }

  /// The third knob, which no finger on the field turns.
  func turn(card i: Int, third v: Double) { turnCards { $0[i].z = v } }

  /// An effect is left on, or only there for a finger again.
  func leave(card i: Int, on: Bool) {
    guard let engine = app?.engine else { return }
    turnCards { $0.leave(i, on: on) { Effects.shares($0, $1, engine) } }
  }

  /// Another effect onto a card, with the knobs it comes with.
  func change(card i: Int, to kind: Int) {
    guard let app = app, let engine = app.engine else { return }
    touch(card: i, nil)
    engine.set(GS_FX_KIND, i, Float(kind))
    read(app)
    if extras.cards[i].stays { leave(card: i, on: true) }
    keepSoon()
    speak()
  }

  /// The effect works on one player, or on everything (nil). What still rings of it rings out where it was.
  func give(card i: Int, to t: Int?) {
    turnCards { $0[i].to = t }
    if extras.cards[i].stays { leave(card: i, on: true) }
  }

  /// The next effect that is on no card, or the one before.
  func step(card i: Int, _ d: Int) {
    let n = Effects.count, there = extras.cards.map { $0.kind }
    var k = there[i]
    repeat { k = ((k + d) % n + n) % n } while there.contains(k) && k != there[i]
    change(card: i, to: k)
  }

  /// A finger on an effect's field: its two knobs, and it is on while the finger is there.
  func touch(card i: Int, _ at: (x: Double, y: Double)?) {
    guard let engine = app?.engine else { return }
    if let k = at {
      turnCards {
        $0[i].x = k.x
        $0[i].y = k.y
      }
      if !touched.contains(i) {
        touched.insert(i)
        engine.post(.screen, HubPE.fx, i, 1)
        something()
      }
    } else if touched.remove(i) != nil {
      engine.post(.screen, HubPE.fx, i, 0)
    }
    strip?.wake()
  }

  /// An effect is heard on something: where nothing sounds and nobody else can play, the loops start, or with none of
  /// them the sound's own phrase.
  private func something() {
    guard let app = app, app.sources.isEmpty, !sounds else { return }
    let tp = app.transport
    guard tp.recording < 0, !tp.running, !tp.phrase, tp.count == 0 else { return }
    app.play()
    started = true
  }

  /// All that the effects' pictures depend on.
  struct Of: Equatable {
    var key: SoundKey
    var knobs: [Double]
    var effects: [SoundPictures.Effect]
  }
  func of(_ app: Afterglow) -> Of {
    Of(key: StripSurface.key(app, app.song.selected), knobs: app.song.tracks[app.song.selected].macros,
       effects: extras.cards.map { SoundPictures.Effect(kind: $0.kind, x: $0.x, y: $0.y, z: $0.z) })
  }

  /// What each effect makes of the instrument in front, a moment after the last change.
  func measure(_ of: Of) {
    later?.cancel()
    let w = DispatchWorkItem { [weak self] in
      guard let self = self, let app = self.app else { return }
      self.measured += 1
      let my = self.measured, mine = app.song.tracks[app.song.selected].mine.flatMap { app.mine($0) }
      self.pictures.made(of: of.key, mine: mine, knobs: of.knobs, by: of.effects) { [weak self] got in
        guard let self = self, self.measured == my, !got.isEmpty else { return }
        self.answers = got
        self.strip?.wake()
      }
    }
    later = w
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.1, execute: w)
  }
}

// MARK: the loops in rows
extension Desk {
  /// A finger on a place that its instrument is not at: the loop there comes in on the next bar line, or one is recorded
  /// there from that line on; again, and it does not.
  func bring(_ t: Int, _ row: Int) {
    guard let app = app else { return }
    let s = app.live.snap
    switch Parts.place(s, t, row) {
    case .at: return
    case .comes:
      shelf.drop()
      app.queue(t, slot: row)
    case .waits:
      shelf.drop(t)
      app.queue(t, slot: row)
      go(s)
    case .free:
      shelf.lay(t, row)
      app.queue(t, slot: row)
      app.select(t)
      // (nothing but the glass is there to play: the pads, in time for the first note)
      if app.sources.isEmpty { toPads() }
    }
    strip?.wake()
    tiles?.wake()
  }

  /// A row comes in, all of it together; again, and it does not.
  func bring(row: Int) {
    guard let app = app else { return }
    let s = app.live.snap
    shelf.drop()
    let comes = s.queued.indices.filter { s.queued[$0] == row }
    if comes.isEmpty {
      app.queueSet(row)
      go(s)
    } else {
      for t in comes { app.queue(t, slot: row) }
    }
    strip?.wake()
    tiles?.wake()
  }

  /// Every loop of every row goes, and each instrument is at its first place again.
  func clearLoops() {
    shelf.drop()
    app?.clearAll()
    for t in 0..<Afterglow.tracks where app?.live.snap.slot[t] ?? 0 > 0 { app?.queue(t, slot: 0, again: false) }
    strip?.wake()
    tiles?.wake()
  }

  /// (a loop that is brought in is heard: the clock starts if it stood)
  private func go(_ s: Snap) {
    guard let app = app, !s.running, s.recording < 0 else { return }
    if s.phrase { app.phrase(false) }
    app.play()
  }

  fileprivate func toPads() {
    app?.showMixer = false
    if page == .effects { page = .pads }
  }

  /// With every picture of the engine: which loop each instrument is at now, and whether the empty place that was asked for
  /// is there. -> true: something is still to come.
  fileprivate func follow(_ s: Snap) -> Bool {
    let sets = s.sets
    if let t = shelf.follow(sets, faces: &faces) {
      app?.rec(track: t)
    }
    if shelf.at != at { at = shelf.at }
    let now = Parts.beats(sets, toGo: s.toSwitch)
    if now != beats {
      beats = now
      speak()
    }
    return shelf.lays != nil || sets.contains { $0.queued != nil }
  }
}

// MARK: a sound tried away from the pads
extension Desk {
  /// Eight notes of the scale from the home note nearest the middle of the pads; a kit's first eight drums.
  func tryNotes() -> [TryNote] {
    guard let app = app, let engine = app.engine else { return [] }
    if app.grid.kit {
      return app.grid.notes.prefix(8).enumerated().map { i, n in
        TryNote(note: n, home: i == 0, name: i < app.grid.labels.count ? Said.name(app.grid.labels[i]) : "")
      }
    }
    let notes = app.grid.notes.filter { $0 >= 0 }, low = notes.min() ?? 48
    let from = (low..<low + 12).first { engine.isRoot(note: $0) } ?? low
    return (from...from + 24).filter { engine.inScale(note: $0) }.prefix(8).map {
      TryNote(note: $0, home: engine.isRoot(note: $0), name: Said.key(app.keyNames[$0 % 12]))
    }
  }

  /// One of them down or up, a finger of its own (MPE's channels, from 2).
  func tries(_ n: TryNote, finger: Int, on: Bool) {
    guard let app = app, n.note >= 0, n.note < 128 else { return }
    let ch = 1 + finger % 15
    if on {
      if app.transport.phrase { app.phrase(false) }
      player.stop()
      app.screen(0xE0 | ch, 0, 64)
      app.screen(0xB0 | ch, 74, 64)
      app.screen(0xD0 | ch, 50, 0)
      app.screen(0x90 | ch, n.note, 90)
    } else {
      app.screen(0x80 | ch, n.note, 64)
    }
  }

  /// The scale that was picked, once up, while nothing else plays.
  func hearScale() {
    scaleRun += 1
    let run = scaleRun
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.08) { [weak self] in self?.climb(0, run) }
  }
  private func climb(_ i: Int, _ run: Int) {
    guard run == scaleRun, let app = app, !app.transport.running, app.transport.recording < 0, !app.grid.kit, !extras.tracks[app.song.selected].arp else { return }
    let notes = tryNotes()
    guard i < notes.count else { return }
    tries(notes[i], finger: 13, on: true)
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.16) { [weak self] in
      self?.tries(notes[i], finger: 13, on: false)
      self?.climb(i + 1, run)
    }
  }

  /// The sound's own phrase, on and off.
  func phrase() {
    guard let app = app else { return }
    app.phrase(!app.transport.phrase)
  }

  /// A touch, played as its picture was measured.
  func play(_ hand: SoundPictures.Hand) {
    guard let app = app, app.transport.recording < 0, let note = tryNotes().first(where: { $0.home })?.note else { return }
    player.play(hand, note: note, kit: app.grid.kit)
    answer?.wake()
  }

  /// The page went: nothing it started plays on.
  func stopTrying() {
    scaleRun += 1
    player.stop()
    if app?.transport.phrase ?? false { app?.phrase(false) }
  }
}

/// The display link holds its target strongly: this holds the desk weakly.
private final class ShowTicker: NSObject {
  weak var desk: Desk?
  init(_ desk: Desk) { self.desk = desk }
  @objc func tick(_ link: CADisplayLink) {
    if let desk = desk { desk.showStep() } else { link.invalidate() }
  }
}

// MARK: the instruments' faces and rings

/// The four faces over the tabs: each sound's picture, lit where the sound is while it plays, and its loop round it.
final class StripSurface: LightSurface {
  weak var desk: Desk?
  /// The middle of the faces from the top, and how large one is with its ring, points.
  var disc = 86.0 { didSet { if disc != oldValue { wake() } } }

  private struct Dressed {
    var key: SoundKey?
    var picture: SoundPicture?
    var rings = 0
    var dots: [SoundPicture.Dot] = []
  }
  private var dressed = [Dressed](repeating: Dressed(), count: Afterglow.tracks)
  /// The effects' faces, on their page: a sound without each and with it; and how far each is lit.
  private var made: [SoundPictures.Answer] = []
  private var madeRings = 0
  private var before: [[SoundPicture.Dot]] = []
  private var after: [[SoundPicture.Dot]] = []
  private var lit = [Double](repeating: 0, count: Extras.cards)
  /// How far the take is, between two pictures of the engine.
  private var take = TakeClock()
  /// Seconds since a loop was made: the empty places ask for the next one.
  private var asked = 99.0

  init() {
    super.init(room: 4 * (700 + 80), rate: 60, ground: nil)
    isUserInteractionEnabled = false
    isAccessibilityElement = false
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  static func key(_ app: Afterglow, _ t: Int) -> SoundKey {
    app.song.tracks[t].mine.map { .mine($0) } ?? .builtIn(app.song.tracks[t].sound)
  }

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    guard let desk = desk, let app = desk.app else { return true }
    let snap = app.live.snap, column = Double(bounds.width) / Double(Afterglow.tracks), y = disc / 2 + 5, k = disc / 86
    var still = true
    let effects = desk.page == .effects && !app.showMixer
    if desk.follow(snap) { still = false }
    let laid = take.laid(records: snap.loops.contains { $0.state == .rec }, bar: snap.bar, clock: now, tempo: Double(app.song.tempo))
    var states = desk.states
    asked += dt
    for t in 0..<Afterglow.tracks {
      let loop = t < snap.loops.count ? snap.loops[t] : Snap.Loop()
      dress(t, app, desk, radius: 30.8 * k)
      var n = FaceLife.Now()
      for v in snap.voices where v.track == t { n.amps[v.note] = max(n.amps[v.note] ?? 0, v.amp) }
      n.peak = Double(snap.peak[t])
      n.loop = FaceLife.Loop(state: loop.state.face, bars: loop.bars, place: loop.pos, laid: laid, target: snap.target)
      n.running = snap.running
      n.muted = app.song.tracks[t].mute
      n.calm = UIAccessibility.isReduceMotionEnabled
      let s = desk.step(t, n, dt: dt, clock: now, asked: asked)
      if s.closed { asked = 0 }
      if !s.still { still = false }
      if !effects { desk.faces[t].draw(dressed[t].dots, in: &list, x: column * (Double(t) + 0.5), y: y, radius: 39.6 * k, ink: Ink.track(t), muted: n.muted, calm: n.calm) }
      states[t] = Guide.state(loop, running: snap.running, bar: Int(loop.pos * Double(loop.bars)) + 1, muted: n.muted, loading: app.looks[t].loading)
    }
    if effects, !drawEffects(desk, column: column, y: y, radius: 38.5 * k, dt: dt) { still = false }
    if states != desk.states { desk.states = states }
    if desk.page == .chords {
      let now = Set(snap.voices.filter { $0.track == app.song.selected && $0.amp > 0.01 }.map { $0.note }).sorted()
      if now != desk.notes { desk.notes = now }
    }
    let heard = snap.peak.contains { $0 > 0.0004 }
    if heard != desk.sounds { desk.sounds = heard }
    if heard { still = false }
    if !still { desk.tiles?.wake() }
    return still
  }

  /// Each effect over its tab: the sound it was measured on, and in white what it adds. -> true: nothing in them moves.
  private func drawEffects(_ desk: Desk, column: Double, y: Double, radius: Double, dt: Double) -> Bool {
    let rings = SoundPicture.rings(radius: radius)
    if made != desk.answers || rings != madeRings {
      made = desk.answers
      madeRings = rings
      before = made.map { $0.before.dots(rings: rings) }
      after = made.map { $0.after.dots(rings: rings) }
    }
    var still = true
    for i in 0..<Extras.cards {
      let want = desk.touched.contains(i) || desk.extras.cards[i].stays ? 1.0 : 0.0
      lit[i] += (want - lit[i]) * (1 - pow(0.75, dt * 60))
      if abs(lit[i] - want) < 0.01 { lit[i] = want } else { still = false }
      let x = column * (Double(i) + 0.5)
      if i < before.count {
        PictureLight.changed(before[i], to: after[i], in: &list, x: x, y: y, radius: radius, ink: .bone, strength: 0.42 + 0.58 * lit[i])
      } else {
        list.dot(x, y, 2, Ink.bone.faint)
      }
    }
    return still
  }

  /// The face's dots, made again when its sound or its size changed.
  private func dress(_ t: Int, _ app: Afterglow, _ desk: Desk, radius: Double) {
    let key = StripSurface.key(app, t), picture = desk.pictures.all[key], rings = SoundPicture.rings(radius: radius)
    guard key != dressed[t].key || picture != dressed[t].picture || rings != dressed[t].rings else { return }
    if picture == nil, case .mine(let id) = key, let s = app.mine(id) { desk.pictures.want(s) }
    dressed[t] = Dressed(key: key, picture: picture, rings: rings, dots: picture?.dots(rings: rings) ?? [])
  }
}

extension Desk {
  fileprivate func step(_ t: Int, _ n: FaceLife.Now, dt: Double, clock: Double, asked: Double) -> (still: Bool, closed: Bool) {
    faces[t].step(n, dt: dt, clock: clock, asked: asked)
  }
}

/// The loops as tiles, in rows: their notes, where those are that go round, and what comes in on the next bar line.
final class TileSurface: LightSurface {
  weak var desk: Desk?
  var layout = PartsLayout(width: 343, height: 400, rows: 1, clears: false)

  init() {
    super.init(room: 4 * Parts.most * (16 * 8 + 12), rate: 60, ground: Ink.ground)
    isUserInteractionEnabled = false
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    guard let desk = desk, let app = desk.app else { return true }
    let snap = app.live.snap, sets = snap.sets, near = Parts.near(sets, toGo: snap.toSwitch), l = layout
    var still = true
    for row in 0..<Parts.rows(sets) {
      for t in 0..<Afterglow.tracks {
        let (state, ring, moves) = tile(t, row, sets, near, snap, app, desk)
        if moves { still = false }
        TileLight.draw(state, ring, in: &list, x: l.x(t), y: l.y(row), width: l.tile, height: l.high, ink: Ink.track(t), bars: snap.slotBars[t][row])
      }
    }
    return still
  }

  private func tile(_ t: Int, _ row: Int, _ sets: [LoopSet], _ near: Double?, _ snap: Snap, _ app: Afterglow, _ desk: Desk) -> (TileLight.State, [LoopEar.Step], moves: Bool) {
    switch Parts.place(sets, t, row) {
    case .free(let first): return (.empty(selected: first && snap.recording < 0), [], false)
    case .waits: return (.rests, desk.shelf.drawn[t][row] ?? [], false)
    case .comes(let lays): return (.comes(sets[t].lays ? 0 : near ?? 0, lays: lays), desk.shelf.drawn[t][row] ?? [], true)
    case .at: break
    }
    let loop = snap.loops[t], at = desk.faces[t].place, moves = loop.state != .empty && (snap.running || snap.count > 0)
    switch loop.state {
    case .empty: return (.empty(selected: snap.recording < 0), [], false)
    case .armed: return (.waits(count: snap.count), [], moves)
    case .rec: return (.records(at: at), desk.faces[t].laid(FaceLife.Loop(target: snap.target)), moves)
    case .dub: return (snap.running ? .adds(at: at) : .stopped, desk.faces[t].ear.ring, moves)
    case .play: return (app.song.tracks[t].mute ? .muted : snap.running ? .plays(at: at) : .stopped, desk.faces[t].ear.ring, moves)
    }
  }
}

// MARK: in SwiftUI

struct StripHost: UIViewRepresentable {
  @EnvironmentObject private var desk: Desk
  let disc: Double
  func makeUIView(context: Context) -> StripSurface {
    let v = StripSurface()
    v.desk = desk
    v.disc = disc
    desk.strip = v
    return v
  }
  func updateUIView(_ v: StripSurface, context: Context) {
    v.disc = disc
    v.wake()
  }
}

struct TileHost: UIViewRepresentable {
  @EnvironmentObject private var desk: Desk
  let layout: PartsLayout
  func makeUIView(context: Context) -> TileSurface {
    let v = TileSurface()
    v.desk = desk
    desk.tiles = v
    return v
  }
  func updateUIView(_ v: TileSurface, context: Context) {
    v.layout = layout
    v.wake()
  }
}

struct PadHost: UIViewRepresentable {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  let board: PadBoard
  let chords: Bool

  func makeUIView(context: Context) -> PadSurface {
    let v = PadSurface()
    v.emit = { [weak app] status, d1, d2 in app?.screen(status, d1, d2) }
    v.sounding = { [weak app] in app?.live.glow ?? [] }
    v.counting = { [weak desk] in desk?.counting() ?? (0, 0) }
    v.onHeld = { [weak desk] notes, glide in desk?.held(notes, glide: glide) }
    v.board = board
    v.chords = chords
    desk.pads = v
    return v
  }

  func updateUIView(_ v: PadSurface, context: Context) {
    v.board = board
    v.chords = chords
    v.wake()
  }

  static func dismantleUIView(_ v: PadSurface, coordinator: ()) { v.releaseAll() }
}
