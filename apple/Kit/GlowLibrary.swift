// GlowKit – a person's own sounds: the zips in the app's folder, what each one holds, and a sound of one made ready.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// The library is a folder of zips and nothing more: the app's Documents folder, which the Files app shows and a
// computer fills over a cable. Every zip in it is read by GlowCore (Core/include/glow_packs.h: the reader the web apps
// have, in C, with the same answers): NOISE packs, folders of rendered kits, .sfz instruments. What is read is a copy
// of the app's own that nobody else can reach (`GlowZip`): a file of that folder may be cut short or written over
// under the app's feet. A sound is decoded only when it is asked for (`prepare`, on any thread), and
// then goes into one of the engine's slots (`GlowSlots`). Nothing is sent anywhere, and nothing is kept but the zips.
//
// A NOISE pack's sounds that have no samples, only oscillators, are here too (`isSynth`): GlowCore reads each as a
// voice of the engine's own, which is a translation and not the original (Core/glow_preset.c says what is kept).

import AVFoundation
import Foundation
import GlowCore
import os
import UIKit

/// An effect, a chain of them, a touch curve or a modulator of a library: it goes into an Equator2 sound.
public struct GlowModule: Identifiable {
  public enum Kind { case effect, chain, curve, modulator }
  /// The same from one launch to the next: its zip's file name and its own id in it.
  public let id: String
  public let name: String
  /// What it is, in a person's words: "Chorus", "Effect chains", "Touch curves", "Modulators".
  public let group: String
  public let kind: Kind
  /// What of a sound it takes the place of: two of the same are never on together. Nil: it goes in beside the others.
  let place: String?
  let zip: GlowZip
  let raw: UnsafePointer<glow_module>
}

/// A sound a pack holds. It is not decoded yet: `GlowLibrary.prepare` does that.
public struct GlowPackSound: Identifiable {
  /// The same from one launch to the next: its zip's file name and the sound's own id in it.
  public let id: String
  public let name: String
  /// Its pack's name.
  public let pack: String
  public let isKit: Bool
  /// The engine's category (GLOW_CAT_*: keys, pluck, bass, lead, pad, fx, drums).
  public let category: Int
  /// Its two colours, each 0xRRGGBB.
  public let colours: [UInt32]
  public let tags: String
  public let about: String
  /// The zones it has in its file (a slot may take fewer: `GlowReady.zones`).
  public let zones: Int
  /// A synth voice read from a preset of oscillators, not samples: no zones, and no memory to speak of.
  public let isSynth: Bool

  /// A preset that an engine of its own plays (Core/include/glow_tropic.h): TROPIC an Equator one, whose samples may lie in
  /// another zip of the folder, SOLO a Strobe2 one, TRIO a Cypher2 one.
  public let isTropic: Bool
  /// A library's effects, curves and modulators go into it: TROPIC's sounds (an Equator 1 preset still says no when asked).
  public var takesModules: Bool {
    guard isTropic else { return false }
    let file = GlowLibrary.text(glow_zip_name(zip.zip, raw.pointee.preset)).lowercased()
    return !file.hasSuffix(".strobe2") && !file.hasSuffix(".cypher2")
  }
  /// Its zip (kept open as long as this sound is) and GlowCore's own record of it there. Nil for a sound of an instrument.
  let zip: GlowZip!
  let raw: UnsafePointer<glow_psound>!
  /// The instrument that is built into the app and plays it, and which of its sounds it is.
  public var instrument: (of: GlowInstrument, sound: Int)?
  /// A setting of an effect: silent by itself.
  public var isEffect: Bool { instrument?.of.isEffect ?? false }

  /// Why it did not get ready, in words a person can act on.
  public func says(_ error: Error) -> String { GlowPackWords.cannotPlay(error.localizedDescription, names: zip?.names ?? []) }

  /// What was put into it, in that order. `id` names them too, so a sound with them is another sound than the one without.
  public let modules: [GlowModule]
  /// The id of the sound itself, whatever was put into it.
  public var base: String { GlowPackSound.base(of: id) }

  /// (a character no file's name has)
  static let and: Character = "\u{1F}"
  public static func base(of id: String) -> String { String(id.prefix { $0 != GlowPackSound.and }) }

  /// It with one more: a chain takes the place of all effects, a curve that of the same touch's, a modulator the other's.
  public func with(_ m: GlowModule) -> GlowPackSound {
    having(modules.filter { $0.id != m.id && ($0.place == nil || $0.place != m.place) && !(m.kind == .chain && $0.kind == .effect) } + [m])
  }
  public func without(_ m: GlowModule) -> GlowPackSound { having(modules.filter { $0.id != m.id }) }
  func having(_ some: [GlowModule]) -> GlowPackSound {
    GlowPackSound(id: ([base] + some.map { $0.id }).joined(separator: String(GlowPackSound.and)), name: name, pack: pack, isKit: isKit, category: category,
                  colours: colours, tags: tags, about: about, zones: zones, isSynth: isSynth, isTropic: isTropic, zip: zip, raw: raw, instrument: instrument, modules: some)
  }
}

extension GlowPackSound {
  /// A sound of an instrument that is built into the app.
  init(_ i: GlowInstrument, _ n: Int) {
    let s = i.sounds[n]
    self.init(id: GlowPackSound.ofModule + i.id + "/" + s.name, name: s.name, pack: i.name, isKit: false, category: GlowInstrument.category(of: s.family),
              colours: i.colours, tags: (s.tags + [s.family]).joined(separator: " "), about: i.about, zones: 0, isSynth: false, isTropic: false,
              zip: nil, raw: nil, instrument: (of: i, sound: n), modules: [])
  }
  /// How the ids of the instruments' sounds begin. (A pack's begin with its file's name, which has no slash.)
  static let ofModule = "/module/"
  public static func isInstrument(_ id: String) -> Bool { id.hasPrefix(ofModule) }
}

/// A pack of the library: what one zip holds under one name.
public struct GlowPack: Identifiable {
  public enum Kind {
    /// A NOISE pack, by its manifest.
    case noise
    /// Kits rendered one WAV a pad, listed in a renders.json.
    case kits
    /// .sfz instruments.
    case sfz
    /// An instrument that is built into the app, with its sounds.
    case instrument
  }

  /// A sound it lists that does not play here, and why (a sample that is missing, a preset of which nothing is heard).
  public struct Skipped: Identifiable {
    public let id: Int
    public let name: String
    public let why: String
  }

  public let id: String
  public let name: String
  public let kind: Kind
  /// The zip it came in: a file's name in the library's folder. One zip may hold several packs.
  public let file: String
  public let sounds: [GlowPackSound]
  public let skipped: [Skipped]
}

/// A hand on the knobs of a module's copy, wherever that is: made ready, or in a slot. The screens' thread's alone.
public final class GlowHand {
  public let of: GlowInstrument
  public let sound: Int
  private let raw: OpaquePointer

  init(_ raw: OpaquePointer, of: GlowInstrument, sound: Int) { (self.raw, self.of, self.sound) = (raw, of, sound) }
  deinit { glow_agm_drop(raw) }

