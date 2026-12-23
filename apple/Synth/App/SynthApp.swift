// The synth as an app of its own: its screen (Kit/SynthView.swift) over its Audio Unit.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// Its plug-in (Extension/) is inside this app: installing the app is what puts the synth into AUM, GarageBand and the
// other hosts on the device.

import SwiftUI
import SynthKit

@main
struct SynthApp: App {
  @StateObject private var host = SynthHost()
  @Environment(\.scenePhase) private var phase

  var body: some Scene {
    WindowGroup {
      ZStack {
        Color("LaunchGround").ignoresSafeArea()     // (what iOS showed while it opened: no flash between)
        if let model = host.model { SynthView(model: model) }
      }
      .overlay(alignment: .bottom) {
        if !host.trouble.isEmpty { Text(host.trouble).padding().background(.regularMaterial, in: Capsule()).padding().allowsHitTesting(false) }
      }
      .preferredColorScheme(.dark)
      // (the keys lie at the bottom edge: a swipe there is a player's first)
      .persistentSystemOverlays(.hidden)
      .defersSystemGestures(on: .bottom)
      .onAppear {
        // (the tests run inside the app: there it starts nothing, they make their own)
        if ProcessInfo.processInfo.environment["XCTestConfigurationFilePath"] == nil { host.start() }
      }
      .onChange(of: phase) { _, now in
        if now == .active { host.play() }
        if now == .background { host.rest() }
      }
    }
  }
}
