// SynthKit - how a sound of a person's own gets into the synth: the window with their files, a file that is dropped on a wave,
// and whatever kind of sound the system can open.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import AVFAudio
import SynthCore
import UIKit
import UniformTypeIdentifiers

enum SynthWaveFile {
  /// Every kind of sound, and the wavetables that have a name of their own.
  static let kinds: [UTType] = [.audio, UTType(filenameExtension: "wt")].compactMap { $0 }

  /// Up to half a second: never on the main thread.
  static func read(_ url: URL, name: String) -> Result<SynthWave.Found, SynthWave.Unfit> {
    do {
      do { return .success(try SynthWave.read(Data(contentsOf: url, options: .mappedIfSafe), name: name)) } catch SynthWave.Unfit.noFile {}
      // (the core reads .wav and .wt, where a wavetable says how long its forms are; the system reads the rest)
      let (x, rate) = try samples(url)
      return .success(try SynthWave.listen(x, rate: rate, name: name))
    } catch { return .failure(error as? SynthWave.Unfit ?? .noFile) }
  }

  /// As much as is listened to, all channels in one.
  private static func samples(_ url: URL) throws -> ([Float], Double) {
    let file = try AVAudioFile(forReading: url), kind = file.processingFormat, sides = Int(kind.channelCount)
    let most = Int(min(Double(file.length), kind.sampleRate * Double(SYNTH_TABLE_SECONDS)))
    guard most > 0, sides > 0, let piece = AVAudioPCMBuffer(pcmFormat: kind, frameCapacity: 1 << 16) else { throw SynthWave.Unfit.noFile }
    var x: [Float] = []
    x.reserveCapacity(most)
    while x.count < most {
      // (where a file is cut off, what came before it still counts)
      guard (try? file.read(into: piece, frameCount: AVAudioFrameCount(min(1 << 16, most - x.count)))) != nil, piece.frameLength > 0,
            let from = piece.floatChannelData else { break }
      for i in 0..<Int(piece.frameLength) { x.append((0..<sides).reduce(0) { $0 + from[$1][i] } / Float(sides)) }
    }
    return (x, kind.sampleRate)
  }
}

/// Between the synth's screen and a person's files.
@MainActor final class FaceFiles: NSObject, UIDocumentPickerDelegate, UIDropInteractionDelegate {
  private weak var view: SynthFaceView?
  /// Which oscillator each window was opened for. (Kept by window: iOS says that one is there only once it has come, and a
  /// second tap in the meantime opens none, and must not send the first one's file elsewhere.)
  private let wanted = NSMapTable<UIDocumentPickerViewController, NSNumber>.weakToStrongObjects()
  /// How many files each oscillator has been given: only the last one counts.
  private var given = [0, 0]
  private static let desk = DispatchQueue(label: "synth.files", qos: .userInitiated)

  init(_ view: SynthFaceView) {
    self.view = view
    super.init()
    view.addInteraction(UIDropInteraction(delegate: self))
    view.scene.fetch = { [weak self] in self?.pick(for: $0) }
  }

  // MARK: the window with the files

  private func pick(for osc: Int) {
    guard let view = view, let from = sequence(first: view as UIResponder, next: { $0.next }).lazy.compactMap({ $0 as? UIViewController }).first,
          from.presentedViewController == nil else { return }
    let window = UIDocumentPickerViewController(forOpeningContentTypes: SynthWaveFile.kinds, asCopy: true)
    wanted.setObject(NSNumber(value: osc), forKey: window)
    window.delegate = self
    from.present(window, animated: true)
  }
  func documentPicker(_ controller: UIDocumentPickerViewController, didPickDocumentsAt urls: [URL]) {
    guard let url = urls.first, let osc = wanted.object(forKey: controller)?.intValue else { return }
    // (it is a copy, which is ours to throw away; whatever lies anywhere else is the person's)
    let ours = url.resolvingSymlinksInPath().path.hasPrefix(FileManager.default.temporaryDirectory.resolvingSymlinksInPath().path)
    open(url, for: osc, copy: ours)
  }

  func open(_ url: URL, for osc: Int, copy: Bool = false) {
    let name = url.deletingPathExtension().lastPathComponent, n = listen(osc, name)
    FaceFiles.desk.async { [weak self] in
      let found = SynthWaveFile.read(url, name: name)
      if copy { try? FileManager.default.removeItem(at: url) }
      DispatchQueue.main.async { [weak self] in self?.came(found, osc, name, n) }
    }
  }
  private func listen(_ osc: Int, _ name: String) -> Int {
    given[osc] += 1
    view?.scene.listens(osc, to: name)
    return given[osc]
  }
  private func came(_ found: Result<SynthWave.Found, SynthWave.Unfit>, _ osc: Int, _ name: String, _ n: Int) {
    guard let scene = view?.scene, given[osc] == n else { return }
    guard scene.took(found, for: osc, from: name) else { return }
    UIAccessibility.post(notification: .announcement, argument: scene.words)
  }

  // MARK: a file that is dropped

  /// As what it gives itself out, if that is a sound.
  private func kind(_ p: NSItemProvider) -> String? {
    let all = p.registeredTypeIdentifiers
    if let k = all.first(where: { id in UTType(id).map { t in SynthWaveFile.kinds.contains { t == $0 || t.conforms(to: $0) } } ?? false }) { return k }
    return p.suggestedName?.lowercased().hasSuffix(".wt") == true ? all.first : nil
  }
  @discardableResult private func over(_ session: UIDropSession?) -> Int? {
    guard let view = view else { return nil }
    return view.scene.hover(session.map { let at = $0.location(in: view); return (Double(at.x), Double(at.y)) })
  }

  func dropInteraction(_ interaction: UIDropInteraction, canHandle session: UIDropSession) -> Bool { session.items.contains { kind($0.itemProvider) != nil } }
  func dropInteraction(_ interaction: UIDropInteraction, sessionDidUpdate session: UIDropSession) -> UIDropProposal {
    UIDropProposal(operation: over(session) == nil ? .cancel : .copy)
  }
  func dropInteraction(_ interaction: UIDropInteraction, sessionDidExit session: UIDropSession) { over(nil) }
  func dropInteraction(_ interaction: UIDropInteraction, sessionDidEnd session: UIDropSession) { over(nil) }
  func dropInteraction(_ interaction: UIDropInteraction, performDrop session: UIDropSession) {
    let osc = over(session), item = session.items.lazy.map(\.itemProvider).first { self.kind($0) != nil }
    over(nil)
    guard let o = osc, let p = item, let kind = kind(p) else { return }
    let said = p.suggestedName.map { $0 as NSString }, name = said.map { UTType(filenameExtension: $0.pathExtension)?.isDeclared == true || $0.pathExtension.lowercased() == "wt" ? $0.deletingPathExtension : $0 as String }
    let n = listen(o, name ?? "Your sound")
    // (the file is there only until this returns)
    p.loadFileRepresentation(forTypeIdentifier: kind) { [weak self] url, _ in
      let called = name ?? url?.deletingPathExtension().lastPathComponent ?? "Your sound"
      let found = url.map { SynthWaveFile.read($0, name: called) } ?? .failure(.noFile)
      DispatchQueue.main.async { [weak self] in self?.came(found, o, called, n) }
    }
  }
}
