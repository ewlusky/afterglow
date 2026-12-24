// SynthKit - a person's own sounds: a folder with a file for each, which they can copy, send and bring back.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// A file is a patch (SynthPatch.swift), and its name is the sound's name, whatever stands inside: who renames the file has
// renamed the sound. Only a name of one of our own sounds is not to be had: such a file's sound goes by the next one that is
// free ("Slow Weather 2"), and the file stays as it is. The app's folder is the one the Files app shows. The plug-in lives in a folder of its own, where the
// app's sounds are not: iOS lets the two share one only through an App Group, which is still to come.
// Any thread: a host asks for them on whichever it likes.

import Foundation

public final class SynthShelf {
  public static let ending = "synthpatch"
  /// Told on the main thread, by the shelf: its sounds are not the ones that they were.
  static let turned = Notification.Name("SynthShelf.turned")
  /// No sound is larger: with two waves of its own it has some 3 MB.
  static let most = 8 << 20
  /// The longest name there is room for.
  static let longest = 40

  /// The app's, or the plug-in's.
  public static let own = SynthShelf(FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0],
                                     rest: FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask)[0].appendingPathComponent("Waves"))

  let folder: URL
  private let rest: SynthRest?
  private let lock = NSLock()
  private var files: [String: (from: Date, size: Int, patch: SynthPatch?)] = [:]
  private var known: [SynthPatch] = []
  private var turn = 0

  /// rest: where the sounds' waves lie while nobody plays them; nil: in memory.
  init(_ folder: URL, rest: URL? = nil) {
    self.folder = folder
    self.rest = rest.map(SynthRest.init)
    look()
  }

  /// By name, as the Files app sorts them.
  public var sounds: [SynthPatch] { lock.withLock { known } }
  /// Another number whenever they are not the same as before.
  var version: Int { lock.withLock { turn } }
  public func named(_ name: String) -> SynthPatch? { sounds.first { SynthShelf.same($0.name, name) } }
  /// There is a file of that name which is no sound to us, a later version's perhaps: it stays as it is.
  func strange(_ name: String) -> Bool {
    lock.withLock { files.contains { $0.value.patch == nil && SynthShelf.same(($0.key as NSString).deletingPathExtension, name) } }
  }
  /// Nobody else can have it: it is one of ours, or a file has it.
  func taken(_ name: String) -> Bool { SynthShelf.ours(name) || strange(name) || named(name) != nil }
  private static func ours(_ name: String) -> Bool { FaceSound.all.contains { same($0.name, name) } }
  /// Two names that a person would take for one.
  static func same(_ a: String, _ b: String) -> Bool { a.compare(b, options: .caseInsensitive) == .orderedSame }

  /// Reads what has come, gone or changed since: a person may have put files there. One that is no sound is passed over.
  public func look() { lock.withLock { read() } }
  private func read() {
    let keys: Set<URLResourceKey> = [.contentModificationDateKey, .fileSizeKey]
    let there = (try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: Array(keys), options: .skipsHiddenFiles)) ?? []
    var now: [String: (from: Date, size: Int, patch: SynthPatch?)] = [:]
    for url in there where url.pathExtension.lowercased() == SynthShelf.ending {
      let has = try? url.resourceValues(forKeys: keys), file = url.lastPathComponent
      let from = has?.contentModificationDate ?? .distantPast, size = has?.fileSize ?? 0
      if let was = files[file], was.from == from, was.size == size {
        now[file] = was
        continue
      }
      now[file] = (from, size, SynthShelf.alone { opened(url) })
    }
    // (put here through the Files app, or kept before there was one of ours of that name)
    let name = { (file: String) in (file as NSString).deletingPathExtension }
    var had = now.keys.map(name).filter { !SynthShelf.ours($0) }
    for file in now.keys.sorted() where now[file]?.patch != nil {
      var n = name(file)
      if SynthShelf.ours(n) {
        n = SynthShelf.free(n) { m in SynthShelf.ours(m) || had.contains { SynthShelf.same($0, m) } }
        had.append(n)
      }
      now[file]?.patch?.name = n
    }
    files = now
    let all = now.values.compactMap(\.patch).sorted { a, b in
      let order = a.name.localizedStandardCompare(b.name)
      return order == .orderedSame ? a.name < b.name : order == .orderedAscending
    }
    if all != known {
      known = all
      turn += 1
      rest?.keep(all.flatMap { $0.waves.compactMap { $0 } })
      DispatchQueue.main.async { [weak self] in NotificationCenter.default.post(name: SynthShelf.turned, object: self) }
    }
  }

  private func opened(_ file: URL) -> SynthPatch? {
    guard let data = try? Data(contentsOf: file), var patch = try? SynthPatch(data: data) else { return nil }
    if let rest = rest { patch.waves = patch.waves.map { $0.map(rest.lay) } }
    return patch
  }
  /// What reading a file took is given back before the next one is read.
  private static func alone<T>(_ work: () -> T) -> T {
    #if canImport(Darwin)
    return autoreleasepool(invoking: work)
    #else
    return work()
    #endif
  }

  /// Puts it there under its name, in place of the one that had it.
  public func keep(_ patch: SynthPatch) throws {
    try lock.withLock {
      try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
      let to = url(patch.name), data = patch.data()
      // (the same name in other letters: one sound, not two)
      let others = files.filter { $0.key != to.lastPathComponent && $0.value.patch.map { SynthShelf.same($0.name, patch.name) } == true }
        .map { folder.appendingPathComponent($0.key) }
      // Where capitals do not matter to the disk, its file has the new name already, and nothing can be written there under
      // it: it gets the new letters first. (Always, and not only where the two are one file: a simulator tells the names
      // apart when it is asked for one, and its Mac's disk does not when one is made.)
      if files[to.lastPathComponent] == nil, let other = others.first { rename(other.path, to.path) }
      try data.write(to: to, options: .atomic)
      for other in others where FileManager.default.fileExists(atPath: other.path) && !SynthShelf.one(other, to) { try FileManager.default.removeItem(at: other) }
      files[to.lastPathComponent] = nil              // (read it again: a file may be written twice in one tick of its clock)
      read()
    }
  }

  public func remove(_ name: String) throws {
    try lock.withLock {
      for (file, was) in files where was.patch.map({ SynthShelf.same($0.name, name) }) == true {
        try FileManager.default.removeItem(at: folder.appendingPathComponent(file))
      }
      read()
    }
  }

  /// A file from anywhere, opened with the app: it is kept as one more, and gives nobody's name away. Nil: it is no sound.
  public func take(_ file: URL) -> SynthPatch? {
    #if canImport(Darwin)
    let lent = file.startAccessingSecurityScopedResource()   // (it may lie in another app's folder)
    defer { if lent { file.stopAccessingSecurityScopedResource() } }
    #endif
    guard let size = try? file.resourceValues(forKeys: [.fileSizeKey]).fileSize, size < SynthShelf.most,
          let data = try? Data(contentsOf: file), var patch = try? SynthPatch(data: data) else { return nil }
    look()
    if SynthShelf.one(file.deletingLastPathComponent(), folder), let here = lock.withLock({ files[file.lastPathComponent]?.patch }) { return here }
    patch.name = SynthShelf.name(file.deletingPathExtension().lastPathComponent)
    if patch.name.isEmpty { patch.name = "A sound" }
    if named(patch.name) == patch { return patch }   // (it is there already)
    patch.name = SynthShelf.free(patch.name, taken)
    guard (try? keep(patch)) != nil else { return nil }
    // (iOS lays what another app hands over into a folder in here: it has been kept, and goes)
    if file.deletingLastPathComponent().lastPathComponent == "Inbox", file.path.contains(folder.path) { try? FileManager.default.removeItem(at: file) }
    return patch
  }

  private func url(_ name: String) -> URL { folder.appendingPathComponent(name).appendingPathExtension(SynthShelf.ending) }
  /// (where capitals do not matter to the disk, two names can be one file)
  private static func one(_ a: URL, _ b: URL) -> Bool {
    let id = { (u: URL) in (try? FileManager.default.attributesOfItem(atPath: u.path))?[.systemFileNumber] as? Int }
    return id(a) != nil && id(a) == id(b)
  }

  /// What somebody has written, as a name that a file can have too. Empty: there is none in it.
  static func name(_ written: String) -> String {
    var s = String(written.map { "/:\\".contains($0) ? "-" : $0.isNewline ? " " : $0 }.filter { c in !c.unicodeScalars.contains { $0.properties.generalCategory == .control } })
    s = s.trimmingCharacters(in: .whitespaces)
    while s.hasPrefix(".") { s.removeFirst() }       // (such a file is hidden)
    return String(s.prefix(longest)).trimmingCharacters(in: .whitespaces)
  }

  /// The first of "Pad", "Pad 2", "Pad 3" that nobody has.
  static func free(_ name: String, _ taken: (String) -> Bool) -> String {
    guard taken(name) else { return name }
    // (from "Pad 2" on it goes on counting)
    var stem = name, n = 2
    if let last = name.split(separator: " ").last, let from = Int(last), from > 1, from < 1000, name.count > last.count + 1 {
      stem = String(name.dropLast(last.count + 1))
      n = from + 1
    }
    while taken("\(stem) \(n)") { n += 1 }
    return "\(stem) \(n)"
  }
}
