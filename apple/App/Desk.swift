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
  /// What the hand holds: a note, a chord, a drum.
  @Published private(set) var read = ""
  /// What each tab says of its loop.
  @Published fileprivate(set) var states = ["", "", "", ""]
  /// "Show me" is under way.
  @Published private(set) var shows = false
  /// Something is heard: the light in the faders moves.
  @Published fileprivate(set) var sounds = false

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

  private var watching: Set<AnyCancellable> = []
  private var showLine: Line?
  private var showTimer: CADisplayLink?
  private var showAt = 0.0
  private var showKit = false
  private var hit = -1
  // the count-in's beat: when the count last changed
  private var count = 0
  private var countAt = 0.0
  /// The player's message the toast on show stands for.
  private var said: (id: Int, code: Int, arg: Int)?

  func follow(_ app: Afterglow) {
    guard self.app == nil else { return }
    self.app = app
    player.emit = { [weak app] status, d1, d2 in app?.screen(status, d1, d2) }
    app.live.onGlow = { [weak self] in
      self?.pads?.wake()
      self?.strip?.wake()
    }
    app.onRelease = { [weak self] in
      self?.stopShowing()
      self?.pads?.releaseAll()
    }
    // (@Published tells before it changes: the words are made a moment later, once for all that changed together)
    app.objectWillChange.receive(on: DispatchQueue.main).sink { [weak self] in self?.speak() }.store(in: &watching)
    pictures.objectWillChange.receive(on: DispatchQueue.main).sink { [weak self] in self?.strip?.wake() }.store(in: &watching)
    // (a person's own sound put back at the start is known before the library is read, and has no picture until then)
    app.$packs.receive(on: DispatchQueue.main).sink { [weak self, weak app] _ in
      guard let self = self, let app = app else { return }
      let all = app.mySounds
      for t in 0..<Afterglow.tracks { if let id = app.song.tracks[t].mine, let s = all.first(where: { $0.id == id }) { self.pictures.want(s) } }
    }.store(in: &watching)
    pictures.start()
    speak()
  }

  func names(_ app: Afterglow) -> [String] { app.looks.map { Said.name($0.name) } }

  private func speak() {
    guard let app = app else { return }
    strip?.wake()
    tiles?.wake()
    var m = Guide.Moment()
    m.transport = app.transport
    m.selected = app.song.selected
    m.names = names(app)
    let look = app.looks[app.song.selected], tr = app.song.tracks[app.song.selected]
    m.isKit = look.isKit
    m.home = Said.key(app.keyNames[app.song.key])
    m.chords = tr.chords
    m.arp = tr.arp
    if let toast = app.toast {
      let s = app.live.snap
      if said?.id != toast.id { said = toast.text == Say.text(code: s.say, arg: s.sayArg) ? (toast.id, s.say, s.sayArg) : nil }
      if let said = said { m.said = (said.code, said.arg) } else { m.note = toast.text }
    }
    if look.loading && m.note == nil { m.note = "\(m.names[m.selected]) is on its way." }
    let made = showLine ?? Guide.line(m)
    if made != line { line = made }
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
    let now = CACurrentMediaTime(), c = app.live.snap.count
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
      } else if app.song.tracks[app.song.selected].chords, let engine = app.engine {
        s = Guide.chord(last, name: name(last)) { engine.inScale(note: $0) }
      } else if notes.count > 1 {
        s = notes.suffix(4).map(name).joined(separator: " ")
      } else {
        s = name(last) + (abs(glide) > 0.12 ? (glide > 0 ? " +" : " −") + String(format: "%.1f", abs(glide)) : "")
      }
    }
    if s != read { read = s }
    if !notes.isEmpty, shows, pads?.played ?? false { stopShowing() }     // (a person's own finger: their turn)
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
    pads?.show(nil, press: 0)
    speak()
  }

  fileprivate func showStep() {
    guard let app = app, let pads = pads else { return stopShowing() }
    let t = CACurrentMediaTime() - showAt
    func tell(_ big: String, _ small: String) {
      let l = Line(big: big, small: small, tone: .strong)
      if l != showLine {
        showLine = l
        speak()
      }
    }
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

  /// The pad of a home note, the nearest to the middle.
  private static func home(_ app: Afterglow) -> Int {
    let n = app.grid.side, c = Double(n - 1) / 2
    let homes = app.grid.notes.indices.filter { app.grid.notes[$0] >= 0 && (app.engine?.isRoot(note: app.grid.notes[$0]) ?? false) }
    func far(_ i: Int) -> Double { hypot(Double(i % n) - c, Double(i / n) - c) }
    return homes.min { far($0) < far($1) } ?? (n * n) / 2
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
      desk.faces[t].draw(dressed[t].dots, in: &list, x: column * (Double(t) + 0.5), y: y, radius: 39.6 * k, ink: Ink.track(t), muted: n.muted, calm: n.calm)
      states[t] = Guide.state(loop, running: snap.running, bar: Int(loop.pos * Double(loop.bars)) + 1, muted: n.muted, loading: app.looks[t].loading)
    }
    if states != desk.states { desk.states = states }
    let heard = snap.peak.contains { $0 > 0.0004 }
    if heard != desk.sounds { desk.sounds = heard }
    if heard { still = false }
    if !still { desk.tiles?.wake() }
    return still
  }

  /// The face's dots, made again when its sound or its size changed.
  private func dress(_ t: Int, _ app: Afterglow, _ desk: Desk, radius: Double) {
    let key = StripSurface.key(app, t), picture = desk.pictures.all[key], rings = SoundPicture.rings(radius: radius)
    guard key != dressed[t].key || picture != dressed[t].picture || rings != dressed[t].rings else { return }
    if picture == nil, case .mine(let id) = key, let s = app.mySounds.first(where: { $0.id == id }) { desk.pictures.want(s) }
    dressed[t] = Dressed(key: key, picture: picture, rings: rings, dots: picture?.dots(rings: rings) ?? [])
  }
}

