// ATELIER for the iPad – how the wiring table moves, with nothing of a screen in it: the things as bodies that are dragged,
// slide and bump, the fibers as ropes that swing between them, and what a finger does there.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
//
// The rules are Wiring.swift's. This file asks them (`verdict`), tells them what a hand did (`connect`, `insert`,
// `takeOut`) and keeps where everything lies. Whoever draws the table takes a `Tabletop` one step at a time (`step`, or
// `pass` with the seconds that went by), hands it the touches in the screen's points (`down`, `moved`, `up`) and reads
// each frame what there is: `bodies`, `ropes`, `loose`, `slots`, `camera`. The same calls make the same table: its only
// clock is its steps, and nothing is left to chance.
//
// An instrument, a sound and Out are a body each. Effects that stand in a row (Wiring.Row) are one body, the left one
// first. A fiber is a chain of points, each moved by its own last step and then pulled back to its length (Jakobsen,
// "Advanced Character Physics", 2001), with its two ends held on the nearest corners of its two things: a thing that is
// dragged stretches and swings its fibers and never breaks a link.
//
// Every number of how it feels is in `Feel`, and nowhere else.
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/WiringMovesTests.swift).

import Foundation

struct Tabletop: Equatable {
  // MARK: places

  /// A place, or the way from one to another. On the table one unit is a point of the screen at zoom 1.
  struct Point: Codable, Equatable {
    var x = 0.0
    var y = 0.0
    init(x: Double = 0, y: Double = 0) {
      self.x = x
      self.y = y
    }
    static func + (a: Point, b: Point) -> Point { Point(x: a.x + b.x, y: a.y + b.y) }
    static func - (a: Point, b: Point) -> Point { Point(x: a.x - b.x, y: a.y - b.y) }
    static func * (a: Point, k: Double) -> Point { Point(x: a.x * k, y: a.y * k) }
    var length: Double { (x * x + y * y).squareRoot() }
    func far(from o: Point) -> Double { (self - o).length }
    /// Both are numbers. (A touch that is not is left out.)
    var real: Bool { x.isFinite && y.isFinite }
  }
  struct Size: Codable, Equatable {
    var w = 0.0
    var h = 0.0
  }
  struct Rect: Codable, Equatable {
    var x = 0.0
    var y = 0.0
    var w = 0.0
    var h = 0.0
    init(x: Double = 0, y: Double = 0, w: Double = 0, h: Double = 0) {
      self.x = x
      self.y = y
      self.w = w
      self.h = h
    }
    init(mid: Point, size: Size) { self.init(x: mid.x - size.w / 2, y: mid.y - size.h / 2, w: size.w, h: size.h) }
    var mid: Point { Point(x: x + w / 2, y: y + h / 2) }
    var maxX: Double { x + w }
    var maxY: Double { y + h }
    /// Its corners: top left, top right, bottom left, bottom right. A fiber's corner is a number in this order.
    var corners: [Point] { [Point(x: x, y: y), Point(x: maxX, y: y), Point(x: x, y: maxY), Point(x: maxX, y: maxY)] }
    func holds(_ p: Point) -> Bool { p.x >= x && p.x <= maxX && p.y >= y && p.y <= maxY }
    func grown(by d: Double) -> Rect { Rect(x: x - d, y: y - d, w: w + 2 * d, h: h + 2 * d) }
    /// They lie over each other. (Side by side, touching, they do not.)
    func meets(_ o: Rect) -> Bool { x < o.maxX && o.x < maxX && y < o.maxY && o.y < maxY }
  }

  // MARK: how it feels

  /// Every number of how the table feels. Lengths are in the table's units, speeds in units a second, times in seconds,
  /// but for what a finger needs (`reach`, `fiberReach`, `slop`): a finger is as wide at every zoom, so those are in
  /// the screen's points.
  struct Feel: Equatable {
    /// One step of the table.
    var step = 1.0 / 120
    /// `pass` makes up for so much time at most: after a long wait the table does not race.
    var catchUp = 0.1

    /// Where things are first put: the part of the table that is seen when nothing was moved yet. (And on to its
    /// right when it is too narrow for the instruments side by side: `ground`.)
    var surface = Rect(x: 0, y: 0, w: 1024, h: 768)
    var instrument = Size(w: 148, h: 96)
    var sound = Size(w: 104, h: 104)
    var effect = Size(w: 76, h: 76)
    var out = Size(w: 96, h: 132)
    /// From one effect of a row to the next: an effect's width and the little room between two.
    var slot = 84.0
    /// From the surface's edge to the things along it.
    var edge = 28.0
    /// The room left between things that are put on the table side by side, and between the line of the instruments,
    /// the line of the sounds under it and the line of the effects under that.
    var room = 40.0
    var lane = 90.0

    /// How hard a dragged thing is pulled to the finger, and how much of its speed that takes: it trails a little.
    var spring = 900.0
    var damping = 46.0
    /// How fast a thing that slides loses its speed (so much of it each second), and the speed under which it stands.
    var friction = 4.2
    var still = 2.0
    /// No thing slides faster, however it was thrown or knocked.
    var most = 1500.0
    /// How much of their speed two things keep when they bump: 0 none, 1 all of it.
    var bounce = 0.45
    /// So often in a step things that lie over each other are pushed apart: more for a crowd.
    var bumps = 4
    /// An effect reaches its place in a row in about three times this: a row that opens, one that closes, an effect
    /// that snaps on. And so does the end of a fiber that goes to another corner.
    var glide = 0.07
    /// Nearer than this to its place, an effect is there.
    var there = 0.05

    /// A fiber has so many points.
    var fiberPoints = 18
    /// A fiber is longer than the way between its ends by this: it hangs a little. One in the hand is nearly taut.
    var slack = 1.1
    var handSlack = 1.03
    /// No fiber between two things is shorter.
    var fiberLeast = 40.0
    /// How much of what a piece of a fiber is too long or too short is set right each time, and how many times a step:
    /// less of either is more like rubber.
    var fiberStiff = 1.0
    var fiberRounds = 8
    /// How fast a fiber's swing dies (so much of it each second): less is wigglier.
    var fiberDrag = 3.0
    /// A fiber whose thing was moved takes about three times this to have its length again: until then it is stretched.
    var fiberEase = 0.16
    /// No point of a fiber is faster.
    var fiberMost = 6000.0
    /// Fibers hang down the screen, as if it stood upright: how hard they are pulled there. 0: they lie as they fell.
    var sag = 600.0
    /// A fiber's end stays on its corner until another corner is nearer by this: it does not flicker between two.
    var cornerKeep = 34.0
    /// A finger moved across a fiber pushes the points this near, the nearest by this share of its way.
    var pluckNear = 46.0
    var pluckShare = 0.5

    /// How fast the light runs down a new fiber.
    var lightSpeed = 800.0
    /// The light starts where the fiber was set down and runs back to the corner it came out of ("it connects and a
    /// light starts from it, down the fiber"): it shows under the finger at once. false: it runs the way the sound
    /// goes, from the fiber's `a` to its `b`. A fiber that no hand set down (`sync`) is always lit that way.
    var lightFromTheHand = true
    /// How long the whole fiber pulses when the light has arrived.
    var pulse = 0.5

    /// A fiber that was let go is back in its corner after this.
    var reel = 0.6
    /// How it is reeled in: 1 evenly, more is slowly at first, so that it whips round before it is pulled in.
    var reelCurve = 2.0
    /// How fast the swing of a fiber that was let go dies.
    var whipDrag = 1.0
    /// The sideways speed its far end is given as it is let go, so that it whips when the finger stood still as well.
    var flick = 240.0
    /// The finger's speed is what it was over about this long.
    var fingerEase = 0.04

