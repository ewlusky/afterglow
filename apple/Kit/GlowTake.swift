// GlowKit – what is heard, as a sound file: everything the engine makes, as it is played.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// The engine hands it over (Core/include/glowcore.h, glow_heard): what the host gets, 48 kHz whatever the hardware runs
// at and nothing of another app's, but for the loops' click, which only the player hears. It is fetched and written on a
// queue, so that a slow disk holds nobody up.
// The file is a WAV of 24 bits, which every music program opens. It begins with the first sound, not with the silence
// before it, and is made in another place (`part`): only a finished one goes to its own, so a file that is there is
// whole. What an app that was ended leaves at `part` can still be mended (both apps do: Look/SongShelf.swift).
// Everything here is for the main thread but what is on the queue.

import AVFoundation

public final class GlowTake {
  public struct Made: Equatable {
    public let file: URL
    public let seconds: Double
    /// It ended by itself: no more could be written.
    public let cut: Bool
  }
  public enum Failure: LocalizedError {
    case nothingHeard
    public var errorDescription: String? { "Nothing was heard, so there is no recording." }
  }

  /// Under this a sample is silence (-90 dB).
  static let silence: Float = 0.000_032
  /// A WAV counts its bytes in 32 bits: it ends by itself before that (four hours).
  static let longest: AVAudioFramePosition = 48_000 * 60 * 60 * 4

  /// How often what was heard is fetched (the engine keeps 2.7 seconds of it).
  static let every = 0.05
  /// So many frames are kept back until more has come: when the sound stops before the file does, there is still an end to
  /// fade out (20 ms).
  static let tail = 960

  private let engine: GlowEngine
  private let file: URL
  private let part: URL
  private let done: (Result<Made, Error>) -> Void

  // (both threads')
  private let lock = NSLock()
  private var written: AVAudioFramePosition = 0
  /// It is finished, and could not go to its place: it stays at `part`, to be mended there.
  private var stays = false

  // (the queue's)
  private let files = DispatchQueue(label: "glow.take", qos: .userInitiated)
  private let clock: DispatchSourceTimer
  private let piece = AVAudioPCMBuffer(pcmFormat: GlowAudioUnit.format, frameCapacity: 1 << 17 + 1 << 10)!   // (as much as the engine keeps, and the tail)
  /// Frames at the start of `piece` that wait to be written.
  private var kept = 0
  /// The first sound was there.
  private var begun = false
  private var out: AVAudioFile?

  init(engine: GlowEngine, file: URL, part: URL, _ done: @escaping (Result<Made, Error>) -> Void) throws {
    self.engine = engine
    self.file = file
    self.part = part
    self.done = done
    // (both places now: when the file is finished the device may be full)
    for place in [part, file] { try FileManager.default.createDirectory(at: place.deletingLastPathComponent(), withIntermediateDirectories: true) }
    let format = GlowAudioUnit.format
    out = try AVAudioFile(forWriting: part, settings: [
      AVFormatIDKey: kAudioFormatLinearPCM, AVSampleRateKey: format.sampleRate, AVNumberOfChannelsKey: format.channelCount,
      AVLinearPCMBitDepthKey: 24, AVLinearPCMIsFloatKey: false, AVLinearPCMIsBigEndianKey: false, AVLinearPCMIsNonInterleaved: false
    ], commonFormat: .pcmFormatFloat32, interleaved: false)
    guard engine.hear(true) else { throw POSIXError(.ENOMEM) }
    clock = DispatchSource.makeTimerSource(queue: files)
    clock.schedule(deadline: .now() + GlowTake.every, repeating: GlowTake.every)
    clock.setEventHandler { [weak self] in self?.fetch() }
    clock.resume()
  }

  deinit {
    clock.cancel()
    if !stays { try? FileManager.default.removeItem(at: part) }
  }

  /// How long the file is so far (0: nothing was heard yet).
  public var seconds: Double {
    lock.lock()
    defer { lock.unlock() }
    return Double(written) / GlowAudioUnit.format.sampleRate
  }

  /// A tenth of a second more, faded out. (No more sound comes when it was stopped meanwhile: then the tail is what fades.)
  func end() {
    files.async {
      self.clock.cancel()
      self.files.asyncAfter(deadline: .now() + 0.1) { self.fetch(last: true) }
    }
  }

  /// What was heard since the last time, into the file (on the queue).
  private func fetch(last: Bool = false) {
    guard let out = out else { return }
    var failed: Error?
    do {
      let all = read(), now = last ? all : max(0, all - GlowTake.tail)
      kept = all
      if now > 0 {
        piece.frameLength = AVAudioFrameCount(now)
        if last { GlowTake.fade(piece) }
        try out.write(from: piece)
        kept = all - now
        for c in 0..<2 { memmove(piece.floatChannelData![c], piece.floatChannelData![c] + now, kept * MemoryLayout<Float>.size) }
        lock.lock()
        written += AVAudioFramePosition(now)
        lock.unlock()
      }
    } catch { failed = error }
    guard last || failed != nil || written >= GlowTake.longest else { return }
    clock.cancel()
    self.out = nil                                     // (that closes it)
    let n = written
    DispatchQueue.main.async { self.close(failed, n) }
  }

  /// To its place, and told.
  private func close(_ error: Error?, _ n: AVAudioFramePosition) {
    engine.hear(false)
    // (a device that is full still has what fitted)
    guard n > 0 else { return done(.failure(error ?? Failure.nothingHeard)) }
    do {
      try FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
      try FileManager.default.moveItem(at: part, to: file)
      done(.success(Made(file: file, seconds: Double(n) / GlowAudioUnit.format.sampleRate, cut: error != nil)))
    } catch {
      stays = true
      done(.failure(error))
    }
  }

  /// All that waits to be read, into `piece` behind the tail; at the start of the file without the silence before the first
  /// sound. How many frames `piece` has then.
  private func read() -> Int {
    let d = piece.floatChannelData!
    var n = engine.heard(d[0] + kept, d[1] + kept, Int(piece.frameCapacity) - kept)
    if !begun {
      let first = (0..<n).first { max(abs(d[0][$0]), abs(d[1][$0])) > GlowTake.silence } ?? n
      n -= first
      for c in 0..<2 { memmove(d[c], d[c] + first, n * MemoryLayout<Float>.size) }
      begun = n > 0
    }
    return kept + n
  }

  /// Down to nothing by its end.
  private static func fade(_ b: AVAudioPCMBuffer) {
    let d = b.floatChannelData!, n = Int(b.frameLength)
    for c in 0..<2 { for i in 0..<n { d[c][i] *= Float(n - 1 - i) / Float(n) } }
  }
}