  public func turn(_ row: Int, _ v: Double) { glow_agm_knob(raw, Int32(row), Float(v)) }
  public func value(_ row: Int) -> Double { Double(glow_agm_knob_at(raw, Int32(row))) }
  /// Somebody looks at its face, or nobody any more: only then does the module write what moves on it.
  public func watch(_ on: Bool) { glow_agm_watch(raw, 0, on ? 1 : 0) }
  /// The numbers that move its face, 0 ... 1.
  public var view: [Float] {
    [Float](unsafeUninitializedCapacity: Int(AGM_VIEW)) { b, n in
      glow_agm_view(raw, b.baseAddress!)
      n = Int(AGM_VIEW)
    }
  }
  /// The song as its last block heard it, while its face is watched: whether it runs, beats a minute, its place in beats.
  public var song: GlowDrawnFace.Song {
    var s = glow_song()
    glow_agm_song(raw, &s)
    return (s.playing != 0, Double(s.tempo), Double(s.beat))
  }
  /// The cables that go into it, in place of those that did. (One that stays as it was is not touched.)
  public func wire(_ all: [GlowWire]) {
    for i in 0..<Int(GLOW_AGM_CABLES) {
      let new = i < all.count ? all[i] : nil
      guard new != wires[i] else { continue }
      wires[i] = new
      if let w = new, glow_agm_cable(raw, Int32(i), Int32(w.lane), Int32(w.row), Float(w.depth)) != 0 { continue }
      glow_agm_uncable(raw, Int32(i))
    }
  }
  private var wires = [GlowWire?](repeating: nil, count: Int(GLOW_AGM_CABLES))
  /// Where it goes, before it goes there.
  func sit(on engine: GlowEngine, seat: Int) { glow_agm_sit(raw, glow_lanes_of(engine.raw), Int32(seat)) }

  /// Every knob as the sound has it, but for those a person turned (by the rows' keys).
  public func wear(_ turned: [String: Double]) {
    for (i, r) in of.rows.enumerated() {
      let v = r.held(turned[r.key] ?? of.sounds[sound].knobs[i])
      if Float(v) != Float(value(i)) { turn(i, v) }
    }
  }
}

extension GlowLand {
  /// A sound of a person's own, made ready for this land alone. false: it cannot be played.
  @discardableResult
  public func play(_ ready: GlowReady) -> Bool {
    guard let mine = ready.raw else { return false }
    ready.raw = nil
    return play(raw: mine)
  }
}

/// A sound decoded and cut to fit a slot. `GlowEngine.put` gives it to an engine; one never given is freed with this.
public final class GlowReady {
  public let id: String
  public let name: String
  public let isKit: Bool
  /// Its samples' bytes in memory (16-bit PCM).
  public let bytes: Int
  public let zones: Int
  public let samples: Int
  /// What was done to fit it (the pages' order): stereo made mono, only the layer a firm touch plays kept, long notes
  /// that do not loop cut shorter.
  public let mono: Bool
  public let firmOnly: Bool
  public let shortened: Bool
  /// How loud its measure was (LUFS), and the gain that brings it to the built-in sounds' level.
  public let lufs: Double
  public let gain: Double
  /// A synth voice. No sample says how loud one is, so it was played once on a spare engine that nobody hears;
  /// `measured` is false when no engine was free for that and a usual level was taken.
  public let isSynth: Bool
  public let measured: Bool
  /// An Equator2 preset: the part of one core's time that a held note took when it was measured. 0 for the others.
  public let load: Double

  /// GlowCore's sound; nil once an engine has it.
  var raw: OpaquePointer?
  /// A module's sound: its knobs.
  public internal(set) var hand: GlowHand?

  init(sound: GlowPackSound, raw: OpaquePointer, made: glow_made) {
    id = sound.id
    name = sound.name
    isKit = sound.isKit
    bytes = Int(made.bytes)
    zones = Int(made.nz)
    samples = Int(made.ns)
    mono = made.mono != 0
    firmOnly = made.firm != 0
    shortened = made.cap > 0
    lufs = made.lufs
    gain = made.gain
    isSynth = sound.isSynth
    measured = !sound.isSynth || made.measured != 0
    load = 0
    self.raw = raw
  }

  /// (an instrument's too: it tells the same)
  init(sound: GlowPackSound, raw: OpaquePointer, tropic made: glow_tropic_made) {
    id = sound.id
    name = sound.name
    isKit = false
    bytes = Int(made.bytes)
    zones = sound.zones
    samples = 0
    mono = false
    firmOnly = false
    shortened = false
    lufs = made.lufs
    gain = made.gain
    isSynth = false
    measured = made.lufs > -100
    load = Double(made.load)
    self.raw = raw
  }

  deinit {
    if let raw = raw { glow_sound_free(raw) }
  }
}

extension GlowEngine {
  /// A sound made ready goes into a slot, in place of what the slot held (the voices that played that stop). The
  /// engine has it from here, also when it refuses it. False: the slot is none, the sound was given before or is
  /// not sane, or too many wait for an audio thread that does not run.
  @discardableResult
  public func put(_ sound: GlowReady, slot: Int) -> Bool {
    guard let s = sound.raw else { return false }
    sound.raw = nil
    sound.hand?.sit(on: self, seat: slot)
    return glow_put(raw, Int32(slot), s) != 0
  }

  /// The same for an effect, into a place of the effects' own (GlowPlaces). An instrument is refused, and freed.
  @discardableResult
  public func put(_ sound: GlowReady, place: Int) -> Bool {
    guard let s = sound.raw else { return false }
    sound.raw = nil
    sound.hand?.sit(on: self, seat: Int(GLOW_SEAT_PLACE) + place)
    return glow_fx_put(raw, Int32(place), s) != 0
  }
}

/// A zip of the folder, open, with what GlowCore found in it. It is never changed once made, so any thread may read it;
/// it lives as long as the library or any sound of it does.
///
/// It is read a piece at a time, only what is asked for, and never mapped: an app may map only so much of an iPhone's
/// memory space, and a library of all of a person's packs is larger than that. A disk that fails gives an error here.
///
/// The bytes read are not the file in the folder but a copy of it in the app's Caches. On an iPhone's disk such a copy
/// is a clone: no byte is copied and no room is taken while the two are the same. The folder's file is the person's:
/// the Files app, a cable or another app may cut it short or write over it at any time, and half of a sound would be
/// of the old file, half of the new. Nobody else reaches the copy, and its name is taken away as soon as it is open, so
/// that it is gone when it is closed, whatever becomes of the app.
final class GlowZip {
  /// Its file's name, and where that lies: in the folder, or in a folder of it.
  let file: String
  let url: URL
  let size: Int
  let changed: Date
  /// What a pack of one's own says of itself (GlowPackFile). A zip without that is a plain one, which is always read.
  let card: GlowPackFile?
  /// What is in it; nil for a pack of one's own that is not turned on. (Turned on or off it is another GlowZip over the same open file.)
  let scan: OpaquePointer?
  private let held: Held
  var zip: OpaquePointer { held.zip }
  /// The folder's zips as they were when this one was last listed, itself among them: where a preset's samples are
  /// looked for. (Weak: a zip that has left the folder is not kept open by the others.)
  private let beside = OSAllocatedUnfairLock(uncheckedState: [Weak]())
  private struct Weak { weak var zip: GlowZip? }

  /// The open file and its directory, closed with the last that reads in it.
  private final class Held {
    let zip: OpaquePointer
    private let source: OpenFile
    init(_ copy: OpenFile) throws {
      var why: UnsafePointer<CChar>?
      guard let z = glow_zip_open_read(OpenFile.read, Unmanaged.passUnretained(copy).toOpaque(), copy.size, &why) else {
        throw GlowLibrary.Failure(GlowLibrary.text(why, or: "it is not a zip"))
      }
      (source, zip) = (copy, z)
    }
    deinit { glow_zip_close(zip) }

    /// One of its files whole; nil where there is none of that name, or one larger than `most`.
    func bytes(_ name: String, most: Int) -> Data? {
      let at = glow_zip_find(zip, name)
      guard at >= 0, glow_zip_size(zip, at) <= UInt64(most) else { return nil }
      var n = 0
      var own: UnsafeMutableRawPointer?
      var why: UnsafePointer<CChar>?
      guard let b = glow_zip_bytes(zip, at, &n, &own, &why) else { return nil }
      defer { free(own) }
      return Data(bytes: b, count: n)
    }
  }

