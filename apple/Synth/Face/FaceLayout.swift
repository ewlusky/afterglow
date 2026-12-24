// The synth's face - where everything lies, for every size a window can have.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// Three shapes. `whole`: all five parts of the sound beside each other, what moves it below them, the keys below that (an
// iPad on its side, a large window). `tall`: as many parts as fit side by side, one on an iPhone, the others a tab or a
// swipe away. `low`: a flat window of a host, or an iPhone on its side: the parts lie flat in a row that scrolls, and
// there are no keys. A sheet (all settings of a part) lies over the parts and the movers; a card (a list, an exact number)
// lies over everything.

import Foundation

enum FaceButton: Hashable { case before, name, after, undo, redo, find, beat, done, more, time, show, hold, down, up, close, less, greater, start, set, keep, remove, tap, steady }

enum FaceWord: Hashable {
  case line, side, routes, follows, title, heading(String), help(Int), label(Int), exact, range, unit, yours, ours
}

enum FaceItem: Hashable {
  enum Ground: Hashable { case panel, square, edge, card, exact }
  // what is only looked at
  case ground(Ground)
  case word(FaceWord)
  case sound
  // what a finger drags
  case picture(FacePicture)
  /// A setting's line. `own`: the setting of the mover that is chosen, which goes on being a setting.
  case fader(Int, own: Bool)
  case only(String)
  case semis(Int)
  case mover(Int)
  case keys
  // what a finger taps
  case button(FaceButton)
  case tab(FaceStage)
  case head(FaceStage)
  case effect(String)
  /// One of the row of effects: a tap brings it out large, a drag along the row changes where it stands.
  case link(String)
  case pick(Int, Int)
  case opens(Int)
  /// One of many small pictures, with its name: it opens the list of them. Beside it: the one before, the one after.
  case wave(Int)
  case step(Int, up: Bool)
  /// The file that an oscillator (0, 1) has its own wave from: another can be picked.
  case file(Int)
  case route(Int)
  case drop(Int)
  case by(Int)
  case offer(Int)
  case field
}

/// What can be scrolled.
enum FaceRoll: Hashable { case flow, stage(FaceStage), movers, sheet, routes, sounds }

/// What lies over everything.
enum FaceCard: Equatable { case sounds, naming, tempo, choices(Int), by(Int), exact(Int) }

struct FaceThing: Equatable {
  let item: FaceItem
  let box: FaceBox
  let clip: FaceBox
  /// What moves it when it is scrolled, the innermost last.
  let rolls: [FaceRoll]
  let card: Bool
  var shown: Bool { !box.apart(from: clip) }
}

struct FaceScreen: Equatable {
  var w = 0.0
  var h = 0.0
  /// What the device keeps for itself at its edges.
  var top = 0.0
  var left = 0.0
  var bottom = 0.0
  var right = 0.0
}

/// Does an oscillator play a wave of the person's own, and is there one?
enum FaceFile { case no, asked, there }

/// What decides where things lie, beside the size.
struct FacePose {
  var mover: FaceMover?
  /// It is an LFO that keeps the song's time.
  var timed = false
  var sheet: FaceSheet?
  var card: FaceCard?
  /// The effects as the sound goes through them, and the one that is large.
  var row = FaceTable.effects
  var effect = "reverb"
  var files: [FaceFile] = [.no, .no]
  /// The places of the routes in the list.
  var routes: [Int] = []
  var name = ""
  /// It is not as it was kept, or as it was made.
  var changed = false
  /// How many of the sounds in the list are the person's own, and how many are ours. The one that plays is one of the first.
  var yours = 0
  var ours = FaceSound.all.count
  var own = false
  /// There is a button for instruments.
  var finds = false
  /// The tempo is the person's to set.
  var beats = false
  var rolled: [FaceRoll: Double] = [:]
}

struct FaceLayout {
  enum Shape { case whole, tall, low }
  struct Room: Equatable {
    let box: FaceBox
    let across: Bool
    let length: Double
    /// Where it comes to rest; empty: anywhere.
    var stops: [Double] = []
    var most: Double { max(0, length - (across ? box.w : box.h)) }
  }

  let screen: FaceScreen
  let shape: Shape
  private(set) var things: [FaceThing] = []
  private(set) var rooms: [FaceRoll: Room] = [:]
  /// Where each part begins in the row of parts.
  private(set) var starts: [FaceStage: Double] = [:]
  private(set) var keys = false
  private let pose: FacePose
  private var clip: FaceBox
  private var rolls: [FaceRoll] = []
  private var over = false

  init(_ screen: FaceScreen, _ pose: FacePose) {
    self.screen = screen
    self.pose = pose
    clip = FaceBox(0, 0, screen.w, screen.h)
    let w = screen.w - screen.left - screen.right, h = screen.h - screen.top - screen.bottom
    shape = w >= 1060 && h >= 540 ? .whole : h < 460 || w >= 1060 ? .low : .tall
    guard w > 200, h > 150 else { return }
    switch shape {
    case .whole: whole()
    case .tall: tall()
    case .low: low()
    }
    if let card = pose.card { self.card(card) }
  }

