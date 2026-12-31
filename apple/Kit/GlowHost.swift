// GlowKit – the app's own sound: the audio session and an AVAudioEngine with AFTERGLOW's Audio Unit in it.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// The engine always runs at 48 kHz, as on the FM-1 and in the pages, so a sound is the same sound everywhere; when the
// hardware runs at another rate (some Bluetooth and USB outputs) AVAudioEngine's mixer converts.
//
// The engine (GlowEngine: the settings, the loops, a person's sounds) is made once and kept. Everything of iOS's
// around it can be lost and is then made again around the same engine: after iOS resets its media services every
// audio object an app holds is dead (`rebuild`). And the sound sleeps when nobody can want it: the app in the
// background, nothing heard for a while and no instrument connected (`sleep`); it wakes when the app comes back.
// The loops outlive the app too, once it says so (`keepLoops`, GlowLoops).
// Main thread only.

import AVFoundation
import AudioToolbox
import GlowCore
import UIKit

public final class GlowHost {
  public enum Failure: Error { case noUnit }

  /// What the hardware gives, for the screens.
  public struct Report {
    public var running = false
    /// Put to sleep in the background (`sleep`): it wakes with the app.
    public var asleep = false
    public var sampleRate = 0.0
    public var bufferFrames = 0
    public var bufferMs = 0.0
    public var outputLatencyMs = 0.0
    public var route = ""
  }

  public private(set) var unit: GlowAudioUnit?
  /// The engine: the same from the first start on, whatever becomes of the unit and of iOS's audio around it.
  public private(set) var engine: GlowEngine?
  /// Asked while the app is in the background and the sound is quiet: can somebody still play, though the screen is
  /// away (an instrument is connected)? The sound then stays awake much longer.
  public var instrumentConnected: () -> Bool = { false }
  /// Called when the sound was built again, went to sleep or woke.
  public var onChange: (() -> Void)?
  /// Seconds of nothing heard and nothing played, in the background, before the sound sleeps: with no instrument
  /// connected, and with one (ten minutes: a Lightpad left on beside a phone in a pocket must not empty it).
  public var sleepAfter = 3.0
  public var sleepAfterWithInstrument = 600.0
  public private(set) var asleep = false
  /// The recorded loops' file, once an app keeps them (`keepLoops`).
  public private(set) var loops: GlowLoops?
  /// What is heard goes into a file while there is one (`record`, GlowTake).
  public private(set) var take: GlowTake?
  /// How often the sound was built again around the engine.
  public private(set) var rebuilds = 0
  /// Over 0: the AVAudioEngine does not play to the hardware but makes sound when it is asked to, at most so many
  /// frames at a time (`audio.renderOffline`), and the audio session is left alone. Set before `start`. A test hears
  /// the app's own way of holding the unit so, on a machine with no loudspeaker; a bounce to a file could later.
  public var manualFrames: AVAudioFrameCount = 0
  /// The AVAudioEngine the unit is in now (another after `rebuild`).
  public var audio: AVAudioEngine { av }
  /// Voices the engine keeps back when it is an app's own sound (GS_VOICE_SPARE), so that a note which gives way to
  /// another fades out in a voice of its own instead of being cut off, which clicks: four, so a chord of four struck
  /// when every other voice sounds stays clean. An engine made any other way keeps none back, as the pages' engine
  /// does, and the golden scripts are played so.
  public static let voicesKeptBack: Float = 4
  /// The built-in sounds that hardly answered to pressing answer to a finger that leans in, when the engine is an app's
  /// own sound (GS_PRESS; `GLOW_APPS_PRESS` in glowcore.h is the one place to take it back). An engine made any other
  /// way has them as they were first made, as the pages' engine does.
  public static let leansIn = Float(GLOW_APPS_PRESS)

  private var av = AVAudioEngine()
  private var node: AVAudioUnit?
  private var watching: [NSObjectProtocol] = []
  private var watchingEngine: NSObjectProtocol?
  private var building = false
  /// `start` has not come to its end yet: nothing else makes the sound meanwhile.
  private var starting = false
  /// The next try, put off while the app is in the background: made as soon as it comes back.
  private var nextTry: (() -> Void)?
  /// How long `start` waits between two tries, in seconds, and what a test puts in place of opening the session.
  public var triesEvery = 2.0
  public var opens: (() throws -> Void)?
  /// iOS's audio was lost while it was being built: it is built once more when that is done.
  private var lostMeanwhile = false
  private var inBackground = false
  private var idle: Timer?
  private var eventsSeen: UInt64 = 0
  private var eventsAt = Date()

