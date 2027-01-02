// The look of both apps – the pictures of the sounds: measured on the device by an engine of their own that nobody hears
// (Core/include/glow_picture.h), once for each sound, and kept.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Combine
import Foundation
import GlowKit
import GlowCore

/// Which sound: one of the engine's own, or one of a person's packs (GlowPackSound.id).
enum SoundKey: Hashable {
  case builtIn(Int)
  case mine(String)

  /// The name its picture is kept under.
  fileprivate var file: String {
    switch self {
    case .builtIn(let n): return "own-\(n)"
    case .mine(let id):
      var h: UInt64 = 0xcbf2_9ce4_8422_2325                      // (FNV-1a: an id may hold any letter, a file's name may not)
      for b in id.utf8 { h = (h ^ UInt64(b)) &* 0x100_0000_01b3 }
      return "mine-" + String(h, radix: 16)
    }
  }
}

final class SoundPictures: ObservableObject {
  /// The pictures as they are drawn (what all sounds have in common turned down). A sound is in here once it is measured.
  @Published private(set) var all: [SoundKey: SoundPicture] = [:]
  /// What each is like, in two words.
  @Published private(set) var characters: [SoundKey: String] = [:]

  /// A way of touching.
  enum Hand: CaseIterable {
    case strike, press, glide, slide, lift

    /// The touch that does it, and the one it is held against: the same without it (a soft strike, no pressing, a
    /// finger that stays, one that leaves at once).
    var hand: glow_hand {
      switch self {
      case .strike: return glow_hand(strike: 127, press: 50, slide: 64, glide: 0, lift: 64)
      case .press: return glow_hand(strike: 90, press: 127, slide: 64, glide: 0, lift: 64)
      case .glide: return glow_hand(strike: 90, press: 50, slide: 64, glide: 12, lift: 64)
      case .slide: return glow_hand(strike: 90, press: 50, slide: 127, glide: 0, lift: 64)
      case .lift: return glow_hand(strike: 90, press: 50, slide: 64, glide: 0, lift: 1)
      }
    }
    var without: glow_hand {
      switch self {
      case .strike: return glow_hand(strike: 50, press: 50, slide: 64, glide: 0, lift: 64)
      case .press: return glow_hand(strike: 90, press: 0, slide: 64, glide: 0, lift: 64)
      case .glide, .slide: return SoundPictures.plainHand
      case .lift: return glow_hand(strike: 90, press: 50, slide: 64, glide: 0, lift: 127)
      }
    }
  }
  private static let plainHand = glow_hand(strike: 90, press: 50, slide: 64, glide: 0, lift: 64)

  /// How a sound answers a touch: what it is without it, what it becomes, and that in words.
  struct Answer: Equatable {
    let before: SoundPicture
    let after: SoundPicture
    /// louder, brighter, longer ... none when it changes in a way these don't say (`changes`) or hardly at all.
    let words: [String]
    let changes: Bool
  }

  // (everything below but `all` belongs to the queue)
  // (soon: until the first of them are measured, which takes about a second, the players' rings stand empty)
  private let queue = DispatchQueue(label: "sound pictures", qos: .userInitiated)
  private var raw: [SoundKey: SoundPicture] = [:]
  private var common: [Float]?
  private var wanted: Set<SoundKey> = []
  /// What a knob's picture was held against last.
  private var held: (key: SoundKey, knobs: [Double], db: [Float])?
  private let folder: URL?

  /// A new way of measuring gets a new number here: pictures kept from before are measured again.
  private static let version = 1

