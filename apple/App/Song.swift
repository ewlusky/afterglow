// AFTERGLOW for the iPhone – what the app keeps from one launch to the next: the song's settings and each track's.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation

/// A track's settings, as the iPad page keeps them.
struct TrackSettings: Codable, Equatable {
  /// A built-in sound (the engine's number) ...
  var sound: Int
  /// ... or one of the person's own (`GlowPackSound.id`), which wins when it can still be found.
  var mine: String?
  /// One's own sound whose pack was not there when the app opened: it comes back when the pack does, unless the track
  /// was given another sound meanwhile.
  var missing: String?
  /// The sound's three macros, 0 ... 1 (0.5: as it was made).
  var macros: [Double] = [0.5, 0.5, 0.5]
  var level: Double = 0.8
  var mute = false
  /// Octaves up or down, -2 ... 2.
  var octave = 0
  var chords = false
  var arp = false

  init(sound: Int) { self.sound = sound }

  // (a field a later version adds, or one an earlier version did not write, takes its usual value)
  init(from decoder: Decoder) throws {
    let c = try decoder.container(keyedBy: CodingKeys.self)
    sound = try c.decodeIfPresent(Int.self, forKey: .sound) ?? 0
    mine = try c.decodeIfPresent(String.self, forKey: .mine)
    missing = try c.decodeIfPresent(String.self, forKey: .missing)
    macros = try c.decodeIfPresent([Double].self, forKey: .macros) ?? [0.5, 0.5, 0.5]
    level = try c.decodeIfPresent(Double.self, forKey: .level) ?? 0.8
    mute = try c.decodeIfPresent(Bool.self, forKey: .mute) ?? false
    octave = try c.decodeIfPresent(Int.self, forKey: .octave) ?? 0
    chords = try c.decodeIfPresent(Bool.self, forKey: .chords) ?? false
    arp = try c.decodeIfPresent(Bool.self, forKey: .arp) ?? false
  }

  /// What a saved one says, made sane.
  mutating func tidy(sounds: Int, fallback: Int) {
    if sound < 0 || sound >= sounds { sound = fallback }
    if macros.count != 3 { macros = [0.5, 0.5, 0.5] }
    macros = macros.map { min(1, max(0, $0.isFinite ? $0 : 0.5)) }
    level = min(1, max(0, level.isFinite ? level : 0.8))
    octave = min(2, max(-2, octave))
  }
}

/// The song: the key, the scale, the tempo and the tracks.
struct Song: Codable, Equatable {
  static let tracks = 4
  /// How loud each instrument starts: the keys, the pad sound, the bass, the kit. At one level for all, chords on the keys
  /// were heard 5 dB over the drums (GlowStage.start has the same for the iPad's seats).
  static let start = [0.64, 0.68, 0.8, 0.8]

  var selected = 0
  var key = 0
  var scale = 1
  var tempo = 100
  var volume: Double = 0.8
  var click = 0
  /// The bars a new loop gets (LoopLength; 0: as many as it is played).
  var length = 0
  /// Only the scale's notes on the grid (NOISE's Hide Notes).
  var hide = false
  var tracks: [TrackSettings]
  /// What was turned on a sound, by the sound's name on the shelf or its id and the knob's own name (SoundKnobs, ShapeKnobs).
  var turned: [String: [String: Double]] = [:]
  /// What each player's sound goes through (Strip.swift). Nil in a song from before there were strips: its players share the
  /// engine's own room, as they did.
  var strips: [PlayerStrip]? = [PlayerStrip.Kind.middle, .wide, .low, .drums].map { PlayerStrip($0) }
  /// How much more a harder strike does to the engine's own sounds than they were made with, where nothing was turned on them
  /// (ShapeKnobs). A song from before has none.
  var strike = Song.newStrike
  /// It takes them most of the way to what a strike does to the synths' sounds: 7 dB from a soft to a hard one without it, 12 with.
  static let newStrike = 0.75
  /// 0: kept by a version whose instruments all started at one level.
  var mix = 1

  init(defaults: [Int]) {
    tracks = (0..<Song.tracks).map {
      var t = TrackSettings(sound: $0 < defaults.count ? defaults[$0] : 0)
      t.level = Song.start[$0]
      return t
    }
    for t in 0..<Song.tracks { strips?[t].kind.wear(t, &turned) }
  }