  func box(_ item: FaceItem) -> FaceBox? { things.last { $0.item == item }?.box }

  private mutating func add(_ item: FaceItem, _ box: FaceBox) {
    things.append(FaceThing(item: item, box: box, clip: clip, rolls: rolls, card: over))
  }

  /// A place that scrolls: `fill` lays out in a box that has been moved, and says how long all of it is.
  private mutating func rolling(_ roll: FaceRoll, _ box: FaceBox, across: Bool, stops: [Double] = [], _ fill: (inout FaceLayout, FaceBox) -> Double) {
    let (outer, before) = (clip, rolls), at = pose.rolled[roll] ?? 0
    clip = clip.cut(box)
    rolls.append(roll)
    let length = fill(&self, FaceBox(box.x - (across ? at : 0), box.y - (across ? 0 : at), box.w, box.h))
    rooms[roll] = Room(box: box, across: across, length: length, stops: stops)
    clip = outer
    rolls = before
  }

  // MARK: the three shapes

  private mutating func whole() {
    let s = screen, room = FaceBox(s.left + 20, s.top + 6, s.w - s.left - s.right - 40, s.h - s.top - 6 - max(12, s.bottom))
    keys = s.h - s.top - s.bottom >= 660
    let rows = room.rows([52, -1, 80] + (keys ? [bounded(s.h * 0.183, 120, 200)] : []), gap: 8)
    let head = rows[0].columns([340, -1, toolsWide], gap: 16)
    who(head[0], 24)
    add(.word(.line), head[1])
    tools(head[2])
    if let sheet = pose.sheet {
      self.sheet(sheet, FaceBox(room.x, rows[1].y, room.w, rows[2].bottom - rows[1].y))
    } else {
      add(.ground(.panel), rows[1])
      let columns = rows[1].columns([-1.24, -1.05, -1.07, -0.86, -1.1])
      for (stage, box) in zip(FaceStage.allCases, columns) {
        if stage != .sound { add(.ground(.edge), FaceBox(box.x, box.y, 1, box.h)) }
        self.stage(stage, FaceBox(box.x + 14, box.y + 10, box.w - 28, box.h - 20))
      }
      movers(rows[2], 57)
    }
    if keys { play(rows[3], beside: true) }
  }

  private mutating func tall() {
    let s = screen, w = s.w - s.left - s.right, h = s.h - s.top - s.bottom, wide = w >= 680
    keys = h >= 590
    let room = FaceBox(s.left, s.top + 6, w, s.h - s.top - 6 - max(10, s.bottom))
    let play = keys ? [wide ? bounded(h * 0.17, 136, 200) : bounded(h * 0.2, 146, 190)] : []
    let rows = room.rows((wide ? [52, 44] : [48, 40, 44]) + [-1, 78] + play, gap: 6)
    let head = rows[0].inset(wide ? 20 : 8, 0)
    if wide {
      let named = FaceFont.width(pose.name, 24, .bold) + 14 + (pose.mover == nil ? 88 : 0)
      let parts = head.columns([min(named, 340, head.w - toolsWide - 24), -1, toolsWide], gap: 12)
      who(parts[0], 24)
      add(.word(.line), parts[1])
      tools(parts[2])
      tabs(rows[1].inset(20, 0))
    } else {
      let parts = head.columns([-1, toolsWide])
      who(parts[0], 21)
      tools(parts[1])
      let line = rows[1].inset(16, 0)
      if pose.beats {                                // (beside the name there is no room for it)
        add(.word(.line), FaceBox(line.x, line.y, line.w - beatWide, line.h))
        add(.button(.beat), FaceBox(line.right + 8 - beatWide, line.y, beatWide, line.h))
      } else {
        add(.word(.line), line)
      }
      tabs(rows[2].inset(8, 0))
    }
    let from = wide ? 2 : 3, flow = FaceBox(0, rows[from].y, s.w, rows[from].h)
    if let sheet = pose.sheet {
      self.sheet(sheet, FaceBox(0, flow.y, s.w, rows[from + 1].bottom - flow.y))
    } else {
      add(.ground(.square), flow)
      // (whole parts beside each other: one on an iPhone, two or three on an iPad held upright)
      let at = max(1, (w / 320).rounded(.down)), one = w / at
      rolling(.flow, FaceBox(s.left, flow.y, w, flow.h), across: true, stops: FaceStage.allCases.map { min(Double($0.rawValue) * one, (5 - at) * one) }) { me, box in
        for stage in FaceStage.allCases {
          let x = Double(stage.rawValue) * one, page = FaceBox(box.x + x, box.y, one, box.h)
          me.starts[stage] = x
          if at > 1, stage != .sound { me.add(.ground(.edge), FaceBox(page.x, page.y, 1, page.h)) }
          me.rolling(.stage(stage), page, across: false) { me, page in
            let least = me.least(stage), inner = page.inset(16, 10)
            let h = max(least, page.h - 20)
            me.stage(stage, FaceBox(inner.x, inner.y, inner.w, h))
            return h + 20
          }
        }
        return one * 5
      }
      movers(rows[from + 1].inset(8, 0), 62)
    }
    if keys { self.play(rows[from + 2].inset(wide ? 20 : 8, 0), beside: wide) }
  }