    /// How near a corner a touch must be to pull a fiber out of it, and how near a thing a fiber must be let go.
    var reach = 26.0
    /// How near a fiber a touch must be to take it.
    var fiberReach = 14.0
    /// A finger that stays this near to where it came down is held still.
    var slop = 8.0
    /// An effect held still for so long comes out of its row.
    var lift = 1.0 / 3
    /// How near an effect in the hand must be to the place it would take in a row.
    var snap = 60.0

    /// How far out and how far in the table can be seen.
    var zoomLeast = 0.28
    var zoomMost = 2.2

    func size(of kind: Wiring.Kind) -> Size {
      switch kind {
      case .instrument: return instrument
      case .sound: return sound
      case .effect: return effect
      case .out: return out
      }
    }
  }

  // MARK: what stands on the table

  /// How the table is seen: a place on the screen is the table's place less `pan`, times `zoom`.
  struct Camera: Codable, Equatable {
    /// The place on the table that lies under the screen's corner (0, 0).
    var pan = Point()
    /// Points of the screen for one unit of the table.
    var zoom = 1.0
  }

  /// What moves as one: an instrument, a sound, Out, or a row of effects.
  struct Body: Equatable {
    /// The thing's id, or the row's.
    let id: String
    let kind: Wiring.Kind
    /// What stands in it, from left to right: the one thing, or the row's effects.
    fileprivate(set) var things: [String]
    /// Its middle, and how fast it moves.
    fileprivate(set) var at: Point
    fileprivate(set) var speed = Point()
    /// The size of each thing in it, and how far it is from one to the next.
    fileprivate var each: Size
    fileprivate var pitch: Double
    /// How far each of its things still is from its place: an effect that comes to a row glides there, and a row
    /// opens where another effect would stand.
    fileprivate var shift: [Point]
    /// A finger has it.
    fileprivate(set) var held = false
    /// It is in the air: an effect alone that no fiber holds, in a hand. It bumps into nothing, and can be set down
    /// in a row.
    fileprivate(set) var carried = false
    /// A row that no fiber holds.
    fileprivate(set) var loose = false
    /// It can be carried: an effect alone that no fiber holds.
    fileprivate var light: Bool { loose && kind == .effect && things.count == 1 }

    var size: Size { Size(w: each.w + Double(things.count - 1) * pitch, h: each.h) }
    var frame: Rect { Rect(mid: at, size: size) }
    /// The middle of a place in it.
    fileprivate func place(_ i: Int) -> Point { Point(x: at.x - Double(things.count - 1) * pitch / 2 + Double(i) * pitch, y: at.y) }
    /// Where the thing in that place stands just now.
    fileprivate func frame(_ i: Int) -> Rect { Rect(mid: place(i) + shift[i], size: each) }
  }

  /// A fiber between two things: `points` run from a corner of `a` to a corner of `b`, as the Wiring.Fiber of that id does.
  struct Rope: Equatable {
    let id: String
    fileprivate(set) var a: String
    fileprivate(set) var b: String
    fileprivate(set) var kind: Wiring.Does
    fileprivate(set) var points: [Point]
    /// Where the points were a step ago.
    fileprivate var last: [Point]
    /// How long it wants to be.
    fileprivate(set) var rest: Double
    /// How far the light has run down it since it was made: 0 not at all, 1 it has arrived.
    fileprivate(set) var lit: Double
    /// 1 at the moment the light arrives, and then down to 0, once: the whole fiber pulses.
    fileprivate(set) var pulse: Double
    /// The light runs from `b` to `a`: the fiber was set down on `b` (`Feel.lightFromTheHand`).
    fileprivate(set) var back: Bool
    /// The light takes so long.
    fileprivate var run: Double
    /// The corners it ends on, and how far each end still is from its corner: an end that goes to another corner
    /// glides there.
    fileprivate(set) var ca: Int
    fileprivate(set) var cb: Int
    fileprivate var offA = Point()
    fileprivate var offB = Point()

    /// How long it is as it lies.
    var length: Double { Tabletop.length(points) }
    /// Where the light's head is.
    var head: Point { Tabletop.along(points, back ? 1 - lit : lit) }
  }

  /// A fiber with one end on a corner and the other in a hand, or let go and on its way back into the corner.
  struct Loose: Equatable {
    let id: Int
    /// The thing it came out of, and which of its corners.
    let from: String
    let corner: Int
    fileprivate(set) var points: [Point]
    fileprivate var last: [Point]
    /// The finger that pulls it; nil: it was let go.
    fileprivate(set) var finger: Int?
    /// The thing under the finger, and what a fiber to it would mean: `verdict.yes?.say`, or why not (`verdict.no?.why`).
    fileprivate(set) var over: String? = nil
    fileprivate(set) var verdict: Wiring.Verdict? = nil
    fileprivate var hint: Wiring.Side? = nil
    /// How far it is reeled in: 0 as it was let go, at 1 it is gone.
    fileprivate(set) var reel = 0.0
    /// It did its work and is not needed: the effect snapped on to a row. It is reeled in like one that was refused,
    /// and whoever draws it can show that it was none.
    fileprivate(set) var done = false
    fileprivate var rest = 0.0

    /// How long it is as it lies.
    var length: Double { Tabletop.length(points) }
  }

  /// The place an effect in the hand would take if it were set down now: in that row, before the effect that stands
  /// at `at` (0: first in the chain; as many as the row has: last). `frame` is where it would stand.
  struct Slot: Equatable {
    let effect: String
    let row: String
    let at: Int
    let frame: Rect
  }

  /// What a finger took hold of.
  enum Grab: Equatable {
    /// A corner of a thing: a fiber comes out of it.
    case corner(thing: String, corner: Int)
    /// The middle of a thing: it is dragged, an effect with its whole row.
    case thing(String)
    /// A fiber, by its id. (To cut it is for whoever draws the table to ask: `Wiring.cut`.)
    case fiber(String)
    /// The empty table: it moves under the finger.
    case table
  }

  /// What happened on the table.
  enum Event: Equatable {
    /// A fiber was set on a thing and the rules took it: what it means, and the fiber that stays (nil: the effect
    /// snapped on to a row and none is needed).
    case linked(from: String, to: String, Wiring.Verdict.Yes, fiber: String?)
    /// The rules refused it, and why. The fiber reels back.
    case refused(from: String, to: String, Wiring.Verdict.No)
    /// A fiber was let go over nothing. It reels back.
    case letGo(from: String)
    /// The light reached the end of a new fiber: now it pulses.
    case arrived(fiber: String)
    /// An effect was set down in a row, at that place.
    case snapped(effect: String, row: String, at: Int)
    /// An effect that was held still came out of that row.
    case lifted(effect: String, from: String)
    /// A thing that was dragged was put down.
    case putDown(String)
    /// A finger came down and went up where it was.
    case tapped(Grab)
  }

  /// Where everything lies, for a song to keep: the middle of each thing by its id (an effect's is its place in its
  /// row), and how the table is seen.
  struct Layout: Codable, Equatable {
    var things: [String: Point] = [:]
    var camera = Camera()
  }

  // MARK: the table

