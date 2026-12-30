// GlowKit – the Drums generator's settings and rules (ADR-001 Slice 1b): the engine's groove (app/ag_play.h agp_groove_t,
// ipad/core/glue.h GS_GV_*), what kind of drum each pad is (ag_engine.h AGR_*), and the bars a written loop gets.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Pure values, tested on Linux too (KitTests/HubDrumsTests.swift).

import Foundation

/// What kind of drum a pad is (ag_engine.h AGR_*): the groove plays pads by their role.
public enum HubDrumRole: Int, CaseIterable {
  case none = 0, kick, snare, clap, hat, open, cymbal, tom, perc, fx
}

/// The Drums generator's settings, as the engine's groove has them (agp_set.gv; GS_GV_* in ipad/core/glue.h).
public struct HubDrums: Equatable {
  public static let groups = 4            // AGG_KICK, AGG_SNARE, AGG_HATS, AGG_PERC
  public static let pads = 16
  public static let lanesAll: UInt32 = 0xFFFF
  public static let maxNotes = 256        // GLOW_LOOP_MAX_NOTES (glue.h)
  public static let phraseBars = 4        // ag_groove.h: vary turns through four bars (gv_bar & 3)

  /// The kit track it plays on (0 ..< 4).
  public var track = 0
  /// Its style (GS_GV_STYLE; 0 ..< the engine's groove styles).
  public var style = 0
  /// The four faders: KICK, SNARE, HATS, PERC, 0 (silent) .. 1.
  public var density: [Double] = [0.6, 0.6, 0.5, 0.2]
  public var swing = 0.0
  public var vary = 0.25
  /// A bit a pad: the pads the groove plays (GS_GV_LANES).
  public var lanes: UInt32 = HubDrums.lanesAll

  public init() {}

  /// A pad's role from its name: a built-in kit's own sixteen names first (ag_engine.c DRUMS, by pad), then the
  /// words kits use for their drums (the pages' roleOf, ipad/atelier/drums.js). `pad` may be -1 for a name alone.
  public static func role(forPadName name: String, pad: Int = -1) -> HubDrumRole {
    let up = name.uppercased().trimmingCharacters(in: .whitespacesAndNewlines)
    let padded = " " + up + " "
    let builtIn: [(String, HubDrumRole)] = [
      ("KICK", .kick), ("RIM", .snare), ("SNARE", .snare), ("CLAP", .clap), ("SNARE 2", .snare), ("TOM LO", .tom),
      ("HAT", .hat), ("TOM MID", .tom), ("HAT 2", .hat), ("TOM HI", .tom), ("OPEN HAT", .open), ("CONGA", .perc),
      ("COWBELL", .perc), ("CRASH", .cymbal), ("SHAKER", .perc), ("ZAP", .fx)
    ]
    if pad >= 0, pad < builtIn.count, builtIn[pad].0 == up { return builtIn[pad].1 }
    func has(_ words: [String]) -> Bool { words.contains { up.contains($0) } }
    func word(_ words: [String]) -> Bool { words.contains { padded.contains(" " + $0 + " ") } }
    if has(["KICK", "BASS DRUM", "BASSDRUM", "BOOM", "KCK"]) || word(["BD", "808"]) { return .kick }
    if has(["OPEN"]) || word(["OH", "OHH", "HHO"]) { return .open }
    if has(["HAT", "HIHAT"]) || word(["HH", "HHC", "CH"]) { return .hat }
    if has(["CLAP", "SNAP", "CLP"]) { return .clap }
    if has(["SNARE", "RIM", "STICK"]) || word(["SD", "SNR"]) { return .snare }
    if has(["CRASH", "RIDE", "CYM", "SPLASH", "CHINA"]) { return .cymbal }
    if has(["TOM", "FLOOR"]) { return .tom }
    if has(["SHAK", "TAMB", "COWB", "CONGA", "BONGO", "CLAVE", "WOOD", "BLOCK", "PERC", "TABLA", "TRIANG", "CABASA",
            "GUIRO", "AGOGO", "TIMB", "CAJON", "BELL", "MARACA", "DJEMBE", "KNOCK"]) { return .perc }
    if has(["ZAP", "SWEEP", "NOISE", "VOX", "VOC", "LASER", "RISER", "IMPACT", "GLITCH", "SYNTH", "STAB", "REVERSE"])
      || word(["FX", "REV"]) { return .fx }
    return .none
  }
}

/// The bars a loop written from the generator goes round in: the smallest of the first loop's bars times 1, 2, 4 or 8
/// that is at least the phrase; 4 when there is no loop yet (the engine's rule for loops: ag_loops.h kp_bars and
/// lp_write's bars check).
public enum GenLength {
  public static func bars(firstBars: Int, phrase: Int) -> Int {
    let want = max(1, phrase)
    guard firstBars > 0 else { return 4 }
    var m = 1
    while m <= 8 {
      if firstBars * m >= want { return firstBars * m }
      m <<= 1
    }
    return firstBars * 8
  }
}
