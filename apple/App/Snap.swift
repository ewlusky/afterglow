// AFTERGLOW for the iPhone – what plays, as the engine pictures it for the screens.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// The engine hands the screens a picture of floats about 125 times a second (ipad/core/glue.c g_snap has its layout;
// ipad/core/engine.js readSnap reads it for the pages, and this is the same reading).

import Foundation
import GlowKit

/// The player's events (app/ag_play.h PE_*). The numbers are generated: apple/tools/hubgen.py -> GlowHub.gen.swift.
enum PE {
  static let select = HubPE.select
  static let sustain = HubPE.sustain
  static let trackOff = HubPE.trackOff
  static let demo = HubPE.demo
  static let rec = HubPE.rec
  static let undo = HubPE.undo
  static let clear = HubPE.clear
  static let clearAll = HubPE.clearAll
  static let btnPlay = HubPE.btnPlay
  static let panic = HubPE.panic
  /// (AG_GROOVE) the drummer plays (1) or stops (0), and a fill while it is held (App/Beat.swift)
  static let groove = HubPE.groove
  static let fill = HubPE.fill
  /// (the native engine's loop slots, AG_LOOP_SLOTS) a track's slot in on the next bar line; a set of them
  static let queue = HubPE.queue
  static let queueSet = HubPE.queueSet
  /// "Keep that": what was just played on a track becomes a loop
  static let keep = HubPE.keep
  /// a slot's loop goes, the one that plays or one that waits
  static let clearSlot = HubPE.clearSlot
  /// the last change to the loops undone (0), or done again (1)
  static let step = HubPE.step
  /// right after a Keep that which set the speed: the one there was before
  static let stay = HubPE.stay
}

/// A track's loop (app/ag_play.h AGL_*): none; the count-in runs; its first take is laid; it plays; a layer is laid.
enum LoopState: Int {
  case empty = 0, armed, rec, play, dub
}

/// What plays, at one moment.
struct Snap {
  struct Voice {
    let track: Int
    let note: Int
    let amp: Float
  }

  struct Loop: Equatable {
    var state: LoopState = .empty
    var bars = 0
    var layers = 0
    /// How far round it is, 0 ..< 1.
    var pos: Double = 0
  }

  var voices: [Voice] = []
  var sustain = false
  /// Each track's loudest moment just past, 0 ..< 1 and more.
  var peak: [Float] = [0, 0, 0, 0]
  /// The clock: it runs, the beat (1 ... 4), beats of count-in to go, the bar.
  var running = false
  /// The drummer plays (App/Beat.swift).
  var groove = false
  var beat = 1
  var count = 0
  var bar = 1
  /// The track whose loop is being laid (-1: none) and the bar its first take closes on (0: open).
  var recording = -1
  var target = 0
  /// Loop memory used, 0 ... 100.
  var memory = 0
  var loops: [Loop] = Array(repeating: Loop(), count: 4)
  /// The player's last message (app/ag_play.h SAY_*), its argument, and how many it has said so far.
  var say = 0
  var sayArg = 0
  var sayCount = 0
  /// The phrase plays (PLAY with no loop: what the sound is, heard without a pad).
  var phrase = false
  /// Each track's loop slots (the native engine's, AG_LOOP_SLOTS): the bars of each (0: empty), the one it plays and
  /// the one queued for the next bar line (-1: none).
  var slotBars: [[Int]] = Array(repeating: Array(repeating: 0, count: 12), count: 4)
  var slot: [Int] = [0, 0, 0, 0]
  var queued: [Int] = [-1, -1, -1, -1]
  /// Beats to the bar line where what is queued comes in (-1: nothing queued, or the clock stopped).
  var toSwitch: Double = -1
  /// The first loop's bars (every loop goes round in that many, or 2, 4 or 8 times as many; 0: no loop yet).
  var firstBars = 0
  /// The bars the take being laid closes on (if REC came now, or as REC set them; 0: none laid).
  var takeBars = 0
  /// The track whose take begins when the one being laid closes (REC handed over; -1: none).
  var next = -1
  /// The last change to the loops, of any instrument, can be undone; the last one undone can be done again.
  var canUndo = false
  var canRedo = false
  /// The speed the player itself set last (Keep that found it, or Undo put it back), and how often it did.
  var foundTempo = 0.0
  var foundCount = 0
  /// Right after a Keep that which found the speed: the one there was before (0: there is nothing to go back to).
  var tempoBefore = 0.0

  init() {}