  var feel: Feel {
    didSet { if feel != oldValue { dress() } }
  }
  private(set) var camera = Camera()
  /// The things that are no effects, as they came, and then the rows.
  private(set) var bodies: [Body] = []
  /// A rope for every fiber of the Wiring, in its order.
  private(set) var ropes: [Rope] = []
  /// The fibers that are in a hand or on their way back.
  private(set) var loose: [Loose] = []
  /// Where the effects that are in a hand would be set down.
  private(set) var slots: [Slot] = []
  /// The time that passed in steps.
  private(set) var clock = 0.0

  /// What `pass` has not stepped yet.
  private var owed = 0.0
  private var seats: [String] = []
  /// The Wiring that `bodies` and `ropes` were made of.
  private var seen: Wiring? = nil
  /// Where a thing is: in which body, and in which place of it.
  private struct Spot: Equatable {
    let body: Int
    let place: Int
  }
  private var spots: [String: Spot] = [:]
  /// Where things that are not on the table yet are to stand.
  private var wished: [String: Point] = [:]
  private var fingers: [Finger] = []
  private var pinch: Pinch? = nil
  private var made = 0

  private struct Finger: Equatable {
    enum Act: Equatable {
      /// Nothing: there is no use for it, or what it held is gone.
      case idle
      /// It holds this place of the table.
      case pan(grip: Point)
      case pinch
      /// It drags a thing by its body; the body's middle is so far from it.
      case drag(thing: String, body: String, offset: Point)
      case pull(Int)
      case pluck(String)
    }
    /// An effect in a row of several comes out when it is held still long enough.
    enum Hold: Equatable { case waiting, passed, lifted }
    let id: Int
    let grab: Grab
    var act: Act
    /// Where it came down and where it is, on the screen; when, by the touches' clock and by the table's.
    let down: Point
    var at: Point
    let downTime: Double
    var time: Double
    let downClock: Double
    /// How fast it moves over the table.
    var speed = Point()
    /// It left the place where it came down.
    var moved = false
    var hold = Hold.waiting
  }
  /// Two fingers on the empty table: the place between them as they came down, how far apart they were, and the zoom.
  private struct Pinch: Equatable {
    let a: Int
    let b: Int
    let grip: Point
    let span: Double
    let zoom: Double
  }

  /// Smaller than anything on a table: what is nearer has no direction.
  private static let tiny = 1e-9
  /// So many places are tried for a new thing before it is left to the bumping.
  private static let tries = 64
  /// So many steps bring a fiber to rest (`settle`).
  private static let calm = 240

  init(feel: Feel = Feel()) { self.feel = feel }

  // MARK: what there is to draw

  /// Where a thing stands: an instrument, a sound or Out its body, an effect its place in its row. nil: it is not
  /// on the table.
  func frame(of thing: String) -> Rect? { spots[thing].map { bodies[$0.body].frame($0.place) } }
  /// The four corners a fiber can come out of: top left, top right, bottom left, bottom right.
  func corners(of thing: String) -> [Point] { frame(of: thing)?.corners ?? [] }
  /// The body a thing moves with.
  func body(of thing: String) -> Body? { spots[thing].map { bodies[$0.body] } }
  /// The fiber a finger pulls just now, if one does.
  var pulled: Loose? { loose.first { $0.finger != nil } }

  func toTable(_ screen: Point) -> Point { Point(x: screen.x / camera.zoom + camera.pan.x, y: screen.y / camera.zoom + camera.pan.y) }
  func toScreen(_ table: Point) -> Point { Point(x: (table.x - camera.pan.x) * camera.zoom, y: (table.y - camera.pan.y) * camera.zoom) }

  /// The table is moved by so much of the screen.
  mutating func pan(by screen: Point) {
    guard screen.real else { return }
    camera.pan = camera.pan - screen * (1 / camera.zoom)
  }
  /// Nearer or farther by a factor, within `feel`'s limits. What lies under that place of the screen stays under it.
  mutating func zoom(by factor: Double, about screen: Point) {
    guard factor.isFinite, factor > 0, screen.real else { return }
    let grip = toTable(screen)
    camera.zoom = zoomed(camera.zoom * factor)
    hold(grip, under: screen)
  }
  private func zoomed(_ z: Double) -> Double { max(max(feel.zoomLeast, Tabletop.tiny), min(feel.zoomMost, z)) }
  /// The table is moved until this place of it lies under that place of the screen.
  private mutating func hold(_ grip: Point, under screen: Point) { camera.pan = grip - screen * (1 / camera.zoom) }

  var layout: Layout {
    var l = Layout(things: [:], camera: camera)
    for b in bodies { for i in b.things.indices { l.things[b.things[i]] = b.place(i) } }
    return l
  }

  /// Everything lies where a layout says, and stands still there. A thing the layout does not know stays where it is;
  /// one that is not on the table yet will stand there when it comes.
  mutating func place(_ layout: Layout) {
    camera = Camera(pan: layout.camera.pan.real ? layout.camera.pan : Point(), zoom: zoomed(layout.camera.zoom.isFinite ? layout.camera.zoom : 1))
    for (id, p) in layout.things where spots[id] == nil && p.real { wished[id] = p }
    for i in bodies.indices {
      var lie: [(at: Int, p: Point)] = []
      for k in bodies[i].things.indices {
        if let p = layout.things[bodies[i].things[k]], p.real { lie.append((at: k, p: p)) }
      }
      guard !lie.isEmpty else { continue }
      bodies[i].at = middle(of: bodies[i].things.count, pitch: bodies[i].pitch, lying: lie)
      bodies[i].speed = Point()
      bodies[i].shift = bodies[i].shift.map { _ in Point() }
    }
    ropes = ropes.map { laid($0) }
    slots = seek()
  }

  /// Everything is at rest, with no flight there: effects at their places, fibers hanging as they will, their light
  /// arrived. For the first picture of a table that was there before.
  mutating func settle() {
    for i in bodies.indices {
      bodies[i].speed = Point()
      bodies[i].shift = bodies[i].shift.map { _ in Point() }
    }
    for i in ropes.indices {
      var r = laid(ropes[i])
      if let a = r.points.first, let b = r.points.last {
        for _ in 0..<Tabletop.calm { Tabletop.swing(&r.points, &r.last, from: a, to: b, rest: r.rest, keep: exp(-feel.fiberDrag * feel.step), feel: feel) }
      }
      r.last = r.points
      r.lit = 1
      r.pulse = 0
      ropes[i] = r
    }
    loose.removeAll { $0.finger == nil }
  }

  // MARK: following the rules

  /// A thing was dropped at this place of the screen: it stands there, an effect's row with it. One that the table has
  /// not seen yet (`sync`) will stand there when it comes.
  mutating func add(thing: String, at screen: Point) {
    guard screen.real else { return }
    let p = toTable(screen)
    guard let s = spots[thing] else {
      wished[thing] = p
      return
    }
    bodies[s.body].at = bodies[s.body].at + (p - bodies[s.body].place(s.place))
    bodies[s.body].speed = Point()
  }