  init(from decoder: Decoder) throws {
    let c = try decoder.container(keyedBy: CodingKeys.self)
    selected = try c.decodeIfPresent(Int.self, forKey: .selected) ?? 0
    key = try c.decodeIfPresent(Int.self, forKey: .key) ?? 0
    scale = try c.decodeIfPresent(Int.self, forKey: .scale) ?? 1
    tempo = try c.decodeIfPresent(Int.self, forKey: .tempo) ?? 100
    volume = try c.decodeIfPresent(Double.self, forKey: .volume) ?? 0.8
    click = try c.decodeIfPresent(Int.self, forKey: .click) ?? 0
    length = try c.decodeIfPresent(Int.self, forKey: .length) ?? 0
    hide = try c.decodeIfPresent(Bool.self, forKey: .hide) ?? false
    tracks = try c.decodeIfPresent([TrackSettings].self, forKey: .tracks) ?? []
    turned = try c.decodeIfPresent([String: [String: Double]].self, forKey: .turned) ?? [:]
    mix = try c.decodeIfPresent(Int.self, forKey: .mix) ?? 0
    strips = try c.decodeIfPresent([PlayerStrip].self, forKey: .strips)
    strike = try c.decodeIfPresent(Double.self, forKey: .strike) ?? 0
  }

  // MARK: the strips

  /// Every player with one made for its sound; nil: none again, and the room they share.
  mutating func setStrips(_ kinds: [PlayerStrip.Kind]?) {
    for t in 0..<Song.tracks { clearStrip(t) }
    strips = kinds.map { $0.prefix(Song.tracks).map { PlayerStrip($0) } }
    for (t, k) in (kinds ?? []).prefix(Song.tracks).enumerated() { k.wear(t, &turned) }
  }
  /// A player's as it is made for a kind of sound.
  mutating func setStrip(_ t: Int, _ kind: PlayerStrip.Kind) {
    guard strips?.indices.contains(t) ?? false else { return }
    clearStrip(t)
    strips?[t] = PlayerStrip(kind)
    kind.wear(t, &turned)
  }
  private mutating func clearStrip(_ t: Int) { for k in turned.keys where k.hasPrefix(PlayerStrip.root(t)) { turned[k] = nil } }

  mutating func tidy(sounds: Int, scales: Int, defaults: [Int]) {
    if selected < 0 || selected >= Song.tracks { selected = 0 }
    key = ((key % 12) + 12) % 12
    if scale < 0 || scale >= scales { scale = 1 }
    tempo = min(240, max(40, tempo))
    volume = min(1, max(0, volume.isFinite ? volume : 0.8))
    if click < 0 || click > 3 { click = 0 }
    if !LoopLength.all.contains(length) { length = 0 }
    if tracks.count != Song.tracks { tracks = Song(defaults: defaults).tracks }
    if let s = strips, s.count != Song.tracks { setStrips(nil) }
    strike = min(1, max(-1, strike.isFinite ? strike : 0))
    for t in 0..<Song.tracks { tracks[t].tidy(sounds: sounds, fallback: t < defaults.count ? defaults[t] : 0) }
    // (no fader was ever moved, and the sounds are those it came with: it gets the better start)
    if mix < 1, tracks.allSatisfy({ $0.level == 0.8 && $0.mine == nil }), tracks.map({ $0.sound }) == Array(defaults.prefix(Song.tracks)) {
      for t in 0..<Song.tracks { tracks[t].level = Song.start[t] }
    }
    mix = 1
  }
}

/// Where the song is kept: the app's own settings, written a moment after the last change.
final class SongStore {
  private let key = "afterglow.song.v1"
  private let defaults: UserDefaults
  private var pending: DispatchWorkItem?

  init(defaults: UserDefaults = .standard) { self.defaults = defaults }

  func load() -> Song? {
    guard let data = defaults.data(forKey: key) else { return nil }
    return try? JSONDecoder().decode(Song.self, from: data)
  }

  /// Kept within a third of a second (many changes in a row are written once).
  func save(_ song: Song) {
    pending?.cancel()
    let work = DispatchWorkItem { [weak self] in self?.write(song) }
    pending = work
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.33, execute: work)
  }

  /// Kept now (the app is going away).
  func flush(_ song: Song) {
    pending?.cancel()
    pending = nil
    write(song)
  }

  private func write(_ song: Song) {
    if let data = try? JSONEncoder().encode(song) { defaults.set(data, forKey: key) }
  }
}