  public init() {}

  deinit {
    idle?.invalidate()
    watching.forEach { NotificationCenter.default.removeObserver($0) }
    if let w = watchingEngine { NotificationCenter.default.removeObserver(w) }
  }

  /// Opens the session, makes the unit and starts the sound. iOS sometimes refuses, during a call or while another app
  /// lets its sound go: it is tried again until it works. `done`, on the main thread: once with the engine, and once
  /// before that with the reason, when the second try has failed too. Nothing is tried while the app is in the
  /// background. Asked again meanwhile, or when there is a sound, it does nothing.
  public func start(_ done: @escaping (Result<GlowEngine, Error>) -> Void) {
    guard !starting, node == nil else { return }
    starting = true
    watch()                                            // (from now on: a person may leave before the sound is there)
    attempt(1, done)
  }
  private func attempt(_ n: Int, _ done: @escaping (Result<GlowEngine, Error>) -> Void) {
    let failed: (Error) -> Void = { [weak self] error in
      guard let self = self else { return }
      self.drop()                                      // (an AVAudioEngine that did not start is not used again)
      if n == 2 { done(.failure(error)) }
      DispatchQueue.main.asyncAfter(deadline: .now() + (n == 1 ? 0.5 : self.triesEvery)) { [weak self] in
        guard let self = self else { return }
        if self.inBackground { self.nextTry = { [weak self] in self?.attempt(n + 1, done) } } else { self.attempt(n + 1, done) }
      }
    }
    do { try openSession() } catch { return failed(error) }
    build { [weak self] result in
      switch result {
      case .failure(let error): failed(error)
      case .success:
        self?.starting = false
        done(result)
      }
    }
  }

  /// The sound again after iOS stopped it (a call, another app, a new output) or after `sleep`. Safe to call at any
  /// time.
  public func resume() {
    guard !building, !starting else { return }
    guard node != nil else {
      if engine != nil { rebuild() }                   // (iOS's audio was lost while the sound slept)
      return
    }
    if av.isRunning && !asleep { return }
    if manualFrames == 0 { try? AVAudioSession.sharedInstance().setActive(true) }
    do {
      if !av.isRunning { try av.start() }
      if asleep {
        asleep = false
        onChange?()
      }
    } catch {
      rebuild()                                        // (an engine that does not start again is made again)
    }
  }

  /// The sound put to sleep: the notes held let go, the engine stopped, the session given back to iOS, which may
  /// then suspend the app. The engine keeps everything; `resume` wakes it.
  public func sleep() {
    guard node != nil, !asleep, !building else { return }
    engine?.letGo()
    av.stop()
    if manualFrames == 0 { try? AVAudioSession.sharedInstance().setActive(false, options: [.notifyOthersOnDeactivation]) }
    asleep = true
    idle?.invalidate()
    idle = nil
    onChange?()
  }

  /// Everything of iOS's made again around the same engine: after iOS has reset its media services, when the session,
  /// the AVAudioEngine and the unit an app holds are all dead. What the engine holds is untouched: its settings, its
  /// loops, a person's sounds, and everyone's hold of it (Core MIDI's sources, the instruments' drivers).
  public func rebuild() {
    guard engine != nil, !starting else { return }
    if building {
      lostMeanwhile = true
      return
    }
    drop()
    do { try openSession() } catch {
      onChange?()
      return
    }
    build { [weak self] _ in
      guard let self = self else { return }
      self.rebuilds += 1
      self.onChange?()
    }
  }

  /// The loops of the app's last life come back, stopped, and from now on they are kept: call it once the engine has its
  /// settings. `tell`: what a person should know of it (GlowLoops). An app that never asks keeps none (a test).
  public func keepLoops(in file: URL? = GlowLoops.file(), tell: @escaping (String) -> Void) {
    guard loops == nil, let engine = engine, let file = file else { return }
    loops = GlowLoops(engine: engine, file: file, tell: tell)
  }