  private mutating func low() {
    let s = screen, room = FaceBox(s.left + 10, s.top + 4, s.w - s.left - s.right - 20, s.h - s.top - 4 - max(6, s.bottom))
    let rows = room.rows([44, -1, 72], gap: 4), named = FaceFont.width(pose.name, 19, .bold) + 14 + (pose.mover == nil ? 88 : 0)
    let tabbed = room.w >= 900
    // (in a narrow window the name gives way, and not the buttons)
    let head = rows[0].columns([tabbed ? min(named, 300) : min(named, 300, room.w - toolsWide - 20)] + (tabbed ? [310] : []) + [-1, toolsWide], gap: 10)
    who(head[0], 19)
    if tabbed { tabs(head[1]) }
    if head[head.count - 2].w >= 110 { add(.word(.line), head[head.count - 2]) }     // (or it would be one word above the other)
    tools(head[head.count - 1])
    if let sheet = pose.sheet {
      self.sheet(sheet, FaceBox(room.x, rows[1].y, room.w, rows[2].bottom - rows[1].y))
      return
    }
    add(.ground(.panel), rows[1])
    let widths: [Double] = [410, 520, 430, 500, 560], spare = max(1, room.w / widths.reduce(0, +))
    var stops: [Double] = [0]
    for w in widths.dropLast() { stops.append(stops.last! + w * spare) }
    let last = widths.reduce(0, +) * spare - room.w
    rolling(.flow, rows[1], across: true, stops: stops.map { min($0, max(0, last)) }) { me, box in
      for (i, stage) in FaceStage.allCases.enumerated() {
        me.starts[stage] = stops[i]
        if i > 0 { me.add(.ground(.edge), FaceBox(box.x + stops[i], box.y, 1, box.h)) }
        let page = FaceBox(box.x + stops[i], box.y, widths[i] * spare, box.h)
        // (lower than this nobody can use it: then it scrolls. The list of what moves in the sound does that by itself)
        if stage == .sound || page.h >= FaceLayout.lowest { me.flat(stage, page.inset(12, 4)) } else {
          me.rolling(.stage(stage), page, across: false) { me, page in
            me.flat(stage, FaceBox(page.x + 12, page.y + 4, page.w - 24, FaceLayout.lowest - 8))
            return FaceLayout.lowest
          }
        }
      }
      return widths.reduce(0, +) * spare
    }
    movers(rows[2], 58)
  }

  // MARK: the head

  /// The sound's name, and one before and one after it. While a mover is chosen on a small screen, the name alone.
  private mutating func who(_ box: FaceBox, _ size: Double) {
    let arrows = shape == .whole || pose.mover == nil && box.w >= 132
    let most = box.w - (arrows ? 88 : 0), named = min(most, FaceFont.width(pose.name, size, .bold) + 14 + (pose.changed ? 12 : 0))
    let y = box.midY - 22
    if arrows { add(.button(.before), FaceBox(box.x, y, 44, 44)) }
    add(.button(.name), FaceBox(box.x + (arrows ? 44 : 0), y, named, 44))
    if arrows { add(.button(.after), FaceBox(box.x + 44 + named, y, 44, 44)) }
  }

  private var beatWide: Double { 66 }
  /// The tempo stands among the tools. Not on a narrow screen, and not where "Done" needs the room.
  private var beatHere: Bool { pose.beats && (shape == .whole || shape == .tall && breadth >= 680 || shape == .low && pose.mover == nil && breadth >= 560) }
  private var findHere: Bool { pose.finds && (shape != .low || pose.mover == nil || breadth >= 480) }
  private var breadth: Double { screen.w - screen.left - screen.right }
  private var toolsWide: Double { 90 + (keys ? 0 : 46) + (findHere ? 46 : 0) + (beatHere ? beatWide + 2 : 0) + (pose.mover != nil && shape != .whole ? 74 : 0) }
  /// From the right: again, back, "Show me" where there are no keys, instruments where the app connects them, the tempo, and
  /// "Done" while a mover is chosen.
  private mutating func tools(_ box: FaceBox) {
    let y = box.midY - 22
    var x = box.right - 44
    for b in [FaceButton.redo, .undo] + (keys ? [] : [.show]) + (findHere ? [.find] : []) {
      add(.button(b), FaceBox(x, y, 44, 44))
      x -= 46
    }
    if beatHere {
      add(.button(.beat), FaceBox(x + 44 - beatWide, y, beatWide, 44))
      x -= beatWide + 2
    }
    if pose.mover != nil, shape != .whole { add(.button(.done), FaceBox(x + 44 - 68, y, 68, 44)) }
  }

