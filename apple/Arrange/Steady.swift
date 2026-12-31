// ATELIER – what keeps still under a finger while the loops go round.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

/// What is in it is made again only when `key` is another, however often the page round it is. For menus: the pages are made again
/// on every beat, and a menu that is made again while it is open gets new rows, so a finger that was down on a row at that moment
/// has lost it. `key` has all that the content shows, also to VoiceOver; what is set on it from outside counts as made again.
/// (Cacophony has the same: App/Steady.swift, and the trial that found it is in issue 238.)
struct Steady<Key: Equatable, Content: View>: View {
  let key: Key
  @ViewBuilder let content: () -> Content
  var body: some View { Held(key: key, content: content).equatable() }

  private struct Held: View, Equatable {
    let key: Key
    let content: () -> Content
    var body: some View { content() }
    static func == (a: Held, b: Held) -> Bool { a.key == b.key }
  }
}
