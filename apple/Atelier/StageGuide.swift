// ATELIER for the iPad – its pages, where everything stands on a screen of any size, and the one plain line that says what
// to do now.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift).

import Foundation
import GlowKit

enum StagePage: Int, CaseIterable {
  case stage, hub, bench, sound, chords, effects, loops, wires

  var title: String {
    switch self {
    case .stage: return "Stage"
    case .hub: return "Modules"
    case .bench: return "Bench"
    case .sound: return "Sound"
    case .chords: return "Chords"
    case .effects: return "Effects"
    case .loops: return "Loops"
    case .wires: return "Wires"
    }
  }
  var sign: Sign {
    switch self {
    case .stage: return .stage
    case .hub: return .modules
    case .bench: return .mixer
    case .sound: return .sound
    case .chords: return .chords
    case .effects: return .effects
    case .loops: return .loops
    case .wires: return .wires
    }
  }
  /// It is one player's: the four of them stand beside it, the one in front joined to it.
  var isPlayers: Bool { self == .sound || self == .chords }
}

/// What lies over a page until it is put away.
enum StagePanel: Equatable {
  case sounds, layouts(GlowStage.Seat), song, songs, instruments
  /// The knobs of a pad that steers, by its seat (-1: it sits nowhere).
  case steer(Int)

  /// It is one player's.
  var isPlayers: Bool {
    switch self {
    case .sounds, .layouts: return true
    case .song, .songs, .instruments, .steer: return false
    }
  }
}

/// The seats as a person says them.
enum Seats {
  static func name(_ t: Int) -> String { ["Left pad", "Keys", "Right pad", "Fourth"][min(3, max(0, t))] }
  /// Inside a sentence: "the left pad".
  static func the(_ t: Int) -> String { ["the left pad", "the keys", "the right pad", "the fourth player"][min(3, max(0, t))] }
  /// Whose a chain of effects is: a player's, or everything's.
  static func whole(_ chain: Int) -> String { chain >= GlowStage.tracks ? "Everything" : name(chain) }
  static func short(_ t: Int) -> String { ["left pad", "keys", "right pad", "extra"][min(3, max(0, t))] }
}

/// Where everything stands, for a window so wide and high (points, inside the safe area).
struct StageLayout: Equatable {
  static let header = 48.0, foot = 76.0, names = 64.0, label = 44.0, gap = 20.0

  let width: Double
  let height: Double
  /// The keys with a pad on either side; else the pads side by side and the keys under them.
  let wide: Bool
  let margin: Double
  /// The line of words stands under the tabs: there is no room for it beside them.
  let lineBelow: Bool
  /// A page's sign at the top, and how wide the readout is between them and the key and speed.
  static let tab = 40.0
  var readout: Double {
    if lineBelow { return min(width - 2 * margin, 560) }
    let right = width >= 1300 ? 450.0 : 320
    return max(300, min(520, width - 2 * margin - 2 * (right + 12)))
  }
  /// The pads, a square; the keys.
  let pad: Double
  let keysWidth: Double
  let keysHeight: Double
  /// The players on their floor.
  let art: Double

  /// `touched`: somebody has to play a seat on the glass, so its surface is large; else instruments lie on the table, and
  /// what is on the glass shows what they play.
  init(width: Double, height: Double, touched: Bool) {
    self.width = width
    self.height = height
    wide = width > height * 1.05
    margin = width < 700 ? 14 : 20
    lineBelow = width < 1000
    let inside = width - 2 * margin, free = height - StageLayout.header - (lineBelow ? 44 : 0) - StageLayout.foot - StageLayout.names - 12
    if wide {
      let all = free - StageLayout.label
      pad = max(140, min(touched ? 400 : 270, all * (touched ? 0.6 : 0.37), (inside - 2 * StageLayout.gap) * 0.29)).rounded()
      keysHeight = pad
      keysWidth = inside - 2 * pad - 2 * StageLayout.gap
      art = max(90, all - pad)
    } else {
      let all = free - 2 * StageLayout.label
      pad = min((inside - StageLayout.gap) / 2, max(touched ? 220 : 120, all * (touched ? 0.44 : 0.4))).rounded()
      keysHeight = max(110, min(touched ? 260 : 230, all * (touched ? 0.27 : 0.26))).rounded()
      keysWidth = inside
      art = max(90, all - pad - keysHeight)
    }
  }

  /// The players beside a page: how wide their column is (wide) or how high their row (upright).
  static let railWide = 112.0, railHigh = 122.0

  // MARK: the foot

