// GlowKit – a sound's picture for Swift: a thin face on GlowCore's glow_picture.h, which says what each of these does.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// (The apps ask here and not C itself: GlowCore is linked into this framework, and what nothing in the framework calls is
// left out of it.)

import Foundation
import GlowCore

extension GlowEngine {
  /// How many values a picture has: two ears, their bands, their moments.
  public static let pictureLength = 2 * Int(GLOW_PICTURE_BANDS) * Int(GLOW_PICTURE_TIMES)

  /// How loud each band of a sound is at each moment, in dB, as this hand plays it with its three knobs there (and through
  /// an effect); nil: there is no such sound. The engine starts again for it: an engine that plays nothing else
  /// (GlowEngine.spare).
  public func picture(of sound: Int, knobs: [Float], hand: glow_hand, through effect: glow_touch_fx? = nil) -> [Float]? {
    guard knobs.count == 3 else { return nil }
    var db = [Float](repeating: 0, count: GlowEngine.pictureLength), h = hand
    guard var fx = effect else { return glow_picture_play(raw, Int32(sound), knobs, &h, &db) != 0 ? db : nil }
    return glow_picture_fx(raw, Int32(sound), knobs, &h, &fx, &db) != 0 ? db : nil
  }

  /// That loudness as ink, 0 ... 1, held against another picture's (or its own).
  public static func ink(_ db: [Float], against: [Float]) -> [Float] {
    var ink = [Float](repeating: 0, count: pictureLength)
    guard db.count == pictureLength, against.count == pictureLength else { return ink }
    // (C may be given the same picture twice; Swift hands out one array twice as it is)
    db.withUnsafeBufferPointer { d in
      against.withUnsafeBufferPointer { a in
        if let d = d.baseAddress, let a = a.baseAddress { glow_picture_ink(d, db == against ? d : a, &ink) }
      }
    }
    return ink
  }
}
