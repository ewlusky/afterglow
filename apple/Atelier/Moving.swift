// ATELIER for the iPad – what goes on changing by itself while loops play, apart from the desk.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

/// Every page watches the desk, and is made again whenever something the desk publishes has changed. With these two there, that was
/// each time a loop's bar was counted or a sound had died away, and an open menu was made again too: a finger that was down on one of
/// its rows at that moment had lost it, and the menu stood open as if nothing was tapped. (The trial that found it: issue 238.)
final class StageMoves: ObservableObject {
  /// What each player does, in a few words: "Recording", "Bar 2 of 4", "Muted".
  @Published var states = ["", "", "", ""]
  /// Something can be heard.
  @Published var sounds = false
}

/// What shows them, and only that. A menu never goes in here.
struct Moving<Content: View>: View {
  @ObservedObject var moves: StageMoves
  @ViewBuilder let content: () -> Content
  var body: some View { content() }
}