  /// A plain zip is read at once; of a pack of one's own only what it says of itself.
  init(url: URL, size: Int, changed: Date) throws {
    (file, self.url, self.size, self.changed) = (url.lastPathComponent, url, size, changed)
    held = try Held(try GlowZip.copy(url))
    // (at the top of the zip, and nowhere else)
    card = try held.bytes(GlowPackFile.name, most: 4 << 20).map { try GlowPackFile($0) }
    scan = try card == nil ? GlowZip.scan(held, url.deletingPathExtension().lastPathComponent) : nil
  }

  private init(_ z: GlowZip, scan: OpaquePointer?) {
    (file, url, size, changed, card, held, self.scan) = (z.file, z.url, z.size, z.changed, z.card, z.held, scan)
  }
  /// The same zip with what is in it read, or without that.
  func opened() throws -> GlowZip {
    if scan != nil { return self }
    return GlowZip(self, scan: try GlowZip.scan(held, card?.id ?? url.deletingPathExtension().lastPathComponent))
  }
  func closed() -> GlowZip { card == nil || scan == nil ? self : GlowZip(self, scan: nil) }

  private static func scan(_ held: Held, _ name: String) throws -> OpaquePointer {
    var why: UnsafePointer<CChar>?
    guard let s = glow_scan_zip(held.zip, name, &why) else { throw GlowLibrary.Failure(GlowLibrary.text(why, or: "it could not be read")) }
    return s
  }

  deinit {
    if let scan = scan { glow_scan_free(scan) }
  }

  /// A pack's picture, as it lies in the zip: its own, or one of those a file of covers has.
  func cover(_ id: String) -> Data? {
    guard let card = card, let name = card.isCovers ? card.covers[id]?.file : card.id == id ? card.cover : nil else { return nil }
    return held.bytes(name, most: 8 << 20)
  }

  /// A file that is open for reading, for as long as this is there.
  private final class OpenFile {
    let size: UInt64
    private let file: Int32

    init?(_ path: String) {
      let f = Darwin.open(path, O_RDONLY | O_CLOEXEC)
      guard f >= 0 else { return nil }
      var about = stat()
      guard fstat(f, &about) == 0, about.st_size > 0 else {
        Darwin.close(f)
        return nil
      }
      file = f
      size = UInt64(about.st_size)
    }

    deinit { Darwin.close(file) }

    /// What GlowCore reads the zip with (`glow_read`), on any thread and several at once: `pread` has no place in the
    /// file that two could fight over.
    static let read: glow_read = { me, at, into, count in
      guard let me = me else { return 0 }
      let file = Unmanaged<OpenFile>.fromOpaque(me).takeUnretainedValue().file
      var done = 0
      while done < count {
        let got = pread(file, into + done, count - done, off_t(at) + off_t(done))
        if got < 0 && errno == EINTR { continue }
        if got <= 0 { return 0 }
        done += got
      }
      return 1
    }
  }

  /// Where the copies lie for the moment between their making and their opening.
  static let shadows = FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask)[0].appendingPathComponent("GlowZips", isDirectory: true)
  /// What this run of the app names its own files with: a later run knows by it what an earlier one left behind.
  static let mine = "\(ProcessInfo.processInfo.processIdentifier)-"

  private static func copy(_ url: URL) throws -> OpenFile {
    let files = FileManager.default
    try? files.createDirectory(at: shadows, withIntermediateDirectories: true)
    let shadow = shadows.appendingPathComponent(mine + UUID().uuidString + ".zip")
    do {
      try files.copyItem(at: url, to: shadow)
    } catch {
      throw GlowLibrary.Failure("it could not be opened")
    }
    defer { try? files.removeItem(at: shadow) }
    guard let file = OpenFile(shadow.path) else { throw GlowLibrary.Failure("it could not be opened") }
    return file
  }

  /// Every zip a preset of this one is looked up in: itself first, then the others.
  var shelf: [GlowZip] { [self] + beside.withLockUnchecked { $0.compactMap { $0.zip } }.filter { $0 !== self } }
  func stand(beside zips: [GlowZip]) {
    let all = zips.map { Weak(zip: $0) }
    beside.withLockUnchecked { $0 = all }
  }

  /// Its effects, curves and modulators.
  func modules() -> [GlowModule] {
    guard let scan = scan else { return [] }
    return (0..<glow_scan_modules(scan)).compactMap { i in
      guard let raw = glow_scan_module(scan, i) else { return nil }
      let m = raw.pointee
      var kind = GlowModule.Kind.effect
      var place: String?
      switch Int(m.kind) {
      case Int(GLOW_MOD_CHAIN): (kind, place) = (.chain, "chain")
      case Int(GLOW_MOD_MODULATOR): (kind, place) = (.modulator, "modulator")
      case Int(GLOW_MOD_CURVE):
        // (its lines say which touch it is for: "touch", a tab, its name)
        let lines = String(decoding: UnsafeRawBufferPointer(start: m.text, count: Int(m.n)), as: UTF8.self).split(whereSeparator: { $0.isNewline })
        (kind, place) = (.curve, lines.first { $0.hasPrefix("touch\t") }.map(String.init) ?? "touch")
      default: break
      }
      return GlowModule(id: file + "/" + GlowLibrary.text(m.id), name: GlowLibrary.text(m.name), group: GlowLibrary.text(m.group), kind: kind, place: place, zip: self, raw: raw)
    }
  }

  /// The files in it.
  var names: [String] { (0..<glow_zip_count(zip)).map { GlowLibrary.text(glow_zip_name(zip, $0)) } }

  /// Its packs, as the library lists them.
  func packs() -> [GlowPack] {
    guard let scan = scan else { return [] }
    if let card = card { return card.isSamples ? [] : [pack(card, scan)] }
    var out: [GlowPack] = []
    for i in 0..<Int(glow_scan_packs(scan)) {
      let p = glow_scan_pack(scan, Int32(i)).pointee
      let packName = GlowLibrary.text(p.name)
      var sounds: [GlowPackSound] = []
      for j in 0..<Int(p.nsounds) {
        let raw = p.sounds + j
        let s = raw.pointee
        sounds.append(GlowPackSound(
          id: file + "/" + GlowLibrary.text(s.id),
          name: GlowLibrary.text(s.name),
          pack: packName,
          isKit: s.kit != 0,
          category: Int(s.cat),
          colours: [s.col.0 & 0xFF_FFFF, s.col.1 & 0xFF_FFFF],
          tags: GlowLibrary.text(s.tags),
          about: GlowLibrary.text(s.desc),
          zones: Int(s.nz),
          isSynth: s.voice != nil,
          isTropic: s.preset >= 0,
          zip: self,
          raw: raw,
          modules: []))
      }
      var skipped: [GlowPack.Skipped] = []
      for j in 0..<Int(p.nskipped) {
        let k = (p.skipped + j).pointee
        skipped.append(GlowPack.Skipped(id: j, name: GlowLibrary.text(k.name), why: GlowLibrary.text(k.why)))
      }
      let kind: GlowPack.Kind = p.kind == Int32(GLOW_PACK_NOISE) ? .noise : p.kind == Int32(GLOW_PACK_KITS) ? .kits : .sfz
      out.append(GlowPack(id: file + "/" + GlowLibrary.text(p.id), name: packName, kind: kind, file: file, sounds: sounds, skipped: skipped))
    }
    return out
  }
}

