// GlowKit – the app's own sound: the audio session and an AVAudioEngine with AFTERGLOW's Audio Unit in it.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// The engine always runs at 48 kHz, as on the FM-1 and in the pages, so a sound is the same sound everywhere; when the
// hardware runs at another rate (some Bluetooth and USB outputs) AVAudioEngine's mixer converts. Main thread only.

import AVFoundation
import AudioToolbox
import UIKit

public final class GlowHost {
  public enum Failure: Error { case noUnit }

  /// What the hardware gives, for the screens.
  public struct Report {
    public var running = false
    public var sampleRate = 0.0
    public var bufferFrames = 0
    public var bufferMs = 0.0
    public var outputLatencyMs = 0.0
    public var route = ""
  }

  public private(set) var unit: GlowAudioUnit?
  public var engine: GlowEngine? { unit?.engine }

  private let av = AVAudioEngine()
  private var node: AVAudioUnit?
  private var watching: [NSObjectProtocol] = []

  public init() {}

  deinit { watching.forEach { NotificationCenter.default.removeObserver($0) } }

  /// Opens the session, makes the unit and starts the sound. `done` is called on the main thread.
  public func start(_ done: @escaping (Result<GlowEngine, Error>) -> Void) {
    do { try openSession() } catch { done(.failure(error)); return }
    GlowAudioUnit.register()
    AVAudioUnit.instantiate(with: GlowAudioUnit.componentDescription, options: []) { [weak self] node, error in
      DispatchQueue.main.async {
        guard let self = self else { return }
        guard let node = node, let unit = node.auAudioUnit as? GlowAudioUnit else {
          done(.failure(error ?? Failure.noUnit))
          return
        }
        self.node = node
        self.unit = unit
        self.av.attach(node)
        self.av.connect(node, to: self.av.mainMixerNode, format: GlowAudioUnit.format)
        do { try self.av.start() } catch { done(.failure(error)); return }
        self.watch()
        done(.success(unit.engine))
      }
    }
  }

  /// The sound again after iOS stopped it (a call, another app, a new output). Safe to call at any time.
  public func resume() {
    guard node != nil, !av.isRunning else { return }
    try? AVAudioSession.sharedInstance().setActive(true)
    try? av.start()
  }

  public var report: Report {
    let s = AVAudioSession.sharedInstance()
    var r = Report()
    r.running = av.isRunning
    r.sampleRate = s.sampleRate
    r.bufferMs = s.ioBufferDuration * 1000
    r.bufferFrames = Int((s.ioBufferDuration * s.sampleRate).rounded())
    r.outputLatencyMs = s.outputLatency * 1000
    r.route = s.currentRoute.outputs.map { $0.portName }.joined(separator: ", ")
    return r
  }

  private func openSession() throws {
    let s = AVAudioSession.sharedInstance()
    try s.setCategory(.playback, mode: .default, options: [.mixWithOthers])
    try s.setPreferredSampleRate(48_000)
    try s.setPreferredIOBufferDuration(128.0 / 48_000.0)
    try s.setActive(true)
  }

  private func watch() {
    let center = NotificationCenter.default
    let again: (Notification) -> Void = { [weak self] _ in self?.resume() }
    watching.append(center.addObserver(forName: .AVAudioEngineConfigurationChange, object: av, queue: .main, using: again))
    watching.append(center.addObserver(forName: AVAudioSession.mediaServicesWereResetNotification, object: nil, queue: .main, using: again))
    watching.append(center.addObserver(forName: UIApplication.didBecomeActiveNotification, object: nil, queue: .main, using: again))
    watching.append(center.addObserver(forName: AVAudioSession.interruptionNotification, object: nil, queue: .main) { [weak self] note in
      let raw = note.userInfo?[AVAudioSessionInterruptionTypeKey] as? UInt
      if raw == AVAudioSession.InterruptionType.ended.rawValue { self?.resume() }
    })
  }
}
