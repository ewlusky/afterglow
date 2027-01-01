// GlowKit – what is wrong with a zip of sounds, said so that the person who has it knows what to do about it. The reader
// (Core/glow_zip.c, glow_packs.c) says what it met in the bytes, in the pages' own words.
// Nothing of Apple's here: it is tested on Linux too (KitTests/PackWordsTests.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation

public enum GlowPackWords {
  /// A file that does not open as a zip. `head`: its first bytes.
  public static func unread(_ why: String, head: [UInt8], size: Int) -> String {
    func begins(_ s: String) -> Bool { head.starts(with: Array(s.utf8)) }
    switch why {
    case "it could not be opened", "the file could not be read", "no memory", "": break
    case "an entry that does not unpack to its size", "packed in a way this reader does not know":
      return "It has a password, or it was damaged on its way here. Make the zip again without a password, or copy it here again."
    default:
      if size == 0 { return "It is empty. It may still be downloading: open it in Files once, then add it again." }
      if begins("Rar!") || begins("7z") { return "It is a \(begins("7z") ? "7z" : "RAR") file under another name. Unpack it on a computer and make a zip of what was in it." }
      if begins("<") || begins("{") { return "It is a web page, not the pack: the download did not go through. Download it again." }
      if why == "not a zip file" && !begins("PK") { return "It is not a zip, or not the first part of one. If the pack came in several files, put them together on a computer first." }
      return "Part of it is missing. Copy or download it again. If the pack came in several files, put them together on a computer first."
    }
    return "It could not be opened just now. Try again, and free some storage if that does not help."
  }

  /// A zip that opens and has nothing to play. `names`: what is in it.
  public static func nothing(in names: [String]) -> String {
    let kinds = Dictionary(grouping: names, by: ending)
    if locked(names) { return GlowPackWords.lock }
    if let zips = kinds["zip"] { return zips.count == 1 ? "There is another zip in it. Tap it in Files to unpack it, and add the one inside." : "There are \(zips.count) zips in it. Tap it in Files to unpack it, and add those." }
    let sounds = ["wav", "flac", "aif", "aiff", "m4a", "mp3", "caf"].reduce(0) { $0 + (kinds[$1]?.count ?? 0) }
    if sounds > 0 {
      return (sounds == 1 ? "There is a recording in it" : "There are \(sounds) recordings in it") + ", but nothing that says which key plays what. It may be one part of a pack: all its parts have to be in one zip."
    }
    return "There is no sound in it that can be played here."
  }

  /// A sound that was chosen and did not get ready. `names`: what is in its zip.
  public static func cannotPlay(_ why: String, names: [String]) -> String {
    switch why {
    case "samples of it are in none of the zips", "a wavetable of it is in none of the zips", "a sample set that is not in this zip", "its .sfz names no sample that is here":
      return locked(names) ? GlowPackWords.lock : "Its recordings are not here. They are in another zip of the same library: add that one too."
    case _ where why.hasPrefix("it needs the zip \""):
      return "Its recordings are in \(why.dropFirst("it needs the zip ".count)). Add that zip too."
    default: return why
    }
  }

  /// ROLI's own locked files, and no recording that is open.
  public static func locked(_ names: [String]) -> Bool {
    names.contains { ["roliaudio", "equatorwavetable"].contains(ending($0)) } && !names.contains { ["wav", "flac", "aif", "aiff"].contains(ending($0)) }
  }
  static let lock = "Its recordings are locked files (.roliaudio) that only ROLI’s own apps open. A converted copy of the pack, with its recordings as WAV or FLAC, plays here."

  private static func ending(_ name: String) -> String {
    let file = name.split(separator: "/").last ?? "", at = file.lastIndex(of: ".")
    return at.map { file[file.index(after: $0)...].lowercased() } ?? ""
  }
}