extension GlowZip {
  /// A pack of one's own: the sounds it lists, in its order, under the names and ids it gives them.
  fileprivate func pack(_ card: GlowPackFile, _ scan: OpaquePointer) -> GlowPack {
    var found: [String: UnsafePointer<glow_psound>] = [:], why: [String: String] = [:]
    for i in 0..<Int(glow_scan_packs(scan)) {
      let p = glow_scan_pack(scan, Int32(i)).pointee
      for j in 0..<Int(p.nsounds) {
        let raw = p.sounds + j, id = GlowLibrary.text(raw.pointee.id).lowercased()
        if found[id] == nil { found[id] = raw }
      }
      for j in 0..<Int(p.nskipped) { why[GlowLibrary.text((p.skipped + j).pointee.name).lowercased()] = GlowLibrary.text((p.skipped + j).pointee.why) }
    }
    var sounds: [GlowPackSound] = [], skipped: [GlowPack.Skipped] = []
    for s in card.sounds {
      guard let raw = found[s.id.lowercased()] else {
        skipped.append(GlowPack.Skipped(id: skipped.count, name: s.name, why: why[s.name.lowercased()] ?? "it is not in the pack"))
        continue
      }
      let r = raw.pointee
      sounds.append(GlowPackSound(id: GlowPackFile.shelf + s.id, name: s.name, pack: card.name, isKit: r.kit != 0, category: Int(r.cat), colours: [r.col.0 & 0xFF_FFFF, r.col.1 & 0xFF_FFFF],
                                  tags: s.tags.joined(separator: " "), about: GlowLibrary.text(r.desc), zones: Int(r.nz), isSynth: r.voice != nil, isTropic: r.preset >= 0, zip: self, raw: raw, modules: []))
    }
    return GlowPack(id: GlowPackFile.shelf + card.id, name: card.name, kind: .noise, file: file, sounds: sounds, skipped: skipped)
  }
}

public final class GlowLibrary {
  public struct Failure: LocalizedError {
    public let text: String
    public init(_ text: String) { self.text = text }
    public var errorDescription: String? { text }
  }

  /// A zip of the folder that is not read, or holds nothing that plays here, and why.
  public struct Unread: Identifiable {
    /// The file's name.
    public let id: String
    public let why: String
  }

  /// A sound's samples at most, as 16-bit PCM: the pages' limit (ipad/core/library.js BUDGET), so that a sound too
  /// large is cut to fit here exactly as it is there.
  public static let budget = 128.0 * 1_048_576
  /// The same for an Equator2 preset, which is never cut to fit: a third of the room this device gives all sounds together
  /// (a set is in memory twice for a moment, as it was decoded and as the engine keeps it).
  public static var tropicBudget: Double { max(budget, Double(GlowSlots.room()) / 3) }

  public let folder: URL
  /// What the folder's zips hold, by name. Main thread.
  public private(set) var packs: [GlowPack] = []
  public private(set) var unread: [Unread] = []
  /// Every effect, chain, curve and modulator of the folder's zips, by name. Main thread.
  public private(set) var modules: [GlowModule] = []

  /// A pack of one's own that lies in the folder, turned on or not.
  public struct Card {
    public let pack: GlowPackFile
    /// Its zip's name and size.
    public let file: String
    public let bytes: Int
    /// What is in it is read.
    public let isOpen: Bool
    /// Why it is not, though it was asked for.
    public let why: String?
    /// Where its picture comes from: another word when it is another picture. Nil: it has none.
    public let picture: String?
    /// The two colours it is shown in: the pack's own, or those that came with a later picture.
    public let colours: [UInt32]
  }
  /// Every one of them, packs of recordings too, by name. Main thread.
  public private(set) var cards: [Card] = []
  /// The ids of those that are to be read, with what they need; `reload` or `refresh` does it. Nil: every one.
  public var wanted: Set<String>?
  /// Packs that are not turned on and were read all the same, for one of their sounds, each with the zips it needs.
  private var lent: [String: (pack: GlowPack, zips: [GlowZip])] = [:]

  private var zips: [String: GlowZip] = [:]
  private let work = DispatchQueue(label: "com.evanlusky.glow.library", qos: .userInitiated)

  /// What a look at the folder found.
  private struct Shelf {
    var zips: [String: GlowZip] = [:]
    var packs: [GlowPack] = []
    var unread: [Unread] = []
    var modules: [GlowModule] = []
    var cards: [Card] = []
  }

  /// The sounds of a pack that is not turned on, for a song that plays one or to hear one: `sound` finds them from then on, and
  /// `packs` does not list them. Nothing but their names is in memory until one is made ready. `done` is called on the main thread
  /// with what is wrong: nil when the sounds are there.
  public func lend(_ id: String, done: @escaping (String?) -> Void) {
    if lent[id] != nil || packs.contains(where: { $0.id == GlowPackFile.shelf + id }) { return done(nil) }
    let all = zips.values.filter { $0.card != nil }
    guard let card = all.first(where: { $0.card?.id == id })?.card, !card.isSamples else { return done("The pack is not here.") }
    let with = GlowPackFile.read([id], of: all.compactMap { $0.card })
    work.async {
      let answer = Result { () throws -> (pack: GlowPack, zips: [GlowZip]) in
        let open = try all.filter { with.contains($0.card?.id ?? "") }.map { try $0.opened() }
        for zip in open where !all.contains(where: { $0 === zip }) { zip.stand(beside: open) }
        guard let pack = open.first(where: { $0.card?.id == id })?.packs().first else { throw Failure("The pack is not here.") }
        return (pack, open)
      }
      DispatchQueue.main.async {
        switch answer {
        case .success(let found):
          // (the folder was read again meanwhile, and the pack has left it)
          guard self.cards.contains(where: { $0.pack.id == id }) else { return done("The pack is not here.") }
          self.lent[id] = found
          done(nil)
        case .failure(let error): done(error.localizedDescription)
        }
      }
    }
  }

  /// How large one of the folder's zips is.
  public func bytes(of file: String) -> Int { zips[file]?.size ?? 0 }

  /// The file of covers that has a pack's picture: of several the newest. It goes before the pack's own.
  private static func pictured(_ id: String, in zips: [GlowZip]) -> GlowZip? {
    zips.filter { $0.card?.covers[id] != nil }.max { a, b in (a.card?.version ?? 0, b.file) < (b.card?.version ?? 0, a.file) }
  }

  /// A pack's picture as it lies in its zip, or in a file of covers. Any time, from the main thread; it is read on another.
  public func cover(_ id: String, done: @escaping (Data?) -> Void) {
    let zip = GlowLibrary.pictured(id, in: Array(zips.values)) ?? zips.values.first { $0.card?.id == id }
    DispatchQueue.global(qos: .userInitiated).async {
      let data = zip?.cover(id)
      DispatchQueue.main.async { done(data) }
    }
  }

  /// A sound by its id, with what was put into it. A module whose zip has left the folder is left out; nil when the
  /// sound's own has.
  public func sound(_ id: String) -> GlowPackSound? { GlowLibrary.sound(id, of: packs + lent.values.map { $0.pack }, modules) }
  public static func sound(_ id: String, of packs: [GlowPack], _ modules: [GlowModule]) -> GlowPackSound? {
    let parts = id.split(separator: GlowPackSound.and).map(String.init)
    guard let base = parts.first, let s = (GlowPackSound.isInstrument(base) ? instruments : packs).lazy.flatMap({ $0.sounds }).first(where: { $0.id == base }) else { return nil }
    return parts.count == 1 ? s : s.having(parts.dropFirst().compactMap { p in modules.first { $0.id == p } })
  }

