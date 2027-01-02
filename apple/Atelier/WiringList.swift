// ATELIER for the iPad – the list of modules at the left of the wiring table and the hands on the whole page, with
// nothing of a screen in it: a finger that begins on the list moves it up and down, or carries a module onto the table
// at once; one that begins on the table is the table's, and what it carries over the list is put away there.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
//
// The page is the list and, at its right, the table (WiringPlan.swift, whose points begin at the list's right edge).
// The screen hands every touch on the page to `down`, `moved`, `up` and `cancel` here, in the page's own points.
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/WiringListTests.swift).

import Foundation

struct WiringList: Equatable {
  typealias Point = Tabletop.Point
  typealias Rect = Tabletop.Rect

  /// A module of the list as the page draws it, in the page's points.
  struct Row: Equatable {
    /// Its place in `entries`.
    let entry: Int
    let name: String
    let isEffect: Bool
    let frame: Rect
    /// A finger has it, on its way to the table.
    let carried: Bool
  }
  /// A module on its way to the table: which, where the finger is, and whether letting go there sets it on the table.
  struct Carry: Equatable {
    let entry: Int
    let at: Point
    let lands: Bool
  }

  let entries: [WiringShelf.Entry]
  /// How wide the list is, how high a row, and the room between two rows.
  static let width = 176.0, row = 46.0, gap = 6.0
  /// How far a finger goes before it is known what it does.
  static let slack = 10.0
  /// How much of the screen the page has: the list down its left side, the table in the rest.
  var page: Tabletop.Size { didSet { scroll = held(scroll) } }
  /// How far the list was moved up.
  private(set) var scroll = 0.0

  private enum Does: Equatable { case waits, scrolls, carries, table }
  private struct Finger: Equatable {
    var last: Point
    let start: Point
    /// The module it came down on; nil: on none.
    let entry: Int?
    var does: Does
  }
  private var fingers: [Int: Finger] = [:]

  init(_ entries: [WiringShelf.Entry], page: Tabletop.Size) {
    self.entries = entries
    self.page = page
  }

  /// How much of the page the table has: what a WiringPlan is told.
  var table: Tabletop.Size { Tabletop.Size(w: max(0, page.w - WiringList.width), h: page.h) }
  /// A place of the page as the table has it.
  static func onTable(_ at: Point) -> Point { Point(x: at.x - width, y: at.y) }
  private func held(_ s: Double) -> Double {
    let all = WiringList.gap + Double(entries.count) * (WiringList.row + WiringList.gap)
    return s.isFinite && page.h.isFinite ? min(max(0, all - page.h), max(0, s)) : 0
  }
  private func frame(_ i: Int) -> Rect {
    Rect(x: WiringList.gap, y: WiringList.gap + Double(i) * (WiringList.row + WiringList.gap) - scroll, w: WiringList.width - 2 * WiringList.gap, h: WiringList.row)
  }

  // MARK: what there is to draw

  /// The modules that are on the page now, from the top.
  var rows: [Row] {
    let taken = carried.map { $0.entry }
    return entries.indices.compactMap { i in
      let f = frame(i)
      guard f.maxY > 0, f.y < page.h else { return nil }
      return Row(entry: i, name: entries[i].name, isEffect: entries[i].isEffect, frame: f, carried: taken.contains(i))
    }
  }
  /// The modules that fingers carry to the table, in the order of the fingers' numbers.
  var carried: [Carry] {
    fingers.sorted { $0.key < $1.key }.compactMap { f in
      guard f.value.does == .carries, let e = f.value.entry else { return nil }
      return Carry(entry: e, at: f.value.last, lands: f.value.last.x >= WiringList.width)
    }
  }
  /// There is more of the list above, and below.
  var more: (above: Bool, below: Bool) { (scroll > 0.5, held(scroll + 1) > scroll + 0.5) }

  // MARK: the hands

  /// A finger comes down at a place of the page.
  mutating func down(_ finger: Int, at: Point, time: Double, plan: inout WiringPlan) {
    guard at.real else { return }
    if at.x < WiringList.width {
      fingers[finger] = Finger(last: at, start: at, entry: entries.indices.first { frame($0).holds(at) }, does: .waits)
    } else {
      fingers[finger] = Finger(last: at, start: at, entry: nil, does: .table)
      plan.down(finger, at: WiringList.onTable(at), time: time)
    }
  }
  /// It moves: up and down, the list moves with it; across to the table from a module, it takes the module along.
  mutating func moved(_ finger: Int, at: Point, time: Double, plan: inout WiringPlan) {
    guard at.real, var f = fingers[finger] else { return }
    if f.does == .table {
      plan.moved(finger, at: WiringList.onTable(at), time: time, off: at.x < WiringList.width)
    } else {
      let d = at - f.start
      if f.does == .waits, (d.x * d.x + d.y * d.y).squareRoot() > WiringList.slack { f.does = f.entry != nil && d.x > abs(d.y) ? .carries : .scrolls }
      if f.does == .scrolls { scroll = held(scroll - (at.y - f.last.y)) }
    }
    f.last = at
    fingers[finger] = f
  }
  /// It goes up. A module that was carried onto the table stands where it was let go, and one that was only tapped
  /// where the table has room for it, as near its middle as that is: the id of what stands there. (A sound that is on the table already stays
  /// where it is: its id.) Let go over the list, a module that was carried is not dropped.
  @discardableResult
  mutating func up(_ finger: Int, at: Point, time: Double, plan: inout WiringPlan) -> String? {
    guard let f = fingers.removeValue(forKey: finger) else { return nil }
    let at = at.real ? at : f.last
    switch f.does {
    case .table:
      plan.up(finger, at: WiringList.onTable(at), time: time, off: at.x < WiringList.width)
      return nil
    case .waits:
      guard let e = f.entry else { return nil }
      let room = plan.free(for: entries[e].def.kind, in: table)
      return plan.drop(entries[e].def, at: room)
    case .carries:
      guard at.x >= WiringList.width, let e = f.entry else { return nil }
      return plan.drop(entries[e].def, at: WiringList.onTable(at))
    case .scrolls:
      return nil
    }
  }
  /// The touch was taken away: nothing is dropped, linked or put away.
  mutating func cancel(_ finger: Int, plan: inout WiringPlan) {
    if fingers.removeValue(forKey: finger)?.does == .table { plan.cancel(finger) }
  }
  /// The table is another one now: no finger carries a module, and what a finger that is still down does is nothing.
  mutating func letGo() { fingers = [:] }
}