  /// Bodies and fibers follow the Wiring after it was changed. What is new gets a place: the instruments along the top
  /// in the order of `seats` (their types), Out at the right, a sound under who plays it, a module where it was dropped
  /// (`add`). A row that gained or lost effects lies so that those it had stay where they are, and the others glide to
  /// their places. What is gone goes, and a fiber that was pulled out whips back into its corner. Whatever is handed
  /// a Wiring here does this by itself when the Wiring is another than the last; `seats` are kept from call to call.
  mutating func sync(with wiring: Wiring, seats: [String]? = nil) {
    if let seats = seats { self.seats = seats }
    var stood: [String: Point] = [:], was: [String: Body] = [:]
    for b in bodies {
      was[b.id] = b
      for i in b.things.indices { stood[b.things[i]] = b.frame(i).mid }
    }
    var now: [String: Body] = [:], taken: [Rect] = []
    func put(_ b: Body) {
      now[b.id] = b
      taken.append(b.frame)
    }
    func row(_ r: Wiring.Row) -> Body {
      Body(id: r.id, kind: .effect, things: r.effects, at: Point(), each: feel.effect, pitch: feel.slot, shift: r.effects.map { _ in Point() })
    }
    // what stood on the table stays where it is
    for id in wiring.order {
      guard let t = wiring.things[id], t.kind != .effect, var b = was[id] else { continue }
      b.each = feel.size(of: t.kind)
      put(b)
    }
    for r in wiring.rows {
      // (the effects that stood in this row already say where it lies; in a row that is new, all that stood anywhere)
      let old = was[r.id]
      var mine = r.effects.indices.filter { old?.things.contains(r.effects[$0]) == true }
      if mine.isEmpty { mine = r.effects.indices.filter { stood[r.effects[$0]] != nil } }
      var lie: [(at: Int, p: Point)] = []
      for i in mine { if let p = stood[r.effects[i]] { lie.append((at: i, p: p)) } }
      if lie.isEmpty { for i in r.effects.indices { if let p = wished[r.effects[i]] { lie.append((at: i, p: p)) } } }
      guard !lie.isEmpty else { continue }
      var b = row(r)
      b.at = middle(of: r.effects.count, pitch: b.pitch, lying: lie)
      b.speed = old?.speed ?? Point()
      for i in r.effects.indices { if let p = stood[r.effects[i]] { b.shift[i] = p - b.place(i) } }
      put(b)
    }
    // what is new gets a place: the instruments and Out, then the sounds under them, then the rows
    let meaning = wiring.read()
    let instruments = wiring.order.filter { wiring.things[$0]?.kind == .instrument }
    let places = max(self.seats.count, instruments.count), s = ground(for: places)
    var strangers = 0
    for id in wiring.order {
      guard let t = wiring.things[id], t.kind == .instrument || t.kind == .out, now[id] == nil else { continue }
      let size = feel.size(of: t.kind)
      var at = Point(x: s.maxX - feel.edge - size.w / 2, y: s.mid.y)
      if t.kind == .instrument {
        // (a seat has its place along the top whoever is there; an instrument of no seat comes after them)
        var k = self.seats.firstIndex(of: t.type) ?? -1
        if k < 0 {
          k = self.seats.count + strangers
          strangers += 1
        }
        // (they share the width that Out leaves them, so that what stands under the last one is not in Out's way)
        let cells = max(places, k + 1), wide = s.w - feel.edge - feel.out.w - feel.room
        at = Point(x: s.x + wide * (Double(k) + 0.5) / Double(cells), y: s.y + feel.edge + size.h / 2)
      }
      put(Body(id: id, kind: t.kind, things: [id], at: wished[id] ?? free(at, size, taken, on: s), each: size, pitch: 0, shift: [Point()]))
    }
    let below = s.y + feel.edge + feel.instrument.h + feel.lane
    for id in wiring.order {
      guard let t = wiring.things[id], t.kind == .sound, now[id] == nil else { continue }
      let size = feel.size(of: t.kind), by = meaning.plays.first { $0.sound == id }?.instrument
      let at = Point(x: by.flatMap { now[$0]?.at.x } ?? s.x + feel.edge + size.w / 2, y: below + size.h / 2)
      put(Body(id: id, kind: t.kind, things: [id], at: wished[id] ?? free(at, size, taken, on: s), each: size, pitch: 0, shift: [Point()]))
    }
    for r in wiring.rows where now[r.id] == nil {
      var b = row(r)
      let owner = meaning.owner[r.id]
      b.at = Point(x: owner.flatMap { now[$0]?.at.x } ?? s.x + feel.edge + b.size.w / 2, y: below + feel.sound.h + feel.lane + b.size.h / 2)
      if owner == Wiring.out, let o = now[Wiring.out] { b.at = Point(x: o.frame.x - feel.room - b.size.w / 2, y: o.at.y) }
      b.at = free(b.at, b.size, taken, on: s)
      put(b)
    }
    let holds = wiring.links.filter { $0.kind == .joins }
    bodies = wiring.order.compactMap { wiring.things[$0]?.kind == .effect ? nil : now[$0] }
    for r in wiring.rows {
      guard var b = now[r.id] else { continue }
      b.loose = !holds.contains { r.effects.contains($0.a) || r.effects.contains($0.b) }
      bodies.append(b)
    }
    spots = [:]
    for (i, b) in bodies.enumerated() { for k in b.things.indices { spots[b.things[k]] = Spot(body: i, place: k) } }

    // a rope for every fiber; one that is gone whips back into the corner it came from
    let fibers = wiring.fibers()
    var next: [Rope] = []
    for f in fibers {
      if var r = ropes.first(where: { $0.id == f.id }) {
        if r.a == f.b && r.b == f.a && f.a != f.b {
          // (it is read the other way round now: the light too)
          r.points.reverse()
          r.last.reverse()
          (r.ca, r.cb) = (r.cb, r.ca)
          (r.offA, r.offB) = (r.offB, r.offA)
          (r.a, r.b) = (r.b, r.a)
          r.back.toggle()
        }
        // (an end that is on another thing now finds its corner there)
        if r.a != f.a { r.ca = -1 }
        if r.b != f.b { r.cb = -1 }
        r.a = f.a
        r.b = f.b
        r.kind = f.kind
        next.append(r)
      } else if frame(of: f.a) != nil, frame(of: f.b) != nil {
        var r = laid(Rope(id: f.id, a: f.a, b: f.b, kind: f.kind, points: [], last: [], rest: 0, lit: 0, pulse: 0, back: false, run: 0, ca: -1, cb: -1))
        r.run = r.rest / max(feel.lightSpeed, Tabletop.tiny)
        next.append(r)
      }
    }
    for r in ropes where !fibers.contains(where: { $0.id == r.id }) {
      let n = r.points.count
      guard n > 1 else { continue }
      if spots[r.a] != nil {
        reel(Loose(id: mint(), from: r.a, corner: r.ca, points: r.points, last: r.last, finger: nil, rest: r.rest), speed: (r.points[n - 1] - r.last[n - 1]) * (1 / feel.step))
      } else if spots[r.b] != nil {
        reel(Loose(id: mint(), from: r.b, corner: r.cb, points: r.points.reversed(), last: r.last.reversed(), finger: nil, rest: r.rest), speed: (r.points[0] - r.last[0]) * (1 / feel.step))
      }
    }
    ropes = next

    // the fingers keep what they hold, where it is now
    for i in bodies.indices { bodies[i].held = false }
    for i in fingers.indices {
      switch fingers[i].act {
      case .drag(let thing, let body, _):
        guard let at = spots[thing], !bodies[at.body].held else {
          fingers[i].act = .idle
          continue
        }
        bodies[at.body].held = true
        if bodies[at.body].id != body {
          fingers[i].act = .drag(thing: thing, body: bodies[at.body].id, offset: bodies[at.body].at - toTable(fingers[i].moved ? fingers[i].at : fingers[i].down))
        }
      case .pull(let id):
        if !loose.contains(where: { $0.id == id && spots[$0.from] != nil }) { fingers[i].act = .idle }
      case .pluck(let id):
        if !ropes.contains(where: { $0.id == id }) { fingers[i].act = .idle }
      default:
        break
      }
    }
    loose.removeAll { $0.finger != nil && spots[$0.from] == nil }
    for i in bodies.indices { bodies[i].carried = bodies[i].held && bodies[i].light }
    // (a place kept for a thing that has not come yet is kept on)
    wished = wished.filter { spots[$0.key] == nil }
    seen = wiring
    slots = seek()
    hover(wiring, anew: true)
  }

