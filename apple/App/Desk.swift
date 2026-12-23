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

  let pictures = SoundPictures()
  /// Each instrument's loop as it was heard (LoopRing.swift), fed by the strip.
  fileprivate(set) var ears = [LoopEar](repeating: LoopEar(), count: Afterglow.tracks)
  /// How far round each loop is, 0 ..< 1, at the last picture.
  fileprivate(set) var places = [Double](repeating: 0, count: Afterglow.tracks)

  /// When the touch that is being shown away from the pads began, and what lets its note go.
  fileprivate(set) var playing: CFTimeInterval?
  fileprivate var letGo: (() -> Void)?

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
    app.live.onGlow = { [weak self] in
      self?.pads?.wake()
      self?.strip?.wake()
    }
    app.onRelease = { [weak self] in
      self?.stopShowing()
      self?.pads?.releaseAll()
    }
    // (@Published tells before it changes: the words are made a moment later, once for all that changed together)
    app.objectWillChange.receive(on: RunLoop.main).sink { [weak self] in self?.speak() }.store(in: &watching)
    pictures.objectWillChange.receive(on: RunLoop.main).sink { [weak self] in self?.strip?.wake() }.store(in: &watching)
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

  /// A kit's bar: when, which pad.
  private static let beat: [(Double, Int)] = [(0, 0), (0.35, 6), (0.7, 2), (1.05, 6), (1.4, 0), (1.6, 0), (1.75, 6), (2.1, 2), (2.45, 10)]

  fileprivate func showStep() {
    guard let app = app, let pads = pads else { return stopShowing() }
    let t = CACurrentMediaTime() - showAt
    func ease(_ u: Double) -> Double { u <= 0 ? 0 : u >= 1 ? 1 : u * u * (3 - 2 * u) }
    func tell(_ big: String, _ small: String) {
      let l = Line(big: big, small: small, tone: .strong)
      if l != showLine {
        showLine = l
        speak()
      }
    }
    let side = Double(max(1, app.grid.side))
    if showKit {
      tell("Watch", "Kick, hat, snare. Then it is your turn.")
      if t > 3.1 { return stopShowing() }
      guard let k = Desk.beat.lastIndex(where: { $0.0 <= t }) else { return }
      let (at, pad) = Desk.beat[k]
      if hit != k {
        pads.show(nil, press: 0)
        hit = k
        pads.show(CGPoint(x: (Double(pad % 4) + 0.5) / 4, y: (3.5 - Double(pad / 4)) / 4), press: 0.55)
      } else if t - at > 0.13 {
        pads.show(nil, press: 0)
      }
      return
    }
    // (on the home note nearest the middle)
    let mid = Desk.home(app)
    let x = (Double(mid % app.grid.side) + 0.5) / side, y = (side - 0.5 - Double(mid / app.grid.side)) / side, pad = 1 / side
    if t < 1.9 {
      tell("Lean in", "Press harder, slowly, and listen.")
      pads.show(CGPoint(x: x, y: y), press: CGFloat(0.05 + 0.9 * ease((t - 0.3) / 1.1)))
    } else if t < 3.7 {
      tell("Slide up and down", "It changes the colour of the sound.")
      pads.show(CGPoint(x: x, y: y - 0.9 * pad * sin((t - 1.9) / 1.8 * 2 * .pi)), press: 0.55)
    } else if t < 5.4 {
      tell("Glide sideways", "It bends the note.")
      pads.show(CGPoint(x: x + pad * ease((t - 3.7) / 0.95) * (mid % app.grid.side < app.grid.side - 1 ? 1 : -1), y: y), press: 0.5)
    } else if t < 6.6 {
      tell("Let go", "Fast stops short, slow lingers.")
      pads.show(nil, press: 0)
    } else {
      stopShowing()
    }
  }

  /// The pad of a home note, the nearest to the middle.
  private static func home(_ app: Afterglow) -> Int {
    let n = app.grid.side, c = Double(n - 1) / 2
    let homes = app.grid.notes.indices.filter { app.grid.notes[$0] >= 0 && (app.engine?.isRoot(note: app.grid.notes[$0]) ?? false) }
    func far(_ i: Int) -> Double { hypot(Double(i % n) - c, Double(i / n) - c) }
    return homes.min { far($0) < far($1) } ?? (n * n) / 2
  }
}

/// A pad to try a sound with, away from the pads.
struct TryNote: Equatable {
  let note: Int
  let home: Bool
  let name: String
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
      stopPlaying()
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

