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
        #if targetEnvironment(macCatalyst)
        MacWindow.open()
        #endif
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

#if targetEnvironment(macCatalyst)
/// The window of the Mac app (mac.sh). macOS gives an app that says nothing 1024 x 768, where three of the five parts of a sound
/// are seen; so the first time it is asked for a size that has them all, and from then on macOS remembers the person's own.
/// (SwiftUI's own way, `defaultSize`, makes a window here that has this one size for ever.)
private enum MacWindow {
  static func open() {
    guard let scene = UIApplication.shared.connectedScenes.compactMap({ $0 as? UIWindowScene }).first else { return }
    scene.sizeRestrictions?.minimumSize = CGSize(width: 700, height: 640)   // (smaller than this there are no keys)
    // (an empty file says that it was)
    let folder = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0], known = folder.appendingPathComponent("window")
    guard !FileManager.default.fileExists(atPath: known.path) else { return }
    try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
    try? Data().write(to: known)
    let now = scene.effectiveGeometry.systemFrame, screen = scene.screen.bounds
    let w = max(now.width, min(1240, screen.width)), h = max(now.height, min(860, screen.height - 80))
    let frame = CGRect(x: max(0, min(now.midX - w / 2, screen.width - w)), y: max(40, min(now.midY - h / 2, screen.height - h - 40)), width: w, height: h)
    scene.requestGeometryUpdate(UIWindowScene.GeometryPreferences.Mac(systemFrame: frame))
  }
}
#endif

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
