// AFTERGLOW for the iPhone – the menu of a loop: UIKit's own, so that it stands still whatever happens to the page under it.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

/// A clear button that opens a menu. SwiftUI's `Menu` is made again with its page, and a finger that is down on a row at that
/// moment has lost it, so "Clear this loop" did nothing now and then. This one gets new rows only when they say something else.
struct StillMenu: UIViewRepresentable {
  struct Choice {
    let name: String, symbol: String
    var destroys = false
    let act: () -> Void
  }
  /// What stands over the rows.
  let title: String
  let choices: [Choice]
  /// What VoiceOver says of the button.
  let label: String, value: String, hint: String

  final class Coordinator { var says: [String] = [] }
  func makeCoordinator() -> Coordinator { Coordinator() }

  func makeUIView(context: Context) -> UIButton {
    let b = UIButton(type: .custom)
    b.showsMenuAsPrimaryAction = true
    b.setContentHuggingPriority(.defaultLow, for: .horizontal)
    b.setContentHuggingPriority(.defaultLow, for: .vertical)
    return b
  }

  func updateUIView(_ b: UIButton, context: Context) {
    if b.accessibilityLabel != label { b.accessibilityLabel = label }
    if b.accessibilityValue != value { b.accessibilityValue = value }
    if b.accessibilityHint != hint { b.accessibilityHint = hint }
    let says = [title] + choices.flatMap { [$0.name, $0.symbol] }
    guard says != context.coordinator.says else { return }
    context.coordinator.says = says
    b.menu = UIMenu(title: title, children: choices.map { c in
      UIAction(title: c.name, image: UIImage(systemName: c.symbol), attributes: c.destroys ? .destructive : []) { _ in c.act() }
    })
  }

  func sizeThatFits(_ proposal: ProposedViewSize, uiView: UIButton, context: Context) -> CGSize? { proposal.replacingUnspecifiedDimensions() }
}
