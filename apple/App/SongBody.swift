// AFTERGLOW for the iPhone – what makes a song but for its loops (Look/SongShelf.swift keeps it).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/LookTests.swift).

import Foundation

struct SongBody: Codable, Equatable {
  var song: Song
  var extras: Extras
  var book: ChordBook

  init(song: Song, extras: Extras, book: ChordBook) {
    (self.song, self.extras, self.book) = (song, extras, book)
  }

  init(from decoder: Decoder) throws {
    let c = try decoder.container(keyedBy: CodingKeys.self)
    song = try c.decode(Song.self, forKey: .song)
    // (the loops and the sounds are the song: with dials that make no sense it still opens, with a new song's)
    let e = try? c.decode(Extras.self, forKey: .extras), b = try? c.decode(ChordBook.self, forKey: .book)
    extras = e.flatMap { $0.sane ? $0 : nil } ?? .new
    book = b.flatMap { $0.tracks.count == ChordBook.count && $0.hands.count == ChordBook.count ? $0 : nil } ?? ChordBook()
  }

  private enum CodingKeys: String, CodingKey { case song, extras, book }
}