  private mutating func follow(_ wiring: Wiring) {
    if seen != wiring { sync(with: wiring) }
  }

  private mutating func mint() -> Int {
    made += 1
    return made
  }

  /// The sizes are `feel`'s.
  private mutating func dress() {
    for i in bodies.indices {
      bodies[i].each = feel.size(of: bodies[i].kind)
      bodies[i].pitch = bodies[i].kind == .effect ? feel.slot : 0
    }
  }

  /// The middle of a row of `n` whose effects in the places `at` should stand as near as can be to the points `p`.
  private func middle(of n: Int, pitch: Double, lying lie: [(at: Int, p: Point)]) -> Point {
    let k = Double(max(lie.count, 1))
    let first = lie.reduce(0) { $0 + $1.p.x - Double($1.at) * pitch } / k, y = lie.reduce(0) { $0 + $1.p.y } / k
    return Point(x: first + Double(n - 1) * pitch / 2, y: y)
  }

  /// Where what is new is put: the surface, and when that is too narrow for so many instruments side by side with
  /// Out past them, as much more of the table to its right as it takes. (The page then shows all of it smaller: on an
  /// upright iPad four instruments would else be pushed into lines of their own, with their fibers across each other.)
  private func ground(for places: Int) -> Rect {
    var s = feel.surface
    s.w = max(s.w, Double(places) * (feel.instrument.w + feel.room) + feel.edge + feel.out.w + feel.room)
    return s
  }

  /// A place near `want` where something of that size lies over nothing that is there: along to the right, and then
  /// in the next line of the ground `s`.
  private func free(_ want: Point, _ size: Size, _ taken: [Rect], on s: Rect) -> Point {
    var p = want
    for _ in 0..<Tabletop.tries {
      let r = Rect(mid: p, size: size)
      if !taken.contains(where: { $0.meets(r) }) { return p }
      p.x += size.w + feel.room
      if p.x + size.w / 2 > s.maxX - feel.edge {
        p.x = s.x + feel.edge + size.w / 2
        p.y += size.h + feel.room
      }
    }
    return want
  }

  /// The two corners a fiber runs between: the nearest two, but it stays on those it has until others are clearly nearer.
  private func corners(_ fa: Rect, _ fb: Rect, _ ca: Int, _ cb: Int) -> (Int, Int) {
    let A = fa.corners, B = fb.corners
    var best = Double.infinity, ia = 0, ib = 0
    for i in A.indices {
      for j in B.indices {
        let d = A[i].far(from: B[j])
        if d < best {
          best = d
          ia = i
          ib = j
        }
      }
    }
    if A.indices.contains(ca) && B.indices.contains(cb) && A[ca].far(from: B[cb]) < best + feel.cornerKeep { return (ca, cb) }
    return (ia, ib)
  }

  /// A fiber laid out straight between its two things, at rest.
  private func laid(_ rope: Rope) -> Rope {
    guard let fa = frame(of: rope.a), let fb = frame(of: rope.b) else { return rope }
    var r = rope
    (r.ca, r.cb) = corners(fa, fb, -1, -1)
    let a = fa.corners[r.ca], b = fb.corners[r.cb], n = max(2, feel.fiberPoints)
    r.points = (0..<n).map { a + (b - a) * (Double($0) / Double(n - 1)) }
    r.last = r.points
    r.rest = max(feel.fiberLeast, a.far(from: b) * feel.slack)
    r.offA = Point()
    r.offB = Point()
    return r
  }

  // MARK: a step

  /// So much time went by: the whole steps of it are taken, and what is left is kept for the next time. Hand it the time
  /// from one picture to the next as the screen counts it, not a clock read in between: then every picture gets as many
  /// steps as the last, and nothing stutters.
  @discardableResult
  mutating func pass(_ seconds: Double, wiring: inout Wiring) -> [Event] {
    guard seconds.isFinite, seconds > 0, feel.step > 0 else { return [] }
    owed = min(owed + seconds, max(feel.catchUp, feel.step))
    var events: [Event] = []
    while owed >= feel.step {
      owed -= feel.step
      events += step(wiring: &wiring)
    }
    return events
  }

  /// One step of `feel.step` seconds. The Wiring is changed only when an effect that was held still comes out of its row.
  @discardableResult
  mutating func step(wiring: inout Wiring) -> [Event] {
    follow(wiring)
    var events: [Event] = []
    let dt = feel.step
    clock += dt
    for i in fingers.indices where fingers[i].hold == .waiting && !fingers[i].moved && clock - fingers[i].downClock >= feel.lift {
      lift(i, &wiring, &events)
    }
    drive(dt)
    bump()
    slots = seek()
    ease(dt)
    hover(wiring, anew: false)
    swing(dt, &events)
    return events
  }

  /// An effect that was held still comes out of its row and goes alone, under the finger.
  private mutating func lift(_ i: Int, _ wiring: inout Wiring, _ events: inout [Event]) {
    fingers[i].hold = .passed
    guard case .drag(let thing, _, _) = fingers[i].act, let at = spots[thing], bodies[at.body].kind == .effect, bodies[at.body].things.count > 1 else { return }
    let from = bodies[at.body].id
    guard wiring.takeOut(thing) != nil else { return }
    fingers[i].hold = .lifted
    sync(with: wiring)
    events.append(.lifted(effect: thing, from: from))
  }

  /// The bodies move: one in a hand is pulled to the finger as by a spring, the others slide on and come to rest.
  private mutating func drive(_ dt: Double) {
    for f in fingers {
      guard case .drag(let thing, _, let offset) = f.act, let at = spots[thing] else { continue }
      // (the spring is taken with the speed the step ends on: that holds at any stiffness)
      let goal = toTable(f.moved ? f.at : f.down) + offset, b = bodies[at.body]
      let by = 1 + dt * feel.damping + dt * dt * feel.spring
      bodies[at.body].speed = Point(x: (b.speed.x + dt * feel.spring * (goal.x - b.at.x)) / by, y: (b.speed.y + dt * feel.spring * (goal.y - b.at.y)) / by)
    }
    let keep = exp(-feel.friction * dt)
    for i in bodies.indices {
      if !bodies[i].held {
        var v = bodies[i].speed * keep
        let fast = v.length
        if fast > feel.most { v = v * (feel.most / fast) }
        if fast < feel.still { v = Point() }
        bodies[i].speed = v
      }
      bodies[i].at = bodies[i].at + bodies[i].speed * dt
    }
  }

