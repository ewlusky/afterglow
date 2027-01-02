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

  /// How loud each band of a sound is at each moment, in dB, as this hand plays it with its three knobs there (and what was
  /// turned on it, GS_SHAPE in their order, and through an effect); nil: there is no such sound. The engine starts again for it: an engine that plays nothing else
  /// (GlowEngine.spare).
  public func picture(of sound: Int, knobs: [Float], shape: [Float] = [], hand: glow_hand, through effect: glow_touch_fx? = nil) -> [Float]? {
    guard knobs.count == 3 else { return nil }
    var db = [Float](repeating: 0, count: GlowEngine.pictureLength), h = hand
    guard var fx = effect else { return glow_picture_shaped(raw, Int32(sound), knobs, shape, Int32(shape.count), &h, nil, &db) != 0 ? db : nil }
    return glow_picture_shaped(raw, Int32(sound), knobs, shape, Int32(shape.count), &h, &fx, &db) != 0 ? db : nil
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

  /// A short taste of a sound, left and right in turn: one note that is struck, pressed and let go; of a kit its kick, clap, hat and
  /// snare. The engine starts again for it, as for a picture: an engine that plays nothing else (GlowEngine.spare).
  public func taste(of sound: Int, seconds: Double = 2.4) -> [Float] {
    guard reopen(sampleRate: sampleRate) else { return [] }
    let block = 128, kit = soundIsKit(sound), note: Int32 = [2: 36, 3: 60][Int(glow_names_of(raw).pointee.g_sound_cat(Int32(sound)))] ?? 55
    var l = [Float](repeating: 0, count: block), r = l, out: [Float] = []
    func make() { l.withUnsafeMutableBufferPointer { a in r.withUnsafeMutableBufferPointer { b in glow_render(raw, a.baseAddress!, b.baseAddress!, Int32(block), 0) } } }
    set(GS_PRESS, 0, Float(GLOW_APPS_PRESS))
    select(track: 0)
    set(GS_SOUND, 0, Float(sound))
    for _ in 0..<200 { make() }                        // (the settings glide there first)
    let blocks = Int(seconds * sampleRate) / block, off = blocks * 5 / 8
    out.reserveCapacity(2 * blocks * block)
    for b in 0..<blocks {
      if kit {
        if let hit = (0..<4).first(where: { b == $0 * blocks / 4 }) { glow_render_midi(raw, 0, 1, 0x90, [36, 39, 42, 38][hit], 105) }
      } else if b == 0 {
        glow_render_midi(raw, 0, 1, 0x90, note, 100)
      } else if b < off, b % 4 == 0 {
        glow_render_midi(raw, 0, 1, 0xD0, Int32(70 * b / off), 0)
      } else if b == off { glow_render_midi(raw, 0, 1, 0x80, note, 64) }
      make()
      for i in 0..<block {
        out.append(l[i])
        out.append(r[i])
      }
    }
    return out
  }

  /// Such samples as a sound file (a .wav of two channels, 16 bits), for a player that takes one.
  public static func wav(_ samples: [Float], sampleRate: Double) -> Data {
    var d = Data()
    func put<T: FixedWidthInteger>(_ v: T) { withUnsafeBytes(of: v.littleEndian) { d.append(contentsOf: $0) } }
    let bytes = UInt32(samples.count * 2), rate = UInt32(sampleRate)
    d.append(contentsOf: Array("RIFF".utf8)); put(36 + bytes); d.append(contentsOf: Array("WAVEfmt ".utf8)); put(UInt32(16))
    put(UInt16(1)); put(UInt16(2)); put(rate); put(rate * 4); put(UInt16(4)); put(UInt16(16))
    d.append(contentsOf: Array("data".utf8)); put(bytes)
    for s in samples { put(Int16(max(-1, min(1, s)) * 32_767)) }
    return d
  }
}
