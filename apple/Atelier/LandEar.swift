// ATELIER for the iPad – who listens for the sound's page: on a queue of its own it plays what the player in front plays and hears
// what each touch adds (GlowLand); the screen takes what it has with each picture it draws.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation
import GlowKit

final class LandEar {
  /// All that decides how the sound in front sounds.
  struct Sound: Equatable {
    var key: SoundKey
    /// A module's own knobs that were turned (SynthKnobs).
    var turned: [String: Double] = [:]
  }

  private let queue = DispatchQueue(label: "the land of a sound", qos: .userInteractive)
  // (the queue's)
  private var land: GlowLand?
  private var row = GlowLand.Row()
  private var plays: Sound?
  /// It has a sound to listen to.
  private var ready = false

  // (both sides', under the lock)
  private let lock = NSLock()
  private var heard: (row: GlowLand.Row, top: Double)?
  private var laid: [GlowLand.Row]?
  private var asked = 0
  private var atWork = false
  private var owed = 0.0
  private func locked<T>(_ work: () -> T) -> T {
    lock.lock()
    defer { lock.unlock() }
    return work()
  }

  // MARK: from the screen

  /// Another sound, or the same with its knobs or touches turned. `portrait`: the land is to show it before it is played.
  func wear(_ sound: Sound, mine: GlowPackSound?, knobs: [Double], ways: [GlowWay], portrait: Bool) {
    let my = locked { () -> Int in
      asked += 1
      return asked
    }
    queue.async { [weak self] in self?.dress(my, sound, mine, knobs, ways, portrait) }
  }
  /// The page went away: the copies of the engine are free for others again.
  func close() {
    locked { asked += 1 }
    queue.async { [weak self] in
      guard let self = self else { return }
      (self.land, self.plays, self.ready) = (nil, nil, false)
      self.locked { (self.heard, self.laid) = (nil, nil) }
    }
  }

  /// A picture is drawn, `dt` seconds after the last one: what the player plays now is heard. -> what was heard last, and a portrait
  /// if one was made. (Whoever is behind makes up for it in one go.)
  func frame(_ picture: [Float], track: Int, dt: Double) -> (row: (row: GlowLand.Row, top: Double)?, laid: [GlowLand.Row]?) {
    let (out, free) = locked { () -> ((row: (row: GlowLand.Row, top: Double)?, laid: [GlowLand.Row]?), Bool) in
      let got = (row: heard, laid: laid), idle = !atWork
      (heard, laid) = (nil, nil)
      owed += dt
      atWork = true
      return (got, idle)
    }
    if free { queue.async { [weak self] in self?.listen(picture, track) } }
    return out
  }

  // MARK: on the queue

  private func listen(_ picture: [Float], _ track: Int) {
    let dt = locked { () -> Double in
      let s = owed
      owed = 0
      return s
    }
    var top = 0.0
    if ready, let land = land {
      land.follow(picture, track: track)
      top = land.step(dt, into: &row)
    }
    locked {
      heard = (row, top)
      atWork = false
    }
  }

  private func dress(_ my: Int, _ sound: Sound, _ mine: GlowPackSound?, _ knobs: [Double], _ ways: [GlowWay], _ portrait: Bool) {
    guard locked({ asked == my || plays != sound }) else { return }       // (a newer one of the same sound is on its way)
    if land == nil {
      land = GlowLand(sampleRate: 48_000)
      plays = nil
    }
    guard let land = land else { return }
    if plays != sound {
      (ready, row) = (false, GlowLand.Row())
      switch sound.key {
      case .builtIn(let n): land.play(sound: n)
      case .mine:
        guard let mine = mine, let made = try? GlowLibrary.prepare(mine, budget: 24 * 1_048_576) else { return plays = nil }
        made.hand?.wear(sound.turned)
        guard land.play(made) else { return plays = nil }
      }
      plays = sound
      ready = true
    }
    land.set(knobs: knobs, ways: ways)
    guard portrait, locked({ asked == my }) else { return }
    let rows = land.portrait(rows: LandPicture.deep, perSecond: LandPicture.perSecond)
    locked { laid = rows }
  }
}
