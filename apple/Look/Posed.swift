// The look of both apps – for the pictures of their screens (.github/workflows/screens.yml): each starts as a new app does,
// whatever the one before it left behind. Not in a release build.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

#if DEBUG
import Foundation
import GlowKit

enum Posed {
  /// Before anything is read: with a picture asked for (`variable` in the environment), what the app keeps is forgotten.
  static func fresh(_ variable: String) {
    guard ProcessInfo.processInfo.environment[variable] != nil, let name = Bundle.main.bundleIdentifier else { return }
    UserDefaults.standard.removePersistentDomain(forName: name)
    if let loops = GlowLoops.file() { try? FileManager.default.removeItem(at: loops.deletingLastPathComponent()) }
  }
}
#endif
