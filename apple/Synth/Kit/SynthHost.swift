// SynthKit - the app's own sound: the audio session, an AVAudioEngine with the synth's Audio Unit in it, and the instruments
// that play it (SynthMIDI.swift).
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// Off the screen it plays on for whoever plays an instrument, with the notes on another app's page perhaps, and rests ten
// minutes after the last note; with no instrument it rests at once. Main thread only.

import AVFoundation
import Combine

public final class SynthHost: ObservableObject {
  /// What is wrong, in words for a person. Empty while there is sound.
  @Published public private(set) var trouble = ""
  /// The screen's side of the unit that plays now. Nil until there is one.
  @Published public private(set) var model: SynthModel?
  public private(set) var unit: SynthAudioUnit?
  /// Somebody has played in the last ten minutes, on an instrument perhaps, and touches no screen: the device is not to go
  /// to sleep over it.
  @Published public private(set) var awake = false

  private var engine = AVAudioEngine()
  private var midi: SynthMIDI?
  private var watch: Timer?
  private var heard: (notes: UInt64, at: Date) = (0, .distantPast)
  /// Off the screen; and there it has been put to rest.
  private var away = false, resting = false
  private var watching: [NSObjectProtocol] = []

  public init() {}

  deinit {
    watch?.invalidate()
    watching.forEach { NotificationCenter.default.removeObserver($0) }
  }

  /// Once, when the app opens.
  public func start() {
    guard watching.isEmpty else { return }
    SynthAudioUnit.register()
    on(.AVAudioEngineConfigurationChange) { host, note in
      if note.object as? AVAudioEngine === host.engine { host.play() }
    }
    on(AVAudioSession.interruptionNotification) { host, note in
      let kind = note.userInfo?[AVAudioSessionInterruptionTypeKey] as? UInt
      if kind == AVAudioSession.InterruptionType.ended.rawValue { return host.play() }
      // (a call: nothing is played now, and nothing is to wait and sound after it)
      host.midi = nil
      host.model?.hush()
    }
    // (iOS reset its media services: every audio object is dead, and is made again with the same patch)
    on(AVAudioSession.mediaServicesWereResetNotification) { host, _ in host.build() }
    build()
  }

  /// On the screen, or back on it.
  public func front() {
    (away, resting) = (false, false)
    play()
  }

  /// Off the screen.
  public func leave() {
    away = true
    look()
    if !awake || model?.instruments.isEmpty ?? true { rest() }
  }

  /// Plays on if it had stopped, unless it rests.
  private func play() {
    guard let unit = unit, !engine.isRunning, !resting else { return }
    let session = AVAudioSession.sharedInstance()
    do {
      try session.setCategory(.playback, mode: .default, options: [.mixWithOthers])
      try session.setPreferredSampleRate(SynthAudioUnit.format.sampleRate)
      try session.setPreferredIOBufferDuration(128 / SynthAudioUnit.format.sampleRate)
      try session.setActive(true)
      try engine.start()
      trouble = ""
      if midi == nil { midi = SynthMIDI(engine: unit.engine) { [weak self] in self?.model?.instruments = $0 } }
      if watch == nil { watch = Timer.scheduledTimer(withTimeInterval: 5, repeats: true) { [weak self] _ in self?.look() } }
    } catch {
      trouble = "No sound: \(error.localizedDescription)"
    }
  }

  /// It stops, and so uses no battery. (iOS puts the app to sleep, and what an instrument sends meanwhile would wait for it:
  /// so nobody is connected then)
  private func rest() {
    resting = true
    midi = nil
    watch?.invalidate()
    watch = nil
    awake = false
    model?.hush()
    engine.pause()
  }

  /// Has anybody played?
  private func look() {
    guard let now = unit?.engine.stats else { return }
    if now.notes != heard.notes || now.voices > 0 { heard = (now.notes, Date()) }
    let lately = Date().timeIntervalSince(heard.at) < 600
    if lately != awake { awake = lately }
    if away, !awake { rest() }
  }

  private func on(_ name: Notification.Name, _ what: @escaping (SynthHost, Notification) -> Void) {
    watching.append(NotificationCenter.default.addObserver(forName: name, object: nil, queue: .main) { [weak self] note in
      if let self = self { what(self, note) }
    })
  }

  private func build() {
    // (the first time: the first sound of our own)
    let patch = unit?.patch ?? FaceSound.all[0].patch, tempo = model?.tempo ?? FaceSound.all[0].bpm
    midi = nil
    engine = AVAudioEngine()
    unit = nil
    AVAudioUnit.instantiate(with: SynthAudioUnit.inApp, options: []) { [weak self] node, error in
      DispatchQueue.main.async {
        guard let self = self else { return }
        guard let node = node, let unit = node.auAudioUnit as? SynthAudioUnit else {
          self.trouble = "No sound: \(error?.localizedDescription ?? "the synth did not open")"
          return
        }
        unit.patch = patch
        unit.keep(tempo: tempo)
        self.engine.attach(node)
        self.engine.connect(node, to: self.engine.mainMixerNode, format: SynthAudioUnit.format)
        self.unit = unit
        self.model = SynthModel(unit: unit)
        self.play()
      }
    }
  }
}