  private mutating func tabs(_ box: FaceBox) {
    for (stage, b) in zip(FaceStage.allCases, box.columns(FaceStage.allCases.map { -FaceFont.width($0.tab, 14, .semibold) - 20 })) { add(.tab(stage), b) }
  }

  // MARK: the parts of the sound

  /// The least height a part can be used at, lying flat.
  private static let lowest = 160.0
  /// And one below the other.
  private func least(_ stage: FaceStage) -> Double {
    switch stage {
    case .sound: return 36 + 160 + ownHeight + 24 + routesHeight + 24
    case .waves: return 36 + 2 * 124 + 88 + 18
    case .filter: return 36 + 120 + 44 + 88 + 18
    case .note: return 36 + 120 + 92 + (pose.mover == nil ? 44 : 176) + 18
    case .effects: return 36 + 48 + 30 + 92 + 132 + 16
    }
  }

  private mutating func stage(_ stage: FaceStage, _ box: FaceBox) {
    if stage == .sound {
      side(box)
      return
    }
    switch stage {
    case .waves:
      let r = box.rows([36, -1, -1, 88], gap: 6)
      add(.head(stage), r[0])
      oscillator("osc1", r[1])
      oscillator("osc2", r[2])
      faders(["sub.level", "noise.level"], r[3])
    case .filter:
      let r = box.rows([36, -1, 44, 88], gap: 6)
      add(.head(stage), r[0])
      add(.picture(.filter1), r[1])
      picks("filter1.type", r[2])
      faders(["filter1.resonance", "filter1.drive"], r[3])
    case .note:
      // (what only a mover moves is there once one is chosen, in the room of the curve, which no mover moves: so the curve is
      // large when it can be dragged, and nothing under it goes anywhere)
      let r = box.rows([36, -1, 92, 44], gap: 6), only = pose.mover == nil ? 0 : 3 * 44.0, c = r[1].rows([-1, only])
      add(.head(stage), r[0])
      add(.picture(.amp), c[0])
      if only > 0 { targets(c[1]) }
      after(r[2])
      add(.fader(FaceTable.at("amp.strike"), own: false), r[3])
    default:
      let r = box.rows([36, 48, -1], gap: 6), e = r[2].rows([30, -1, 132], gap: 2)
      add(.head(stage), r[0])
      row(r[1])
      add(.effect(pose.effect), e[0])
      add(.picture(FacePicture(rawValue: pose.effect)!), e[1])
      for (key, b) in zip(FaceTable.first[pose.effect]!, e[2].rows([-1, -1, -1])) { turn(key, b) }
    }
  }

  /// The same, lying flat.
  private mutating func flat(_ stage: FaceStage, _ box: FaceBox) {
    let r = box.rows([30, -1], gap: 2), b = r[1]
    if stage != .sound, stage != .effects { add(.head(stage), r[0]) }
    switch stage {
    case .sound:
      add(.word(.side), r[0])
      let c = b.columns([-1, 230], gap: 10)
      add(.sound, c[0])
      let all = FaceBox(c[1].x, box.y, c[1].w, box.h)
      rolling(.routes, all, across: false) { me, at in me.own(at) }
    case .waves:
      let c = b.columns([-1, -1, -1], gap: 14)
      oscillator("osc1", c[0])
      oscillator("osc2", c[1])
      faders(["sub.level", "noise.level"], middle(c[2], 88))
    case .filter:
      let c = b.columns([-1, 150], gap: 14), left = c[0].rows([-1, 44], gap: 2)
      add(.picture(.filter1), left[0])
      picks("filter1.type", left[1])
      faders(["filter1.resonance", "filter1.drive"], middle(c[1], 88))
    case .note:
      let c = b.columns([-1, 150, 150], gap: 14)
      add(.picture(.amp), c[0])
      after(middle(c[1], 92))
      note(middle(c[2], min(c[2].h, 176)))
    case .effects:
      let head = r[0].columns([150, -1], gap: 14), c = b.columns([-1, 320], gap: 14)
      add(.head(stage), head[0])
      row(head[1])
      add(.picture(FacePicture(rawValue: pose.effect)!), c[0])
      let four = middle(c[1], 108).rows([-1, -1]).flatMap { $0.columns([-1, -1], gap: 14) }
      add(.effect(pose.effect), four[0])
      for (key, b) in zip(FaceTable.first[pose.effect]!, four.dropFirst()) { turn(key, b) }
    }
  }
  private func middle(_ b: FaceBox, _ h: Double) -> FaceBox { FaceBox(b.x, b.y + max(0, b.h - h) / 2, b.w, min(b.h, h)) }