  /// The engine's floats read. `voices` and `fxSlots` are the engine's own counts (GS_N_VOICES, GS_N_FX_SLOTS).
  init?(_ s: [Float], voices nv: Int, fxSlots: Int) {
    // (16 at the head, 8 a voice, 2 an FX slot, 3 the arp's layers, 5 the timing; then 4 peaks, 1, 4 the groove, 3
    // the clock, 2 the count-in, 7 the loops' own, 4 a track, 2 at the end: within glue.c's SNAP_TAIL)
    let need = 16 + nv * 8 + fxSlots * 2 + 3 + 5 + 14 + 7 + 4 * 4 + 2
    guard s.count >= need else { return nil }
    let i = { (k: Int) -> Int in Int(s[k]) }
    sustain = s[4] != 0
    var o = 16
    for _ in 0..<nv {
      if s[o] >= 0 && s[o + 1] >= 0 { voices.append(Voice(track: Int(s[o]), note: Int(s[o + 1]), amp: s[o + 5])) }
      o += 8
    }
    o += fxSlots * 2 + 3 + 5
    peak = [s[o], s[o + 1], s[o + 2], s[o + 3]]
    groove = s[o + 5] != 0
    running = s[o + 9] != 0
    beat = i(o + 10)
    count = i(o + 12)
    bar = i(o + 13)
    o += 14
    recording = i(o)
    target = i(o + 1)
    memory = i(o + 2)
    say = i(o + 4)
    sayArg = i(o + 5)
    sayCount = i(o + 6)
    o += 7
    for t in 0..<4 {
      loops[t] = Loop(state: LoopState(rawValue: i(o)) ?? .empty, bars: i(o + 1), layers: i(o + 2), pos: Double(s[o + 3]) / 256)
      o += 4
    }
    phrase = s[o + 1] != 0
    // the slots, after glue.c's tail (SNAP_TAIL 52): 2 + 12 a track, then 9
    o = 16 + nv * 8 + fxSlots * 2 + 52
    guard s.count >= o + 4 * 14 + 9 else { return }
    for t in 0..<4 {
      slot[t] = i(o)
      queued[t] = i(o + 1)
      slotBars[t] = (0..<12).map { i(o + 2 + $0) }
      o += 14
    }
    toSwitch = Double(s[o])
    firstBars = i(o + 1)
    takeBars = i(o + 2)
    next = i(o + 3)
    canUndo = s[o + 4] != 0
    canRedo = s[o + 5] != 0
    foundTempo = Double(s[o + 6])
    foundCount = i(o + 7)
    tempoBefore = Double(s[o + 8])
  }
}

/// What the transport and the tracks say: the part of a picture that changes a few times a second at most, so that the
/// screens are drawn again only when it does.
struct Transport: Equatable {
  var running = false
  var groove = false
  var phrase = false
  var count = 0
  /// The bar that is being recorded. (The beat, and the bar while nothing is recorded, are not here: every screen would be
  /// made again on every beat, for nothing it shows. Who moves with them reads the picture: Live.)
  var bar = 1
  var recording = -1
  /// The track that is recorded after this one (-1: none).
  var next = -1
  var target = 0
  var memory = 0
  var sustain = false
  var canUndo = false
  var canRedo = false
  /// The speed there was before Keep that found another (0: nothing to go back to).
  var tempoBefore = 0
  var loops: [Snap.Loop] = Array(repeating: Snap.Loop(), count: 4)

  init() {}

  init(_ s: Snap) {
    running = s.running
    groove = s.groove
    phrase = s.phrase
    count = s.count
    bar = s.recording >= 0 ? s.bar : 1
    recording = s.recording
    next = s.next
    target = s.target
    memory = s.memory
    sustain = s.sustain
    canUndo = s.canUndo
    canRedo = s.canRedo
    tempoBefore = Int(s.tempoBefore.rounded())
    // (how far round a loop is changes every picture: the loop squares read it from the picture itself)
    loops = s.loops.map { Snap.Loop(state: $0.state, bars: $0.bars, layers: $0.layers, pos: 0) }
  }

  /// The state of the loop being laid, if any.
  var recState: LoopState {
    recording >= 0 && recording < loops.count ? loops[recording].state : .empty
  }

  /// A track's loop in words, as the iPad page says it.
  func info(_ t: Int, selected: Bool) -> String {
    let x = loops[t]
    switch x.state {
    case .armed: return "COUNT-IN"
    case .rec: return target > 0 ? "CLOSES AT \(Say.bars(target))" : "RECORDING · BAR \(bar)"
    case .dub: return "LAYER \(x.layers + 1) · \(Say.bars(x.bars))"
    default:
      if x.bars > 0 { return "\(Say.bars(x.bars)) · \(x.layers) LAYER\(x.layers == 1 ? "" : "S")" }
      return selected ? "TAP TO RECORD" : "NO LOOP"
    }
  }
}

/// The player's messages in words, as the FM-1's screen puts them (app/ag_play.h SAY_*).
enum Say {
  static func bars(_ n: Int) -> String { "\(n) BAR\(n == 1 ? "" : "S")" }

  static func text(code: Int, arg: Int) -> String {
    let t = arg & 3, n = arg >> 4, tr = "TRACK \(t + 1) · "
    switch code {
    case 2: return "SUSTAIN " + (arg != 0 ? "ON" : "OFF")
    case 3: return tr + "COUNT-IN"
    case 4: return tr + "RECORDING"
    case 5: return tr + (n > 0 ? "CLOSES AT " + bars(n) : "CLOSES ON THE BAR LINE")
    case 6: return tr + "LOOP " + bars(n)
    case 7: return tr + "LAYER \(n) RECORDING"
    case 8: return tr + "\(n) LAYER\(n == 1 ? "" : "S")"
    case 9: return tr + (n != 0 ? "LAYER OFF" : "LOOP OFF")
    case 10: return tr + "NOTHING TO UNDO"
    case 11: return tr + "CALLED OFF"
    case 12: return tr + "LOOP CLEARED"
    case 13: return "ALL LOOPS CLEARED"
    case 14: return tr + "LOOP MEMORY FULL"
    case 15: return tr + "8 LAYERS: FULL"
    case 16: return "LOOPS PLAY"
    case 17: return "LOOPS STOP"
    case 18: return tr + "NO LOOP YET"
    case 19: return tr + "NOTHING PLAYED"
    case 21: return arg != 0 ? "THE PHRASE PLAYS" : "THE PHRASE STOPS"
    case 22: return "NO LOOPS"
    case 23: return tr + "KEPT IN SLOT \((arg >> 4 & 15) + 1) · " + bars(arg >> 8 & 255)
    case 24: return tr + "EVERY SLOT FULL"
    case 25: return tr + (arg >> 8 & 1 != 0 ? "DONE AGAIN" : "UNDONE")
    default: return ""
    }
  }
}