  /// Bodies that lie over each other are pushed apart, along the side where less of them does, and bounce a little. One
  /// in a hand is not pushed: it pushes. One in the air meets nothing.
  private mutating func bump() {
    for _ in 0..<max(1, feel.bumps) {
      var met = false
      for i in bodies.indices where !bodies[i].carried {
        for j in bodies.indices where j > i && !bodies[j].carried {
          let wi = bodies[i].held ? 0.0 : 1.0, wj = bodies[j].held ? 0.0 : 1.0, sum = wi + wj
          if sum == 0 { continue }
          let a = bodies[i].frame, b = bodies[j].frame
          let dx = b.mid.x - a.mid.x, dy = b.mid.y - a.mid.y
          let ox = (a.w + b.w) / 2 - abs(dx), oy = (a.h + b.h) / 2 - abs(dy)
          if ox <= 0 || oy <= 0 { continue }
          met = true
          let n = ox < oy ? Point(x: dx < 0 ? -1 : 1, y: 0) : Point(x: 0, y: dy < 0 ? -1 : 1), over = min(ox, oy)
          bodies[i].at = bodies[i].at - n * (over * wi / sum)
          bodies[j].at = bodies[j].at + n * (over * wj / sum)
          let toward = (bodies[j].speed.x - bodies[i].speed.x) * n.x + (bodies[j].speed.y - bodies[i].speed.y) * n.y
          if toward < 0 {
            let push = -(1 + feel.bounce) * toward / sum
            bodies[i].speed = bodies[i].speed - n * (push * wi)
            bodies[j].speed = bodies[j].speed + n * (push * wj)
          }
        }
      }
      if !met { break }
    }
  }

  /// Where the effects that are in a hand would be set down: each in the row whose free place is nearest, if one is
  /// near enough.
  private func seek() -> [Slot] {
    var found: [Slot] = []
    for f in fingers where f.moved || f.hold == .lifted {
      guard case .drag(let thing, _, let offset) = f.act, let at = spots[thing], bodies[at.body].carried else { continue }
      let p = toTable(f.moved ? f.at : f.down) + offset
      guard p.real else { continue }
      var best: Slot? = nil, nearest = Double.infinity
      for r in bodies where r.kind == .effect && r.id != bodies[at.body].id && !r.carried && r.things.count < EffectChains.long && r.pitch > 0 {
        // (left of an effect's middle is before it)
        let n = r.things.count, first = r.place(0).x
        let k = Int(max(0, min(Double(n), ((p.x - first) / r.pitch).rounded(.down) + 1)))
        let x = k == 0 ? first - r.pitch : k == n ? first + Double(n) * r.pitch : first + (Double(k) - 0.5) * r.pitch
        let dx = k == 0 ? max(0, x - p.x) : k == n ? max(0, p.x - x) : 0, dy = abs(p.y - r.at.y)
        if dx <= feel.snap && dy <= feel.snap && max(dx, dy) < nearest {
          nearest = max(dx, dy)
          best = Slot(effect: thing, row: r.id, at: k, frame: Rect(mid: Point(x: x, y: r.at.y), size: r.each))
        }
      }
      if let best = best { found.append(best) }
    }
    return found
  }

  /// Each effect goes to its place in its row. A row opens where an effect in a hand would stand between two of its own.
  private mutating func ease(_ dt: Double) {
    let keep = feel.glide > 0 ? exp(-dt / feel.glide) : 0
    for i in bodies.indices {
      let n = bodies[i].things.count, gap = slots.first { $0.row == bodies[i].id }?.at ?? 0
      for k in 0..<n {
        let want = gap > 0 && gap < n ? Point(x: (k < gap ? -0.5 : 0.5) * bodies[i].pitch, y: 0) : Point()
        let s = want + (bodies[i].shift[k] - want) * keep
        bodies[i].shift[k] = s.far(from: want) < feel.there ? want : s
      }
    }
  }

  /// The fibers swing, their ends on their corners; the light runs down the new ones; those let go are reeled in.
  private mutating func swing(_ dt: Double, _ events: inout [Event]) {
    let glide = feel.glide > 0 ? exp(-dt / feel.glide) : 0
    for i in ropes.indices {
      guard let fa = frame(of: ropes[i].a), let fb = frame(of: ropes[i].b) else { continue }
      var r = ropes[i]
      // (an end that goes to another corner starts from where it is, and glides there)
      let (ca, cb) = corners(fa, fb, r.ca, r.cb), n = r.points.count
      if ca != r.ca, n > 0 { r.offA = r.points[0] - fa.corners[ca] }
      if cb != r.cb, n > 0 { r.offB = r.points[n - 1] - fb.corners[cb] }
      (r.ca, r.cb) = (ca, cb)
      r.offA = r.offA.length < feel.there ? Point() : r.offA * glide
      r.offB = r.offB.length < feel.there ? Point() : r.offB * glide
      let a = fa.corners[ca] + r.offA, b = fb.corners[cb] + r.offB
      let want = max(feel.fiberLeast, fa.corners[ca].far(from: fb.corners[cb]) * feel.slack)
      r.rest += (want - r.rest) * (feel.fiberEase > 0 ? 1 - exp(-dt / feel.fiberEase) : 1)
      Tabletop.swing(&r.points, &r.last, from: a, to: b, rest: r.rest, keep: exp(-feel.fiberDrag * dt), feel: feel)
      if r.lit < 1 {
        r.lit = r.run > 0 ? min(1, r.lit + dt / r.run) : 1
        if r.lit >= 1 {
          r.pulse = 1
          events.append(.arrived(fiber: r.id))
        }
      } else if r.pulse > 0 {
        r.pulse = feel.pulse > 0 ? max(0, r.pulse - dt / feel.pulse) : 0
      }
      ropes[i] = r
    }
    var left: [Loose] = []
    for var l in loose {
      let a = frame(of: l.from).flatMap { $0.corners.indices.contains(l.corner) ? $0.corners[l.corner] : nil } ?? l.points[0]
      if let finger = l.finger {
        guard let f = fingers.first(where: { $0.id == finger }) else { continue }
        let b = tip(l, toTable(f.at))
        l.rest = a.far(from: b) * feel.handSlack
        Tabletop.swing(&l.points, &l.last, from: a, to: b, rest: l.rest, keep: exp(-feel.fiberDrag * dt), feel: feel)
      } else {
        l.reel += feel.reel > 0 ? dt / feel.reel : 1
        if l.reel >= 1 { continue }
        Tabletop.swing(&l.points, &l.last, from: a, to: nil, rest: l.rest * (1 - pow(l.reel, feel.reelCurve)), keep: exp(-feel.whipDrag * dt), feel: feel)
      }
      left.append(l)
    }
    loose = left
  }

  /// Where the far end of a fiber in a hand is: at the finger, or on the nearest corner of a thing it may be linked to.
  private func tip(_ l: Loose, _ finger: Point) -> Point {
    guard let over = l.over, l.verdict?.ok == true, let corners = frame(of: over)?.corners else { return finger }
    return corners.min { $0.far(from: finger) < $1.far(from: finger) } ?? finger
  }

  /// One step of a chain of points from `a` to `b`, or with its far end free: each point goes on as it went (less what
  /// `keep` leaves of it) and hangs a little, and then every piece is pulled back to its length, a few times over.
  private static func swing(_ p: inout [Point], _ q: inout [Point], from a: Point, to b: Point?, rest: Double, keep: Double, feel: Feel) {
    let n = p.count, dt = feel.step
    guard n > 1, q.count == n else { return }
    let most = feel.fiberMost * dt, fall = feel.sag * dt * dt
    for i in 1..<(b == nil ? n : n - 1) {
      var step = (p[i] - q[i]) * keep
      let far = step.length
      if far > most { step = step * (most / far) }
      q[i] = p[i]
      p[i] = Point(x: p[i].x + step.x, y: p[i].y + step.y + fall)
    }
    let piece = rest / Double(n - 1)
    for _ in 0..<max(1, feel.fiberRounds) {
      p[0] = a
      if let b = b { p[n - 1] = b }
      for i in 0..<(n - 1) {
        let d = p[i + 1] - p[i], long = d.length
        let wa = i == 0 ? 0.0 : 0.5, wb = i == n - 2 && b != nil ? 0.0 : 0.5, sum = wa + wb
        guard long > tiny, sum > 0 else { continue }
        let off = (long - piece) / long * feel.fiberStiff
        p[i] = p[i] + d * (off * wa / sum)
        p[i + 1] = p[i + 1] - d * (off * wb / sum)
      }
    }
    p[0] = a
    q[0] = a
    if let b = b {
      p[n - 1] = b
      q[n - 1] = b
    }
  }

