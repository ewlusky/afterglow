// The synth's face - the sound's own picture: measured from a synth that plays it where nobody hears (synth_picture.h).
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import Foundation
import SynthCore

/// One picture to be made, and the same sound with the mover that is chosen all the way up.
struct FaceLook {
  struct Take {
    var values: [Float]
    var routes: [SynthRoute?]
    var waves: [SynthWave?]
    var hand: synth_hand
  }

  var plain: Take
  var with: Take?

  static func hand(_ key: Int) -> synth_hand { synth_hand(key: Int32(key), strike: 0.7, press: 0, slide: 0.5, lift: 0.5, wheel: 0, bend: 0) }

  init(_ values: [Float], _ routes: [SynthRoute?], _ waves: [SynthWave?], key: Int, mover: FaceMover? = nil) {
    plain = Take(values: values, routes: routes, waves: waves, hand: FaceLook.hand(key))
    guard let m = mover else { return }
    var full = plain
    switch m.key {
    case "strike":
      plain.hand.strike = 0.35
      full.hand.strike = 1
    case "press": full.hand.press = 1
    case "slide": full.hand.slide = 1
    case "bend": full.hand.bend = 2
    case "lift": full.hand.lift = 1
    case "wheel": full.hand.wheel = 1
    default:
      if let i = m.macro {
        plain.values[i] = 0
        full.values[i] = 100
      } else {                                       // (what runs by itself: with it, and without)
        plain.routes = routes.map { $0?.from == m.source ? nil : $0 }
      }
    }
    with = full
  }

  /// Takes a tenth of a second or more: never on the main thread. `with` has its strength from the plain one, so that what
  /// is stronger looks stronger.
  func made() -> (plain: [Float], with: [Float]?)? {
    guard let a = FaceLook.play(plain) else { return nil }
    return (FaceLook.ink(a, against: a), with.flatMap(FaceLook.play).map { FaceLook.ink($0, against: a) })
  }

  private static func play(_ t: Take) -> [Float]? {
    var db = [Float](repeating: 0, count: SoundPicture.count), hand = t.hand
    let own = t.waves.map { $0?.table() }
    return withExtendedLifetime(own) {
      synth_picture(t.values, t.routes.map { $0?.raw ?? synth_route() }, own[0]?.raw, own[1]?.raw, &hand, &db) == 1 ? db : nil
    }
  }
  private static func ink(_ db: [Float], against: [Float]) -> [Float] {
    var out = [Float](repeating: 0, count: SoundPicture.count)
    synth_picture_ink(db, against, &out)
    return out
  }

  /// Our own sounds, and what they have in common. Worked out once, when first asked for: half a second.
  static let ours: [[Float]] = FaceSound.all.map { FaceLook($0.patch.values, $0.patch.routes, $0.patch.waves, key: $0.key).made()?.plain ?? [Float](repeating: 0, count: SoundPicture.count) }
  static let common = SoundPicture.mean(of: ours.compactMap { SoundPicture($0) })
  /// As small as it stands in the list of sounds.
  static func small(_ s: FaceSound) -> [SoundPicture.Dot] {
    let made = zip(FaceSound.all, ours).first { $0.0.patch == s.patch }?.1 ?? FaceLook(s.patch.values, s.patch.routes, s.patch.waves, key: s.key).made()?.plain
    return made.map { dots($0, rings: 9) } ?? []
  }

  /// As dots. What every sound has is turned down, so that what is this one's stands out.
  static func dots(_ ink: [Float], rings: Int = 13) -> [SoundPicture.Dot] {
    SoundPicture(zip(ink, common).map { max(0, $0 - 0.5 * $1) * 1.5 })?.dots(rings: rings) ?? []
  }
}
