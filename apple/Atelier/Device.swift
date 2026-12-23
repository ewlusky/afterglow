// ATELIER for the iPad – the two places where the screens need UIKit itself.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import UIKit
import CoreAudioKit

/// Apple's own screen for finding and connecting Bluetooth MIDI instruments.
struct BluetoothMIDI: UIViewControllerRepresentable {
  func makeUIViewController(context: Context) -> UINavigationController {
    UINavigationController(rootViewController: CABTMIDICentralViewController())
  }

  func updateUIViewController(_ controller: UINavigationController, context: Context) {}
}

#if DEBUG
enum Device {
  /// The iPad turned on its side, for a picture of the stage as it lies on a table (AtelierModel.shot). Not in a
  /// release build.
  static func turnWide() {
    for scene in UIApplication.shared.connectedScenes {
      (scene as? UIWindowScene)?.requestGeometryUpdate(.iOS(interfaceOrientations: .landscapeRight))
    }
  }
}
#endif