  /// Room is short: smaller buttons, closer together.
  var footTight: Bool { width < 900 }
  /// A button beside Record; Record; what is between them.
  var footSide: Double { footTight ? 74 : 84 }
  var footRecord: Double { footTight ? 118 : 132 }
  var footGap: Double { footTight ? 2 : 10 }
  /// The five of them, centred under the page.
  var footButtons: Double { 4 * footSide + footRecord + 4 * footGap }
  /// What there is on either side of them.
  private var footBeside: Double { (width - 2 * margin - footButtons) / 2 }
  /// The bar the loops are in, on the left; in a narrow window the buttons stand to the right of it, not centred.
  var footWords: Double { width < 700 ? 130 : max(130, min(240, footBeside - 11)) }
  /// The whole mix, on the right: how wide its fader is, beside its sign; nil: there is no room for it.
  var footMix: Double? { footTight ? nil : min(200, footBeside - 20 - StageLayout.mixSign) }
  static let mixSign = 36.0
}

/// The loops' page: a row is a player – its face, the loop it is at from end to end, all twelve of its loops as small tiles,
/// how loud it is – and a column of the small ones is a part of the song, with its letter at the foot (Arrange/).
struct LoopsLayout: Equatable {
  static let gap = 12.0, column = 8.0, between = 16.0, foot = 46.0, over = 10.0
  /// There is room for a fader in each row.
  let wide: Bool
  /// There is room for the small tiles. Where there is none the loops of a row are in its menu, and the parts at the foot.
  let tiles: Bool
  /// The faces' room at the left of the long tiles.
  let faces: Double
  let row: Double
  /// The faces with the long tiles; a small tile; the small ones' room on the page, and all of them; the controls.
  let main: Double
  let tile: Double
  let shown: Double
  let whole: Double
  let side: Double

  /// `parts`: how many columns there are to see (Parts.rows).
  init(width: Double, height: Double, parts: Int) {
    let n = Double(max(1, parts)), c = LoopsLayout.column
    wide = width > 690
    side = wide ? 214 : 60
    tile = wide ? 68 : 60
    row = LoopsLayout.row(height - LoopsLayout.foot - LoopsLayout.over)
    whole = n * (tile + c) - c
    let large = 112.0, free = width - side - 2 * LoopsLayout.between, most = max(tile, free - large - min(240, free * 0.3))
    var room = min(whole, most)
    if room < whole {
      // (a column cut in its middle says that there are more)
      let k = ((room - tile * 0.4) / (tile + c)).rounded(.down)
      room = max(tile, min(room, k * (tile + c) + tile * 0.55))
    }
    tiles = free - room - large > 130
    faces = tiles ? large : 84
    shown = tiles ? room : 0
    main = tiles ? free - room : width - side - LoopsLayout.between
  }

  /// A row's height when four of them fill so much.
  static func row(_ height: Double) -> Double { max(40, (height - 3 * gap) / 4) }
  /// The four rows together.
  var rows: Double { 4 * row + 3 * LoopsLayout.gap }
}

extension GlowStage.Picture {
  /// Every player's loops, for what both apps know about them (Look/LoopParts.swift).
  var sets: [LoopSet] {
    strips.map { s in LoopSet(bars: s.slots.bars, at: s.slots.at, queued: s.slots.queued, lays: s.loop.state == .armed || s.loop.state == .recording || s.loop.state == .layering) }
  }
}

enum StageGuide {
  /// All the line depends on.
  struct Moment {
    var page = StagePage.stage
    var panel: StagePanel?
    var picture = GlowStage.Picture()
    var live = GlowStage.Live()
    /// The sounds' names, as a screen says them.
    var names = ["", "", "", ""]
    /// The player in front.
    var front = 1
    /// "A minor".
    var key = ""
    /// The chords stand by their steps in the key, not on the circle.
    var inKey = false
    /// What the library has to say, while it is new.
    var note = ""
    /// The sound that is being made ready; "": none is.
    var loading = ""
    /// The players whose sound is on its way.
    var away: Set<Int> = []
    /// The players whose sound plays one note at a time while no arp plays its chords.
    var single: Set<Int> = []
    /// The knob or the touch whose work the picture shows.
    var shown = ""
    /// The Effects page shows the punch-ins; the one that is held, what it does, and whether there is no more of it.
    var punching = false
    var punch: (name: String, does: String, all: Bool)?
    /// Some notes were played since there was a loop, or since the app was opened.
    var played = false
    /// The player a new loop is recorded for as soon as it is at that empty place.
    var lays: Int?
    /// The bench's menus are put away.
    var locked = false
    /// The loops' page is turned to building a song or to playing by hand; nil: it shows the loops.
    var jams: (mode: JamMode, jams: Jams, blocks: Int)?
  }

  static func line(_ m: Moment) -> Line { news(m) ?? rest(m) }

