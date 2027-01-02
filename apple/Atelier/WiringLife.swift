// ATELIER for the iPad – the wiring page between two pictures: when what the hands changed goes into the song and onto
// the stage, when a song that something else changed is laid on the table again, when the desk is told what the song
// keeps of the table, and what the line under the tabs says.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/WiringLifeTests.swift), against a desk that is made up.
// The page itself (WiringPage.swift) hands it the time of each picture and the fingers, and draws what it has.

import Foundation
import GlowKit

/// What the wiring page needs of the desk it is on (StageDesk).
protocol WiringHome: AnyObject {
  /// The song as the stage has it now; nil: the stage is not there yet.
  var songNow: SongBody? { get }
  /// What the line under the tabs says; "": what the page says when nothing is happening (`WiringPlan.rest`).
  var shown: String { get set }
  /// The name of one of the engine's own sounds.
  func ownName(_ sound: Int) -> String?
  /// The rows of effects and the cables are to be as the table has them.
  func stand(_ rows: EffectChains, _ strung: Cables)
  /// Who plays what is to be as the table has it: these steps, in this order.
  func stand(_ steps: [Wiring.Song.Asked.Step])
  /// What the song keeps of the table besides what it says itself is this now: the table as the hands left it, and
  /// where each thing lies (`SongBody.wiring`).
  func stand(_ kept: Wiring.Kept)
}

/// What the page keeps for as long as the app runs: the table as the hands left it, and the list beside it. Nothing of
/// it is published: the page draws it picture by picture, and what the desk has to know is told between two pictures.
final class WiringLife {
  typealias Point = Tabletop.Point

  /// The four players: all of them are on the table (a seat that no instrument is at is played on the glass).
  static let seats: [Wiring.Def?] = (0..<GlowStage.tracks).map { Wiring.Def(kind: .instrument, type: "player/\($0)", name: Seats.name($0)) }
  /// The song is held against the table every so many pictures: three times a second.
  static let looks = 20

  /// The modules that are built into the app.
  let modules: [GlowInstrument]
  private(set) var plan: WiringPlan?
  private(set) var list: WiringList
  /// How something is done right after a picture, and not in it (a picture is drawn while the screen is being laid
  /// out: what changes the desk then would change what is being drawn).
  var soon: (@escaping () -> Void) -> Void = { DispatchQueue.main.async(execute: $0) }
  /// When the last picture was drawn, how many there were, and whether the desk is about to be told something.
  private var last: Double?
  private var pictures = 0
  private var telling = false

  init(modules: [GlowInstrument]) {
    self.modules = modules
    list = WiringList(WiringShelf.list(modules), page: Tabletop.Size(w: 0, h: 0))
  }

  /// What a word of the song is on the table.
  private func says(_ home: WiringHome) -> (String) -> Wiring.Def {
    let modules = self.modules
    return { [weak home] word in WiringShelf.says(word, own: { home?.ownName($0) }, module: { id in modules.first { $0.id == id } }) }
  }

  /// A picture is about to be drawn, at this time, on a page of this size: the table moves on by the time that went
  /// by. (Called while the page draws: nothing here changes the desk. What does is done right after, in `tell`.)
  func picture(_ now: Double, _ page: Tabletop.Size, _ home: WiringHome) {
    if list.page != page {
      list.page = page
      plan?.fit(list.table)
    }
    if plan == nil, list.table.w > 0, list.table.h > 0, let song = home.songNow {
      plan = WiringPlan(song: song, seats: WiringLife.seats, says: says(home), surface: list.table)
    }
    // (a time that is no number is no time: nothing moves, and the next picture counts from the last good one. How
    // much of a long wait the table takes is its own to say, and it takes none of a clock that went back: Tabletop.pass)
    if now.isFinite {
      plan?.pass(last.map { now - $0 } ?? 0)
      last = now
    }
    pictures += 1
    guard let p = plan, !telling else { return }
    // (the song is written when the hands are off the table, and held against the table a few times a second)
    guard WiringLife.line(p) != home.shown || p.idle && (p.changed || pictures % WiringLife.looks == 0) else { return }
    telling = true
    soon { [weak self, weak home] in
      guard let self = self else { return }
      self.telling = false
      if let home = home { self.tell(home) }
    }
  }

  /// The line as the desk has it: the page's own words for "nothing is happening" are the desk's to say.
  private static func line(_ p: WiringPlan) -> String { p.line.text == WiringPlan.rest ? "" : p.line.text }

  /// Between two pictures, with no finger on the table: a song that something else changed is laid on the table
  /// again; else what the hands changed goes into the song and onto the stage. Once nothing on the table moves, the
  /// song keeps it as it lies. And the desk has the page's line.
  private func tell(_ home: WiringHome) {
    guard var p = plan else { return }
    if p.idle, var song = home.songNow {
      if !p.follows(song) {
        // (something else changed the song: another page, a letter of the loops, a stage that did not do what it was
        // asked. The table is the song's again, and what the hands did meanwhile is not written over it)
        plan = p.again(song: song, says: says(home))
      } else if p.changed {
        if let asked = p.write(into: &song) {
          plan = p
          home.stand(song.chains, song.cables)
          home.stand(asked.steps(from: song))
        } else {
          // (a table that fits no song)
          plan = p.again(song: song, says: says(home))
        }
      }
      if let now = plan, now.still {
        let kept = now.kept
        if kept != song.wiring { home.stand(kept) }
      }
    }
    if let p = plan, WiringLife.line(p) != home.shown { home.shown = WiringLife.line(p) }
  }

  // MARK: the hands (the page's own points)

  func down(_ finger: Int, at: Point, time: Double) {
    if plan != nil { list.down(finger, at: at, time: time, plan: &plan!) }
  }
  func moved(_ finger: Int, at: Point, time: Double) {
    if plan != nil { list.moved(finger, at: at, time: time, plan: &plan!) }
  }
  func up(_ finger: Int, at: Point, time: Double) {
    if plan != nil { list.up(finger, at: at, time: time, plan: &plan!) }
  }
  func cancel(_ finger: Int) {
    if plan != nil { list.cancel(finger, plan: &plan!) }
  }
  /// All of the table on the page again.
  func seeAll() { plan?.seeAll(in: list.table) }
  /// The page is gone from the screen, or the song is about to leave the desk: the time that goes by until the page
  /// is drawn again is none of the table's. And the song keeps the table as it lies now, though something on it may
  /// still be on its way: the song is held against the table only a few times a second, and not at all while the page
  /// is away. (Not a table that says what no song has yet: that is written first, when the page is back.)
  func rest(_ home: WiringHome? = nil) {
    last = nil
    guard let p = plan, p.idle, !p.changed, let home = home, let song = home.songNow, p.follows(song) else { return }
    let kept = p.kept
    if kept != song.wiring { home.stand(kept) }
  }
  /// Another song is on the desk: its table is laid when the page is next drawn, of that song alone, and no finger
  /// has hold of anything. (Laid again as for a song that something else changed, what waited on the last song's table
  /// would be on this one's.)
  func forget() {
    plan = nil
    list.letGo()
  }
  /// The table in words, for a person who does not see it.
  var words: String { plan?.wiring.inWords().joined(separator: " ") ?? "" }
}
