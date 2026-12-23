// AFTERGLOW for the iPhone – its name, and the two colours the model starts from. The look is in Look/Ink.swift.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation

/// The app's name as its screens show it: here alone, so that it changes in one place.
enum Brand {
  static let name = "AFTERGLOW"
}

enum Palette {
  /// A pad that has nothing to show yet.
  static let panel = RGB(0x15141C)
  /// A sound whose colours are not known yet.
  static let unknown = RGB(0x7199FF)
}
