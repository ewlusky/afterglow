// ATELIER for the iPad – what goes on changing by itself while loops play, apart from the desk.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

/// Every page watches the desk, and is made again whenever something the desk publishes has changed. With these there, that was
/// each time a bar was counted, a sound had died away or the line's words went, and an open menu was made again too: a finger that was down on one of
/// its rows at that moment had lost it, and the menu stood open as if nothing was tapped. (The trial that found it: issue 238.)
final class StageMoves: ObservableObject {
  /// What each player does, in a few words: "Recording", "Bar 2 of 4", "Muted".
  @Published var states = ["", "", "", ""]
  /// Something can be heard.
  @Published var sounds = false
  /// The one plain line that says what to do now, and the way back while it tells of a change to the loops.
  @Published var line = Line(small: "")
  @Published var offer: LineOffer?
  /// Of that line what a player has to know now; nil: it only tells what the page is for.
  @Published var news: Line?
  /// The control that is being turned, or was a moment ago.
  @Published var told: TraceTold?
  /// Beats of count-in still to go before a recording.
  @Published var count = 0
}

/// What shows them, and only that. A menu never goes in here.
struct Moving<Content: View>: View {
  @ObservedObject var moves: StageMoves
  @ViewBuilder let content: () -> Content
  var body: some View { content() }
}
