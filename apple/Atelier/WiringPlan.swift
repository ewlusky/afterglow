// ATELIER for the iPad – the wiring page with nothing of a screen in it: the song laid out as a table of things, a hand
// on it, the one line that says what a link means, what there is to draw, and what goes back into the song.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
//
// The rules are Wiring.swift's, the movement WiringMoves.swift's (`Tabletop`), and how a song becomes a table and a
// table a song WiringSong.swift's. This file holds the three together for a page: it hands the touches on, keeps the
// line, and says when the song has to be written. The page draws `shapes`, `strands` and `gaps`, all in its own points.
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/WiringPlanTests.swift).

import Foundation

struct WiringPlan: Equatable {
  typealias Point = Tabletop.Point
  typealias Rect = Tabletop.Rect

  /// The one line of the page: what to do now, what a fiber would mean, what a link meant, or why not.
  struct Line: Equatable {
    enum Mood: Equatable { case plain, yes, no }
    var text: String
    var mood = Mood.plain
  }

  /// A thing as the page draws it, in the screen's points.
  struct Shape: Equatable {
    let id: String
    let kind: Wiring.Kind
    let name: String
    let frame: Rect
    /// The player it is, or is played by (its colour): 0 ... 3; nil: nobody's yet, or everybody's (Out and its row).
    let player: Int?
    /// It is heard, or works on something that is.
    let lit: Bool
    /// A finger has it.
    let held: Bool
  }

  /// A fiber as the page draws it, in the screen's points.
  struct Strand: Equatable {
    /// The fiber's id; one in a hand or on its way back has none of the rules': "loose" and a number.
    let id: String
    /// What it does; nil: it is in a hand, or on its way back into its corner.
    let does: Wiring.Does?
    let points: [Point]
    /// How far the light has run down a new one (0 ... 1), where its head is, and the pulse as it arrives (1 down to 0).
    let lit: Double
    let head: Point
    let pulse: Double
    /// The player whose colour it has; nil: nobody's.
    let player: Int?
    /// It was tapped: one more tap pulls it out.
    let picked: Bool
    /// In a hand, over a thing: the rules would take it (true) or not (false). nil: over nothing, or in no hand.
    let would: Bool?
    /// On its way back though it was not refused: an effect snapped on to a row and needs no fiber.
    let done: Bool
  }

  static let rest = "Pull a fiber from the corner of one thing to another."

  private(set) var wiring: Wiring
  private(set) var top: Tabletop
  /// The instrument at each player; nil: nobody sits there, and that player is not on the table.
  let seats: [Wiring.Def?]
  private(set) var line = Line(text: WiringPlan.rest)
  /// The fiber that was tapped: one more tap pulls it out.
  private(set) var picked: String? = nil
  /// The table may be another than the song: `write` it.
  private(set) var changed = false
  /// The song's effects as they were when the page was opened, and the highest tag an effect got here: a new effect
  /// gets a tag that none has and none had while the page was open, so that it never comes with the knobs of one that
  /// was put away.
  private let chains: EffectChains
  private var tagged = 0
  /// The line says what the fiber in a hand is over: when the hand is gone it says what to do again.
  private var hovering = false

  /// A saved song on the table. `seats`: the instrument at each player (nil: nobody sits there). `says`: what a sound or
  /// an effect is, by its word. `surface`: how much of the page the table has, so that new things are put where they
  /// are seen. `layout`: where things lay when the page was last open; with none, all of the table is seen.
  init(song: SongBody, seats: [Wiring.Def?], says: (String) -> Wiring.Def, surface: Tabletop.Size, layout: Tabletop.Layout? = nil) {
    self.seats = seats
    chains = song.chains
    wiring = Wiring(song: song, seats: seats, says: says)
    top = Tabletop()
    if surface.w.isFinite && surface.h.isFinite && surface.w > 0 && surface.h > 0 { top.feel.surface = Rect(x: 0, y: 0, w: surface.w, h: surface.h) }
    top.sync(with: wiring)
    if let layout = layout { top.place(layout) }
    top.settle()
    if layout == nil { seeAll(in: surface) }
  }

