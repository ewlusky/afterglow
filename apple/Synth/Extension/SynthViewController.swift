// The synth's plug-in (AUv3): what a host such as AUM or GarageBand loads.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// iOS runs it in a process of its own, asks this object for the Audio Unit on whatever thread it likes, and shows its
// view when the player opens it; either may come first.

import CoreAudioKit
import SwiftUI
import SynthKit

@objc(SynthViewController)
public final class SynthViewController: AUViewController, AUAudioUnitFactory {
  private var unit: AUAudioUnit?                     // (main thread)
  private var shown = false

  public nonisolated func createAudioUnit(with componentDescription: AudioComponentDescription) throws -> AUAudioUnit {
    let made = try SynthAudioUnit(componentDescription: componentDescription, options: [])
    DispatchQueue.main.async {
      self.unit = made
      self.show()
    }
    return made
  }

  public override func viewDidLoad() {
    super.viewDidLoad()
    view.backgroundColor = .black
    preferredContentSize = CGSize(width: 800, height: 560)
    show()
  }

  private func show() {
    guard isViewLoaded, !shown, let unit = unit else { return }
    shown = true
    let screen = UIHostingController(rootView: SynthView(model: SynthModel(unit: unit)).preferredColorScheme(.dark))
    addChild(screen)
    screen.view.frame = view.bounds
    screen.view.autoresizingMask = [.flexibleWidth, .flexibleHeight]
    view.addSubview(screen.view)
    screen.didMove(toParent: self)
  }
}