  /// `folder` nil: the app's Documents folder. `reload` or `refresh` reads it.
  public init(folder: URL? = nil) {
    let files = FileManager.default
    self.folder = folder ?? files.urls(for: .documentDirectory, in: .userDomainMask)[0]
    try? files.createDirectory(at: self.folder, withIntermediateDirectories: true)
    GlowLibrary.sweep(self.folder)
  }

  /// What an earlier run of the app left behind when it was ended in the middle of something: half a copy of a zip
  /// in the folder (a hidden .part file), a zip's copy that was not opened yet. This run's own are left alone.
  private static func sweep(_ folder: URL) {
    let files = FileManager.default
    for url in (try? files.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil, options: [])) ?? [] {
      let name = url.lastPathComponent
      if name.hasPrefix(".") && name.hasSuffix(".part") && !name.hasPrefix("." + GlowZip.mine) { try? files.removeItem(at: url) }
    }
    for url in (try? files.contentsOfDirectory(at: GlowZip.shadows, includingPropertiesForKeys: nil, options: [])) ?? [] {
      if !url.lastPathComponent.hasPrefix(GlowZip.mine) { try? files.removeItem(at: url) }
    }
  }

  // MARK: the folder

  /// Every zip of the folder read, here and now (a zip that has not changed is not read again). Main thread.
  public func reload() {
    take(GlowLibrary.read(folder, known: zips, wanted: wanted))
  }

  /// The same off the main thread; `done` is called on it when `packs` is what the folder holds.
  public func refresh(_ done: @escaping () -> Void) {
    let folder = self.folder
    let known = zips, wanted = self.wanted
    work.async {
      let shelf = GlowLibrary.read(folder, known: known, wanted: wanted)
      DispatchQueue.main.async {
        self.take(shelf)
        done()
      }
    }
  }

  /// Zips from anywhere (the Files app's picker, another app) copied into the folder; one of the same name is
  /// replaced. `done` is called on the main thread with what went wrong, one line a file: nothing when all are in.
  /// A file that turns out to be no zip of sounds does not stay.
  public func add(_ urls: [URL], done: @escaping ([String]) -> Void) { add(urls, each: { _, _ in }, done: done) }
  /// The same, and `each` is called on the main thread before every one: how many were before it, and its name. A large one that lies in
  /// a cloud takes as long as it takes to come down, and iOS does not say how far it is.
  public func add(_ urls: [URL], each: @escaping (Int, String) -> Void, done: @escaping ([String]) -> Void) {
    let folder = self.folder
    work.async {
      var names: [String] = []
      var failed: [String] = []
      for (n, url) in urls.enumerated() {
        DispatchQueue.main.async { each(n, url.lastPathComponent) }
        do {
          names.append(try GlowLibrary.copy(url, into: folder).lastPathComponent)
        } catch {
          failed.append(url.lastPathComponent + ": " + error.localizedDescription)
        }
      }
      let copied = names
      let notCopied = failed
      DispatchQueue.main.async {
        for name in copied { self.zips[name] = nil }
        self.refresh {
          let said = notCopied + self.dropUnread(copied)
          // (who adds a pack wants to play it: it is turned on)
          let new = Set(self.cards.filter { copied.contains($0.file) && !$0.pack.isSamples && !$0.isOpen }.map { $0.pack.id })
          guard self.wanted != nil, !new.isEmpty else { return done(said) }
          self.wanted?.formUnion(new)
          self.refresh { done(said) }
        }
      }
    }
  }

  /// One zip copied in and read, here and now: for a small one. Throws what is wrong with it; it does not stay then.
  public func add(_ url: URL) throws {
    let name = try GlowLibrary.copy(url, into: folder).lastPathComponent
    zips[name] = nil
    reload()
    if let said = dropUnread([name]).first { throw Failure(said) }
  }

  /// A zip out of the folder for good, with every pack it holds. A sound of it that an engine has plays on.
  public func remove(file: String) throws {
    do {
      try FileManager.default.removeItem(at: zips[file]?.url ?? folder.appendingPathComponent(file))
    } catch {
      throw Failure("it could not be removed: " + error.localizedDescription)
    }
    zips[file] = nil
    cards.removeAll { $0.file == file }
    lent = lent.filter { !$0.value.zips.contains { $0.file == file } }
    packs.removeAll { $0.file == file }
    modules.removeAll { $0.zip.file == file }
    unread.removeAll { $0.id == file }
  }

  private func take(_ shelf: Shelf) {
    zips = shelf.zips
    packs = shelf.packs
    modules = shelf.modules
    unread = shelf.unread
    cards = shelf.cards
    // (a pack that is turned on now, and one whose file or whose recordings' file is another or gone, is lent no more)
    lent = lent.filter { _, l in
      !packs.contains { $0.id == l.pack.id } && l.zips.allSatisfy { z in zips[z.file].map { $0.size == z.size && $0.changed == z.changed } ?? false }
    }
  }

  /// Of the files just added, those that are not read: each leaves the folder, and what was wrong with it is said.
  private func dropUnread(_ names: [String]) -> [String] {
    var said: [String] = []
    for name in names {
      guard let bad = unread.first(where: { $0.id == name }) else { continue }
      said.append(name + ": " + bad.why)
      try? FileManager.default.removeItem(at: folder.appendingPathComponent(name))
      unread.removeAll { $0.id == name }
      zips[name] = nil
    }
    return said
  }

  private static func copy(_ url: URL, into folder: URL) throws -> URL {
    let scoped = url.startAccessingSecurityScopedResource()
    defer { if scoped { url.stopAccessingSecurityScopedResource() } }
    let files = FileManager.default
    let to = folder.appendingPathComponent(url.lastPathComponent)
    if url.standardizedFileURL.path == to.standardizedFileURL.path { return to }      // (it lies in the folder already)
    // (the same file is here, from an earlier time that did not get to the end: it does not come down again)
    let about: Set<URLResourceKey> = [.fileSizeKey, .contentModificationDateKey]
    if let a = try? url.resourceValues(forKeys: about), let b = try? to.resourceValues(forKeys: about), let size = a.fileSize, size > 0, size == b.fileSize,
       let was = a.contentModificationDate, let at = b.contentModificationDate, abs(was.timeIntervalSince(at)) < 1 { return to }
    // (copied beside its place first: half a copy is never read. And read as iOS asks a file of somebody else's to
    // be read: one that lies in iCloud and is not on the device yet is fetched first, and nobody writes it meanwhile)
    let part = folder.appendingPathComponent("." + GlowZip.mine + UUID().uuidString + ".part")
    var refused: NSError?
    var failed: Error?
    NSFileCoordinator(filePresenter: nil).coordinate(readingItemAt: url, options: [], error: &refused) { readable in
      do {
        try files.copyItem(at: readable, to: part)
        // (a provider of files has been seen to hand over the beginning of a large one as if it were all of it)
        let size = (try? files.attributesOfItem(atPath: part.path)[.size] as? NSNumber)?.intValue ?? 0
        if let whole = (try? url.resourceValues(forKeys: about))?.fileSize, size < whole { throw Failure("only part of it arrived. Add it once more") }
        if files.fileExists(atPath: to.path) { try files.removeItem(at: to) }
        try files.moveItem(at: part, to: to)
      } catch {
        failed = error
      }
    }
    if let error = failed ?? (refused as Error?) {
      try? files.removeItem(at: part)
      throw Failure("it could not be copied: " + error.localizedDescription)
    }
    return to
  }

  /// The zips of the folder and of the folders in it, one deep: of two of one name the first. (iOS's own Inbox is not looked into:
  /// what is opened with the app is copied out of it.)
  private static func files(_ folder: URL, _ keys: Set<URLResourceKey>) -> [URL] {
    func list(_ u: URL) -> [URL] {
      ((try? FileManager.default.contentsOfDirectory(at: u, includingPropertiesForKeys: Array(keys), options: [.skipsHiddenFiles])) ?? []).sorted { $0.lastPathComponent < $1.lastPathComponent }
    }
    let here = list(folder)
    let inside = here.filter { $0.lastPathComponent != "Inbox" && ((try? $0.resourceValues(forKeys: keys).isDirectory) ?? false) }.flatMap(list)
    var seen = Set<String>()
    return (here + inside).filter { url in
      url.pathExtension.lowercased() == "zip" && ((try? url.resourceValues(forKeys: keys).isRegularFile) ?? false) && seen.insert(url.lastPathComponent).inserted
    }
  }

  private static func read(_ folder: URL, known: [String: GlowZip], wanted: Set<String>?) -> Shelf {
    var shelf = Shelf()
    var all: [GlowZip] = []
    let keys: Set<URLResourceKey> = [.fileSizeKey, .contentModificationDateKey, .isRegularFileKey, .isDirectoryKey]
    for url in files(folder, keys) {
      let values = try? url.resourceValues(forKeys: keys)
      let name = url.lastPathComponent
      let size = values?.fileSize ?? 0
      let changed = values?.contentModificationDate ?? Date.distantPast
      if let old = known[name], old.size == size, old.changed == changed, old.url == url {
        all.append(old)
        continue
      }
      do {
        all.append(try GlowZip(url: url, size: size, changed: changed))
      } catch let wrong as GlowPackFile.Wrong {
        shelf.unread.append(Unread(id: name, why: wrong.text))
        continue
      } catch {
        let head = (try? FileHandle(forReadingFrom: url)).flatMap { try? $0.read(upToCount: 8) } ?? Data()
        shelf.unread.append(Unread(id: name, why: GlowPackWords.unread(error.localizedDescription, head: [UInt8](head), size: size)))
        continue
      }
      // (a pack can be added again from where it came: it does not have to fill a backup of the device)
      var mark = URLResourceValues()
      mark.isExcludedFromBackup = true
      var file = url
      try? file.setResourceValues(mark)
    }
    // (of two files with one pack the newer version, and only that; of the same version the one that was here before)
    var newest: [String: GlowZip] = [:]
    for z in all.filter({ known[$0.file] != nil }) + all.filter({ known[$0.file] == nil }) { if let c = z.card, c.version > newest[c.id]?.card?.version ?? -1 { newest[c.id] = z } }
    let covers = newest.values.filter { $0.card?.isCovers ?? false }
    let here = newest.values.compactMap { $0.card }.filter { !$0.isCovers }, read = GlowPackFile.read(wanted ?? Set(here.map { $0.id }), of: here)
    for zip in all {
      var zip = zip
      if let c = zip.card {
        guard newest[c.id] === zip else {
          shelf.unread.append(Unread(id: zip.file, why: "Another file has the same pack, \(c.name), and that one is used."))
          continue
        }
        if c.isCovers {
          shelf.zips[zip.file] = zip
          continue
        }
        var why: String?
        do {
          zip = try read.contains(c.id) ? zip.opened() : zip.closed()
        } catch {
          why = GlowPackWords.unread(error.localizedDescription, head: Array("PK".utf8), size: zip.size)
          shelf.unread.append(Unread(id: zip.file, why: why ?? ""))
        }
        let later = pictured(c.id, in: covers)
        shelf.cards.append(Card(pack: c, file: zip.file, bytes: zip.size, isOpen: zip.scan != nil, why: why, picture: later.map { "\($0.file) \($0.card?.version ?? 0) \($0.size)" } ?? c.cover.map { "\($0) \(c.version) \(zip.size)" }, colours: later?.card?.covers[c.id]?.colours ?? c.colours))
      }
      shelf.zips[zip.file] = zip
      let packs = zip.packs(), modules = zip.modules()
      shelf.modules.append(contentsOf: modules)
      if zip.card == nil && packs.isEmpty && modules.isEmpty {
        shelf.unread.append(Unread(id: zip.file, why: GlowPackWords.nothing(in: zip.names)))
      }
      shelf.packs.append(contentsOf: packs)
    }
    let open = shelf.zips.filter { $0.value.scan != nil }.sorted { $0.key < $1.key }.map { $0.value }
    for zip in open { zip.stand(beside: open) }
    shelf.cards.sort { $0.pack.name.localizedStandardCompare($1.pack.name) == .orderedAscending }
    shelf.packs.sort { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
    shelf.modules.sort { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
    shelf.unread.sort { $0.id.localizedStandardCompare($1.id) == .orderedAscending }
    return shelf
  }

  // MARK: a sound made ready

  /// A sound decoded and made ready for a slot. Any thread; it takes as long as its samples are large. FLAC, WAV and
  /// AIFF are decoded by GlowCore as the pages decode them, anything else by iOS (an .m4a, an .mp3, a .caf).
  /// A synth voice has nothing to decode: it is played for a moment, unheard, for its level (GlowCore opens a second
  /// engine for that and closes it again: the app runs one, so one is free, and GlowEngine.spare keeps it so).
  ///
  /// An Equator preset (1 or 2) is made for TROPIC, with its samples from whichever zip has them. One that has samples of
  /// its own, or that could be read as a synth voice, falls back on that when TROPIC does not take it. `load` of what comes back says how much of one core's
  /// time a held note took here.
  public static func prepare(_ sound: GlowPackSound, budget: Double = GlowLibrary.budget) throws -> GlowReady {
    if let i = sound.instrument { return try play(i.of, i.sound, as: sound) }
    if sound.isTropic {
      do {
        return try tropic(sound, budget: budget == GlowLibrary.budget ? tropicBudget : budget)
      } catch where sound.modules.isEmpty && (sound.zones > 0 || sound.isSynth) {}
    }
    var made = glow_made()
    var why: UnsafePointer<CChar>?
    if sound.isSynth { GlowEngine.spare.lock() }
    defer { if sound.isSynth { GlowEngine.spare.unlock() } }
    guard let raw = glow_pack_prepare(sound.zip.zip, sound.raw, budget, hostDecoder, nil, &made, &why) else {
      throw Failure(text(why, or: "it could not be made ready"))
    }
    return GlowReady(sound: sound, raw: raw, made: made)
  }

  /// Where big sample sets are kept decoded, to be read from there while they sound (Core/include/glow_store.h): a folder of
  /// the app's caches, which iOS may empty while the app is not running. They may take a third of the storage that is
  /// free, 1 to 16 GB. Nil (big sets stay in memory) when there is no such folder.
  static let store: OpaquePointer? = {
    let files = FileManager.default
    guard let caches = files.urls(for: .cachesDirectory, in: .userDomainMask).first else { return nil }
    let folder = caches.appendingPathComponent("Samples", isDirectory: true)
    guard (try? files.createDirectory(at: folder, withIntermediateDirectories: true)) != nil else { return nil }
    let there = (try? files.contentsOfDirectory(at: folder, includingPropertiesForKeys: [.fileSizeKey]))?.reduce(0) { $0 + ((try? $1.resourceValues(forKeys: [.fileSizeKey]).fileSize) ?? 0) } ?? 0
    let free = (try? folder.resourceValues(forKeys: [.volumeAvailableCapacityKey]).volumeAvailableCapacity) ?? 0
    let most = min(max((Double(free) + Double(there)) / 3, 1_073_741_824), 16 * 1_073_741_824)
    return folder.path.withCString { glow_store_open($0, UInt64(most), 16 * 1_048_576) }
  }()

  /// A file of a module that is built in: "art/back.png".
  public static func file(of module: String, _ name: String) -> URL? { Bundle.main.resourceURL?.appendingPathComponent("modules/" + module + "/" + name) }

  /// The instruments and effects built into this app, each with its sounds as a pack has them.
  public static let instruments: [GlowPack] = Bundle.main.resourceURL.map { instruments(in: $0.appendingPathComponent("modules", isDirectory: true)) } ?? []
  /// The ones whose files are in that folder.
  public static func instruments(in folder: URL) -> [GlowPack] {
    (0..<glow_agm_count()).compactMap { n -> GlowPack? in
      guard let code = glow_agm_at(n) else { return nil }
      let at = folder.appendingPathComponent(String(cString: code.pointee.id), isDirectory: true)
      guard let m = try? Data(contentsOf: at.appendingPathComponent("module.json")), let s = try? Data(contentsOf: at.appendingPathComponent("sounds.json")),
            let i = GlowInstrument(module: m, sounds: s) else { return nil }
      return GlowPack(id: GlowPackSound.ofModule + i.id, name: i.name, kind: .instrument, file: "", sounds: i.sounds.indices.map { GlowPackSound(i, $0) }, skipped: [])
    }.sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
  }

  /// A copy of an instrument with one of its sounds, for a slot.
  private static func play(_ i: GlowInstrument, _ n: Int, as sound: GlowPackSound) throws -> GlowReady {
    guard let code = (0..<glow_agm_count()).lazy.compactMap({ glow_agm_at($0) }).first(where: { String(cString: $0.pointee.id) == i.id }) else {
      throw Failure("this version of the app does not have \(i.name)")
    }
    let rows = i.rows.map { glow_agm_row(def: Float($0.def), min: Float($0.min), max: Float($0.max), log: $0.isLog ? 1 : 0, steps: $0.steps ? 1 : 0) }
    let knobs = i.sounds[n].knobs.map { Float($0) }, macros = i.macros
    // (what C is given to read, in memory of its own until it has read it)
    let words = ([i.sounds[n].name] + macros.map { $0 < 0 ? "" : i.rows[$0].name.uppercased() }).map { strdup($0) }
    defer { for w in words { free(w) } }
    guard let named = words[0] else { throw Failure("no memory") }
    var made = glow_tropic_made()
    var hand: OpaquePointer?
    var why = [CChar](repeating: 0, count: 256)
    let raw = rows.withUnsafeBufferPointer { r in
      knobs.withUnsafeBufferPointer { k -> OpaquePointer? in
        var kind = glow_agm_kind(code: code, rows: r.baseAddress, nrows: Int32(r.count), sound_in: Int32(i.soundIn), sound_out: Int32(i.soundOut), control_out: Int32(i.controlOut))
        var one = glow_agm_sound(name: UnsafePointer(named), knobs: k.baseAddress, macro: (Int32(macros[0]), Int32(macros[1]), Int32(macros[2])),
                                 macro_name: (UnsafePointer(words[1]), UnsafePointer(words[2]), UnsafePointer(words[3])),
                                 cat: Int32(sound.category), col: (i.colours[0], i.colours[1]))
        return i.isEffect ? glow_agm_prepare_effect(&kind, &one, nil, 48_000, &hand, &made, &why, why.count)
          : glow_agm_prepare(&kind, &one, nil, 48_000, &hand, &made, &why, why.count)
      }
    }
    guard let raw = raw else { throw Failure(String(cString: why)) }
    let ready = GlowReady(sound: sound, raw: raw, tropic: made)
    ready.hand = hand.map { GlowHand($0, of: i, sound: n) }
    return ready
  }

  private static func tropic(_ sound: GlowPackSound, budget: Double) throws -> GlowReady {
    let zips = sound.zip.shelf
    var scans: [OpaquePointer] = zips.compactMap { $0.scan }
    var made = glow_tropic_made()
    var why = [CChar](repeating: 0, count: 256)
    // (the rate is only where it starts: the engine says its own when the sound goes into a slot)
    let modules = sound.modules.map { $0.raw }
    let raw = withExtendedLifetime((zips, sound)) {
      scans.withUnsafeMutableBufferPointer { shelf in
        modules.withUnsafeBufferPointer { mods in
          glow_tropic_prepare_with(sound.zip.zip, sound.raw, shelf.baseAddress!, Int32(shelf.count), mods.baseAddress, Int32(mods.count), 48_000, budget, store, &made, &why, why.count)
        }
      }
    }
    guard let raw = raw else { throw Failure(String(cString: why)) }
    return GlowReady(sound: sound, raw: raw, tropic: made)
  }

  /// The samples' bytes a sound will take once made ready, known from its files' first bytes: nothing is decoded.
  /// 0 for a sound that will not fit even cut down, and for a synth voice, which has none.
  public static func plannedBytes(_ sound: GlowPackSound, budget: Double = GlowLibrary.budget) -> Int {
    guard sound.instrument == nil else { return 0 }
    var plan = glow_plan()
    guard glow_pack_plan(sound.zip.zip, sound.raw, budget, &plan) != 0 else { return 0 }
    free(plan.zones)
    return plan.fits != 0 ? Int(plan.bytes) : 0
  }

  /// Frames iOS's decoder is asked for at a time (a test asks for few, to see a file read in many pieces).
  public static var decodeChunk = 32_768

  /// A sound file GlowCore does not read, decoded by iOS: at most two channels, as floats, in memory from malloc
  /// that GlowCore frees. 1, or 0 when iOS does not read it either. It is read a piece at a time straight into that
  /// memory, so that at no moment more of it is held than what comes out.
  static func hostDecode(_ name: UnsafePointer<CChar>?, _ bytes: UnsafePointer<UInt8>?, _ count: Int, _ out: UnsafeMutablePointer<glow_audio>?) -> Int32 {
    guard let bytes = bytes, let out = out, count > 0 else { return 0 }
    // (AVAudioFile reads files, and tells a file's kind by its name's ending; the bytes are written as they lie)
    let ending = (text(name) as NSString).pathExtension
    let url = FileManager.default.temporaryDirectory.appendingPathComponent("glow-" + UUID().uuidString + (ending.isEmpty ? "" : "." + ending))
    let packed = Data(bytesNoCopy: UnsafeMutableRawPointer(mutating: bytes), count: count, deallocator: .none)
    guard (try? packed.write(to: url)) != nil else { return 0 }
    defer { try? FileManager.default.removeItem(at: url) }
    guard let file = try? AVAudioFile(forReading: url) else { return 0 }
    let format = file.processingFormat
    let channels = Int(format.channelCount)
    let chunk = AVAudioFrameCount(max(1, decodeChunk))
    guard channels > 0, file.length > 0, file.length < Int64(UInt32.max),
          let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: chunk) else { return 0 }
    let total = Int(file.length)
    let kept = min(channels, 2)
    guard let room = malloc(total * kept * MemoryLayout<Float>.size) else { return 0 }
    let x = room.bindMemory(to: Float.self, capacity: total * kept)
    var frames = 0
    while frames < total {
      buffer.frameLength = 0
      // (a piece that does not come: the file ends before it said it would, and what came before it is the sound)
      guard (try? file.read(into: buffer, frameCount: min(chunk, AVAudioFrameCount(total - frames)))) != nil else { break }
      let n = min(Int(buffer.frameLength), total - frames)
      guard n > 0, let heard = buffer.floatChannelData else { break }
      for c in 0..<kept {
        let from = heard[c]
        for i in 0..<n { x[(frames + i) * kept + c] = from[i] }
      }
      frames += n
    }
    guard frames > 0 else {
      free(room)
      return 0
    }
    out.pointee.rate = UInt32(format.sampleRate.rounded())
    out.pointee.ch = UInt32(kept)
    out.pointee.frames = UInt64(frames)
    out.pointee.x = x
    return 1
  }

  /// A C text, or `or` where there is none.
  static func text(_ p: UnsafePointer<CChar>?, or none: String = "") -> String {
    guard let p = p else { return none }
    return String(cString: p)
  }
}

