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
  /// The sound as it was left, for the next time the app opens; and as it was written last.
  private let left: URL
  private var wrote: SynthPatch?
  /// It is there while the tempo is to stay with every sound.
  private var steady: URL { left.appendingPathExtension("steady") }
  /// One that was opened with the app before there was a synth to play it.
  private var wanted: SynthPatch?

  public init(left: URL? = nil) {
    self.left = left ?? FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("left.\(SynthShelf.ending)")
  }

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
    write()
    away = true
    look()
    if !awake || model?.instruments.isEmpty ?? true { rest() }
  }

  /// A sound that a person has opened with the app, in Files or from a message: it goes to their own, and plays.
  public func open(_ file: URL) {
    guard let patch = SynthShelf.own.take(file) else {
      let words = "\(file.lastPathComponent) is not a sound for this synth."
      trouble = words
      return DispatchQueue.main.asyncAfter(deadline: .now() + 5) { [weak self] in if self?.trouble == words { self?.trouble = "" } }
    }
    if let model = model { model.open(patch) } else { wanted = patch }
  }

  private func write() {
    guard var now = unit?.patch, let model = model else { return }
    now.tempo = model.tempo
    let stays = FileManager.default.fileExists(atPath: steady.path)
    guard now != wrote || stays != model.steady else { return }
    wrote = now
    try? FileManager.default.createDirectory(at: left.deletingLastPathComponent(), withIntermediateDirectories: true)
    if model.steady { try? Data().write(to: steady) } else { try? FileManager.default.removeItem(at: steady) }
    try? now.data().write(to: left, options: .atomic)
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
    write()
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
    // (the first time: the sound as it was left, or the first of ours)
    let was = (try? Data(contentsOf: left)).flatMap { try? SynthPatch(data: $0) }
    let patch = unit?.patch ?? was ?? FaceSound.all[0].patch, tempo = model?.tempo ?? was?.tempo ?? FaceSound.all[0].bpm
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
        let model = SynthModel(unit: unit)
        model.steady = self.model?.steady ?? FileManager.default.fileExists(atPath: self.steady.path)
        if let sound = self.wanted { model.open(sound) }
        self.wanted = nil
        self.model = model
        self.play()
      }
    }
  }
}
