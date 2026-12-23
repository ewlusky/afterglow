// AFTERGLOW for the iPhone – what the app keeps from one launch to the next: the song's settings and each track's.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation

/// A track's settings, as the iPad page keeps them.
struct TrackSettings: Codable, Equatable {
  /// A built-in sound (the engine's number) ...
  var sound: Int
  /// ... or one of the person's own (`GlowPackSound.id`), which wins when it can still be found.
  var mine: String?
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

  var selected = 0
  var key = 0
  var scale = 1
  var tempo = 100
  var volume: Double = 0.8
  var click = 0
  /// Only the scale's notes on the grid (NOISE's Hide Notes).
  var hide = false
  var tracks: [TrackSettings]

  init(defaults: [Int]) {
    tracks = (0..<Song.tracks).map { TrackSettings(sound: $0 < defaults.count ? defaults[$0] : 0) }
  }

  init(from decoder: Decoder) throws {
    let c = try decoder.container(keyedBy: CodingKeys.self)
    selected = try c.decodeIfPresent(Int.self, forKey: .selected) ?? 0
    key = try c.decodeIfPresent(Int.self, forKey: .key) ?? 0
    scale = try c.decodeIfPresent(Int.self, forKey: .scale) ?? 1
    tempo = try c.decodeIfPresent(Int.self, forKey: .tempo) ?? 100
    volume = try c.decodeIfPresent(Double.self, forKey: .volume) ?? 0.8
    click = try c.decodeIfPresent(Int.self, forKey: .click) ?? 0
    hide = try c.decodeIfPresent(Bool.self, forKey: .hide) ?? false
    tracks = try c.decodeIfPresent([TrackSettings].self, forKey: .tracks) ?? []
  }

  mutating func tidy(sounds: Int, scales: Int, defaults: [Int]) {
    if selected < 0 || selected >= Song.tracks { selected = 0 }
    key = ((key % 12) + 12) % 12
    if scale < 0 || scale >= scales { scale = 1 }
    tempo = min(240, max(40, tempo))
    volume = min(1, max(0, volume.isFinite ? volume : 0.8))
    if click < 0 || click > 3 { click = 0 }
    if tracks.count != Song.tracks { tracks = Song(defaults: defaults).tracks }
    for t in 0..<Song.tracks { tracks[t].tidy(sounds: sounds, fallback: t < defaults.count ? defaults[t] : 0) }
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
