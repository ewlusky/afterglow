// AFTERGLOW for the iPhone: NOISE's way of playing, grown up. Four tracks, a loop on each laid with one tap, the 5 x 5
// grid in the sound's two colours, the Lightpad and the LUMI keys at once, a person's own sound packs. The engine is the
// one the FM-1 and the iPad pages play (app/), in an Audio Unit (GlowKit).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Model.swift holds the state and talks to the engine; PlayScreen.swift is the screen; GridSurface.swift the grid
// (Metal); Tracks.swift the tracks and their loop squares; MixView.swift the mixer; SoundBrowser.swift the sounds;
// InstrumentsView.swift the MIDI instruments and what the device reports.

import SwiftUI

@main
struct AfterglowApp: App {
  @StateObject private var app = Afterglow()

  var body: some Scene {
    WindowGroup {
      PlayScreen()
        .environmentObject(app)
        .preferredColorScheme(.dark)
        .statusBarHidden(false)
        .persistentSystemOverlays(.hidden)          // (the home indicator fades while the grid is played)
        .onOpenURL { app.add([$0]) }                // (a zip opened with AFTERGLOW from Files or another app)
    }
  }
}