  /// The key the app starts with is on the engine: from now on the recorded loops (not the drums') move when it does. Until
  /// then a key moves nothing, for it is the one the loops were made in.
  public func loopsFollowKey() { engine?.set(GS_LOOPS_FULL, 0, 1) }

  /// All that is heard from now on, but the loops' click, goes into a sound file too, until `endTake`. False: one is being made already, or
  /// there is no sound to take. `done`: the file, or why there is none, on the main thread; also when the file ends by
  /// itself, because the device is full. Until it is finished it is at `part`.
  @discardableResult
  public func record(to file: URL, by part: URL, _ done: @escaping (Result<GlowTake.Made, Error>) -> Void) -> Bool {
    guard take == nil, let engine = engine, node != nil, !asleep else { return false }
    do {
      take = try GlowTake(engine: engine, file: file, part: part) { [weak self] result in
        self?.take = nil
        done(result)
      }
    } catch { done(.failure(error)) }
    return true
  }

  /// The file closes a moment later, faded out, so that it does not end in a click.
  public func endTake() { take?.end() }

  /// The app goes to the background: iOS lets it finish what is not in the file yet.
  private func finishLoops() {
    guard let loops = loops else { return }
    var task = UIBackgroundTaskIdentifier.invalid
    let end = {
      guard task != .invalid else { return }
      UIApplication.shared.endBackgroundTask(task)
      task = .invalid
    }
    task = UIApplication.shared.beginBackgroundTask(withName: "loops", expirationHandler: end)
    loops.flush(end)
  }

  public var report: Report {
    let s = AVAudioSession.sharedInstance()
    var r = Report()
    r.running = av.isRunning
    r.asleep = asleep
    r.sampleRate = s.sampleRate
    r.bufferMs = s.ioBufferDuration * 1000
    r.bufferFrames = Int((s.ioBufferDuration * s.sampleRate).rounded())
    r.outputLatencyMs = s.outputLatency * 1000
    r.route = s.currentRoute.outputs.map { $0.portName }.joined(separator: ", ")
    return r
  }

  /// Whether a sound that has been quiet and untouched so long, in the background, is to sleep.
  public static func sleeps(quiet: Double, untouched: Double, instrument: Bool, after: Double, afterWithInstrument: Double) -> Bool {
    let wait = instrument ? afterWithInstrument : after
    return quiet >= wait && untouched >= wait
  }

  private func openSession() throws {
    if let opens = opens { return try opens() }
    if manualFrames > 0 { return }
    let s = AVAudioSession.sharedInstance()
    try s.setCategory(.playback, mode: .default, options: [.mixWithOthers])
    try s.setPreferredSampleRate(48_000)
    try s.setPreferredIOBufferDuration(128.0 / 48_000.0)
    try s.setActive(true)
  }

  /// A unit around the engine there is (the first time: a new engine, the unit's own), in the AVAudioEngine, started.
  private func build(_ done: @escaping (Result<GlowEngine, Error>) -> Void) {
    building = true
    GlowAudioUnit.register()
    GlowAudioUnit.adopt(engine)
    AVAudioUnit.instantiate(with: GlowAudioUnit.componentDescription, options: []) { [weak self] node, error in
      DispatchQueue.main.async {
        GlowAudioUnit.adopt(nil)
        guard let self = self else { return }
        self.building = false
        guard let node = node, let unit = node.auAudioUnit as? GlowAudioUnit else {
          done(.failure(error ?? Failure.noUnit))
          return
        }
        if self.engine == nil {                        // (the first start)
          unit.engine.set(GS_VOICE_SPARE, 0, GlowHost.voicesKeptBack)
          unit.engine.set(GS_PRESS, 0, GlowHost.leansIn)
          unit.engine.set(GS_HEADROOM, 0, 1)           // (chords stay clean: ag_engine.c, headroom_sub)
          unit.engine.set(GS_FX_LINE, 0, 1)            // (Emulsion and Wobbler come on without a click: ag_fx_dsp.h)
          unit.engine.set(GS_LOOPS_FULL, 0, 2)         // (the loops as the apps have them: ag_play.h, lp_full; once the
                                                       //  app has set its key they go with it: loopsFollowKey)
        }
        if self.lostMeanwhile {                        // (what was just made is dead already: once more)
          self.lostMeanwhile = false
          self.engine = unit.engine
          done(.success(unit.engine))
          self.rebuild()
          return
        }
        self.node = node
        self.unit = unit
        self.engine = unit.engine
        self.av.attach(node)
        self.watchEngine()
        do {
          if self.manualFrames > 0 {
            self.av.connect(node, to: self.av.outputNode, format: GlowAudioUnit.format)
            try self.av.enableManualRenderingMode(.offline, format: GlowAudioUnit.format, maximumFrameCount: self.manualFrames)
          } else {
            self.av.connect(node, to: self.av.mainMixerNode, format: GlowAudioUnit.format)
          }
          try self.av.start()
        } catch {
          done(.failure(error))
          return
        }
        self.asleep = false
        done(.success(unit.engine))
      }
    }
  }