  /// What a player has to know now, for the readout at the top; nil: nothing, and the line is only what this page is for.
  static func news(_ m: Moment) -> Line? {
    // (Record was pressed for another one: who is next is news, that the first is still laid is not)
    if let n = m.picture.next, n.closing == m.picture.recording, let l = next(n, m) { return l }
    if let l = making(m) { return l }
    if let l = coming(m) { return l }
    if !m.note.isEmpty { return Line(small: m.note) }
    if !m.loading.isEmpty { return Line(small: "\(m.loading) is on its way.") }
    let p = m.picture
    if p.saidCode != 0,
       let l = LoopTalk.said(p.saidCode, p.saidArgument, names: m.names, selected: m.front, slots: p.strips.map { $0.slots.at }, free: p.strips.contains { $0.loop.state == .empty }, letters: true,
                             more: (next: "Now add another player to it.", mix: "All four are playing. Drag them to mix.")) { return l }
    guard m.panel == nil else { return nil }
    switch m.page {
    case .chords:
      // (why nothing will be heard)
      return m.front < m.picture.strips.count && m.picture.strips[m.front].kit || m.single.contains(m.front) ? rest(m) : nil
    case .effects: return m.punch != nil ? rest(m) : nil
    case .loops: return m.jams != nil || m.picture.memory >= 60 ? rest(m) : nil
    case .wires: return m.shown.isEmpty ? nil : rest(m)
    default: return nil
    }
  }

  /// The way back that goes with the line, while that tells of a change to the loops. (Undo stands at the foot of every page.)
  static func offer(_ m: Moment) -> LineOffer? {
    let p = m.picture
    guard p.recording < 0, p.next == nil, m.note.isEmpty, m.loading.isEmpty, p.saidCode != 0, coming(m) == nil else { return nil }
    return LoopTalk.offer(p.saidCode, p.saidArgument, before: Int(p.tempoBefore.rounded()), undo: p.canUndo, redo: p.canRedo, near: true)
  }

  /// A loop is being laid.
  private static func making(_ m: Moment) -> Line? {
    let r = m.picture.recording
    guard r >= 0, r < m.names.count, r < m.picture.strips.count else { return nil }
    let loop = m.picture.strips[r].loop, name = m.names[r], bar = r < m.live.bars.count ? m.live.bars[r] : 0
    switch loop.state {
    case .armed:
      let n = m.live.countIn
      return Line(big: n > 0 && n < 4 ? "Recording \(name) in \(n)" : "Get ready", small: "Find your first note. The clicks count you in.", tone: .strong)
    case .recording:
      if let left = loop.barsLeft(in: bar) {
        return Line(big: left == 0 ? "\(name) loops by itself after this bar" : "\(name) loops by itself in \(LoopTalk.bars(left + 1))",
                    small: "Keep playing: it will be \(LoopTalk.bars(loop.closesAt)) long.", tone: .records)
      }
      return Line(big: "Recording \(name), bar \(max(1, bar))", small: "Tap the red button and it goes round.", tone: .records)
    case .layering:
      return Line(big: "Adding layer \(loop.layers + 1) to \(name)", small: "Play over it. Tap the red button when it is done.", tone: .records)
    default: return nil
    }
  }

  /// Record was pressed for one player while another one is being recorded: the engine closes that one on its bar line, and
  /// the other's begins there.
  private static func next(_ n: GlowStage.Next, _ m: Moment) -> Line? {
    guard n.closing < m.names.count, n.closing < m.picture.strips.count, n.asked < m.names.count else { return nil }
    let one = m.names[n.closing], bar = n.closing < m.live.bars.count ? m.live.bars[n.closing] : 0
    let left = n.was == .layering ? 0 : m.picture.strips[n.closing].loop.barsLeft(in: bar) ?? 0
    let when = left == 0 ? "after this bar" : "in \(LoopTalk.bars(left + 1))"
    return Line(big: n.was == .layering ? "\(one)’s layer ends \(when)" : "\(one) loops by itself \(when)",
                small: "Then \(m.names[n.asked]) records by itself.", tone: .records)
  }

  /// Other loops come in on the next bar line.
  private static func coming(_ m: Moment) -> Line? {
    let l = m.live.letters
    if let next = l.next, l.asked != .no, let go = l.beatsToGo {
      let name = GlowLetters.name(next), n = max(1, Int(go.rounded(.up))), now = l.now.map(GlowLetters.name) ?? "what plays"
      return Line(big: l.asked == .end && n > 4 ? "\(name) when \(now == "what plays" ? "this" : now) ends" : "\(name) in \(LoopTalk.beats(n))", small: "Tap it again and \(now) goes on.", tone: .strong)
    }
    let sets = m.picture.sets, turning = Parts.turning(sets), n = Parts.beats(sets, toGo: m.live.beatsToSwitch)
    guard n > 0, let t = turning.first, let row = sets[t].queued, t < m.names.count else { return nil }
    if turning.count > 1 {
      return Line(big: turning.allSatisfy { sets[$0].queued == row } ? "\(GlowLetters.name(row)) in \(LoopTalk.beats(n))" : "New loops in \(LoopTalk.beats(n))", small: "They come in together on the bar.", tone: .strong)
    }
    if m.lays == t { return Line(big: "Recording \(m.names[t]) in \(n)", small: "Find your first note.", tone: .strong) }
    return Line(big: "Loop \(GlowLetters.name(row)) in \(LoopTalk.beats(n))", small: "Tap it again and \(m.names[t]) stays as it is.", tone: .strong)
  }

