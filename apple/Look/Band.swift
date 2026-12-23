// The look of both apps – the four players as they sound: what each one's face remembers of its loop, stepped once for
// everything that shows it (the stage, the rail beside a page, the loops).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here.

import Foundation

final class Band {
  static let players = 4

  /// What the engine says of each player now. Read at every step.
  var now: (() -> [FaceLife.Now])?
  /// The pictures of their sounds; nil: not measured yet.
  var pictures: (() -> [SoundPicture?])?
  /// A player's loop was made just now.
  var closed: ((Int) -> Void)?
  /// Each player's twelve loops. Read at every step.
  var sets: (() -> [LoopSet])?
  /// A player is at the empty place where a new loop was asked for (`shelf`): it is recorded now.
  var lay: ((Int) -> Void)?
  /// The loops that wait.
  var shelf = LoopShelf(tracks: Band.players)
  private(set) var parts: [LoopSet] = []

  private(set) var faces = [FaceLife](repeating: FaceLife(), count: Band.players)
  /// How strongly each sounds, for the light it throws: up at once, down softly.
  private(set) var glow = [Double](repeating: 0, count: Band.players)
  private(set) var muted = [Bool](repeating: false, count: Band.players)
  private(set) var loops = [FaceLife.Loop](repeating: FaceLife.Loop(), count: Band.players)
  private(set) var running = false
  private var clock = 0.0
  private var asked = 99.0
  private var still = true

  /// Up to this moment (any clock in seconds). Several views may call it in one frame: only the first moves it on. True:
  /// nothing of it moves.
  @discardableResult
  func step(_ time: Double) -> Bool {
    guard time - clock > 0.004 || time < clock else { return still }
    let dt = clock > 0 && time > clock ? min(0.1, time - clock) : 1.0 / 60
    clock = time
    guard let all = now?(), all.count == Band.players else { return true }
    still = true
    asked += dt
    parts = sets?() ?? []
    if let t = shelf.follow(parts, faces: &faces) { lay?(t) }
    for t in 0..<Band.players {
      let s = faces[t].step(all[t], dt: dt, clock: time, asked: asked)
      if s.closed {
        asked = 0
        closed?(t)
      }
      if !s.still { still = false }
      muted[t] = all[t].muted
      loops[t] = all[t].loop
      running = all[t].running
      let target = all[t].muted ? 0 : min(1, sqrt(max(0, all[t].peak)) * 1.2)
      glow[t] = target > glow[t] ? target : glow[t] * pow(0.88, dt * 60)
      if glow[t] < 0.01 { glow[t] = 0 } else { still = false }
    }
    return still
  }

  /// A player's loop as a tile: how it stands and its notes. `count`: the beats of count-in still to go.
  func tile(_ t: Int, count: Int) -> (state: TileLight.State, ring: [LoopEar.Step]) {
    let loop = loops[t], face = faces[t], ring = face.ear.ring
    switch loop.state {
    case .empty: return (.empty(selected: !loops.contains { $0.state == .armed || $0.state == .rec || $0.state == .dub }), ring)
    case .armed: return (.waits(count: count), ring)
    case .rec: return (.records(at: face.place), face.laid(loop))
    case .dub: return (running ? .adds(at: face.place) : .stopped, ring)
    case .play: return (muted[t] ? .muted : running ? .plays(at: face.place) : .stopped, ring)
    }
  }

  /// One of a player's twelve loops as a tile. `near`: how near the bar line is where others come in (Parts.near).
  func place(_ t: Int, _ row: Int, near: Double?, count: Int) -> (state: TileLight.State, ring: [LoopEar.Step]) {
    switch Parts.place(parts, t, row) {
    case .at:
      let one = tile(t, count: count)
      // (the long tile beside it asks for a first loop already)
      if case .empty(let asks) = one.state { return (.empty(selected: asks && parts[t].bars.contains { $0 > 0 }), []) }
      return one
    case .free(let first): return (.empty(selected: first && !parts.contains { $0.lays }), [])
    case .waits: return (.rests, shelf.drawn[t][row] ?? [])
    // (while its player is being recorded it waits for more than the bar line)
    case .comes(let lays): return (.comes(parts[t].lays ? 0 : near ?? 0, lays: lays), shelf.drawn[t][row] ?? [])
    }
  }
}

/// The players' pictures as dots, made again only when a sound or its size changed.
struct Wardrobe {
  private struct Dressed {
    var picture: SoundPicture?
    var rings = 0
    var dots: [SoundPicture.Dot] = []
  }
  private var all = [Dressed](repeating: Dressed(), count: Band.players)

  mutating func dots(_ t: Int, _ picture: SoundPicture?, radius: Double) -> [SoundPicture.Dot] {
    let rings = SoundPicture.rings(radius: radius)
    if picture != all[t].picture || rings != all[t].rings {
      all[t] = Dressed(picture: picture, rings: rings, dots: picture?.dots(rings: rings) ?? [])
    }
    return all[t].dots
  }
}