  private mutating func oscillator(_ o: String, _ box: FaceBox) {
    let r = box.rows([-1, 44], gap: 2), top = r[0].columns([-1, 44], gap: 6)
    let copies = FacePicture.copies(o), high = top[1]
    // (its copies: under the pitch, or beside it where that is too low; where there is no room at all, More has them)
    if high.h >= 110 {
      let c = high.rows([-1, 44], gap: 4)
      form(o, top[0])
      add(.semis(FaceTable.at(o + ".semis")), c[0])
      add(.picture(copies), c[1])
    } else {
      let c = top[0].columns([-1, 44], gap: 6), room = c[0].w >= 80 && high.h >= 44
      form(o, room ? c[0] : top[0])
      if room { add(.picture(copies), FaceBox(c[1].x, high.midY - min(high.h, 72) / 2, 44, min(high.h, 72))) }
      add(.semis(FaceTable.at(o + ".semis")), high)
    }
    picks(o + ".shape", r[1])
  }
  /// A wave's picture. One of the person's own has its name above it: that picks another. While there is none, all of it asks
  /// for one.
  private mutating func form(_ o: String, _ box: FaceBox) {
    let n = FaceTable.oscillator(o), picture = FaceItem.picture(FacePicture(rawValue: o)!)
    switch pose.files[n] {
    case .no: add(picture, box)
    case .asked: add(.file(n), box)
    case .there:
      let r = box.rows([box.h < 104 ? 28 : 32, -1], gap: 4)
      add(.file(n), r[0])
      add(picture, r[1])
    }
  }
  private mutating func faders(_ keys: [String], _ box: FaceBox) {
    for (key, b) in zip(keys, box.rows(keys.map { _ in -1 })) { add(.fader(FaceTable.at(key), own: false), b) }
  }
  /// How one note comes after another: many at once, one at a time, or tied; and how long it glides there.
  private mutating func after(_ box: FaceBox) {
    let r = box.rows([44, 44], gap: 4)
    picks("play.notes", r[0])
    add(.fader(FaceTable.at("play.glide"), own: false), r[1])
  }
  private mutating func note(_ box: FaceBox) {
    let r = box.rows([-1, -3])
    add(.fader(FaceTable.at("amp.strike"), own: false), r[0])
    targets(r[1])
  }
  /// Of a whole note, what has no setting: a mover moves it.
  private mutating func targets(_ box: FaceBox) {
    for (key, b) in zip(["voice.pitch", "voice.level", "voice.pan"], box.rows([-1, -1, -1])) { add(.only(key), b) }
  }
  /// The row of effects. (In the narrowest window it goes a little over the part's edges: no tile is under 29.)
  private mutating func row(_ box: FaceBox) {
    let one = max(29, box.w / Double(pose.row.count)), x = box.midX - one * Double(pose.row.count) / 2
    for (i, key) in pose.row.enumerated() { add(.link(key), FaceBox(x + Double(i) * one, box.y, one, box.h)) }
  }
  private mutating func turn(_ key: String, _ box: FaceBox) {
    let i = FaceTable.at(key)
    if FaceTable.params[i].kind == .choice { picks(key, middle(box, 44)) } else { add(.fader(i, own: false), box) }
  }
  private mutating func picks(_ key: String, _ box: FaceBox, most: Double = .infinity) {
    let i = FaceTable.at(key), n = FaceTable.params[i].choices.count, w = min(most, box.w / Double(n))
    guard w >= 36 || n < 9 else {                    // (more than there is room for)
      let c = box.columns([40, -1, 40])
      add(.step(i, up: false), c[0])
      add(.wave(i), c[1])
      add(.step(i, up: true), c[2])
      return
    }
    for c in 0..<n { add(.pick(i, c), FaceBox(box.x + Double(c) * w, box.y, w, box.h)) }
  }

  // MARK: the sound itself, or the mover that is chosen

  /// What a mover has of its own to set here.
  private var ownHeight: Double {
    guard let m = pose.mover else { return 0 }
    if m.isLFO { return 144 }
    return m.key == "env2" ? 146 : m.key == "amp" ? 62 : 0
  }
  private var routeHeight: Double { pose.mover != nil ? 72 : shape == .tall ? 36 : 29 }
  private var routesHeight: Double { routeHeight * Double(pose.routes.count) }

