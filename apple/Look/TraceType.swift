// Trace, the apps' own lettering (Look/Fonts/AfterglowTrace-*.ttf; drawn by us).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

enum TraceLetters: String {
  /// The bar's big values.
  case value = "AfterglowTrace-Light"
  /// The bar's names.
  case name = "AfterglowTrace-Regular"
  /// Labels, buttons and titles.
  case medium = "AfterglowTrace-Medium"
  case strong = "AfterglowTrace-SemiBold"
  case title = "AfterglowTrace-Bold"
}

extension Font {
  /// A capital is 0.7 of `size` high. It follows a person's own text size, as Font.look does.
  static func trace(_ size: CGFloat, _ letters: TraceLetters = .name) -> Font { .custom(letters.rawValue, size: size, relativeTo: .body) }
}