  init() {
    let build = Bundle.main.object(forInfoDictionaryKey: "CFBundleVersion") as? String ?? "0"
    folder = FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask).first?
      .appendingPathComponent("Pictures-\(SoundPictures.version)-\(build)", isDirectory: true)
  }

  /// The engine's own sounds, all of them, in the background.
  func start() {
    queue.async { [weak self] in
      guard let self = self, self.common == nil else { return }
      if let folder = self.folder { try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true) }
      // (which of them are kits; then one at a time, so that a pack's sound that waits for the spare engine gets its turn)
      let kits: [Bool] = self.with(nil) { engine, _ in (0..<engine.builtinCount).map { engine.soundIsKit($0) } } ?? []
      var own: [SoundPicture] = []
      for (s, kit) in kits.enumerated() {
        let key = SoundKey.builtIn(s)
        guard let p = self.kept(key) ?? self.with(nil, { engine, _ in SoundPictures.plain(engine, s) }) else { continue }
        self.raw[key] = p
        self.keep(p, key)
        if !kit { own.append(p) }
      }
      let common = SoundPicture.mean(of: own)
      self.common = common
      var shown: [SoundKey: SoundPicture] = [:], said: [SoundKey: String] = [:]
      for (key, p) in self.raw {
        var kit = false
        if case .builtIn(let s) = key { kit = kits[s] }
        shown[key] = kit ? p : p.own(without: common)
        said[key] = p.character
      }
      // (the punch-ins have no sound of their own to measure)
      shown[.builtIn(GlowEngine.punchIns)] = Punch.picture
      said[.builtIn(GlowEngine.punchIns)] = "on all that plays"
      DispatchQueue.main.async { [shown, said] in
        self.characters.merge(said) { _, new in new }
        self.all.merge(shown) { _, new in new }
      }
    }
  }

  /// A sound of a person's own: measured when it is first shown, and kept.
  func want(_ sound: GlowPackSound) {
    let key = SoundKey.mine(sound.id)
    guard all[key] == nil else { return }
    if sound.isEffect {
      let p = SoundPicture.effect(sound.id)
      DispatchQueue.main.async { if self.all[key] == nil { self.all[key] = p } }
      return
    }
    queue.async { [weak self] in
      guard let self = self, self.wanted.insert(key).inserted else { return }
      guard let p = self.kept(key) ?? self.with(sound, { engine, n in SoundPictures.plain(engine, n) }) else { return }
      self.raw[key] = p
      self.keep(p, key)
      let shown = sound.isKit ? p : p.own(without: self.common ?? SoundPictures.nothing), said = p.character
      DispatchQueue.main.async {
        self.characters[key] = said
        self.all[key] = shown
      }
    }
  }

  /// What each touch does to a sound with its knobs where they are (`shape`: what was turned on it, GS_SHAPE in their order).
  /// `done` on the main thread.
  func answers(_ key: SoundKey, mine: GlowPackSound?, knobs: [Double], shape: [Float] = [], hands: [Hand], done: @escaping ([Hand: Answer]) -> Void) {
    queue.async { [weak self] in
      var out: [Hand: Answer] = [:]
      if let self = self {
        let k = knobs.map { Float($0) }
        out = self.with(mine) { engine, slot in
          let n = SoundPictures.number(key, slot)
          var got: [Hand: Answer] = [:]
          for h in hands {
            guard let a = SoundPictures.measure(engine, n, h.without, k, shape: shape), let b = SoundPictures.measure(engine, n, h.hand, k, shape: shape) else { continue }
            got[h] = self.answer(h, a, b)
          }
          return got
        } ?? [:]
      }
      DispatchQueue.main.async { [out] in done(out) }
    }
  }

  /// What a knob does: a sound with its knobs in one place, and in another. `done` on the main thread.
  func turned(_ key: SoundKey, mine: GlowPackSound?, from: [Double], to: [Double], done: @escaping (Answer?) -> Void) {
    queue.async { [weak self] in
      let out: Answer? = self?.with(mine) { engine, slot in
        let n = SoundPictures.number(key, slot), hand = SoundPictures.plainHand
        // (while one knob is turned, what it is held against stays the same)
        let kept = self?.held.flatMap { $0.key == key && $0.knobs == from ? $0.db : nil }
        guard let a = kept ?? SoundPictures.measure(engine, n, hand, from.map { Float($0) }), let b = SoundPictures.measure(engine, n, hand, to.map { Float($0) }) else { return nil }
        self?.held = (key, from, a)
        return self?.answer(.press, a, b)
      }
      DispatchQueue.main.async { done(out) }
    }
  }

  /// The same while the knob is on its way: measured at once, one at a time, and only the newest place that was asked for
  /// meanwhile comes next, at most `rate` times a second. The answers come in their order.
  func follow(_ key: SoundKey, mine: GlowPackSound?, from: [Double], to: [Double], done: @escaping (Answer?) -> Void) {
    let ask = { [weak self] in
      guard let self = self else { return }
      let began = DispatchTime.now()
      self.turned(key, mine: mine, from: from, to: to) { [weak self] got in
        done(got)
        DispatchQueue.main.asyncAfter(deadline: max(.now(), began + 1 / SoundPictures.rate)) { self?.followed() }
      }
    }
    if following { waiting = ask } else {
      following = true
      ask()
    }
  }
  private static let rate = 15.0
  // (these two belong to the main thread)
  private var following = false
  private var waiting: (() -> Void)?
  private func followed() {
    guard let next = waiting else { return following = false }
    waiting = nil
    next()
  }

  /// An effect on the whole mix: which, and its three knobs.
  struct Effect: Equatable {
    var kind: Int
    var x: Double
    var y: Double
    var z: Double
  }

  /// What some effects make of a sound, each by itself: the sound without it, and with it. `done` on the main thread;
  /// empty when the sound cannot be measured.
  func made(of key: SoundKey, mine: GlowPackSound?, knobs: [Double], by effects: [Effect], done: @escaping ([Answer]) -> Void) {
    queue.async { [weak self] in
      let out: [Answer] = self?.with(mine) { engine, slot in
        let n = SoundPictures.number(key, slot), k = knobs.map { Float($0) }
        guard let plain = SoundPictures.measure(engine, n, SoundPictures.plainHand, k) else { return nil }
        return effects.compactMap { e in
          SoundPictures.measure(engine, n, SoundPictures.plainHand, k, through: e).flatMap { SoundPictures.answer(plain, $0) }
        }
      } ?? []
      DispatchQueue.main.async { done(out.count == effects.count ? out : []) }
    }
  }

  // MARK: on the queue

  /// The build's spare engine for one piece of work, with a person's sound in its first slot if there is one (smaller
  /// than it would be played: only its picture is wanted). Opening it takes a third of a millisecond, so it is never
  /// held longer: reading a pack's synth voice needs it too (GlowEngine.spare).
  private func with<T>(_ mine: GlowPackSound?, _ work: (GlowEngine, Int) -> T?) -> T? {
    var ready: GlowReady?
    if let mine = mine {
      ready = try? GlowLibrary.prepare(mine, budget: 24 * 1_048_576)
      if ready == nil { return nil }
    }
    return GlowEngine.spare.withLock {
      guard let engine = GlowEngine(sampleRate: 48_000) else { return nil }
      if let ready = ready, !engine.put(ready, slot: 0) { return nil }
      return work(engine, engine.builtinCount)
    }
  }

  private static func number(_ key: SoundKey, _ slot: Int) -> Int {
    if case .builtIn(let n) = key { return n }
    return slot
  }

  private static func measure(_ engine: GlowEngine, _ sound: Int, _ hand: glow_hand, _ knobs: [Float], shape: [Float] = [], through effect: Effect? = nil) -> [Float]? {
    let fx = effect.map { glow_touch_fx(kind: Int32($0.kind), x: Float($0.x), y: Float($0.y), z: Float($0.z)) }
    return engine.picture(of: sound, knobs: knobs, shape: shape, hand: hand, through: fx)
  }

  /// Two measurements of one sound held against each other as they are (an effect may change all that sounds have in
  /// common, so that is not turned down here).
  private static func answer(_ without: [Float], _ with: [Float]) -> Answer? {
    guard let a = inked(without, against: without), let b = inked(with, against: without) else { return nil }
    let said = words(without, with, tail: true)
    return Answer(before: a, after: b, words: said.words, changes: said.changes)
  }

  private static func plain(_ engine: GlowEngine, _ sound: Int) -> SoundPicture? {
    measure(engine, sound, plainHand, [0.5, 0.5, 0.5]).flatMap { inked($0, against: $0) }
  }

  private static let nothing = [Float](repeating: 0, count: SoundPicture.count)

  private static func inked(_ db: [Float], against: [Float]) -> SoundPicture? {
    SoundPicture(GlowEngine.ink(db, against: against))
  }

  private func answer(_ hand: Hand, _ without: [Float], _ with: [Float]) -> Answer? {
    guard let a = SoundPictures.inked(without, against: without), let b = SoundPictures.inked(with, against: without) else { return nil }
    let common = self.common ?? SoundPictures.nothing, said = SoundPictures.words(without, with, tail: hand == .lift)
    return Answer(before: a.own(without: common), after: b.own(without: common, like: a), words: said.words, changes: said.changes)
  }

  /// What a change did, read from the loudness of the two: louder or softer, brighter or darker, and for the end of a
  /// note (`tail`) longer or shorter.
  private static func words(_ a: [Float], _ b: [Float], tail: Bool) -> (words: [String], changes: Bool) {
    let nb = SoundPicture.bands, nt = SoundPicture.times, floor = Double(a.max() ?? 0) - 48
    let go = Int(SoundPicture.place(seconds: 1.4) * Double(nt - 1))          // (the note is let go there)
    /// The power of some bands over some moments. What lies too deep to be heard beside the rest counts as silence.
    func power(_ v: [Float], _ bands: Range<Int>, _ times: Range<Int>) -> Double {
      var p = 1e-12
      for e in 0..<2 { for c in bands { for t in times {
        p += pow(10, max(Double(v[(e * nb + c) * nt + t]), floor) / 10)
      } } }
      return p
    }
    func grew(_ bands: Range<Int>, _ times: Range<Int>) -> Double { 10 * log10(power(b, bands, times) / power(a, bands, times)) }
    var apart = 0.0, heard = 0.0
    for i in 0..<SoundPicture.count {
      let x = max(Double(a[i]), floor), y = max(Double(b[i]), floor)
      if x > floor || y > floor { heard += 1 }
      apart += abs(x - y)
    }
    let half = nb / 2, louder = grew(0..<nb, 0..<go), brighter = grew(half..<nb, 0..<go) - grew(0..<half, 0..<go)
    var w: [String] = []
    if louder > 1.5 { w.append("louder") } else if louder < -1.5 { w.append("softer") }
    if brighter > 1.5 { w.append("brighter") } else if brighter < -1.5 { w.append("darker") }
    if tail {
      let longer = grew(0..<nb, (go + 1)..<nt) - louder
      if longer > 1.5 { w.append("longer") } else if longer < -1.5 { w.append("shorter") }
    }
    return (w, !w.isEmpty || apart > 1.5 * heard)
  }

  // MARK: kept

  private func kept(_ key: SoundKey) -> SoundPicture? {
    guard let url = folder?.appendingPathComponent(key.file), let d = try? Data(contentsOf: url), d.count == SoundPicture.count else { return nil }
    return SoundPicture(d.map { Float($0) / 255 })
  }

  private func keep(_ p: SoundPicture, _ key: SoundKey) {
    guard let url = folder?.appendingPathComponent(key.file), !FileManager.default.fileExists(atPath: url.path) else { return }
    try? Data(p.ink.map { UInt8(min(255, max(0, ($0 * 255).rounded()))) }).write(to: url, options: .atomic)
  }
}
