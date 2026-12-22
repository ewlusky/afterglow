// The synth as an app of its own - for now the proof screen (Kit/SynthView.swift) over the Audio Unit.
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
      VStack(spacing: 0) {
        if !host.trouble.isEmpty { Text(host.trouble).padding() }
        if let model = host.model { SynthView(model: model) } else { Spacer() }
      }
      .preferredColorScheme(.dark)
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