  private mutating func side(_ box: FaceBox) {
    let head = box.top(36)
    if shape == .whole, pose.mover != nil {
      add(.button(.done), FaceBox(head.right - 68, head.midY - 22, 68, 44))
      add(.word(.side), FaceBox(head.x, head.y, head.w - 76, head.h))
    } else {
      add(.word(.side), head)
    }
    let own = ownHeight, left = box.h - 36 - own - 20 - 16
    // (where the list does not fit, half a line shows that it goes on)
    var list = routesHeight
    if list > left - 150 { list = max(1, ((left - 150) / routeHeight - 0.5).rounded(.down) + 0.5) * routeHeight }
    let picture = FaceBox(box.x, head.bottom + 4, box.w, max(60, left - list))
    add(.sound, picture)
    let below = FaceBox(box.x, picture.bottom + 4, box.w, own + 20 + list)
    if list < routesHeight {
      let y = settings(FaceBox(below.x, below.y, below.w, own))
      add(.word(.routes), FaceBox(below.x, y, below.w, 20))
      rolling(.routes, FaceBox(below.x, y + 20, below.w, list), across: false) { me, at in me.list(at) }
    } else {
      _ = self.own(below)
    }
  }

  /// All that stands below the picture (or beside it). -> its height
  private mutating func own(_ box: FaceBox) -> Double {
    let y = settings(box)
    add(.word(.routes), FaceBox(box.x, y, box.w, 20))
    return y + 20 + list(FaceBox(box.x, y + 20, box.w, 0)) - box.y
  }

  /// -> where it ends
  private mutating func settings(_ box: FaceBox) -> Double {
    guard let m = pose.mover, ownHeight > 0 else { return box.y }
    let more = FaceFont.width("More", 14, .semibold) + 28
    if m.isLFO {
      picks(m.key + ".shape", FaceBox(box.x, box.y, box.w, 44))
      let pace = FaceBox(box.x, box.y + 46, box.w, 44).columns([-1, 44], gap: 8)
      add(.fader(FaceTable.at(m.key + (pose.timed ? ".note" : ".rate")), own: true), pace[0])
      add(.button(.time), pace[1])
      let last = FaceBox(box.x, box.y + 94, box.w, 44).columns([-1, more], gap: 4)
      add(.opens(FaceTable.at(m.key + ".start")), last[0])
      add(.button(.more), last[1])
    } else if m.key == "env2" {
      add(.picture(.env2), FaceBox(box.x, box.y, box.w, 94))
      add(.button(.more), FaceBox(box.x, box.y + 98, more, 44))
    } else {
      add(.word(.follows), FaceBox(box.x, box.y, box.w, 58))
    }
    return box.y + ownHeight
  }

  private mutating func list(_ box: FaceBox) -> Double {
    for (n, place) in pose.routes.enumerated() {
      let y = box.y + Double(n) * routeHeight
      if pose.mover == nil {
        add(.route(place), FaceBox(box.x, y, box.w, routeHeight))
      } else {
        add(.route(place), FaceBox(box.x, y, box.w - 44, 34))
        add(.drop(place), FaceBox(box.right - 44, y, 44, 34))
        add(.by(place), FaceBox(box.x, y + 34, box.w, 32))
      }
    }
    return routesHeight
  }

  // MARK: the movers and the keys

  private mutating func movers(_ box: FaceBox, _ least: Double) {
    let all = FaceMover.all, gap = 4.0, after = 12.0
    let wide = all.map { max(least, FaceFont.width($0.name, 13, .semibold) + 10) }
    let needed = wide.reduce(0, +) + gap * Double(all.count - 1) + after * Double(FaceMover.ends.count)
    let more = max(0, box.w - needed) / Double(all.count)
    rolling(.movers, box, across: true) { me, at in
      var x = at.x
      for i in all.indices {
        me.add(.mover(i), FaceBox(x, at.y, wide[i] + more, at.h))
        x += wide[i] + more + gap + (FaceMover.ends.contains(i) ? after : 0)
      }
      return max(needed, box.w)
    }
  }

  private mutating func play(_ box: FaceBox, beside: Bool) {
    if beside {
      let c = box.columns([112, -1], gap: 12), r = c[0].rows([-1, -1, -1], gap: 4), two = r[2].columns([-1, -1], gap: 4)
      for (b, at) in zip([FaceButton.show, .hold, .down, .up], [r[0], r[1], two[0], two[1]]) { add(.button(b), at) }
      add(.keys, c[1])
    } else {
      let r = box.rows([40, -1], gap: 6)
      for (b, at) in zip([FaceButton.show, .hold, .down, .up], r[0].columns([-1, -1, 48, 48], gap: 4)) { add(.button(b), at) }
      add(.keys, r[1])
    }
  }

  // MARK: a sheet: everything a part has, each with a sentence

