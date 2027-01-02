// Stand-ins for what apple/Atelier/WiringPage.swift uses of the app's own files that need a Mac (StageDesk.swift,
// LookViews.swift): the names and types only. When the page uses more of them, it goes in here too.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
import SwiftUI
import GlowKit

final class StageDesk: ObservableObject, WiringHome {
  let wires = WiringLife(modules: [])
  var songNow: SongBody? { nil }
  var shown = ""
  func ownName(_ sound: Int) -> String? { nil }
  func stand(_ rows: EffectChains, _ strung: Cables) {}
  func stand(_ steps: [Wiring.Song.Asked.Step]) {}
  func stand(_ kept: Wiring.Kept) {}
}
enum Letters { case medium, strong, title; var name: String { "" } }
extension Font { static func look(_ size: CGFloat, _ letters: Letters = .strong) -> Font { .custom(letters.name, size: size, relativeTo: .body) } }
extension RGB { var color: Color { Color(red: r, green: g, blue: b) } }
struct Chip: ButtonStyle {
  var on = false
  var fill = Ink.raised
  var lit = Ink.cream
  var height: CGFloat = 44
  var size: CGFloat = 15
  var wide = true
  var whole = false
  var round: CGFloat = 14
  var padding: CGFloat = 12
  func makeBody(configuration: Configuration) -> some View { configuration.label }
}