  /// Nothing is happening: what this page is for.
  private static func rest(_ m: Moment) -> Line {
    if let panel = m.panel {
      switch panel {
      case .sounds: return Line(small: "Tap a sound and play it on \(Seats.the(m.front)) at once.")
      case .layouts: return Line(small: "Tap one and the pad changes at once.")
      case .song: return Line(small: "One key and one speed for the whole stage.")
      case .songs: return Line(small: "Each song is kept as you play. Tap one to carry on.")
      case .instruments: return Line(small: "Every instrument plays the seat you give it.")
      case .steer: return Line(small: "Give each way a knob, then slide or press on the pad.")
      }
    }
    switch m.page {
    case .stage:
      if m.picture.strips.contains(where: { $0.loop.state != .empty }) { return Line(small: "Drag a player to mix it. Hold it to mute it.") }
      if m.played { return Line(small: LoopTalk.keepIt) }
      return Line(small: m.live.playedLast < 0 ? "Play any of them. Tap a name to change its sound." : "Tap Record and play: it becomes a loop.")
    case .hub: return Line(small: "Tap a module, then put it on \(Seats.the(m.front)).")
    case .bench: return Line(small: m.locked ? "The lock lets you change what is here." : "Tap a module’s name to put another in its place.")
    case .sound: return Line(small: m.shown.isEmpty ? "White is what a touch or a knob adds." : m.shown)
    case .chords:
      if m.front < m.picture.strips.count, m.picture.strips[m.front].kit { return Line(small: "Drums play no chords. Pick another player.") }
      if m.single.contains(m.front) { return Line(small: "One note at a time: only the arp plays its chords.") }
      return Line(small: m.inKey ? "Hold a chord of \(m.key), strum the strings." : "Tap a chord to hear it. The big ones fit \(m.key).")
    case .effects:
      if let p = m.punch { return Line(big: "\(p.name): \(p.does)", small: p.all ? "Let go and the music is where it would have been." : "Slide up, or press a Pencil harder, for more of it.", tone: .strong) }
      return Line(small: m.punching ? "Hold one: it works on all that plays. Slide up for more." : "On the whole mix. White is what each one adds.")
    case .loops:
      if let j = m.jams {
        let l = Arranging.line(j.mode, j.jams, blocks: j.blocks)
        return Line(big: l.big, small: l.small)
      }
      if Parts.rows(m.picture.sets) > 2 { return Line(small: "Tap a loop to bring it in, or a letter for the whole part.") }
      if m.picture.memory >= 60 { return Line(small: "The loops have used \(m.picture.memory) % of their room. Clear one you do not need.") }
      return Line(small: "Tap a row to record it, or for what its loop can do.")
    // (the wiring table says what the hand is doing, and what the rules made of it: WiringPlan.line)
    case .wires: return Line(small: m.shown.isEmpty ? WiringPlan.rest : m.shown)
    }
  }

  /// What a player does, under its name.
  static func state(_ t: Int, _ m: Moment, chords: Bool, arp: Bool) -> String {
    guard t < m.picture.strips.count else { return "" }
    if m.away.contains(t) { return "On its way" }
    let chords = chords && !m.single.contains(t)
    let s = m.picture.strips[t], bar = t < m.live.bars.count ? m.live.bars[t] : 0
    if s.loop.state == .recording, let left = s.loop.barsLeft(in: bar) { return left == 0 ? "Recording, last bar" : "Recording, \(LoopTalk.bars(left + 1)) left" }
    if s.loop.state == .empty, !s.muted, chords || arp { return chords && arp ? "Chords and arp on" : chords ? "Chords on" : "Arp on" }
    return LoopTalk.state(s.loop.state.face, bars: s.loop.bars, bar: bar, running: m.picture.playing, muted: s.muted)
  }
}

extension GlowStage.LoopState {
  /// The same for the loops' faces (Look/FaceLife.swift).
  var face: FaceLife.Loop.State {
    switch self {
    case .empty: return .empty
    case .armed: return .armed
    case .recording: return .rec
    case .playing: return .play
    case .layering: return .dub
    }
  }
}