extension Desk {
  fileprivate func step(_ t: Int, _ n: FaceLife.Now, dt: Double, clock: Double, asked: Double) -> (still: Bool, closed: Bool) {
    faces[t].step(n, dt: dt, clock: clock, asked: asked)
  }
}

/// The loops as tiles, side by side: their notes, and where they are.
final class TileSurface: LightSurface {
  weak var desk: Desk?
  /// One tile's side and the way between two, points.
  var side = 80.0
  var gap = 8.0

  init() {
    super.init(room: 4 * (16 * 8 + 12), rate: 60, ground: Ink.ground)
    isUserInteractionEnabled = false
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    guard let desk = desk, let app = desk.app else { return true }
    let snap = app.live.snap
    var still = true
    for t in 0..<Afterglow.tracks {
      let loop = snap.loops[t], at = desk.faces[t].place, muted = app.song.tracks[t].mute
      var state = TileLight.State.empty(selected: snap.recording < 0), ring = desk.faces[t].ear.ring
      switch loop.state {
      case .empty: break
      case .armed: state = .waits(count: snap.count)
      case .rec:
        state = .records(at: at)
        ring = desk.faces[t].laid(FaceLife.Loop(target: snap.target))
      case .dub: state = snap.running ? .adds(at: at) : .stopped
      case .play: state = muted ? .muted : snap.running ? .plays(at: at) : .stopped
      }
      if loop.state != .empty && (snap.running || snap.count > 0) { still = false }
      TileLight.draw(state, ring, in: &list, x: Double(t) * (side + gap), y: 0, width: side, height: side, ink: Ink.track(t))
    }
    return still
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
  let side: Double
  let gap: Double
  func makeUIView(context: Context) -> TileSurface {
    let v = TileSurface()
    v.desk = desk
    desk.tiles = v
    return v
  }
  func updateUIView(_ v: TileSurface, context: Context) {
    v.side = side
    v.gap = gap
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
