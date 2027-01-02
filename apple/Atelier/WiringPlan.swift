// ATELIER for the iPad – the wiring page with nothing of a screen in it: the song laid out as a table of things, a hand
// on it, the one line that says what a link means, what there is to draw, and what goes back into the song.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
//
// The rules are Wiring.swift's, the movement WiringMoves.swift's (`Tabletop`), and how a song becomes a table and a
// table a song WiringSong.swift's. This file holds the three together for a page: it hands the touches on, keeps the
// line, and says when the song has to be written. The page draws `shapes`, `strands` and `gaps`, all in its own points.
//
// A song keeps its table (`kept`, `SongBody.wiring`): it opens as the hands left it, with what waits on it and each
// thing where it lay. How the table was seen is not kept: a song opens with all of its table on the page.
//
// The table shows only what the app does. So the page takes back two things the rules would allow: a new fiber that
// would steer or move a knob (a cable on a module's back does that, and a fiber made here would do nothing yet), and
// whatever would leave an instrument with nothing to play (the engine has no player without a sound yet).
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
    /// The light runs from the last of `points` to the first: the fiber was set down at its last. Else from the first.
    let back: Bool
    /// The player whose colour it has; nil: nobody's.
    let player: Int?
    /// It was tapped: one more tap pulls it out.
    let picked: Bool
    /// In a hand, over a thing: the rules would take it (true) or not (false). nil: over nothing, or in no hand.
    let would: Bool?
    /// On its way back though it was not refused: an effect snapped on to a row and needs no fiber.
    let done: Bool
  }

  /// A name as it is drawn in a box: its lines, how big its letters are, how wide its widest line is then and how
  /// high each line. With no lines it is not drawn.
  struct Name: Equatable {
    var lines: [String] = []
    var size = 0.0
    var wide = 0.0
    var high = 0.0
  }
  /// A name set in a box for the drawing: on one line when that has room, else on one line or with a word on each,
  /// whichever can be bigger, and never a word in two pieces. As big as `size` and no bigger than there is room for;
  /// a name that would be smaller than `least` is not drawn (the table can be seen so small that nothing on it could
  /// be read). `measure`: how wide and how high some words are on one line in letters of `size`.
  static func name(_ name: String, in box: Tabletop.Size, size: Double, least: Double, measure: (String) -> Tabletop.Size) -> Name {
    let words = name.split(separator: " ").map { String($0) }
    guard !words.isEmpty, box.w.isFinite, box.h.isFinite else { return Name() }
    let whole = words.joined(separator: " "), one = measure(whole)
    // (how much smaller than asked these lines have to be, when the widest of them is so wide as asked)
    func share(_ lines: Int, _ widest: Double) -> Double {
      let across: Double = box.w / widest, down: Double = box.h / (Double(lines) * one.h)
      return min(1, across, down)
    }
    var lines = [whole], widest = one.w, best = share(1, one.w)
    if best < 1, words.count > 1 {
      let longest: Double = words.reduce(0.0) { (most: Double, word: String) -> Double in max(most, measure(word).w) }
      let each = share(words.count, longest)
      if each > best { (lines, widest, best) = (words, longest, each) }
    }
    guard size * best >= least else { return Name() }
    return Name(lines: lines, size: size * best, wide: widest * best, high: one.h * best)
  }

  static let rest = "Pull a fiber from the corner of one thing to another."
  /// Why a fiber that would steer or move is not taken.
  static let noSteering = "Fibers cannot steer yet. The cables on a module’s back do that."
  /// What is said on a table that was laid again (`again`) when the hands had changed the old one and the song never
  /// had it.
  static let notKept = "The song changed meanwhile: what you just did was not kept."

  private(set) var wiring: Wiring
  /// The table as the song last had it: as it was laid, or as it was last written. What the hands did since is the
  /// table's alone.
  private var base: Wiring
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
  /// What each finger on the page has hold of, and the finger that carries a thing over the list beside the page.
  private var holds: [Int: Tabletop.Grab] = [:]
  private var away: Int? = nil

  /// A saved song on the table. `seats`: the instrument at each player (nil: nobody sits there). `says`: what a sound or
  /// an effect is, by its word. `surface`: how much of the page the table has, so that new things are put where they
  /// are seen. A song that kept its table (`SongBody.wiring`) opens with it: as the hands left it while that table is
  /// still the song's (`stands`), and else as the song says, with what waited there; each thing lies where it lay, and
  /// all of the table is seen. `layout`: where things lie and how the table is seen, whatever the song kept.
  init(song: SongBody, seats: [Wiring.Def?], says: (String) -> Wiring.Def, surface: Tabletop.Size, layout: Tabletop.Layout? = nil) {
    let own = Wiring(song: song, seats: seats, says: says)
    if let kept = song.wiring, WiringPlan.stands(kept.table, for: song, as: own, seats, says) {
      self.init(song, seats, surface, kept, seen: nil)
    } else {
      self.init(song, seats, surface, WiringPlan.laid(own, with: song.wiring, waited: [], says), seen: nil)
    }
    if let layout = layout {
      top.place(layout)
      top.settle()
    }
  }

  /// A table that was kept is the song's as it stands: it has the instruments the song's own table has (`own`), says
  /// what the song says, and each thing on it is still what the app says it is. (A table is kept with the names, the
  /// families and what a module gives as they were then: a module that was renamed since, taken off this iPad or
  /// given another family is laid as it is now.)
  private static func stands(_ table: Wiring, for song: SongBody, as own: Wiring, _ seats: [Wiring.Def?], _ says: (String) -> Wiring.Def) -> Bool {
    func instruments(_ table: Wiring) -> [String] { table.things.values.filter { $0.kind == .instrument }.map { $0.type + "\n" + $0.name }.sorted() }
    /// A sound or an effect is what its word says now, under that name or as the second, the third of it ("Chorus 2":
    /// the name up to its last gap, and after it a number that `Wiring.add` gives).
    func said(_ t: Wiring.Thing) -> Bool {
      guard t.kind == .sound || t.kind == .effect else { return true }
      let d = says(t.type)
      guard d.gives == t.gives, d.family == t.family else { return false }
      if t.name == d.name { return true }
      guard let gap = t.name.lastIndex(of: " ") else { return false }
      return t.name[..<gap] == d.name && (Int(t.name[t.name.index(after: gap)...]) ?? 0) >= 2
    }
    return instruments(table) == instruments(own) && table.things.values.allSatisfy(said) && shows(table, song, seats)
  }

  /// A song's own table (`own`, laid as a song is) with what waited on another one (`Wiring.carry`; `waited`: what
  /// counts as having waited there whatever that table says of it now), and each thing where it lay there.
  private static func laid(_ own: Wiring, with old: Wiring.Kept?, waited: Set<String>, _ says: (String) -> Wiring.Def) -> Wiring.Kept {
    guard let old = old else { return Wiring.Kept(table: own, lies: [:]) }
    var table = own, lies: [String: Point] = [:]
    let here = table.carry(from: old.table, waited: waited, says)
    for (id, at) in old.lies { if let mine = here[id] { lies[mine] = at } }
    return Wiring.Kept(table: table, lies: lies)
  }

  /// A table of that song, with each thing where it lies (`table`). `seen`: how the table is seen; with none, or when
  /// something has no place of its own yet, all of it is on the page. `tagged`: the highest tag an effect was given
  /// before this table was laid.
  private init(_ song: SongBody, _ seats: [Wiring.Def?], _ surface: Tabletop.Size, _ table: Wiring.Kept, seen: Tabletop.Camera?, tagged least: Int = 0) {
    self.seats = seats
    chains = song.chains
    wiring = table.table
    base = wiring
    // (an effect that waits has a tag too, and no effect of the song has it)
    tagged = max(least, wiring.things.values.compactMap { $0.kind == .effect ? Wiring.effect(of: $0.type).tag : nil }.max() ?? 0)
    top = Tabletop()
    if surface.w.isFinite && surface.h.isFinite && surface.w > 0 && surface.h > 0 { top.feel.surface = Rect(x: 0, y: 0, w: surface.w, h: surface.h) }
    top.sync(with: wiring)
    top.place(Tabletop.Layout(things: table.lies, camera: seen ?? Tabletop.Camera()))
    top.settle()
    if seen == nil || wiring.order.contains(where: { table.lies[$0] == nil }) { seeAll(in: surface) }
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

  /// The page has another size (the iPad was turned, or the app has another part of the screen). When all of the
  /// table was seen, all of it is seen again: as big as the new page takes, and no bigger than it is. When it was not,
  /// a hand had chosen what is seen: what lay in the middle of the page lies there again, as big as it was. A size
  /// that is none, or the one the page has, changes nothing.
  mutating func fit(_ surface: Tabletop.Size) {
    let was = Tabletop.Size(w: top.feel.surface.w, h: top.feel.surface.h)
    guard surface.w.isFinite, surface.h.isFinite, surface.w > 0, surface.h > 0, surface != was else { return }
    // (in steps, each with its type: as one expression an older Swift takes a second to work it out)
    let frames: [Rect] = wiring.order.compactMap { top.frame(of: $0) }.map { onPage($0) }
    let whole = frames.allSatisfy { (r: Rect) -> Bool in
      let across: Bool = r.x >= 0 && r.maxX <= was.w, down: Bool = r.y >= 0 && r.maxY <= was.h
      return across && down
    }
    top.pan(by: Point(x: (surface.w - was.w) / 2, y: (surface.h - was.h) / 2))
    top.feel.surface = Rect(x: 0, y: 0, w: surface.w, h: surface.h)
    guard whole else { return }
    top.zoom(by: 1 / top.camera.zoom, about: Point(x: surface.w / 2, y: surface.h / 2))
    seeAll(in: surface)
  }

  /// A place where a thing of this kind would lie on nothing, with all of it on a page of that size: the nearest such
  /// to the page's middle (above it before beside it), and the middle itself when there is none. (For a module that
  /// is only tapped in the list.)
  func free(for kind: Wiring.Kind, in surface: Tabletop.Size) -> Point {
    let mid = Point(x: surface.w / 2, y: surface.h / 2), size = self.size(of: kind), room = 8.0
    let taken = wiring.order.compactMap { top.frame(of: $0) }.map { onPage($0).grown(by: room) }
    var steps: [(i: Int, j: Int, far: Int)] = []
    for j in -5...5 { for i in -5...5 { steps.append((i: i, j: j, far: i * i + j * j)) } }
    steps.sort { a, b in a.far != b.far ? a.far < b.far : (a.j != b.j ? a.j < b.j : a.i < b.i) }
    for s in steps {
      let at = Point(x: mid.x + Double(s.i) * (size.w + 2 * room), y: mid.y + Double(s.j) * (size.h + 2 * room)), lies = Rect(mid: at, size: size)
      guard lies.x >= 0, lies.y >= 0, lies.maxX <= surface.w, lies.maxY <= surface.h else { continue }
      if !taken.contains(where: { $0.meets(lies) }) { return at }
    }
    return mid
  }

  // MARK: the hand

  /// A finger comes down at a place of the page.
  @discardableResult
  mutating func down(_ finger: Int, at: Point, time: Double) -> Tabletop.Grab {
    let grab = top.down(finger, at: at, time: time, wiring: wiring)
    holds[finger] = grab
    // (a fiber that was tapped is pulled out by the very next touch only: anything else the hand does lets it be)
    if let was = picked, grab != .fiber(was) {
      picked = nil
      say(Line(text: WiringPlan.rest))
    }
    hover()
    return grab
  }
  /// It moves. `off`: it is over the list beside the page now, where a thing that is let go is put away.
  @discardableResult
  mutating func moved(_ finger: Int, at: Point, time: Double, off: Bool = false) -> [Tabletop.Event] {
    if off { away = finger } else if away == finger { away = nil }
    return take(top.moved(finger, at: at, time: time, wiring: &wiring))
  }
  /// It goes up: a fiber over a thing is linked if the rules say so and the app can do it, an effect over a place in a
  /// row is set down there, and a fiber that was tapped for the second time is pulled out. `off`: over the list beside
  /// the page, so that a sound or an effect it carried there is put away; what stays on the table is set down at the
  /// page's edge.
  @discardableResult
  mutating func up(_ finger: Int, at: Point, time: Double, off: Bool = false) -> [Tabletop.Event] {
    let had = holds.removeValue(forKey: finger), was = (wiring: wiring, top: top)
    if away == finger { away = nil }
    var events = top.up(finger, at: at, time: time, wiring: &wiring)
    if let why = events.lazy.compactMap({ e -> String? in
      if case .linked(_, _, let yes, _) = e { return WiringPlan.cannot(yes) }
      return nil
    }).first {
      // (what the app cannot do is not linked: the table is as it was, and the fiber goes back as one that was let go)
      (wiring, top) = was
      top.cancel(finger)
      say(Line(text: why, mood: .no))
      events = []
    } else {
      events = take(events)
    }
    if off, case .thing(let id)? = had, wiring.things[id] != nil, !putAway(id) { setBack(id, at) }
    return events
  }
  /// The touch was taken away: nothing is linked or set down.
  mutating func cancel(_ finger: Int) {
    top.cancel(finger)
    holds[finger] = nil
    if away == finger { away = nil }
    hover()
  }
  /// So much time went by (from one picture to the next, as the screen counts it).
  @discardableResult
  mutating func pass(_ seconds: Double) -> [Tabletop.Event] {
    take(top.pass(seconds, wiring: &wiring))
  }

  /// What the rules would take and the app cannot do yet: why not; nil: it can.
  private static func cannot(_ yes: Wiring.Verdict.Yes) -> String? { yes.does == .steers || yes.does == .gives ? WiringPlan.noSteering : nil }
  /// The instrument that had something to play and would have nothing; nil: there is none. (Only what pulls a fiber
  /// out or puts a thing away can do that: no link the rules take does, which KitTests/WiringPlanTests.swift holds
  /// them to over many hands.)
  private static func robbed(_ was: Wiring, _ now: Wiring) -> String? {
    let has = Set(now.read().plays.map { $0.instrument })
    return was.read().plays.first { !has.contains($0.instrument) && now.things[$0.instrument] != nil }?.instrument
  }
  private func needs(_ instrument: String) -> String { name(instrument) + " needs a sound to play. Link it another one first." }

  /// A sound or an effect from the list is dropped at a place of the page, and stands there: its id on the table. An
  /// effect comes with a tag no effect of the song or of the table has, so that it is the same one when the song is
  /// opened again. A sound is one thing, whoever plays it: one that is on the table already stays where it is, and
  /// the line says so. nil: it is nothing that can be dropped.
  @discardableResult
  mutating func drop(_ def: Wiring.Def, at: Point) -> String? {
    guard def.kind == .sound || def.kind == .effect, at.real else { return nil }
    if def.kind == .sound, let there = wiring.order.first(where: { wiring.things[$0]?.kind == .sound && wiring.things[$0]?.type == def.type }) {
      picked = nil
      say(Line(text: name(there) + " is on the table already."))
      return there
    }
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

  /// A sound or an effect is put away, with its fibers. False, and the line says why: an instrument and Out stay, an
  /// effect among others in a row has to come out of it first, and so does a sound that is all an instrument plays.
  @discardableResult
  mutating func putAway(_ id: String) -> Bool {
    guard let thing = wiring.things[id] else { return false }
    picked = nil
    if let why = stays(id) {
      say(Line(text: why, mood: .no))
      return false
    }
    wiring.remove(id)
    top.sync(with: wiring)
    changed = true
    say(Line(text: thing.name + " is put away."))
    return true
  }
  /// Why a thing is not put away; nil: it is, or there is none of that id.
  private func stays(_ id: String) -> String? {
    guard let thing = wiring.things[id] else { return nil }
    guard thing.kind == .sound || thing.kind == .effect else { return thing.name + " stays on the table." }
    if (wiring.row(of: id)?.effects.count ?? 1) > 1 { return "Hold " + thing.name + " still to take it out of its row first." }
    var next = wiring
    next.remove(id)
    return WiringPlan.robbed(wiring, next).map { needs($0) }
  }
  /// The thing a finger carries over the list beside the page, and whether it is put away when the finger lets go.
  var leaving: (id: String, goes: Bool)? {
    guard let finger = away, case .thing(let id)? = holds[finger], wiring.things[id] != nil else { return nil }
    return (id, stays(id) == nil)
  }
  /// A thing that was carried off the page and stays on the table is set down just inside the page, as high as it was
  /// let go.
  private mutating func setBack(_ id: String, _ at: Point) {
    guard let frame = top.frame(of: id) else { return }
    let w = frame.w * zoom, h = frame.h * zoom, page = top.feel.surface, room = 12.0
    top.add(thing: id, at: Point(x: room + w / 2, y: min(max(at.y, room + h / 2), max(room + h / 2, page.h - room - h / 2))))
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
          var next = wiring
          next.cut(id)
          picked = nil
          if let who = WiringPlan.robbed(wiring, next) {
            say(Line(text: needs(who), mood: .no))
          } else {
            wiring = next
            top.sync(with: wiring)
            changed = true
            say(Line(text: "The fiber is pulled out."))
          }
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
    if let pulled = top.pulled {
      hovering = true
      switch pulled.verdict {
      case .means(let yes)?: line = WiringPlan.cannot(yes).map { Line(text: $0, mood: .no) } ?? Line(text: yes.say + ".", mood: .yes)
      case .refused(let no)?: line = Line(text: no.why, mood: .no)
      case nil: line = Line(text: "Set it on another thing.")
      }
    } else if let over = leaving {
      // (a thing carried over the list: what letting go there does)
      hovering = true
      line = stays(over.id).map { Line(text: $0, mood: .no) } ?? Line(text: "Let go and " + name(over.id) + " is put away.")
    } else if hovering {
      say(Line(text: WiringPlan.rest))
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
    // (what steered an effect that is in no row now has lost its cable with it: the fiber goes too, and the line
    // says so, for the table shows what is so)
    let bare = wiring.bare(in: body, seats: seats)
    if let first = bare.first, let f = wiring.fibers().first(where: { $0.id == first }) {
      let words = name(f.a) + (f.kind == .gives ? " moves " : " steers ") + name(f.b) + " no more: its cable went with it."
      for id in bare { wiring.cut(id) }
      top.sync(with: wiring)
      picked = nil
      say(Line(text: words))
    }
    base = wiring
    return asked
  }
  /// No finger is on the page. (An effect that is carried from one row to another is in no row on the way: written
  /// then, it would leave the song and come back as another, without its knobs and cables. So the song is written
  /// when the hands are off.)
  var idle: Bool { holds.isEmpty }

  /// The table says of a song what the song says: written into it, nothing of it would be another. (What waits on
  /// the table is not what a song says, and hides nothing of it.) When it does not, something else changed the song:
  /// `again`.
  func shows(_ body: SongBody) -> Bool { WiringPlan.shows(wiring, body, seats) }
  /// The song is still what the table was laid from, or what it was last written into: nothing else changed it since.
  /// (Then what the hands did since can be written into it. When it is not, writing would take back what the other
  /// one changed: the table is laid again, `again`.)
  func follows(_ body: SongBody) -> Bool { WiringPlan.shows(base, body, seats) }
  private static func shows(_ wiring: Wiring, _ body: SongBody, _ seats: [Wiring.Def?]) -> Bool {
    var copy = body
    guard let asked = wiring.write(into: &copy, seats: seats) else { return false }
    return asked.sounds.isEmpty && copy.chains == body.chains && copy.cables == body.cables && wiring.bare(in: body, seats: seats).isEmpty
  }

  /// The song as it is now on a table of its own, for when something else changed it: what is still there lies where
  /// it lay (a thing is the same one by its word) and is seen as it was, and what waits on the table waits on that
  /// one too. When something is new, all of the table is seen. No finger has hold of anything. What the hands did on
  /// the old table and the song never had is gone, and the line says so; what they linked of the things that waited
  /// waits again.
  func again(song: SongBody, says: (String) -> Wiring.Def) -> WiringPlan {
    let surface = Tabletop.Size(w: top.feel.surface.w, h: top.feel.surface.h)
    // (what the song did not have when it last had the table is not the song's, whatever a hand made of it since)
    let heard = base.sounding()
    let waited = Set(wiring.order.filter { !heard.contains($0) })
    let table = WiringPlan.laid(Wiring(song: song, seats: seats, says: says), with: kept, waited: waited, says)
    // (an effect that comes from the list gets a tag that none had on the old table either, nor in the old song)
    var next = WiringPlan(song, seats, surface, table, seen: top.camera, tagged: max(tagged, chains.of.values.map { $0.tag }.max() ?? 0))
    if changed { next.say(Line(text: WiringPlan.notKept, mood: .no)) }
    return next
  }

  /// Where everything lies, to open the page again as it was left.
  var layout: Tabletop.Layout { top.layout }
  /// What a song keeps of the table besides what it says itself (`SongBody.wiring`): the table as it is, and where
  /// each thing lies on it.
  var kept: Wiring.Kept { Wiring.Kept(table: wiring, lies: top.layout.things) }
  /// No finger is on the page and nothing on the table moves: where things lie is where they stay.
  var still: Bool { idle && top.bodies.allSatisfy { $0.speed == Point() } }

  // MARK: what there is to draw

  /// How many points of the page one unit of the table is: what is drawn on a thing grows and shrinks with it.
  var zoom: Double { top.camera.zoom }
  /// Where the point the table counts from is on the page: a floor that is drawn from it goes with the table.
  var origin: Point { top.toScreen(Point()) }
  /// How big a thing of this kind is drawn as the table is seen now (for one that is not on it yet).
  func size(of kind: Wiring.Kind) -> Tabletop.Size {
    let each = top.feel.size(of: kind)
    return Tabletop.Size(w: each.w * zoom, h: each.h * zoom)
  }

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
      Strand(id: r.id, does: r.kind, points: r.points.map(top.toScreen), lit: r.lit, head: top.toScreen(r.head), pulse: r.pulse, back: r.back,
             player: player(of: r.a, d) ?? player(of: r.b, d), picked: picked == r.id, would: nil, done: false)
    }
    for l in top.loose {
      let points = l.points.map(top.toScreen)
      all.append(Strand(id: "loose\(l.id)", does: nil, points: points, lit: 0, head: points.first ?? Point(), pulse: 0, back: false,
                        player: player(of: l.from, d), picked: false, would: l.verdict.map { $0.yes.map { WiringPlan.cannot($0) == nil } ?? false }, done: l.done))
    }
    return all
  }

  /// Where the effects in a hand would be set down: the row is open there.
  var gaps: [Rect] { top.slots.map { onPage($0.frame) } }
}