  /// A fiber is let go with the speed its far end had, and a flick to the side it hangs to: it whips round as it is
  /// reeled in.
  private mutating func reel(_ fiber: Loose, speed: Point, done: Bool = false) {
    var l = fiber
    l.done = done
    l.finger = nil
    l.over = nil
    l.verdict = nil
    l.hint = nil
    l.reel = 0
    let n = l.points.count, dt = feel.step
    guard n > 1, l.last.count == n else { return }
    var v = speed.real ? speed : Point()
    if v.length > feel.fiberMost { v = v * (feel.fiberMost / v.length) }
    l.last[n - 1] = l.points[n - 1] - v * dt
    let along = l.points[n - 1] - l.points[0], long = along.length, half = n / 2
    if long > Tabletop.tiny {
      let side = Point(x: -along.y / long, y: along.x / long), hang = l.points[half] - l.points[0]
      let turn = hang.x * side.x + hang.y * side.y < 0 ? -1.0 : 1.0
      for i in half..<n { l.last[i] = l.last[i] - side * (turn * feel.flick * dt * Double(i - half) / Double(max(1, n - 1 - half))) }
    }
    loose.append(l)
  }

  // MARK: the finger

  /// What lies under a place of the table: the nearest corner within reach (and nearer than the thing's middle, so that
  /// a small thing can still be taken by it), else the thing, else a fiber, else the table.
  private func find(_ p: Point) -> Grab {
    var best = Grab.table, nearest = Double.infinity
    let reach = feel.reach / camera.zoom
    for b in bodies {
      for i in b.things.indices {
        let f = b.frame(i), c = f.corners, mid = f.mid.far(from: p)
        for k in c.indices {
          let d = c[k].far(from: p)
          if d <= reach && d < mid && d < nearest {
            nearest = d
            best = .corner(thing: b.things[i], corner: k)
          }
        }
      }
    }
    if best != .table { return best }
    for b in bodies {
      for i in b.things.indices {
        let f = b.frame(i), d = f.mid.far(from: p)
        if f.holds(p) && d < nearest {
          nearest = d
          best = .thing(b.things[i])
        }
      }
    }
    if best != .table { return best }
    let near = feel.fiberReach / camera.zoom
    for r in ropes {
      let d = Tabletop.far(p, from: r.points)
      if d <= near && d < nearest {
        nearest = d
        best = .fiber(r.id)
      }
    }
    return best
  }

  /// The thing a fiber in a hand is over: the nearest one within reach, but not the one it came out of.
  private func under(_ p: Point, not from: String) -> String? {
    var best: String? = nil, nearest = Double.infinity
    let reach = feel.reach / camera.zoom
    for b in bodies {
      for i in b.things.indices where b.things[i] != from {
        let f = b.frame(i), d = f.mid.far(from: p)
        if f.grown(by: reach).holds(p) && d < nearest {
          nearest = d
          best = b.things[i]
        }
      }
    }
    return best
  }

  /// Between two effects, where the one the fiber came from stands, seen from the other. For all else the rules need
  /// no side.
  private func side(_ a: String, _ b: String, _ wiring: Wiring) -> Wiring.Side? {
    guard wiring.things[a]?.kind == .effect, wiring.things[b]?.kind == .effect, let fa = frame(of: a), let fb = frame(of: b) else { return nil }
    return fa.mid.x < fb.mid.x ? .left : .right
  }

  /// What the fibers in the hands are over, and what the rules say to it.
  private mutating func hover(_ wiring: Wiring, anew: Bool) {
    for i in loose.indices {
      guard let finger = loose[i].finger, let f = fingers.first(where: { $0.id == finger }) else { continue }
      let from = loose[i].from, over = f.moved ? under(toTable(f.at), not: from) : nil, hint = over.flatMap { side(from, $0, wiring) }
      if anew || over != loose[i].over || hint != loose[i].hint {
        loose[i].over = over
        loose[i].hint = hint
        loose[i].verdict = over.map { wiring.verdict(from, $0, hint: hint) }
      }
    }
  }

  /// A finger comes down at a place of the screen. What comes back is what it took hold of: a corner (a fiber comes
  /// out), a thing (it is dragged; an effect with its row, unless it is held still until it comes out), a fiber, or
  /// the table, which it moves. A second finger on the empty table makes the two a pinch.
  @discardableResult
  mutating func down(_ finger: Int, at screen: Point, time: Double, wiring: Wiring) -> Grab {
    follow(wiring)
    guard screen.real else { return .table }
    if fingers.contains(where: { $0.id == finger }) { drop(finger) }
    let p = toTable(screen), grab = find(p)
    var f = Finger(id: finger, grab: grab, act: .idle, down: screen, at: screen, downTime: time, time: time, downClock: clock)
    switch grab {
    case .corner(let thing, let corner):
      let n = max(2, feel.fiberPoints), c = corners(of: thing)
      guard c.indices.contains(corner) else { break }
      let id = mint(), points = [Point](repeating: c[corner], count: n)
      loose.append(Loose(id: id, from: thing, corner: corner, points: points, last: points, finger: finger))
      f.act = .pull(id)
    case .thing(let thing):
      guard let at = spots[thing], !bodies[at.body].held else { break }
      bodies[at.body].held = true
      bodies[at.body].carried = bodies[at.body].light
      f.act = .drag(thing: thing, body: bodies[at.body].id, offset: bodies[at.body].at - p)
    case .fiber(let id):
      f.act = .pluck(id)
    case .table:
      if pinch == nil, let k = fingers.firstIndex(where: { if case .pan = $0.act { return true } else { return false } }) {
        let mid = (fingers[k].at + screen) * 0.5
        pinch = Pinch(a: fingers[k].id, b: finger, grip: toTable(mid), span: fingers[k].at.far(from: screen), zoom: camera.zoom)
        fingers[k].act = .pinch
        f.act = .pinch
      } else if pinch == nil {
        f.act = .pan(grip: p)
      }
    }
    fingers.append(f)
    return grab
  }