/// What GlowCore calls for a file it does not decode (Core/include/glow_packs.h glow_decoder).
private let hostDecoder: glow_decoder = { _, name, bytes, count, out in
  GlowLibrary.hostDecode(name, bytes, count, out)
}

/// Which of a person's sounds an engine holds: its slots (24), each a sound the tracks can play like a built-in one.
/// A sound asked for again is found where it is; when room is needed, the sound that was asked for longest ago and
/// that no track plays makes way. How much room there is depends on the device (`room`), and when iOS says memory
/// is short every sound that no track plays leaves at once (`shed`). Main thread.
public final class GlowSlots {
  public struct Held {
    /// `GlowPackSound.id`.
    public let id: String
    public let name: String
    public let isKit: Bool
    public let bytes: Int
    /// The engine's number for it: what a track's GS_SOUND is set to.
    public let sound: Int
    /// A module's sound: its knobs.
    public let hand: GlowHand?
  }

  public let engine: GlowEngine
  /// What each slot holds.
  public private(set) var held: [Held?]
  /// The samples of all slots together stay under this while a slot that no track plays can make way.
  public var limit = GlowSlots.room()
  /// How many tracks the app has: what their GS_SOUND and GS_TWO_SOUND say is never taken away.
  public var tracks = 4
  /// Sounds that must stay though no track plays them now, by the engine's numbers (GlowJams.sounds).
  public var also: (() -> Set<Int>)?
  /// What a person turned on a module's sound, by its id: put on as it goes into a slot, before a note of it is heard.
  public var turned: ((String) -> [String: Double])?
  /// Called when sounds left their slots without being asked to (`shed`).
  public var onChange: (() -> Void)?

