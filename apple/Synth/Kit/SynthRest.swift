// SynthKit - where the waves of a person's own sounds rest while nobody plays them.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// The list of sounds has each of them whole, and one with two large waves has 2 MB in them: a hundred of those would be more
// than iOS lets a plug-in have. So the samples of each wave lie in a small file of their own, in the system's folder for what
// can be made again, and are read through the system's own mapping: they are Data like any other, but what nobody looks at
// takes no memory. Nothing depends on these files. A sound has its waves inside, and where one is missing here, it is written
// again; where none can be written, the wave stays in memory, as if there were no such folder.

import Foundation

final class SynthRest {
  private let folder: URL
  init(_ folder: URL) { self.folder = folder }

  /// The same wave, its samples on the disk and not in memory. Any thread.
  func lay(_ w: SynthWave) -> SynthWave {
    let file = folder.appendingPathComponent(SynthRest.name(w))
    if let there = SynthRest.at(file, w) { return there }
    try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
    try? w.samples.write(to: file, options: .atomic)
    return SynthRest.at(file, w) ?? w
  }
  /// (a mapping outlives its file: whoever holds the wave has it, whatever becomes of the file)
  private static func at(_ file: URL, _ w: SynthWave) -> SynthWave? {
    guard let there = try? Data(contentsOf: file, options: .alwaysMapped), there == w.samples else { return nil }
    return SynthWave(name: w.name, forms: w.forms, size: w.size, samples: there)
  }

  /// Only these are still wanted.
  func keep(_ waves: [SynthWave]) {
    let wanted = Set(waves.map(SynthRest.name))
    for file in (try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil)) ?? [] where !wanted.contains(file.lastPathComponent) {
      try? FileManager.default.removeItem(at: file)
    }
  }

  /// After what is in it (FNV-1a, a word of 64 bits at a time); that two are the same is seen by looking at them.
  private static func name(_ w: SynthWave) -> String {
    var h: UInt64 = 0xCBF2_9CE4_8422_2325
    w.samples.withUnsafeBytes { (all: UnsafeRawBufferPointer) in
      for i in stride(from: 0, to: all.count & ~7, by: 8) { h = (h ^ all.loadUnaligned(fromByteOffset: i, as: UInt64.self)) &* 0x100_0000_01B3 }
    }
    return String(h, radix: 16) + "-\(w.samples.count)"
  }
}