  /// A finger moves. What it holds goes with it; a fiber says what it is over (`loose`), an effect in the air where
  /// it would be set down (`slots`). An effect that was held still long enough comes out of its row as it begins to
  /// move, if no step took it out before.
  @discardableResult
  mutating func moved(_ finger: Int, at screen: Point, time: Double, wiring: inout Wiring) -> [Event] {
    follow(wiring)
    var events: [Event] = []
    guard screen.real, let i = fingers.firstIndex(where: { $0.id == finger }) else { return events }
    let was = fingers[i].at, since = time - fingers[i].time
    if since > 0 && since.isFinite {
      let now = (toTable(screen) - toTable(was)) * (1 / since)
      fingers[i].speed = fingers[i].speed + (now - fingers[i].speed) * (feel.fingerEase > 0 ? 1 - exp(-since / feel.fingerEase) : 1)
      fingers[i].time = time
    }
    fingers[i].at = screen
    if !fingers[i].moved && screen.far(from: fingers[i].down) > feel.slop {
      if fingers[i].hold == .waiting && time - fingers[i].downTime >= feel.lift { lift(i, &wiring, &events) }
      fingers[i].hold = fingers[i].hold == .waiting ? .passed : fingers[i].hold
      fingers[i].moved = true
    }
    switch fingers[i].act {
    case .pan(let grip):
      hold(grip, under: screen)
    case .pinch:
      guard let two = pinch, let a = fingers.first(where: { $0.id == two.a }), let b = fingers.first(where: { $0.id == two.b }) else { break }
      if two.span > Tabletop.tiny { camera.zoom = zoomed(two.zoom * a.at.far(from: b.at) / two.span) }
      hold(two.grip, under: (a.at + b.at) * 0.5)
    case .drag:
      slots = seek()
    case .pull:
      hover(wiring, anew: false)
    case .pluck(let id):
      guard fingers[i].moved, let r = ropes.firstIndex(where: { $0.id == id }) else { break }
      let p = toTable(screen), way = p - toTable(was), n = ropes[r].points.count
      for k in 1..<max(1, n - 1) {
        let d = ropes[r].points[k].far(from: p)
        if d < feel.pluckNear { ropes[r].points[k] = ropes[r].points[k] + way * ((1 - d / feel.pluckNear) * feel.pluckShare) }
      }
    case .idle:
      break
    }
    return events
  }

  /// A finger goes up. A fiber over a thing is linked to it if the rules say so (`Wiring.connect`), and light runs down
  /// it; over nothing, or refused, it whips back into its corner. An effect in the air over a place in a row is set
  /// down there (`Wiring.insert`). A thing that moves slides on.
  @discardableResult
  mutating func up(_ finger: Int, at screen: Point, time: Double, wiring: inout Wiring) -> [Event] {
    var events = moved(finger, at: screen, time: time, wiring: &wiring)
    guard let i = fingers.firstIndex(where: { $0.id == finger }) else { return events }
    let f = fingers.remove(at: i)
    switch f.act {
    case .idle:
      break
    case .pan:
      if !f.moved { events.append(.tapped(f.grab)) }
    case .pinch:
      // (the finger that stays goes on moving the table)
      pinch = nil
      if let k = fingers.firstIndex(where: { $0.act == .pinch }) { fingers[k].act = .pan(grip: toTable(fingers[k].at)) }
    case .pluck:
      if !f.moved { events.append(.tapped(f.grab)) }
    case .drag(let thing, _, _):
      guard let at = spots[thing] else { break }
      bodies[at.body].held = false
      bodies[at.body].carried = false
      if !f.moved && f.hold != .lifted {
        events.append(.tapped(f.grab))
      } else if let slot = slots.first(where: { $0.effect == thing }), wiring.insert(thing, into: slot.row, at: slot.at) {
        sync(with: wiring)
        events.append(.snapped(effect: thing, row: slot.row, at: slot.at))
      } else {
        events.append(.putDown(thing))
      }
      slots = seek()
    case .pull(let id):
      guard let k = loose.firstIndex(where: { $0.id == id }) else { break }
      let l = loose.remove(at: k), speed = f.speed
      guard f.moved else {
        events.append(.tapped(f.grab))
        break
      }
      guard let to = l.over else {
        reel(l, speed: speed)
        events.append(.letGo(from: l.from))
        break
      }
      switch wiring.connect(l.from, to, hint: l.hint) {
      case .refused(let no):
        reel(l, speed: speed)
        events.append(.refused(from: l.from, to: to, no))
      case .means(let yes):
        sync(with: wiring)
        if let r = ropes.firstIndex(where: { $0.id == yes.fiber }) {
          // the fiber that was in the hand is the new one, and light runs down it
          let turned = ropes[r].a != l.from
          ropes[r].points = turned ? l.points.reversed() : l.points
          ropes[r].last = turned ? l.last.reversed() : l.last
          ropes[r].rest = max(l.rest, Tabletop.tiny)
          let set = nearest(l.points[l.points.count - 1], of: to)
          (ropes[r].ca, ropes[r].cb) = turned ? (set, l.corner) : (l.corner, set)
          // (an end that is not on its corner yet glides on to it)
          let ca = corners(of: ropes[r].a), cb = corners(of: ropes[r].b), n = ropes[r].points.count
          ropes[r].offA = ca.indices.contains(ropes[r].ca) ? ropes[r].points[0] - ca[ropes[r].ca] : Point()
          ropes[r].offB = cb.indices.contains(ropes[r].cb) ? ropes[r].points[n - 1] - cb[ropes[r].cb] : Point()
          ropes[r].lit = 0
          ropes[r].pulse = 0
          ropes[r].back = feel.lightFromTheHand && !turned
          ropes[r].run = max(ropes[r].rest, feel.fiberLeast) / max(feel.lightSpeed, Tabletop.tiny)
        } else {
          // (an effect snapped on to a row: no fiber stays)
          reel(l, speed: speed, done: true)
        }
        events.append(.linked(from: l.from, to: to, yes, fiber: yes.fiber))
      }
    }
    return events
  }

  /// A touch was taken away (the system wanted it): what the finger held is let go, and nothing is linked or set down.
  mutating func cancel(_ finger: Int) { drop(finger) }

  private mutating func drop(_ finger: Int) {
    guard let i = fingers.firstIndex(where: { $0.id == finger }) else { return }
    let f = fingers.remove(at: i)
    switch f.act {
    case .pinch:
      pinch = nil
      if let k = fingers.firstIndex(where: { $0.act == .pinch }) { fingers[k].act = .pan(grip: toTable(fingers[k].at)) }
    case .drag(let thing, _, _):
      if let at = spots[thing] {
        bodies[at.body].held = false
        bodies[at.body].carried = false
      }
      slots = seek()
    case .pull(let id):
      if let k = loose.firstIndex(where: { $0.id == id }) { reel(loose.remove(at: k), speed: Point()) }
    default:
      break
    }
  }

  /// Which corner of a thing is nearest to a place.
  private func nearest(_ p: Point, of thing: String) -> Int {
    let c = corners(of: thing)
    return c.indices.min { c[$0].far(from: p) < c[$1].far(from: p) } ?? 0
  }

  // MARK: along a fiber

  /// How long a line through these points is.
  fileprivate static func length(_ points: [Point]) -> Double {
    var sum = 0.0
    for i in points.indices.dropFirst() { sum += points[i].far(from: points[i - 1]) }
    return sum
  }

  /// The place so far along a line through these points: 0 its first, 1 its last.
  fileprivate static func along(_ points: [Point], _ share: Double) -> Point {
    guard let first = points.first, let end = points.last else { return Point() }
    var left = max(0, min(1, share)) * length(points)
    if left <= 0 { return first }
    for i in points.indices.dropFirst() {
      let piece = points[i].far(from: points[i - 1])
      if left <= piece && piece > tiny { return points[i - 1] + (points[i] - points[i - 1]) * (left / piece) }
      left -= piece
    }
    return end
  }

  /// How far a place is from a line through these points.
  private static func far(_ p: Point, from points: [Point]) -> Double {
    var best = points.first.map { $0.far(from: p) } ?? Double.infinity
    for i in points.indices.dropFirst() {
      let a = points[i - 1], way = points[i] - a, long = way.x * way.x + way.y * way.y
      let t = long > tiny ? max(0, min(1, ((p.x - a.x) * way.x + (p.y - a.y) * way.y) / long)) : 0
      best = min(best, (a + way * t).far(from: p))
    }
    return best
  }
}