  private var asked: [Int]
  private var clock = 0
  private let work = DispatchQueue(label: "com.evanlusky.glow.slots", qos: .userInitiated)
  private var warned: NSObjectProtocol?

  public init(engine: GlowEngine) {
    self.engine = engine
    held = Array(repeating: nil, count: engine.slotCount)
    asked = Array(repeating: 0, count: engine.slotCount)
    warned = NotificationCenter.default.addObserver(forName: UIApplication.didReceiveMemoryWarningNotification, object: nil, queue: .main) { [weak self] _ in
      self?.shed()
    }
  }

  deinit {
    if let warned = warned { NotificationCenter.default.removeObserver(warned) }
  }

  /// Bytes for a person's sounds on this device: four tenths of what iOS still lets the app take when it is asked
  /// (at launch: nearly all an app may have), not under 256 MB and not over 2 GB; 512 MB where iOS does not say (a
  /// simulator).
  public static func room() -> Int {
    let mb = 1_048_576
    let free = Int(os_proc_available_memory())
    guard free > 0 else { return 512 * mb }
    return min(max(free / 10 * 4, 256 * mb), 2048 * mb)
  }

  /// What iOS would still give the app, in bytes; 0 where it does not say (a simulator).
  public static func left() -> Int { Int(os_proc_available_memory()) }

