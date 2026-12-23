// SynthKit - the app's own sound: the audio session, and an AVAudioEngine with the synth's Audio Unit in it.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// A small one for the proof screen. What GlowHost (apple/Kit/GlowHost.swift) has learnt besides (playing on in the
// background, instruments that keep it awake) comes with the synth's own screens. Main thread only.

import AVFoundation
import Combine

public final class SynthHost: ObservableObject {
  /// What is wrong, in words for a person. Empty while there is sound.
  @Published public private(set) var trouble = ""
  /// The screen's side of the unit that plays now. Nil until there is one.
  @Published public private(set) var model: SynthModel?
  public private(set) var unit: SynthAudioUnit?

  private var engine = AVAudioEngine()
  private var watching: [NSObjectProtocol] = []

  public init() {}

  deinit { watching.forEach { NotificationCenter.default.removeObserver($0) } }

  /// Once, when the app opens.
  public func start() {
    guard watching.isEmpty else { return }
    AUAudioUnit.registerSubclass(SynthAudioUnit.self, as: SynthAudioUnit.inApp, name: "Evan Lusky: ATELIER Synth (in the app)", version: 1)
    on(.AVAudioEngineConfigurationChange) { host, note in
      if note.object as? AVAudioEngine === host.engine { host.play() }
    }
    on(AVAudioSession.interruptionNotification) { host, note in
      let kind = note.userInfo?[AVAudioSessionInterruptionTypeKey] as? UInt
      if kind == AVAudioSession.InterruptionType.ended.rawValue { host.play() } else { host.model?.hush() }
    }
    // (iOS reset its media services: every audio object is dead, and is made again with the same patch)
    on(AVAudioSession.mediaServicesWereResetNotification) { host, _ in host.build() }
    build()
  }

  /// Back on the screen, or the way is free again: plays on if it had stopped.
  public func play() {
    guard unit != nil, !engine.isRunning else { return }
    let session = AVAudioSession.sharedInstance()
    do {
      try session.setCategory(.playback, mode: .default, options: [.mixWithOthers])
      try session.setPreferredSampleRate(SynthAudioUnit.format.sampleRate)
      try session.setPreferredIOBufferDuration(128 / SynthAudioUnit.format.sampleRate)
      try session.setActive(true)
      try engine.start()
      trouble = ""
    } catch {
      trouble = "No sound: \(error.localizedDescription)"
    }
  }

  /// Off the screen: it stops, and so uses no battery.
  public func rest() {
    model?.hush()
    engine.pause()
  }

  private func on(_ name: Notification.Name, _ what: @escaping (SynthHost, Notification) -> Void) {
    watching.append(NotificationCenter.default.addObserver(forName: name, object: nil, queue: .main) { [weak self] note in
      if let self = self { what(self, note) }
    })
  }

  private func build() {
    let patch = unit?.patch
    engine = AVAudioEngine()
    unit = nil
    AVAudioUnit.instantiate(with: SynthAudioUnit.inApp, options: []) { [weak self] node, error in
      DispatchQueue.main.async {
        guard let self = self else { return }
        guard let node = node, let unit = node.auAudioUnit as? SynthAudioUnit else {
          self.trouble = "No sound: \(error?.localizedDescription ?? "the synth did not open")"
          return
        }
        if let patch = patch { unit.patch = patch }
        self.engine.attach(node)
        self.engine.connect(node, to: self.engine.mainMixerNode, format: SynthAudioUnit.format)
        self.unit = unit
        self.model = SynthModel(unit: unit)
        self.play()
      }
    }
  }
}