  /// The table is seen so that everything on it is on a page of that size, with a little room round it: no bigger
  /// than it is, as big as the page takes, and moved no further than it must be. What is all there already stays as it
  /// is. (When the page opens with nothing kept of where things lay, and for a button: a table that can be moved and
  /// made small can be lost.)
  mutating func seeAll(in surface: Tabletop.Size, room: Double = 20) {
    let frames = wiring.order.compactMap { top.frame(of: $0) }
    // (a room that is no number is not less than anything, and a page without an end is no page)
    guard let first = frames.first, surface.w.isFinite, surface.h.isFinite, surface.w > 2 * room, surface.h > 2 * room else { return }
    let x = frames.reduce(first.x) { min($0, $1.x) }, y = frames.reduce(first.y) { min($0, $1.y) }
    let w = frames.reduce(first.maxX) { max($0, $1.maxX) } - x, h = frames.reduce(first.maxY) { max($0, $1.maxY) } - y
    guard w > 0, h > 0 else { return }
    let fits = min(1, (surface.w - 2 * room) / w, (surface.h - 2 * room) / h)
    if fits < top.camera.zoom { top.zoom(by: fits / top.camera.zoom, about: Point(x: surface.w / 2, y: surface.h / 2)) }
    let all = onPage(Rect(x: x, y: y, w: w, h: h))
    // (a table that is too big even at its smallest is seen from its top left corner)
    func back(_ from: Double, _ to: Double, _ size: Double) -> Double {
      let near = 1e-6
      if from < room - near || to - from > size - 2 * room + near { return room - from }
      return to > size - room + near ? size - room - to : 0
    }
    top.pan(by: Point(x: back(all.x, all.maxX, surface.w), y: back(all.y, all.maxY, surface.h)))
  }

  // MARK: the hand

  /// A finger comes down at a place of the page.
  @discardableResult
  mutating func down(_ finger: Int, at: Point, time: Double) -> Tabletop.Grab {
    let grab = top.down(finger, at: at, time: time, wiring: wiring)
    // (a fiber that was tapped is pulled out by the very next touch only: anything else the hand does lets it be)
    if let was = picked, grab != .fiber(was) {
      picked = nil
      say(Line(text: WiringPlan.rest))
    }
    hover()
    return grab
  }
  /// It moves.
  @discardableResult
  mutating func moved(_ finger: Int, at: Point, time: Double) -> [Tabletop.Event] {
    take(top.moved(finger, at: at, time: time, wiring: &wiring))
  }
  /// It goes up: a fiber over a thing is linked if the rules say so, an effect over a place in a row is set down there,
  /// and a fiber that was tapped for the second time is pulled out.
  @discardableResult
  mutating func up(_ finger: Int, at: Point, time: Double) -> [Tabletop.Event] {
    take(top.up(finger, at: at, time: time, wiring: &wiring))
  }
  /// The touch was taken away: nothing is linked or set down.
  mutating func cancel(_ finger: Int) {
    top.cancel(finger)
    hover()
  }
  /// So much time went by (from one picture to the next, as the screen counts it).
  @discardableResult
  mutating func pass(_ seconds: Double) -> [Tabletop.Event] {
    take(top.pass(seconds, wiring: &wiring))
  }

  /// A sound or an effect from the list is dropped at a place of the page, and stands there: its id on the table. An
  /// effect comes with a tag no effect of the song or of the table has, so that it is the same one when the song is
  /// opened again. nil: it is nothing that can be dropped.
  @discardableResult
  mutating func drop(_ def: Wiring.Def, at: Point) -> String? {
    guard def.kind == .sound || def.kind == .effect, at.real else { return nil }
    var type = def.type
    if def.kind == .effect {
      // (every effect on the table is one of the song's as it was opened, or got its tag here)
      type = chains.fresh(Wiring.effect(of: def.type).sound, besides: [tagged])
      tagged = Wiring.effect(of: type).tag ?? tagged
    }
    let id = wiring.add(Wiring.Def(kind: def.kind, type: type, name: def.name, gives: def.gives, family: def.family))
    top.add(thing: id, at: at)
    top.sync(with: wiring)
    picked = nil
    say(Line(text: name(id) + " is on the table. Pull a fiber from one of its corners."))
    return id
  }

  /// A sound or an effect is put away, with its fibers. An instrument and Out stay: false.
  @discardableResult
  mutating func putAway(_ id: String) -> Bool {
    guard let thing = wiring.things[id], thing.kind == .sound || thing.kind == .effect else { return false }
    wiring.remove(id)
    top.sync(with: wiring)
    picked = nil
    changed = true
    say(Line(text: thing.name + " is put away."))
    return true
  }

  /// What the hand did, in the line, and whether the song has to be written.
  private mutating func take(_ events: [Tabletop.Event]) -> [Tabletop.Event] {
    for e in events {
      switch e {
      case .linked(_, _, let yes, _):
        picked = nil
        changed = true
        say(Line(text: yes.say + ".", mood: .yes))
      case .refused(_, _, let no):
        say(Line(text: no.why, mood: .no))
      case .snapped(let effect, _, _):
        picked = nil
        changed = true
        say(Line(text: name(effect) + " stands " + place(of: effect) + " in its row.", mood: .yes))
      case .lifted(let effect, _):
        picked = nil
        changed = true
        say(Line(text: name(effect) + " is out of its row. Set it down where it should stand."))
      case .tapped(.fiber(let id)):
        if picked == id {
          wiring.cut(id)
          top.sync(with: wiring)
          picked = nil
          changed = true
          say(Line(text: "The fiber is pulled out."))
        } else if let words = words(of: id) {
          picked = id
          say(Line(text: words + " Tap the fiber again to pull it out."))
        }
      case .letGo, .tapped, .putDown, .arrived:
        // (a fiber let go over nothing: the line says what to do again by itself, as the hand is gone)
        break
      }
    }
    hover()
    return events
  }