  /// iOS says memory is short: every sound that no track plays leaves its slot now, and the limit is halved (not
  /// under 256 MB). A sound that left is decoded again when it is next asked for.
  public func shed() {
    let busy = playing()
    var left = false
    for slot in 0..<held.count where held[slot] != nil && !busy.contains(slot) {
      engine.clear(slot: slot)
      held[slot] = nil
      left = true
    }
    engine.pump()
    limit = max(limit / 2, 256 * 1_048_576)
    if left { onChange?() }
  }

  /// The samples' bytes the slots hold.
  public var bytes: Int {
    var total = 0
    for case let h? in held { total += h.bytes }
    return total
  }

  /// The slots whose sounds the tracks play.
  private func playing() -> Set<Int> {
    let base = engine.builtinCount
    var busy = Set<Int>()
    for t in 0..<tracks { for place in [GS_SOUND, GS_TWO_SOUND] { busy.insert(Int(engine.get(place, t)) - base) } }
    for n in also?() ?? [] { busy.insert(n - base) }
    return busy
  }

  /// The engine's number of a sound that a slot holds.
  public func number(of id: String) -> Int? {
    for case let h? in held where h.id == id { return h.sound }
    return nil
  }

  /// A sound of the library decoded off the main thread, then held: `done` gets the engine's number for it, on the
  /// main thread.
  public func load(_ sound: GlowPackSound, done: @escaping (Result<Int, Error>) -> Void) {
    if let n = number(of: sound.id) {
      touch(n - engine.builtinCount)
      done(.success(n))
      return
    }
    // Room is made before the sound is decoded, not after: its size is known from its files' first bytes, and what
    // leaves a slot is only freed once the audio thread has let go of it, which it does while the decoding goes on.
    // What the engine has not freed yet counts here, whatever the slots say.
    engine.pump()
    makeWay(for: GlowLibrary.plannedBytes(sound), beside: engine.soundBytes)
    work.async {
      let ready: GlowReady
      do {
        ready = try GlowLibrary.prepare(sound)
      } catch {
        DispatchQueue.main.async { done(.failure(error)) }
        return
      }
      DispatchQueue.main.async {
        do {
          done(.success(try self.hold(ready)))
        } catch {
          done(.failure(error))
        }
      }
    }
  }

  /// A sound made ready goes into a slot: the engine's number for it.
  public func hold(_ ready: GlowReady) throws -> Int {
    let base = engine.builtinCount
    if let n = number(of: ready.id) {
      touch(n - base)
      return n
    }
    let busy = playing()
    makeWay(for: ready.bytes, beside: self.bytes)
    guard let slot = held.firstIndex(where: { $0 == nil }) ?? oldest(notIn: busy) else {
      throw GlowLibrary.Failure("every slot holds a sound that a track plays")
    }
    let id = ready.id, name = ready.name, isKit = ready.isKit, bytes = ready.bytes, hand = ready.hand
    hand?.wear(turned?(id) ?? [:])
    guard engine.put(ready, slot: slot) else {
      throw GlowLibrary.Failure("the engine did not take it")
    }
    held[slot] = Held(id: id, name: name, isKit: isKit, bytes: bytes, sound: base + slot, hand: hand)
    touch(slot)
    return base + slot
  }

  /// A slot emptied (the voices that play its sound stop).
  public func drop(slot: Int) {
    guard slot >= 0, slot < held.count, held[slot] != nil else { return }
    engine.clear(slot: slot)
    held[slot] = nil
  }

  /// Sounds that no track plays leave, the one asked for longest ago first, until `bytes` more fit under the limit
  /// beside the `total` there is.
  private func makeWay(for bytes: Int, beside total: Int) {
    let busy = playing()
    var total = total
    while total + bytes > limit, let out = oldest(notIn: busy) {
      total -= held[out]?.bytes ?? 0
      engine.clear(slot: out)
      held[out] = nil
    }
  }

  private func touch(_ slot: Int) {
    guard slot >= 0, slot < asked.count else { return }
    clock += 1
    asked[slot] = clock
  }

  /// The slot whose sound was asked for longest ago, of those no track plays.
  private func oldest(notIn busy: Set<Int>) -> Int? {
    var best: Int?
    for slot in 0..<held.count where held[slot] != nil && !busy.contains(slot) {
      if let b = best, asked[b] <= asked[slot] { continue }
      best = slot
    }
    return best
  }
}
