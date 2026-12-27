// ATELIER for the iPad – what makes a song but for its loops (Look/SongShelf.swift keeps it): the four players with their
// sounds and the mixer, every setting of the desk, and the shapes of the chords. Who sits where is the table's, and how a pad
// is laid out goes with its sound: no song has them.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift).

import Foundation
import GlowKit

struct SongBody: Codable, Equatable {
  var stage: GlowStage.Kept
  var dials: Dials
  var book: ChordBook

  init(stage: GlowStage.Kept, dials: Dials, book: ChordBook) {
    (self.stage, self.dials, self.book) = (stage, dials, book)
  }

  init(from decoder: Decoder) throws {
    let c = try decoder.container(keyedBy: CodingKeys.self)
    stage = try c.decode(GlowStage.Kept.self, forKey: .stage)
    // (the loops and the sounds are the song: with dials that make no sense it still opens, with plain ones)
    let d = try? c.decode(Dials.self, forKey: .dials), b = try? c.decode(ChordBook.self, forKey: .book)
    dials = d.flatMap { $0.sane ? $0 : nil } ?? Dials()
    book = b.flatMap { $0.tracks.count == ChordBook.count ? $0 : nil } ?? ChordBook()
  }

  private enum CodingKeys: String, CodingKey { case stage, dials, book }
}