  private mutating func sheet(_ sheet: FaceSheet, _ box: FaceBox) {
    add(.ground(shape == .tall ? .square : .panel), box)
    let inner = FaceBox(box.x + max(18, screen.left), box.y + 10, box.w - 2 * max(18, screen.left), box.h - 10), head = inner.top(44)
    let close = FaceFont.width("Close", 14, .semibold) + 32
    add(.word(.title), FaceBox(head.x, head.y, head.w - close - 12, 44))
    add(.button(.close), FaceBox(head.right - close, head.y, close, 44))
    let body = FaceBox(inner.x, head.bottom + 6, inner.w, inner.bottom - head.bottom - 6)
    var settings = body
    if let picture = sheet.picture, body.w >= 640 {    // (the picture stays, the settings scroll beside it)
      let c = body.columns([-1, -1], gap: 28)
      add(.picture(picture), FaceBox(c[0].x, c[0].y + 4, c[0].w, c[0].h - 20))
      settings = c[1]
    }
    rolling(.sheet, settings, across: false) { me, at in
      var y = at.y + 4
      if let picture = sheet.picture, body.w < 640 {
        me.add(.picture(picture), FaceBox(at.x, y, at.w, 180))
        y += 192
      }
      let one = sheet.groups.count == 1
      let columns = max(1, ((at.w + 28) / (one ? 238 : 258)).rounded(.down)), across = min(columns, one ? 9 : Double(sheet.groups.count))
      let wide = (at.w - 28 * (across - 1)) / across
      // (each where the page is shortest: parts of a sheet with several, settings of one with one)
      var ends = [Double](repeating: y, count: Int(across))
      func next() -> Int { one ? ends.indices.min { ends[$0] < ends[$1] - 0.5 }! : ends.indices.min { ends[$0] < ends[$1] }! }
      for group in sheet.groups {
        var c = next()
        if !one {
          me.add(.word(.heading(group)), FaceBox(at.x + Double(c) * (wide + 28), ends[c], wide, 24))
          ends[c] += 26
        }
        for p in FaceTable.groups(group) where p.ownKey != "place" {        // (that is set in the row)
          if one { c = next() }
          ends[c] += me.setting(p, FaceBox(at.x + Double(c) * (wide + 28), ends[c], wide, 0)) + 8
        }
        if !one { ends[c] += 12 }
      }
      return ends.max()! + 12 - at.y
    }
  }

  /// -> its height
  private mutating func setting(_ p: SynthParam, _ box: FaceBox) -> Double {
    var y = box.y
    if p.kind == .choice, p.choices.allSatisfy({ FaceArt.icon($0) != nil }) {
      add(.word(.label(p.index)), FaceBox(box.x, y, box.w, 22))
      y += 22
      picks(p.key, FaceBox(box.x, y, box.w, 44), most: 56)
      y += 46
      if let n = FaceTable.shapes.firstIndex(of: p.index), pose.files[n] != .no {
        add(.file(n), FaceBox(box.x, y, box.w, 44))
        y += 46
      }
    } else {
      add(p.kind == .choice ? .opens(p.index) : .fader(p.index, own: false), FaceBox(box.x, y, box.w, 44))
      y += p.kind == .choice ? 48 : 45
    }
    let h = FaceFont.line(13) * Double(FaceFont.wrapped(FaceWords.help(p.index), 13, .medium, in: box.w - 2).count)
    add(.word(.help(p.index)), FaceBox(box.x, y, box.w, h))
    return y + h - box.y
  }

  // MARK: a card

