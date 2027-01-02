// A sign on the screen (its shapes are in Signs.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

/// `moves` is the player's colour; give both the same colour for a sign in one ink. A sign with no word beside it is read
/// aloud by its name; hide it with .accessibilityHidden(true) where the control says it already.
struct SignView: View {
  let sign: Sign
  var size: CGFloat = 24
  var still: Color = Ink.cream.color
  var moves: Color = Ink.cream.color
  /// The line's width on the grid of 24.
  var line: CGFloat = 1.7

  init(_ sign: Sign, size: CGFloat = 24, still: Color = Ink.cream.color, moves: Color = Ink.cream.color, line: CGFloat = 1.7) {
    self.sign = sign
    self.size = size
    self.still = still
    self.moves = moves
    self.line = line
  }

  var body: some View {
    Canvas { context, room in
      let k = min(room.width, room.height) / 24
      let parts = sign.layers.map { Self.path($0, k) }
      guard parts.count == 4 else { return }
      let pen = StrokeStyle(lineWidth: line * k, lineCap: .round, lineJoin: .round)
      let edge = StrokeStyle(lineWidth: k, lineCap: .round, lineJoin: .round)
      context.fill(parts[0], with: .color(still))
      context.stroke(parts[0], with: .color(still), style: edge)
      context.stroke(parts[1], with: .color(still), style: pen)
      context.fill(parts[2], with: .color(moves))
      context.stroke(parts[3], with: .color(moves), style: pen)
    }
    .frame(width: size, height: size)
    .accessibilityElement()
    .accessibilityLabel(sign.says)
  }

  private static func path(_ steps: [Sign.Step], _ k: CGFloat) -> Path {
    func at(_ x: Double, _ y: Double) -> CGPoint { CGPoint(x: CGFloat(x) * k, y: CGFloat(y) * k) }
    var p = Path()
    for step in steps {
      switch step {
      case .move(let x, let y): p.move(to: at(x, y))
      case .line(let x, let y): p.addLine(to: at(x, y))
      case .curve(let a, let b, let c, let d, let x, let y): p.addCurve(to: at(x, y), control1: at(a, b), control2: at(c, d))
      case .close: p.closeSubpath()
      }
    }
    return p
  }
}
