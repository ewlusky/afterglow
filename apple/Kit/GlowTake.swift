// GlowKit – what is heard, as a sound file: everything the engine makes, as it is played.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// It listens at the Audio Unit's own output: 48 kHz whatever the hardware runs at, and nothing of another app's. iOS
// hands the sound over on a thread that may write files (not the audio thread). The file is a WAV of 24 bits, which every
// music program opens. It begins with the first sound, not with the silence before it, and is made in a folder that iOS
// empties: only a finished one goes to its place, so a file that is there is whole.
// Everything here is for the main thread but `heard`.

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

  private let file: URL
  private let part: URL
  private let done: (Result<Made, Error>) -> Void
  private var node: AVAudioNode?
  private var told = false

  // (both threads')
  private let lock = NSLock()
  private var out: AVAudioFile?
  private var frames: AVAudioFramePosition = 0
  private var ending = false

  init(file: URL, _ done: @escaping (Result<Made, Error>) -> Void) throws {
    self.file = file
    self.done = done
    part = FileManager.default.temporaryDirectory.appendingPathComponent("take-\(UUID().uuidString).wav")
    let format = GlowAudioUnit.format
    out = try AVAudioFile(forWriting: part, settings: [
      AVFormatIDKey: kAudioFormatLinearPCM, AVSampleRateKey: format.sampleRate, AVNumberOfChannelsKey: format.channelCount,
      AVLinearPCMBitDepthKey: 24, AVLinearPCMIsFloatKey: false, AVLinearPCMIsBigEndianKey: false, AVLinearPCMIsNonInterleaved: false
    ], commonFormat: .pcmFormatFloat32, interleaved: false)
  }

  deinit { try? FileManager.default.removeItem(at: part) }

  /// How long the file is so far (0: nothing was heard yet).
  public var seconds: Double {
    lock.lock()
    defer { lock.unlock() }
    return Double(frames) / GlowAudioUnit.format.sampleRate
  }

  /// The unit's node: the first, and each one iOS's audio is built again with.
  func listen(to node: AVAudioNode) {
    leave()
    self.node = node
    node.installTap(onBus: 0, bufferSize: 4096, format: GlowAudioUnit.format) { [weak self] buffer, _ in self?.heard(buffer) }
  }

  func leave() {
    node?.removeTap(onBus: 0)
    node = nil
  }

  func end() {
    lock.lock()
    ending = true
    lock.unlock()
    // (no more sound comes when it was stopped meanwhile: then the file ends where it is)
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.6) { [weak self] in self?.close(nil) }
  }

  /// The next piece of sound, on a thread of iOS's.
  private func heard(_ buffer: AVAudioPCMBuffer) {
    lock.lock()
    defer { lock.unlock() }
    guard let out = out else { return }
    var piece: AVAudioPCMBuffer? = buffer
    if frames == 0 { piece = GlowTake.first(buffer).flatMap { GlowTake.rest(of: buffer, from: $0) } }
    var failed: Error?
    if ending { piece = piece.flatMap { GlowTake.rest(of: $0, from: 0) } }   // (iOS's own buffer is not written to)
    if let piece = piece {
      if ending { GlowTake.fade(piece) }
      do {
        try out.write(from: piece)
        frames += AVAudioFramePosition(piece.frameLength)
      } catch { failed = error }
    }
    if ending || failed != nil {
      self.out = nil                                   // (that closes it)
      DispatchQueue.main.async { [weak self] in self?.close(failed) }
    }
  }

  /// The file is as long as it gets: to its place, and told, once.
  private func close(_ error: Error?) {
    guard !told else { return }
    told = true
    leave()
    lock.lock()
    out = nil
    let n = frames
    lock.unlock()
    // (a device that is full still has what fitted)
    guard n > 0 else { return done(.failure(error ?? Failure.nothingHeard)) }
    do {
      try FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
      try FileManager.default.moveItem(at: part, to: file)
      done(.success(Made(file: file, seconds: Double(n) / GlowAudioUnit.format.sampleRate, cut: error != nil)))
    } catch { done(.failure(error)) }
  }

  // MARK: a piece of sound

  /// Where the first sound is; nil: it is all silence.
  static func first(_ b: AVAudioPCMBuffer) -> Int? {
    guard let d = b.floatChannelData else { return nil }
    return (0..<Int(b.frameLength)).first { i in (0..<Int(b.format.channelCount)).contains { abs(d[$0][i]) > silence } }
  }

  static func rest(of b: AVAudioPCMBuffer, from: Int) -> AVAudioPCMBuffer? {
    let n = Int(b.frameLength) - from
    guard n > 0, let new = AVAudioPCMBuffer(pcmFormat: b.format, frameCapacity: AVAudioFrameCount(n)), let d = b.floatChannelData, let e = new.floatChannelData else { return nil }
    for c in 0..<Int(b.format.channelCount) { e[c].update(from: d[c] + from, count: n) }
    new.frameLength = AVAudioFrameCount(n)
    return new
  }

  /// Down to nothing by its end.
  static func fade(_ b: AVAudioPCMBuffer) {
    guard let d = b.floatChannelData, b.frameLength > 0 else { return }
    let n = Int(b.frameLength)
    for c in 0..<Int(b.format.channelCount) { for i in 0..<n { d[c][i] *= Float(n - 1 - i) / Float(n) } }
  }
}
