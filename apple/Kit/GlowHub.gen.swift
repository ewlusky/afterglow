// GlowKit – MADE by apple/tools/hubgen.py from app/ag_play.h and the hub tables: do not edit.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

/// The player's events (app/ag_play.h PE_*, the native build), and the hub's own past them (ADR-001 D3).
public enum HubPE {
  public static let key: Int = 1
  public static let kpress: Int = 2
  public static let select: Int = 3
  public static let linkLost: Int = 4
  public static let side: Int = 5
  public static let sustain: Int = 6
  public static let trackOff: Int = 7
  public static let demo: Int = 8
  public static let fx: Int = 9
  public static let rec: Int = 10
  public static let undo: Int = 11
  public static let clear: Int = 12
  public static let clearAll: Int = 13
  public static let transport: Int = 14
  public static let btnRec: Int = 15
  public static let btnPlay: Int = 16
  public static let panic: Int = 17
  public static let scrOn: Int = 18
  public static let scrExpr: Int = 19
  public static let scrOff: Int = 20
  public static let scrGap: Int = 21
  public static let groove: Int = 22
  public static let fill: Int = 23
  public static let queue: Int = 24
  public static let queueSet: Int = 25
  public static let keep: Int = 26
  public static let clearSlot: Int = 27
  public static let step: Int = 28
  public static let stay: Int = 29
  public static let punch: Int = 30
  public static let style: Int = 31
  public static let ring: Int = 32
  public static let pluck: Int = 33
  public static let loops: Int = 34
  public static let last: Int = 34
  public static let hub: Int = 224
  public static let mod: Int = 224
  public static let modRest: Int = 225
  public static let write: Int = 226
}

/// Hub modulation destinations (app/ag_engine.h AGM_* under AG_HUB): the key's base plus the track / slot / group.
public enum HubAGM {
  public static let macro: Int = 0
  public static let level: Int = 16
  public static let pan: Int = 20
  public static let fxX: Int = 32
  public static let fxY: Int = 40
  public static let fxZ: Int = 48
  public static let gvDens: Int = 64
  public static let n: Int = 96
}

/// The picture g_snap (ipad/core/glue.c): offsets from the start of its 52-float tail (after the head, voices, FX).
public enum HubSnap {
  public static let voicesStart: Int = 16
  public static let voiceStride: Int = 8
  public static let fxStride: Int = 2
  public static let tail: Int = 52
  public static let peaks: Int = 8
  public static let chHigh: Int = 12
  public static let playing: Int = 17
  public static let beat: Int = 18
  public static let countIn: Int = 20
  public static let bar: Int = 21
  public static let recTrack: Int = 22
  public static let closesAt: Int = 23
  public static let memory: Int = 24
  public static let sayCode: Int = 26
  public static let sayArgument: Int = 27
  public static let sayCount: Int = 28
  public static let loops: Int = 29
  public static let loopStride: Int = 4
  public static let notes: Int = 45
  public static let demo: Int = 46
  public static let slotsBase: Int = 2
  public static let slotsTail: Int = 9
  public static let switchAt: Int = 0
  public static let firstBars: Int = 1
  public static let take: Int = 2
  public static let next: Int = 3
  public static let undo: Int = 4
  public static let redo: Int = 5
  public static let bpm: Int = 6
  public static let bpmN: Int = 7
  public static let was: Int = 8
  public static let hubBase: Int = 121
  public static let hubMacro: Int = 0
  public static let hubLevel: Int = 12
  public static let hubPan: Int = 16
  public static let hubFXZ: Int = 20
  public static let hubCounter: Int = 27
  public static let hubN: Int = 28
}