  private mutating func say(_ new: Line) {
    line = new
    hovering = false
  }

  /// While a fiber is in a hand the line says what it is over: what the rules would make of it, or why not. When the
  /// hand is gone and nothing else was said, it says what to do again.
  private mutating func hover() {
    guard let pulled = top.pulled else {
      if hovering { say(Line(text: WiringPlan.rest)) }
      return
    }
    hovering = true
    switch pulled.verdict {
    case .means(let yes)?: line = Line(text: yes.say + ".", mood: .yes)
    case .refused(let no)?: line = Line(text: no.why, mood: .no)
    case nil: line = Line(text: "Set it on another thing.")
    }
  }

  private func name(_ id: String) -> String { wiring.things[id]?.name ?? "" }

  /// Where an effect stands in its row: "first", "last", or after the one before it.
  private func place(of effect: String) -> String {
    guard let r = wiring.row(of: effect), let i = r.effects.firstIndex(of: effect), r.effects.count > 1 else { return "alone" }
    return i == 0 ? "first" : i == r.effects.count - 1 ? "last" : "after " + name(r.effects[i - 1])
  }

  /// What a fiber does, in a sentence; nil: there is none of that id.
  func words(of fiber: String) -> String? {
    guard let f = wiring.fibers().first(where: { $0.id == fiber }) else { return nil }
    let a = name(f.a), b = name(f.b)
    switch f.kind {
    case .plays: return (f.instrument.map(name) ?? a) + " plays " + b + "."
    case .through: return a + " goes through " + b + "."
    case .everything: return (f.a == Wiring.out ? b : a) + " works on everything."
    case .steers: return a + " steers " + b + "."
    case .gives: return a + " moves " + b + "."
    case .joins, .waits: return a + " and " + b + " wait: nobody plays them yet."
    }
  }

  // MARK: the song

  /// The table into the song (`Wiring.write`): the rows that changed, and without the cables whose fiber was pulled
  /// out. What comes back is what the stage has to be asked (who plays what); nil, and nothing is changed: the table
  /// does not fit a song.
  mutating func write(into body: inout SongBody) -> Wiring.Song.Asked? {
    guard let asked = wiring.write(into: &body, seats: seats) else { return nil }
    changed = false
    return asked
  }

  /// Where everything lies, to open the page again as it was left.
  var layout: Tabletop.Layout { top.layout }

  // MARK: what there is to draw

  /// How many points of the page one unit of the table is: what is drawn on a thing grows and shrinks with it.
  var zoom: Double { top.camera.zoom }

  private func onPage(_ r: Rect) -> Rect {
    let at = top.toScreen(Point(x: r.x, y: r.y))
    return Rect(x: at.x, y: at.y, w: r.w * zoom, h: r.h * zoom)
  }

  /// The player a thing is or belongs to; nil: nobody's.
  private func player(of id: String, _ d: Wiring.Meaning) -> Int? {
    guard let thing = wiring.things[id] else { return nil }
    func seat(_ instrument: String?) -> Int? {
      guard let type = instrument.flatMap({ wiring.things[$0]?.type }) else { return nil }
      return seats.firstIndex { $0?.type == type }
    }
    switch thing.kind {
    case .instrument: return seat(id)
    case .sound: return seat(d.plays.first { $0.sound == id }?.instrument)
    case .effect: return seat(wiring.row(of: id).flatMap { d.owner[$0.id] })
    case .out: return nil
    }
  }

  /// Every thing on the table, as it came.
  var shapes: [Shape] {
    let d = wiring.read(), lit = wiring.sounding()
    return wiring.order.compactMap { id in
      guard let thing = wiring.things[id], let frame = top.frame(of: id) else { return nil }
      return Shape(id: id, kind: thing.kind, name: thing.name, frame: onPage(frame), player: player(of: id, d), lit: lit.contains(id), held: top.body(of: id)?.held ?? false)
    }
  }

  /// Every fiber: those between two things, and those in a hand or on their way back.
  var strands: [Strand] {
    let d = wiring.read()
    var all: [Strand] = top.ropes.map { r in
      Strand(id: r.id, does: r.kind, points: r.points.map(top.toScreen), lit: r.lit, head: top.toScreen(r.head), pulse: r.pulse,
             player: player(of: r.a, d) ?? player(of: r.b, d), picked: picked == r.id, would: nil, done: false)
    }
    for l in top.loose {
      let points = l.points.map(top.toScreen)
      all.append(Strand(id: "loose\(l.id)", does: nil, points: points, lit: 0, head: points.first ?? Point(), pulse: 0,
                        player: player(of: l.from, d), picked: false, would: l.verdict?.ok, done: l.done))
    }
    return all
  }

  /// Where the effects in a hand would be set down: the row is open there.
  var gaps: [Rect] { top.slots.map { onPage($0.frame) } }
}
