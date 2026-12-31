// ATELIER for the iPad – a synth's knobs on screens: the pages its maker gave it, each cut into as many screens as the room
// needs, so that nothing under a finger that turns a knob ever scrolls.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift).

import Foundation
import GlowKit

struct SynthScreen: Equatable {
  /// The least room of a knob with its words.
  static let cell = (width: 104.0, height: 134.0)
  /// The height of the pages' names over them, with the gap below.
  static let tabs = 50.0

  let title: String
  /// What stands beside each other, line by line. Steps have a line to themselves.
  let lines: [[GlowInstrument.Control]]

  static func fit(_ pages: [GlowInstrument.Page], width: Double, height: Double) -> [SynthScreen] {
    let across = max(1, Int(width / cell.width)), down = max(1, Int(height / cell.height))
    return pages.flatMap { p -> [SynthScreen] in
      var lines: [[GlowInstrument.Control]] = []
      for c in p.controls {
        if c.kind != .steps, let last = lines.last, last.count < across, last[0].kind != .steps { lines[lines.count - 1].append(c) } else { lines.append([c]) }
      }
      return stride(from: 0, to: lines.count, by: down).map { i in
        SynthScreen(title: i == 0 ? p.name : "\(p.name) \(i / down + 1)", lines: Array(lines[i..<min(lines.count, i + down)]))
      }
    }
  }
}

/// What an open module shows (SynthFacePage): the face its maker drew, all its knobs, or its back with the cables.
enum OpenSide: Equatable {
  case face, knobs, back

  /// A module without a face shows its knobs.
  static func shown(face: Bool, knobs: Bool, back: Bool) -> OpenSide { back ? .back : knobs || !face ? .knobs : .face }
}
