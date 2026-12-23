// The synth's face - its hands: the keys on the screen, the sounds that play themselves, the wheel. MIDI for an MPE synth:
// each note on a channel of its own, so that each can be pressed, slid and bent by itself.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import Foundation

final class FacePlayer {
  /// Who holds a note: a finger, "Hold", or "Show me".
  enum Holder: Hashable { case finger(Int), kept(Int), shown(Int, Int) }
  struct Note: Equatable {
    let channel: UInt8
    let key: Int
    var strike: Double
    var press = 0.0
    var slide = 0.5
    /// Semitones.
    var bend = 0.0
  }

  private let synth: FaceSynth
  private(set) var notes: [Holder: Note] = [:]
  /// The last one's hand, for the pictures of what moves.
  private(set) var last = Note(channel: 0, key: 60, strike: 0)
  private(set) var wheel = 0.0
  private var free: [UInt8] = Array(1...15)
  private var show: (sound: FaceSound, start: Double, next: Int, live: [Holder: (at: Double, notes: FaceSound.Notes)])?
  var showing: Bool { show != nil }

  init(_ synth: FaceSynth) { self.synth = synth }

  private func seven(_ x: Double) -> UInt8 { UInt8(bounded(127 * x, 0, 127).rounded()) }

  func on(_ who: Holder, _ key: Int, strike: Double) {
    off(who)
    guard (0...127).contains(key), !free.isEmpty else { return }
    let c = free.removeFirst(), n = Note(channel: c, key: key, strike: strike)
    // (the channel's last finger may have left it bent)
    synth.midi([0xD0 | c, 0])
    synth.midi([0xB0 | c, 74, 64])
    synth.midi([0xE0 | c, 0, 64])
    synth.midi([0x90 | c, UInt8(key), max(1, seven(strike))])
    notes[who] = n
    last = n
  }

  func lean(_ who: Holder, press: Double, slide: Double, bend: Double) {
    guard var n = notes[who] else { return }
    if press != n.press { synth.midi([0xD0 | n.channel, seven(press)]) }
    if slide != n.slide { synth.midi([0xB0 | n.channel, 74, seven(slide)]) }
    if bend != n.bend {                              // (against the range the synth stands at)
      let range = max(1, Double(synth.values[FaceTable.at("play.bend_note")])), q = Int(bounded(8192 + bend * 8191 / range, 0, 16_383).rounded())
      synth.midi([0xE0 | n.channel, UInt8(q & 127), UInt8(q >> 7)])
    }
    n.press = press
    n.slide = slide
    n.bend = bend
    notes[who] = n
    last = n
  }

  func off(_ who: Holder, lift: Double = 0.5) {
    guard let n = notes.removeValue(forKey: who) else { return }
    synth.midi([0x80 | n.channel, UInt8(n.key), seven(lift)])
    free.append(n.channel)
  }

  func silence() {
    show = nil
    for who in Array(notes.keys) { off(who) }
  }
  func dropKept() {
    for who in Array(notes.keys) { if case .kept = who { off(who) } }
  }

  /// Somebody else has turned it.
  func wheelIs(_ x: Double) { wheel = x }
  func turnWheel(_ x: Double) {
    wheel = bounded(x)
    synth.midi([0xB0, 1, seven(wheel)])
  }

  // MARK: "Show me": the sound plays itself

  func start(_ sound: FaceSound, now: Double) {
    silence()
    show = (sound, now + 0.12, 0, [:])
  }
  func stop() {
    guard show != nil else { return }
    show = nil
    for who in Array(notes.keys) { if case .shown = who { off(who) } }
  }

  /// Plays on. False: it has just ended.
  func play(now: Double) -> Bool {
    guard var s = show else { return true }
    let beat = (now - s.start) * max(10, synth.tempo) / 60
    while s.next < s.sound.phrase.count, s.sound.phrase[s.next].beat <= beat {
      let n = s.sound.phrase[s.next]
      for k in n.keys {
        let who = Holder.shown(s.next, k)
        on(who, k, strike: 0.72)
        s.live[who] = (beat, n)
      }
      s.next += 1
    }
    for (who, l) in s.live {
      let gone = beat - l.at, u = bounded(gone / (l.notes.long * 0.85)), rise = pow(sin(u * Double.pi / 2), 2)
      if gone >= l.notes.long {
        off(who)
        s.live[who] = nil
      } else {
        lean(who, press: l.notes.press * rise, slide: 0.5 + (l.notes.slide - 0.5) * u, bend: 0)
      }
    }
    show = s
    guard s.next == s.sound.phrase.count, s.live.isEmpty else { return true }
    show = nil
    return false
  }
}

/// The keys on the screen: as many as a finger's width allows.
struct FaceKeys {
  struct Key: Equatable {
    let note: Int
    let box: FaceBox
    let black: Bool
  }

  let all: [Key]

  init(_ box: FaceBox, from low: Int) {
    let n = Int(bounded((box.w / 56).rounded(), 8, 26)), w = box.w / Double(n)
    var out: [Key] = [], note = low, x = 0
    while x < n {
      if FaceKeys.isBlack(note) {
        out.append(Key(note: note, box: FaceBox(box.x + Double(x) * w - w * 0.3, box.y, w * 0.6, box.h * 0.6), black: true))
      } else {
        out.append(Key(note: note, box: FaceBox(box.x + Double(x) * w, box.y, w, box.h), black: false))
        x += 1
      }
      note += 1
    }
    all = out.filter { !$0.black } + out.filter { $0.black }
  }

  static func isBlack(_ note: Int) -> Bool { [1, 3, 6, 8, 10].contains(note % 12) }
  /// The one on top.
  func at(_ x: Double, _ y: Double) -> Key? { all.last { $0.box.holds(x, y) } }
}

extension FacePlayer.Note {
  /// A note that somebody else plays: what its finger does is known of the last one only. Nil: that key is up.
  init?(_ key: Int, of all: SynthPlayed) {
    guard all.holds(key) else { return nil }
    let last = key == all.key
    self.init(channel: 0, key: key, strike: all.strike, press: last ? all.press : 0, slide: last ? all.slide : 0.5, bend: last ? all.bend : 0)
  }
}