  private mutating func card(_ card: FaceCard) {
    over = true
    let s = screen, all = FaceBox(s.left + 12, s.top + 6, s.w - s.left - s.right - 24, s.h - s.top - s.bottom - 12), under = (box(.button(.name))?.bottom ?? all.y) + 2
    func inside(_ x: Double, _ y: Double, _ w: Double, _ h: Double) -> FaceBox {
      FaceBox(bounded(x, all.x, max(all.x, all.right - w)), bounded(y, all.y, max(all.y, all.bottom - h)), w, h)
    }
    switch card {
    case .sounds:
      let small = shape == .low, narrow = shape == .tall && all.w < 440
      let across = small ? 6 : narrow ? 2 : pose.yours > 6 && all.w > 720 ? 5 : 3, one = small ? 104 : narrow ? (all.w - 24 - 6) / 2 : 132, tall = small ? 112.0 : 142
      let yours = pose.yours, title = yours > 0 ? 30.0 : 0
      func rows(_ n: Int) -> Double { Double((n + across - 1) / across) * (tall + 6) }
      let long = (yours > 0 ? title + rows(yours) + title : 0) + rows(pose.ours) - 6, room = all.bottom - under
      let at = inside(s.left + 16, under, one * Double(across) + 6 * Double(across - 1) + 24, min(12 + 44 + 8 + long + 12, room > 300 ? room : all.h))
      add(.ground(.card), at)
      let head = FaceBox(at.x + 12, at.y + 12, at.w - 24, 44), keep = FaceFont.width("Keep this sound", 14, .semibold) + 32
      add(.button(.keep), FaceBox(head.x, head.y, keep, 44))
      if pose.own { add(.button(.remove), FaceBox(head.right - 90, head.y, 90, 44)) }
      rolling(.sounds, FaceBox(head.x, head.bottom + 8, head.w, at.bottom - 12 - head.bottom - 8), across: false) { me, b in
        var y = b.y
        func tiles(_ range: Range<Int>) {
          for (n, i) in range.enumerated() { me.add(.offer(i), FaceBox(b.x + Double(n % across) * (one + 6), y + Double(n / across) * (tall + 6), one, tall)) }
          y += rows(range.count)
        }
        if yours > 0 {
          me.add(.word(.yours), FaceBox(b.x + 4, y, b.w - 8, title - 4))
          y += title
          tiles(0..<yours)
          me.add(.word(.ours), FaceBox(b.x + 4, y, b.w - 8, title - 4))
          y += title
        }
        tiles(yours..<yours + me.pose.ours)
        return y - 6 - b.y
      }
    case .naming:
      let w = min(all.w, 452), at = inside(s.w / 2 - w / 2, under + 4, w, 106)
      add(.ground(.exact), at)
      let r = at.inset(12, 10).rows([26, 44], gap: 8), parts = r[1].columns([-1, 104], gap: 10)
      add(.word(.exact), FaceBox(r[0].x + 4, r[0].y, r[0].w - 8, 26))
      add(.field, FaceBox(parts[0].x + 4, parts[0].y, parts[0].w - 4, 44))
      add(.button(.set), parts[1])
    case .tempo:
      // (below what opened it, and below the line at the top: that says what the taps have made)
      let w = min(all.w, 452), o = box(.button(.beat)), at = inside((o?.midX ?? s.w / 2) - w / 2, (o?.bottom ?? under) + 4, w, min(246, all.h))
      add(.ground(.exact), at)
      let r = at.inset(12, 10).rows([26, 44, -1, 44], gap: 9), parts = r[1].columns([44, -1, 44, 62], gap: 6)
      add(.word(.exact), FaceBox(r[0].x + 4, r[0].y, r[0].w * 0.62, 26))
      add(.word(.range), FaceBox(r[0].x + r[0].w * 0.62, r[0].y, r[0].w * 0.38 - 4, 26))
      add(.button(.less), parts[0])
      add(.field, FaceBox(parts[1].x + 4, parts[1].y, parts[1].w - 8, 44))
      add(.button(.greater), parts[2])
      add(.button(.set), parts[3])
      add(.button(.tap), r[2])
      let last = r[3].columns([-1, -1], gap: 6)
      add(.button(.start), last[0])
      add(.button(.steady), last[1])
    case .choices(let i): offers(FaceTable.params[i].choices, by: box(.opens(i)) ?? box(.wave(i)) ?? box(.fader(i, own: true)))
    case .by(let place): offers(FaceLayout.partners(pose.mover).map { $0.map { "as much as \(FaceWords.short($0))" } ?? "always" }, by: box(.by(place)))
    case .exact:
      let narrow = all.w < 452, w = narrow ? all.w : 452, at = inside(s.w / 2 - w / 2, under + 4, w, narrow ? 156 : 106)
      add(.ground(.exact), at)
      let inner = at.inset(12, 10), r = inner.rows([26, 44] + (narrow ? [44] : []), gap: 8)
      add(.word(.exact), FaceBox(r[0].x + 4, r[0].y, r[0].w * 0.55, 26))
      add(.word(.range), FaceBox(r[0].x + r[0].w * 0.55, r[0].y, r[0].w * 0.45 - 4, 26))
      let parts = r[1].columns(narrow ? [44, -1, 44] : [44, -1, 44, 106, 62], gap: 6)
      add(.button(.less), parts[0])
      add(.field, FaceBox(parts[1].x + 4, parts[1].y, parts[1].w - 40, 44))
      add(.word(.unit), FaceBox(parts[1].right - 34, parts[1].y, 32, 44))
      add(.button(.greater), parts[2])
      let last = narrow ? r[2].columns([-1, -1], gap: 6) : [parts[3], parts[4]]
      add(.button(.start), last[0])
      add(.button(.set), last[1])
    }

    func offers(_ names: [String], by opener: FaceBox?) {
      let o = opener ?? FaceBox(all.midX, all.midY, 0, 0), most = bounded(((all.h - 16) / 44).rounded(.down), 1, 8)
      let across = (Double(names.count) / most).rounded(.up), down = (Double(names.count) / across).rounded(.up)
      let one = min((all.w - 16) / across, max(130, names.map { FaceFont.width($0, 15, .semibold) }.max()! + 32))
      let at = inside(o.right - one * across - 16, o.midY - down * 22 - 8, one * across + 16, down * 44 + 16)
      add(.ground(.card), at)
      for i in names.indices {
        add(.offer(i), FaceBox(at.x + 8 + (Double(i) / down).rounded(.down) * one, at.y + 8 + Double(i % Int(down)) * 44, one, 44))
      }
    }
  }

  /// Whom a mover can be made to wait for, nobody first.
  static func partners(_ mover: FaceMover?) -> [FaceMover?] { [nil] + FaceMover.all.filter { $0.key != mover?.key }.map(Optional.some) }
}
