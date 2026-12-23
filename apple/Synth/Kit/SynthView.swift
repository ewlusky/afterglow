// SynthKit - the synth's screen, for the app and the plug-in alike.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

public struct SynthView: View {
  private let model: SynthModel

  public init(model: SynthModel) { self.model = model }

  public var body: some View {
    FaceHolder(model: model)
      .id(ObjectIdentifier(model))                   // (another unit: a screen of its own)
      .ignoresSafeArea()                             // (it keeps clear of the device's edges itself)
  }
}

private struct FaceHolder: UIViewRepresentable {
  let model: SynthModel

  func makeUIView(context: Context) -> SynthFaceView { SynthFaceView(model: model) }
  func updateUIView(_ view: SynthFaceView, context: Context) {}
  static func dismantleUIView(_ view: SynthFaceView, coordinator: ()) { view.close() }
}
