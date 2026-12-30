// AFTERGLOW for the iPhone – a menu that keeps still while the loops go round.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

/// What is in it is made again only when `key` is another, however often the page round it is. A page is made again on every
/// beat, and a menu that is made again while it is open loses the tap that comes at that moment: "Clear this loop" now and
/// then did nothing. `key` has all that the content shows.
struct Steady<Key: Equatable, Content: View>: View {
  let key: Key
  @ViewBuilder let content: () -> Content
  // (the trial: -oldMenus is the app as it was)
  private static var old: Bool { ProcessInfo.processInfo.arguments.contains("-oldMenus") }
  var body: some View { if Self.old { content() } else { Held(key: key, content: content).equatable() } }

  private struct Held: View, Equatable {
    let key: Key
    let content: () -> Content
    var body: some View { content() }
    static func == (a: Held, b: Held) -> Bool { a.key == b.key }
  }
}
