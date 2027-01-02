// Both apps – what their packs' pages are made of, over the library (Kit/GlowLibrary.swift): every pack there is as a card, its
// picture made small, one of its sounds heard by itself, which packs are on, and zips added with a word on how far that is.
// What plays on whom is each app's own (`PackHost`, `readLibrary` in its model).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import AVFoundation
import ImageIO
import SwiftUI
import UIKit
import GlowKit

/// What the packs' page (PacksView.swift) asks of its app.
protocol PackHost: AnyObject {
  /// Those that are turned on.
  var packs: [GlowPack] { get }
  func turn(pack id: String, on: Bool)
  func cover(_ id: String, side: Int, done: @escaping (UIImage?) -> Void)
  func hear(pack id: String, sound: String, done: ((String?) -> Void)?)
}

private struct PackHostKey: EnvironmentKey { static let defaultValue: (any PackHost)? = nil }
extension EnvironmentValues {
  var packHost: (any PackHost)? {
    get { self[PackHostKey.self] }
    set { self[PackHostKey.self] = newValue }
  }
}

/// Main thread.
final class PackKeeper {
  private let library: GlowLibrary
  /// Which packs are on: the device keeps it, not a song.
  private static let onKey = "packs.on"
  private let covers = NSCache<NSString, UIImage>()
  private var taster: AVAudioPlayer?, tasting = 0
  /// iOS's leave to go on adding for a moment when the app is left.
  private var pass = UIBackgroundTaskIdentifier.invalid

  init(_ library: GlowLibrary) { self.library = library }

  // MARK: which are on

  /// What the device kept of it; false: nothing yet.
  func readOn() -> Bool {
    guard let on = UserDefaults.standard.stringArray(forKey: PackKeeper.onKey) else { return false }
    library.wanted = Set(on)
    return true
  }
  func keepOn() { UserDefaults.standard.set((library.wanted ?? []).sorted(), forKey: PackKeeper.onKey) }
  /// Every pack that is read now is on: for an app that read them all before there was anything to turn.
  func allOn() {
    library.wanted = Set(library.cards.filter { $0.isOpen && !$0.pack.isSamples }.map { $0.pack.id })
    keepOn()
  }

  // MARK: what the library found

  /// Into the rack, and what the packs that are on say of each of their sounds.
  func read(into rack: inout PackRack) -> [String: PackLine] {
    rack.here = library.cards.map { PackRack.Here(pack: $0.pack, file: $0.file, bytes: $0.bytes, isOpen: $0.isOpen, why: $0.why, picture: $0.picture, colours: $0.colours) }
    rack.on = library.wanted ?? []
    rack.plain = Dictionary(grouping: library.packs.filter { !$0.id.hasPrefix(GlowPackFile.shelf) }) { $0.file }.sorted { $0.key < $1.key }.map { file, packs in
      PackRack.Plain(file: file, bytes: library.bytes(of: file), sounds: packs.flatMap { $0.sounds }.map {
        PackLine(id: $0.id, name: $0.name, engine: $0.isTropic ? "Equator2" : "", shelf: Shelf(category: $0.category), tags: [], shape: nil)
      })
    }
    return Dictionary(rack.here.filter { $0.isOpen }.flatMap { $0.pack.sounds.map(PackRack.line) }.map { ($0.id, $0) }, uniquingKeysWith: { a, _ in a })
  }
  /// The sounds of the packs that are on, by the shelf each pack says they stand on.
  func shelved(_ lines: [String: PackLine]) -> [Shelf: [GlowPackSound]] {
    Dictionary(grouping: library.packs.filter { $0.id.hasPrefix(GlowPackFile.shelf) }.flatMap { $0.sounds }) { lines[$0.id]?.shelf ?? Shelf(category: $0.category) }
  }

