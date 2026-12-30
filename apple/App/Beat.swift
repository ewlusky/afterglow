// AFTERGLOW for the iPhone – the beat: the engine's drummer (app/ag_groove.h) on a kit. A style, four faders that say how
// busy each kind of drum is, swing, and how much the bars differ. It plays on the loops' clock.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/LookTests.swift). BeatPage.swift is its screen.

import Foundation
import GlowCore
import GlowKit

/// How the beat is played; a part of the song (Extras.beat). Whether it plays is not kept: a song opens in silence.
struct Beat: Codable, Equatable {
  static let styles = ["Break", "Steady", "Funk", "Half time", "Tresillo"]

  /// The four faders, in the engine's order (AGG_KICK ...).
  enum Group: Int, CaseIterable {
    case kick, snare, hats, percussion
    var name: String { ["Kick", "Snare", "Hats", "Perc"][rawValue] }
    /// The drum its pad plays: the first of these that the kit has.
    var roles: [Role] { [[.kick], [.snare, .clap], [.hat, .open, .cymbal], [.percussion, .tom, .effect, .none]][rawValue] }
    /// The colours of a kit's parts.
    var ink: Ink {
      [Ink(0x3F1A10, 0x8A3F28, 0xE0714E, 0xFFB59B, 0xFFF0EA), Ink(0x0B3A34, 0x1F7F70, 0x3FCDB4, 0x9DF2E2, 0xE9FFFA),
       Ink(0x40390C, 0x9A8A22, 0xE3CF45, 0xF7EDA0, 0xFFFDEB), Ink(0x1F3A12, 0x4E8030, 0x86CC58, 0xC4F2A4, 0xF4FFEC)][rawValue]
    }
  }

  /// What a pad of a kit is to the drummer (app/ag_engine.h AGR_*).
  enum Role: Int {
    case none, kick, snare, clap, hat, open, cymbal, tom, percussion, effect

    /// By the pad's name, as the engine or a pack writes it. (The pages' words: ipad/atelier/drums.js, roleOf.)
    static func of(_ name: String) -> Role {
      let n = " " + name.uppercased().map { $0.isASCII && ($0.isLetter || $0.isNumber) ? String($0) : " " }.joined() + " "
      let words: [(Role, [String])] = [
        (.kick, ["KICK", " BD ", "BASS DRUM", "BASSDRUM", " 808 ", "BOOM", "KCK"]), (.open, ["OPEN", " OH ", " OHH ", " HHO "]),
        (.hat, ["HAT", " HH ", " HHC ", " CH "]), (.clap, ["CLAP", "SNAP", " CLP "]), (.snare, ["SNARE", " SD ", " SNR ", " RIM", "STICK"]),
        (.cymbal, ["CRASH", "RIDE", "CYM", "SPLASH", "CHINA"]), (.tom, ["TOM", "FLOOR"]),
        (.percussion, ["SHAK", "TAMB", "COWB", "CONGA", "BONGO", "CLAVE", "WOOD", "BLOCK", "PERC", "TABLA", "TRIANG", "CABASA", "GUIRO", "AGOGO",
                       "TIMB", "CAJON", "BELL", "MARACA", "DJEMBE", "KNOCK"]),
        (.effect, [" FX ", "ZAP", "SWEEP", "NOISE", " VOX", "VOC", "LASER", "RISER", "IMPACT", "GLITCH", "SYNTH", "STAB", "REVERSE", " REV "])
      ]
      return words.first { $0.1.contains { n.contains($0) } }?.0 ?? .none
    }
  }

  var style = 0
  var busy = [0.6, 0.6, 0.5, 0.2]
  var swing = 0.0
  var vary = 0.25

  init() {}

  init(reading engine: GlowEngine) {
    // (the engine's numbers are shorter than ours: a fader has a hundred places)
    func round(_ v: Float) -> Double { (Double(v) * 100).rounded() / 100 }
    style = Int(engine.get(GS_GV_STYLE))
    busy = Group.allCases.map { round(engine.get(GS_GV_DENS, $0.rawValue)) }
    swing = round(engine.get(GS_GV_SWING))
    vary = round(engine.get(GS_GV_VARY))
  }

  func put(on engine: GlowEngine) {
    engine.set(GS_GV_STYLE, 0, Float(style))
    for g in Group.allCases { engine.set(GS_GV_DENS, g.rawValue, Float(busy[g.rawValue])) }
    engine.set(GS_GV_SWING, 0, Float(swing))
    engine.set(GS_GV_VARY, 0, Float(vary))
  }

  var sane: Bool { busy.count == Group.allCases.count && Beat.styles.indices.contains(style) }

  // MARK: a kit

  /// What the drummer needs to know of a kit, by its pads' names.
  struct Kit: Equatable {
    var roles: [Role]
    init(_ names: [String]) { roles = names.map(Role.of); self.names = names }
    private let names: [String]

    /// The pads it plays, a bit each: of the main drums the one that is most plainly that (a snare before a rim), every tom and all
    /// the percussion. A kit whose names say nothing is all percussion.
    var lanes: Int {
      var pads = Set(roles.indices.filter { !names[$0].isEmpty && [.tom, .percussion].contains(roles[$0]) })
      let main: [(Role, String)] = [(.kick, "KICK"), (.snare, "SNARE"), (.clap, "CLAP"), (.hat, "HAT"), (.open, "OPEN"), (.cymbal, "CRASH")]
      for (role, word) in main {
        let all = roles.indices.filter { roles[$0] == role }
        if let best = all.first(where: { names[$0].uppercased().contains(word) }) ?? all.first { pads.insert(best) }
      }
      if pads.isEmpty { pads = Set(names.indices.filter { !names[$0].isEmpty }) }
      return pads.reduce(0) { $0 | 1 << $1 }
    }

    /// The pads the drummer plays for a fader.
    func pads(_ g: Group) -> [Int] { roles.indices.filter { lanes >> $0 & 1 == 1 && g.roles.contains(roles[$0]) } }
    /// The one a finger plays there.
    func pad(_ g: Group) -> Int? {
      let all = pads(g)
      return g.roles.compactMap { r in all.first { roles[$0] == r } }.first
    }
  }

  /// The drummer sits down at a track's kit.
  static func seat(_ kit: Kit, track t: Int, on engine: GlowEngine) {
    for (p, r) in kit.roles.enumerated() where p < 16 { engine.set(GS_PART_ROLE, t | p << 2, Float(r.rawValue)) }
    engine.set(GS_PARTS_ON, t, 1)
    engine.set(GS_GV_TRACK, 0, Float(t))
    engine.set(GS_GV_LANES, 0, Float(kit.lanes))
  }
}