  /// The AVAudioEngine and the unit let go of (the engine stays): they are dead, or about to be made again.
  private func drop() {
    engine?.letGo()
    av.stop()
    if let w = watchingEngine { NotificationCenter.default.removeObserver(w) }
    watchingEngine = nil
    node = nil
    unit = nil
    av = AVAudioEngine()
  }

  private func watchEngine() {
    if let w = watchingEngine { NotificationCenter.default.removeObserver(w) }
    watchingEngine = NotificationCenter.default.addObserver(forName: .AVAudioEngineConfigurationChange, object: av, queue: .main) { [weak self] _ in
      guard let self = self, !self.asleep else { return }
      self.resume()
    }
  }

  private func watch() {
    guard watching.isEmpty else { return }
    let center = NotificationCenter.default
    watching.append(center.addObserver(forName: AVAudioSession.mediaServicesWereResetNotification, object: nil, queue: .main) { [weak self] _ in
      guard let self = self else { return }
      if self.asleep { self.drop() } else { self.rebuild() }       // (asleep: made again when the app comes back)
    })
    watching.append(center.addObserver(forName: UIApplication.didBecomeActiveNotification, object: nil, queue: .main) { [weak self] _ in
      guard let self = self else { return }
      self.inBackground = false
      self.idle?.invalidate()
      self.idle = nil
      if let next = self.nextTry {
        self.nextTry = nil
        next()
      } else { self.resume() }
    })
    watching.append(center.addObserver(forName: UIApplication.didEnterBackgroundNotification, object: nil, queue: .main) { [weak self] _ in
      guard let self = self else { return }
      self.inBackground = true
      // (the screen is away: with no instrument connected nobody holds a note any more, and none may ring on)
      if !self.instrumentConnected() { self.engine?.letGo() }
      self.eventsSeen = self.engine?.stats.events ?? 0
      self.eventsAt = Date()
      self.idle?.invalidate()
      self.idle = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in self?.considerSleep() }
      self.finishLoops()
    })
    watching.append(center.addObserver(forName: AVAudioSession.interruptionNotification, object: nil, queue: .main) { [weak self] note in
      guard let self = self else { return }
      let raw = note.userInfo?[AVAudioSessionInterruptionTypeKey] as? UInt
      if raw == AVAudioSession.InterruptionType.began.rawValue {
        self.engine?.letGo()                           // (a call: no note is still held when the sound comes back)
      } else if raw == AVAudioSession.InterruptionType.ended.rawValue, !self.asleep {
        self.resume()
      }
    })
  }

  /// Once a second in the background: the sound sleeps when it has been quiet and untouched long enough.
  private func considerSleep() {
    guard inBackground, !asleep, !building, !(loops?.flushing ?? false), let engine = engine else { return }
    let s = engine.stats
    if s.events != eventsSeen {
      eventsSeen = s.events
      eventsAt = Date()
    }
    if GlowHost.sleeps(quiet: engine.quietSeconds, untouched: Date().timeIntervalSince(eventsAt), instrument: instrumentConnected(),
                       after: sleepAfter, afterWithInstrument: sleepAfterWithInstrument) {
      self.sleep()
    }
  }
}
