// What a library's effects, chains, touch curves and modulators look like in both apps: the ones the sound has on top,
// each taken off by a tap, and all others under what they are, each put on by one.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

struct AddOns: View {
  /// The sound of the player in front; nil: a built-in one.
  let sound: GlowPackSound?
  let all: [GlowModule]
  let ink: Ink
  /// The sound is on its way.
  let busy: Bool
  let choose: (GlowPackSound) -> Void

  var body: some View {
    VStack(alignment: .leading, spacing: 8) {
      if let s = sound, s.takesModules {
        if s.modules.isEmpty {
          words("Tap one and it goes into \(s.name). Tap it again and it is out.")
        } else {
          title("On \(s.name)")
          grid(s.modules, on: s)
        }
        ForEach(groups, id: \.self) { g in
          title(g)
          grid(all.filter { $0.group == g }, on: s)
        }
      } else {
        words("These go into the Equator2 sounds under Mine. Put one of those on first.")
      }
    }
    .padding(.bottom, 12)
  }

  /// Whole chains first, then each kind of effect, then what moves and what answers the touch.
  private var groups: [String] {
    var seen: [String] = []
    for m in all.sorted(by: { (AddOns.order($0.kind), $0.group) < (AddOns.order($1.kind), $1.group) }) where seen.last != m.group { seen.append(m.group) }
    return seen
  }
  private static func order(_ k: GlowModule.Kind) -> Int {
    switch k {
    case .chain: return 0
    case .effect: return 1
    case .modulator: return 2
    case .curve: return 3
    }
  }

  private func grid(_ some: [GlowModule], on s: GlowPackSound) -> some View {
    LazyVGrid(columns: [GridItem(.adaptive(minimum: 150), spacing: 8, alignment: .top)], alignment: .leading, spacing: 8) {
      ForEach(some) { m in
        let on = s.modules.contains { $0.id == m.id }
        Button { choose(on ? s.without(m) : s.with(m)) } label: { Text(m.name) }
          .buttonStyle(Chip(on: on, fill: ink.button, size: 14.5, round: 22, padding: 12))
          .disabled(busy)
          .accessibilityAddTraits(on ? .isSelected : [])
          .accessibilityLabel("\(m.name), \(m.group)")
      }
    }
    .padding(.horizontal, 20)
  }

  private func title(_ s: String) -> some View {
    Text(s).font(.look(17)).foregroundColor(Ink.cream.color).padding(.horizontal, 22).padding(.top, 8).accessibilityAddTraits(.isHeader)
  }
  private func words(_ s: String) -> some View {
    Text(s).font(.look(16, .medium)).lineSpacing(3).foregroundColor(ink.say.color).padding(.horizontal, 22).padding(.top, 8)
  }
}