  /// Those of these sounds whose pack is here but off are read for who plays them, and the pack stays off. `done` at once where there is
  /// nothing to read.
  func lend(for sounds: [String], done: @escaping () -> Void) {
    let here = Set(library.cards.filter { !$0.isOpen }.map { $0.pack.id })
    let off = Set(sounds.compactMap { library.sound($0) == nil ? GlowPackFile.pack(of: $0) : nil }).intersection(here)
    guard !off.isEmpty else { return done() }
    let read = DispatchGroup()
    for p in off {
      read.enter()
      library.lend(p) { _ in read.leave() }
    }
    read.notify(queue: .main, execute: done)
  }

  // MARK: a picture, a sound

  /// A pack's picture, as many pixels wide as asked: made small off the main thread, and kept for the next time.
  func cover(_ id: String, side: Int, done: @escaping (UIImage?) -> Void) {
    guard let picture = library.cards.first(where: { $0.pack.id == id })?.picture else { return done(nil) }
    let key = "\(id) \(picture) \(side)" as NSString
    if let kept = covers.object(forKey: key) { return done(kept) }
    library.cover(id) { [weak self] data in
      DispatchQueue.global(qos: .userInitiated).async {
        let image = data.flatMap { CGImageSourceCreateWithData($0 as CFData, nil) }.flatMap {
          CGImageSourceCreateThumbnailAtIndex($0, 0, [kCGImageSourceCreateThumbnailFromImageAlways: true, kCGImageSourceCreateThumbnailWithTransform: true, kCGImageSourceThumbnailMaxPixelSize: side] as [CFString: Any] as CFDictionary)
        }.map { UIImage(cgImage: $0) }
        DispatchQueue.main.async {
          if let image = image { self?.covers.setObject(image, forKey: key) }
          done(image)
        }
      }
    }
  }

  /// One sound of a pack, heard as it is, whether the pack is on or not: made on an engine of its own, so that nothing of the song
  /// changes, and let go again. `done` with what is wrong, nil once it sounds.
  func hear(pack id: String, sound: String, done: ((String?) -> Void)?) {
    hush()
    let my = tasting
    library.lend(id) { [weak self] why in
      guard let self = self, self.tasting == my else { return }
      guard why == nil, let s = self.library.sound(sound) else {
        done?(why ?? "It is not in the pack.")
        return
      }
      DispatchQueue.global(qos: .userInitiated).async {
        let made = Result { () throws -> Data in
          let ready = try GlowLibrary.prepare(s)
          return try GlowEngine.spare.withLock {
            guard let engine = GlowEngine(sampleRate: 48_000), engine.put(ready, slot: 0) else { throw GlowLibrary.Failure("There is no room to play it now.") }
            return GlowEngine.wav(engine.taste(of: engine.builtinCount), sampleRate: 48_000)
          }
        }
        DispatchQueue.main.async {
          guard self.tasting == my else { return }
          switch made {
          case .failure(let error): done?(error.localizedDescription)
          case .success(let wav):
            self.taster = try? AVAudioPlayer(data: wav)
            self.taster?.play()
            done?(nil)
          }
        }
      }
    }
  }
  func hush() {
    tasting += 1
    taster?.stop()
    taster = nil
  }

  // MARK: more of them

  /// Zips copied into the folder and read, each said as its turn comes. They may have to come down from a cloud first: the screen stays
  /// on, and who leaves the app for a moment does not stop it. `done` with what went wrong, one line a file.
  func add(_ urls: [URL], says: @escaping (String) -> Void, done: @escaping ([String]) -> Void) {
    UIApplication.shared.isIdleTimerDisabled = true
    pass = UIApplication.shared.beginBackgroundTask { [weak self] in self?.endPass() }
    library.add(urls, each: { n, file in says(PackRack.says(adding: file, n, of: urls.count)) }) { [weak self] problems in
      UIApplication.shared.isIdleTimerDisabled = false
      self?.endPass()
      if self?.library.wanted != nil { self?.keepOn() }
      done(problems)
    }
  }
  private func endPass() {
    if pass != .invalid { UIApplication.shared.endBackgroundTask(pass) }
    pass = .invalid
  }
}