  /// A touch, played as it was measured (Core/glow_picture.c): it grows over the first half second and lets go at 1.4.
  func play(_ hand: SoundPictures.Hand) {
    guard let app = app, app.transport.recording < 0, let note = tryNotes().first(where: { $0.home })?.note else { return }
    stopPlaying()
    let h = hand.hand, ch = Desk.ownChannel, kit = app.grid.kit
    shape(h, 0)
    app.screen(0x90 | ch, note, Int(h.strike))
    playing = CACurrentMediaTime()
    answer?.wake()
    let my = playing
    let timer = Timer(timeInterval: 1.0 / 60, repeats: true) { [weak self, weak app] timer in
      guard let self = self, let app = app, self.playing == my, let began = my else { return timer.invalidate() }
      let t = CACurrentMediaTime() - began
      if t < 0.55 { self.shape(h, min(1, max(0, (t - 0.08) / 0.37))) }
      if t > (kit ? 0.3 : 1.4) {
        app.screen(0x80 | ch, note, Int(h.lift))
        self.letGo = nil
        timer.invalidate()
      }
    }
    letGo = { [weak app] in app?.screen(0x80 | ch, note, 64) }
    RunLoop.main.add(timer, forMode: .common)
  }

  private static let ownChannel = 15

  /// The finger that far on its way (0 ... 1), as the picture's hand goes (Core/glow_picture.c).
  private func shape(_ h: glow_hand, _ u: Double) {
    let ch = Desk.ownChannel, bend = min(16383, 8192 + Int((Double(h.glide) * u / PadSurface.bendRange * 8192).rounded()))
    app?.screen(0xE0 | ch, bend & 127, bend >> 7)
    app?.screen(0xB0 | ch, 74, 64 + Int((Double(h.slide - 64) * u).rounded()))
    app?.screen(0xD0 | ch, Int((Double(h.press) * (0.4 + 0.6 * u)).rounded()), 0)
  }

  private func stopPlaying() {
    letGo?()
    letGo = nil
    playing = nil
  }

