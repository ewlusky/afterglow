// SynthKit - the synth's screen, for the app and the plug-in alike.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

public struct SynthView: View {
  private let model: SynthModel
  private let find: (() -> Void)?

  /// `find`: what the button for instruments does. Without it there is no such button: in a host, the host connects them.
  public init(model: SynthModel, find: (() -> Void)? = nil) {
    self.model = model
    self.find = find
  }

  public var body: some View {
    FaceHolder(model: model, find: find)
      .id(ObjectIdentifier(model))                   // (another unit: a screen of its own)
      .ignoresSafeArea()                             // (it keeps clear of the device's edges itself)
  }
}

private struct FaceHolder: UIViewRepresentable {
  let model: SynthModel
  let find: (() -> Void)?

  func makeUIView(context: Context) -> SynthFaceView { SynthFaceView(model: model, find: find) }
  func updateUIView(_ view: SynthFaceView, context: Context) {}
  static func dismantleUIView(_ view: SynthFaceView, coordinator: ()) { view.close() }
}
