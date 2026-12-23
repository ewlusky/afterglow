// The synth as an app of its own: its screen (Kit/SynthView.swift) over its Audio Unit.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// Its plug-in (Extension/) is inside this app: installing the app is what puts the synth into AUM, GarageBand and the
// other hosts on the device.

import CoreAudioKit
import SwiftUI
import SynthKit

@main
struct SynthApp: App {
  @StateObject private var host = SynthHost()
  @Environment(\.scenePhase) private var phase
  @State private var finding = false

  var body: some Scene {
    WindowGroup {
      ZStack {
        Color("LaunchGround").ignoresSafeArea()     // (what iOS showed while it opened: no flash between)
        if let model = host.model { SynthView(model: model) { finding = true } }
      }
      .overlay(alignment: .bottom) {
        if !host.trouble.isEmpty { Text(host.trouble).padding().background(.regularMaterial, in: Capsule()).padding().allowsHitTesting(false) }
      }
      .sheet(isPresented: $finding) { BluetoothMIDI { finding = false }.ignoresSafeArea() }
      .preferredColorScheme(.dark)
      // (the keys lie at the bottom edge: a swipe there is a player's first)
      .persistentSystemOverlays(.hidden)
      .defersSystemGestures(on: .bottom)
      .onAppear {
        // (the tests run inside the app: there it starts nothing, they make their own)
        if ProcessInfo.processInfo.environment["XCTestConfigurationFilePath"] == nil { host.start() }
      }
      .onOpenURL { host.open($0) }
      .onChange(of: host.awake) { _, on in UIApplication.shared.isIdleTimerDisabled = on }
      .onChange(of: phase) { _, now in
        if now == .active { host.front() }
        if now == .background { host.leave() }
      }
    }
  }
}

/// Apple's own screen for finding and connecting instruments by Bluetooth. (On a cable they need no screen)
private struct BluetoothMIDI: UIViewControllerRepresentable {
  let done: () -> Void

  func makeUIViewController(context: Context) -> UINavigationController {
    let list = CABTMIDICentralViewController()
    list.navigationItem.rightBarButtonItem = UIBarButtonItem(systemItem: .done, primaryAction: UIAction { _ in done() })
    return UINavigationController(rootViewController: list)
  }

  func updateUIViewController(_ controller: UINavigationController, context: Context) {}
}
