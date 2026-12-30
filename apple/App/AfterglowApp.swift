// AFTERGLOW for the iPhone: NOISE's way of playing, grown up. Four tracks, a loop on each laid with one tap, the 5 x 5
// grid in the sound's two colours, the Lightpad and the LUMI keys at once, a person's own sound packs. The engine is the
// one the FM-1 and the iPad pages play (app/), in an Audio Unit (GlowKit).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Model.swift holds the state and talks to the engine. Desk.swift stands between it and the lit surfaces and says what
// to do next (Guide.swift has the words). PlayScreen.swift is the pads, LoopsPage.swift the loops, SoundsPage.swift the
// sounds, TouchPage.swift what a hand does to one, SongSheet.swift the song, InstrumentsView.swift the MIDI instruments
// and what the device reports. The look is not here: apple/Look, which both apps are made with.

import SwiftUI

@main
struct AfterglowApp: App {
  @StateObject private var app = Afterglow()

#if DEBUG
  init() { Posed.fresh("AFTERGLOW_SHOT"); TouchLog.start() }
#endif

  var body: some Scene {
    WindowGroup {
      PlayScreen()
        .environmentObject(app)
        .environmentObject(app.takes)
        .preferredColorScheme(.dark)
        .statusBarHidden(false)
        .persistentSystemOverlays(.hidden)          // (the home indicator fades while the grid is played)
        .onOpenURL { app.add([$0]) }                // (a zip opened with AFTERGLOW from Files or another app)
    }
  }
}