  /// The page went: nothing it started plays on.
  func stopTrying() {
    stopPlaying()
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

  private struct Face {
    var key: SoundKey?
    var picture: SoundPicture?
    var rings = 0
    var dots: [SoundPicture.Dot] = []
    /// Seconds into the sound since its last note; the loudest since then; the notes that sound.
    var age = 99.0
    var top: Float = 0
    var amps: [Int: Float] = [:]
    var state = LoopState.empty
    var bars = 0
    /// 1 ... 0 after a loop was made.
    var flash = 0.0
    var press = 0.0
  }
  private var faces = [Face](repeating: Face(), count: Afterglow.tracks)
  /// The bar, and when its beat last changed: between two pictures of the engine the take goes on.
  private var beatAt = (bar: 0, beat: 0, at: 0.0)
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
    let snap = app.live.snap, column = Double(bounds.width) / Double(faces.count), y = disc / 2 + 5
    let calm = UIAccessibility.isReduceMotionEnabled
    var still = true
    if snap.bar != beatAt.bar || snap.beat != beatAt.beat { beatAt = (snap.bar, snap.beat, now) }
    let beats = Double(snap.beat - 1) + min(1, (now - beatAt.at) * Double(app.song.tempo) / 60)
    let inBars = max(0, Double(snap.bar - 1) + beats / 4)
    var states = desk.states
    asked += dt
    for t in faces.indices {
      let ink = Ink.track(t), x = column * (Double(t) + 0.5), k = disc / 86
      let loop = t < snap.loops.count ? snap.loops[t] : Snap.Loop(), muted = app.song.tracks[t].mute
      dress(t, app, desk, radius: 30.8 * k)

      // the notes: a new one starts the picture again; it waits at "held" while the note is held
      var amps: [Int: Float] = [:], most: Float = 0, fresh = false
      for v in snap.voices where v.track == t {
        amps[v.note] = max(amps[v.note] ?? 0, v.amp)
        most = max(most, v.amp)
      }
      for (n, a) in amps where a > 0.02 && a > (faces[t].amps[n] ?? 0) * 1.6 + 0.02 && (faces[t].amps[n] ?? 0) < faces[t].top * 0.5 { fresh = true }
      if fresh {
        faces[t].age = 0
        faces[t].top = most
      }
      faces[t].amps = amps
      faces[t].top = max(most, faces[t].top * 0.995)
      let holds = most > 0.35 * faces[t].top && most > 0.01
      faces[t].age = holds && faces[t].age < 1.35 ? min(1.35, faces[t].age + dt) : holds ? faces[t].age : faces[t].age + dt
      let at = faces[t].age < SoundPicture.seconds && !muted ? SoundPicture.place(seconds: faces[t].age) : nil
      if at != nil { still = false }

      // the loop
      if loop.state != faces[t].state || loop.bars != faces[t].bars {
        if faces[t].state == .rec, loop.bars > 0 {
          desk.closed(t, bars: loop.bars)
          faces[t].flash = 1
          asked = 0
        }
        if loop.bars == 0, loop.state == .empty || loop.state == .armed { desk.forget(t) }
        faces[t].state = loop.state
        faces[t].bars = loop.bars
      }
      if faces[t].flash > 0 {
        faces[t].flash = max(0, faces[t].flash - dt / 0.7)
        still = false
      }
      let heard = amps.reduce(into: [Int: Double]()) { $0[$1.key] = min(1, sqrt(Double($1.value)) * 1.3) }
      let pulse = 0.5 + 0.5 * sin(now * 7.7)
      var ring = RingLight.State.empty(asks: 0), levels = desk.ears[t].levels
      switch loop.state {
      case .empty:
        if asked < 6, !calm { ring = .empty(asks: 0.5 - 0.5 * cos(asked * 4.2)) }
        if asked < 6 { still = false }
      case .armed:
        ring = .waits(pulse: calm ? 0.6 : pulse)
        still = false
      case .rec:
        let round = snap.target > 0 ? snap.target : 4
        desk.lay(t, bars: inBars, peak: Double(snap.peak[t]), notes: heard)
        levels = desk.ears[t].laid(over: round).map { $0.level }
        let at = (inBars / Double(round)).truncatingRemainder(dividingBy: 1)
        ring = .records(at: at, pulse: pulse)
        desk.at(t, at)
        still = false
      case .play, .dub:
        if snap.running {
          if !muted { desk.hear(t, place: loop.pos, peak: Double(snap.peak[t]), notes: heard) }
          let at = calm ? (loop.pos * 32).rounded(.down) / 32 : loop.pos
          ring = loop.state == .dub ? .adds(at: at) : .plays(at: at)
          still = false
        } else {
          ring = .stopped
        }
        desk.at(t, loop.pos)
      }
      RingLight.draw(ring, levels: levels, in: &list, x: x, y: y, radius: 39.6 * k, ink: ink, muted: muted, flash: calm ? 0 : faces[t].flash)
      if faces[t].dots.isEmpty {
        list.dot(x, y, 2, ink.faint)
      } else {
        PictureLight.draw(faces[t].dots, in: &list, x: x, y: y, radius: 30.8 * k, ink: ink, at: at, muted: muted)
      }
      states[t] = Guide.state(loop, running: snap.running, bar: Int(loop.pos * Double(loop.bars)) + 1, muted: muted, loading: app.looks[t].loading)
    }
    if states != desk.states { desk.states = states }
    if !still { desk.tiles?.wake() }
    return still
  }

  /// The face's dots, made again when its sound or its size changed.
  private func dress(_ t: Int, _ app: Afterglow, _ desk: Desk, radius: Double) {
    let key = StripSurface.key(app, t), picture = desk.pictures.all[key], rings = SoundPicture.rings(radius: radius)
    guard key != faces[t].key || picture != faces[t].picture || rings != faces[t].rings else { return }
    if picture == nil, case .mine(let id) = key, let s = app.mySounds.first(where: { $0.id == id }) { desk.pictures.want(s) }
    faces[t].key = key
    faces[t].picture = picture
    faces[t].rings = rings
    faces[t].dots = picture?.dots(rings: rings) ?? []
  }
}

extension Desk {
  fileprivate func closed(_ t: Int, bars: Int) { ears[t].close(bars: bars) }
  fileprivate func forget(_ t: Int) { ears[t].forget() }
  fileprivate func lay(_ t: Int, bars: Double, peak: Double, notes: [Int: Double]) { ears[t].lay(bars: bars, peak: peak, notes: notes) }
  fileprivate func hear(_ t: Int, place: Double, peak: Double, notes: [Int: Double]) { ears[t].hear(place: place, peak: peak, notes: notes) }
  fileprivate func at(_ t: Int, _ place: Double) { places[t] = place }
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
      let loop = snap.loops[t], at = desk.places[t], muted = app.song.tracks[t].mute
      var state = TileLight.State.empty(selected: snap.recording < 0), ring = desk.ears[t].ring
      switch loop.state {
      case .empty: break
      case .armed: state = .waits(count: snap.count)
      case .rec:
        state = .records(at: at)
        ring = desk.ears[t].laid(over: snap.target > 0 ? snap.target : 4)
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
