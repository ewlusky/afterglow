// The synth's face - the sounds of ours to begin with, each with its colour and a phrase that shows it; and a person's own.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import Foundation

struct FaceSound {
  /// Some notes at once: on which beat, for how many, and where press and slide have got to at their end.
  struct Notes {
    let beat: Double
    let keys: [Int]
    let long: Double
    let press: Double
    let slide: Double
    init(_ beat: Double, _ keys: [Int], _ long: Double, _ press: Double, _ slide: Double) {
      self.beat = beat
      self.keys = keys
      self.long = long
      self.press = press
      self.slide = slide
    }
  }

  /// Ours: its number in a host's list, which it keeps for good (a new one takes the next that is free). A person's own: -1.
  let number: Int
  let patch: SynthPatch
  let ink: Ink
  /// The key its picture is measured at.
  let key: Int
  let bpm: Double
  let phrase: [Notes]
  var name: String { patch.name }

  static func named(_ name: String) -> FaceSound? { all.first { $0.name == name } }
  /// A patch of somebody else's keeps one colour too.
  static func ink(of name: String) -> Ink {
    if let ours = named(name) { return ours.ink }
    if name == SynthPatch().name { return .bone }
    let h = name.utf8.reduce(UInt32(2_166_136_261)) { ($0 ^ UInt32($1)) &* 16_777_619 }
    return Ink.of[Int(h % UInt32(Ink.of.count))]
  }

  /// One that a person has kept (SynthShelf): its colour, the key its picture is measured at and its phrase are those of the
  /// sound it was made from.
  init(own p: SynthPatch) {
    let like = p.like.flatMap(FaceSound.named)
    number = -1
    patch = p
    ink = like?.ink ?? FaceSound.ink(of: p.name)
    key = like?.key ?? 60
    bpm = p.tempo ?? like?.bpm ?? 120
    phrase = (like ?? FaceSound.all.last!).phrase
  }

  private typealias Way = (from: String, to: String, depth: Float, both: Bool, by: String?)
  private static func way(_ from: String, _ to: String, _ depth: Float, both: Bool = false, by: String? = nil) -> Way { (from, to, depth, both, by) }

  private init(_ number: Int, _ name: String, _ ink: Ink, key: Int, bpm: Double, _ set: [String: Float], choices: [String: String] = [:], _ ways: [Way], _ phrase: [Notes]) {
    var p = SynthPatch(name: name)
    for (k, v) in set { p.values[FaceTable.at(k)] = FaceTable.params[FaceTable.at(k)].fit(v) }
    for (k, v) in choices { p.values[FaceTable.at(k)] = Float(FaceTable.params[FaceTable.at(k)].choices.firstIndex(of: v)!) }
    for (i, w) in ways.enumerated() {
      p.routes[i] = SynthRoute(SynthSource.named(w.from)!, bothWays: w.both, by: w.by.flatMap(SynthSource.named), to: SynthTarget.named(w.to)!, depth: w.depth)
    }
    self.number = number
    patch = p
    self.ink = ink
    self.key = key
    self.bpm = bpm
    self.phrase = phrase
  }

  static let all: [FaceSound] = [
    FaceSound(0, "Slow Weather", .orchid, key: 48, bpm: 72,
              ["osc2.level": 0, "osc2.fine": 9, "osc1.fine": -6, "sub.level": -14, "noise.level": -34, "filter1.cutoff": 620, "filter1.resonance": 18,
               "amp.attack": 0.5, "amp.decay": 2, "amp.sustain": 78, "amp.release": 2.2, "lfo1.rate": 0.35, "chorus.mix": 45, "chorus.voices": 4,
               "chorus.detune": 11, "reverb.mix": 34, "reverb.size": 42, "reverb.decay": 6.5, "master.volume": -9],
              choices: ["filter1.type": "Low 24", "lfo1.shape": "Drift"],
              [way("press", "filter1.cutoff", 2.6), way("lfo1", "filter1.cutoff", 0.7, both: true), way("slide", "osc2.pitch", 0.12),
               way("strike", "filter1.cutoff", 0.8), way("macro1", "reverb.mix", 40), way("macro2", "osc2.pitch", 12)],
              [Notes(0, [45, 52, 60, 64], 3.6, 0.8, 0.5), Notes(4, [41, 53, 57, 60], 3.6, 0.3, 0.8), Notes(8, [48, 55, 59, 64], 3.6, 1, 0.5),
               Notes(12, [43, 50, 59, 62], 3.4, 0.1, 0.5)]),
    FaceSound(1, "Copper Bass", .sun, key: 36, bpm: 104,
              ["osc1.width": 32, "osc2.level": -5, "osc2.semis": 0, "osc2.fine": 5, "sub.level": -6, "filter1.cutoff": 180, "filter1.resonance": 34,
               "filter1.drive": 11, "filter1.keys": 40, "env2.decay": 0.32, "env2.sustain": 8, "amp.attack": 0.002, "amp.decay": 0.8, "amp.sustain": 62,
               "amp.release": 0.12, "delay.mix": 0, "master.volume": 0],
              choices: ["osc1.shape": "Pulse", "filter1.type": "Low 24"],
              [way("env2", "filter1.cutoff", 2.9), way("strike", "filter1.cutoff", 1.1), way("press", "filter1.cutoff", 1.8), way("slide", "osc1.width", 30),
               way("macro1", "filter1.drive", 16), way("macro2", "filter1.resonance", 45)],
              [Notes(0, [36], 0.7, 0, 0.5), Notes(0.75, [36], 0.2, 0, 0.5), Notes(1.5, [39], 0.45, 0.5, 0.5), Notes(2, [43], 0.9, 0.9, 0.8),
               Notes(3, [41], 0.4, 0, 0.5), Notes(3.5, [34], 0.4, 0.3, 0.5), Notes(4, [36], 0.7, 0, 0.5), Notes(4.75, [48], 0.2, 0, 0.5),
               Notes(5.5, [46], 0.45, 0.5, 0.5), Notes(6, [43], 1.6, 1, 1)]),
    FaceSound(2, "Paper Lanterns", .sky, key: 60, bpm: 96,
              ["osc2.level": -9, "osc2.semis": 19, "osc2.fine": 0, "noise.level": -38, "filter1.cutoff": 2600, "filter1.resonance": 8, "env2.decay": 0.18,
               "env2.sustain": 0, "amp.attack": 0.002, "amp.decay": 1.3, "amp.sustain": 0, "amp.release": 0.9, "delay.mix": 34, "delay.feedback": 46,
               "reverb.mix": 22, "reverb.size": 24, "reverb.decay": 3.2, "master.volume": 0],
              choices: ["osc1.shape": "Triangle", "osc2.shape": "Sine", "filter1.type": "Low 12", "delay.note": "1/8 dotted", "delay.way": "Ping-pong"],
              [way("env2", "osc2.level", 45), way("strike", "osc2.level", 30), way("press", "delay.mix", 45), way("dice", "voice.pan", 55, both: true),
               way("slide", "filter1.cutoff", 1.8, both: true), way("macro1", "delay.feedback", 45), way("macro2", "reverb.mix", 50)],
              [Notes(0, [64], 0.3, 0, 0.5), Notes(0.5, [71], 0.3, 0, 0.5), Notes(1, [67], 0.3, 0, 0.5), Notes(1.5, [76], 0.8, 0.8, 0.9),
               Notes(2.5, [74], 0.3, 0, 0.5), Notes(3, [67], 0.3, 0, 0.5), Notes(4, [62], 0.3, 0, 0.5), Notes(4.5, [69], 0.3, 0, 0.5),
               Notes(5, [66], 0.3, 0, 0.5), Notes(5.5, [74], 1.6, 1, 0.5)]),
    FaceSound(3, "Night Tram", .iris, key: 55, bpm: 120,
              ["osc1.width": 50, "osc2.level": -4, "osc2.semis": 7, "osc2.fine": 3, "filter1.cutoff": 900, "filter1.resonance": 30, "filter1.drive": 6,
               "lfo1.rate": 4, "lfo2.rate": 0.3, "amp.attack": 0.01, "amp.decay": 0.5, "amp.sustain": 80, "amp.release": 0.4, "chorus.mix": 30,
               "delay.mix": 20, "reverb.mix": 14, "master.volume": -5],
              choices: ["osc1.shape": "Pulse", "osc2.shape": "Saw", "filter1.type": "Band", "lfo1.shape": "Steps", "lfo1.start": "Free", "delay.note": "1/8 triplet"],
              [way("lfo1", "filter1.cutoff", 1.6, both: true), way("lfo2", "osc1.width", 35, both: true), way("press", "filter1.resonance", 45),
               way("slide", "lfo1.rate", 2, both: true), way("macro1", "filter1.cutoff", 2), way("macro2", "chorus.mix", 60)],
              [Notes(0, [43, 58, 62], 3.7, 0.9, 0.5), Notes(4, [46, 58, 65], 3.7, 0.4, 0.9), Notes(8, [41, 57, 60], 3.7, 1, 0.2),
               Notes(12, [48, 60, 63], 3.4, 0.2, 0.5)]),
    FaceSound(4, "Tin Whistler", .sun, key: 67, bpm: 88,
              ["osc2.level": -14, "osc2.semis": 12, "noise.level": -24, "filter1.cutoff": 3200, "filter1.keys": 60, "amp.attack": 0.05, "amp.decay": 0.4,
               "amp.sustain": 85, "amp.release": 0.25, "lfo1.rate": 5.4, "lfo1.fade": 0.5, "reverb.mix": 26, "reverb.size": 14, "reverb.decay": 1.8,
               "master.volume": -3],
              choices: ["osc1.shape": "Sine", "osc2.shape": "Triangle", "filter1.type": "Low 12"],
              [way("lfo1", "voice.pitch", 0.35, both: true, by: "press"), way("press", "osc2.level", 35), way("slide", "noise.level", 12),
               way("env2", "voice.pitch", -0.8), way("macro1", "noise.level", 20)],
              [Notes(0, [67], 1.4, 0.8, 0.5), Notes(1.5, [69], 0.45, 0, 0.5), Notes(2, [71], 1.9, 1, 0.8), Notes(4, [74], 0.9, 0.3, 0.5),
               Notes(5, [71], 0.9, 0, 0.5), Notes(6, [67], 2.6, 0.9, 0.5)]),
    FaceSound(6, "Quiet Choir", .orchid, key: 57, bpm: 66,
              ["osc1.morph": 0, "osc1.fine": -5, "osc2.morph": 25, "osc2.fine": 6, "osc2.level": -4, "noise.level": -46, "amp.attack": 0.35, "amp.decay": 1.5,
               "amp.sustain": 85, "amp.release": 1.1, "lfo1.rate": 4.8, "lfo1.fade": 1.2, "lfo2.rate": 0.13, "chorus.mix": 38, "chorus.voices": 3, "chorus.detune": 9,
               "reverb.mix": 32, "reverb.size": 38, "reverb.decay": 5, "master.volume": -13],
              choices: ["osc1.shape": "Voice", "osc2.shape": "Voice"],
              [way("slide", "osc1.morph", 50), way("slide", "osc2.morph", 45), way("press", "voice.level", 45), way("lfo1", "voice.pitch", 0.18, both: true, by: "press"),
               way("lfo2", "osc2.morph", 12, both: true), way("dice", "voice.pan", 45, both: true), way("macro1", "osc1.morph", 100), way("macro2", "reverb.mix", 45)],
              [Notes(0, [45, 57, 64], 3.6, 0.6, 0.9), Notes(4, [41, 57, 65], 3.6, 0.9, 0.3), Notes(8, [48, 55, 64], 3.6, 0.5, 1), Notes(12, [40, 56, 62], 1.8, 0.8, 0.6),
               Notes(14, [45, 57, 60], 2.4, 1, 0)]),
    FaceSound(7, "Frost Bell", .sky, key: 72, bpm: 84,
              ["osc1.morph": 4, "osc2.semis": 12, "osc2.level": -16, "osc2.fine": 4, "filter1.cutoff": 7000, "amp.attack": 0.002, "amp.decay": 2.6, "amp.sustain": 0,
               "amp.release": 1.8, "env2.attack": 0.001, "env2.decay": 0.9, "env2.sustain": 0, "delay.mix": 16, "delay.feedback": 30, "reverb.mix": 30, "reverb.size": 30,
               "reverb.decay": 4.2, "master.volume": 0],
              choices: ["osc1.shape": "Glass", "osc2.shape": "Sine", "filter1.type": "Low 12", "delay.note": "1/4 dotted", "delay.way": "Ping-pong"],
              [way("env2", "osc1.morph", 34, by: "strike"), way("press", "osc1.morph", 30), way("slide", "filter1.cutoff", 1.5, both: true),
               way("key", "osc1.morph", -14, both: true), way("dice", "voice.pan", 60, both: true), way("macro1", "osc1.morph", 60), way("macro2", "delay.mix", 50)],
              [Notes(0, [60, 67], 1.4, 0, 0.5), Notes(1.5, [74], 0.4, 0, 0.5), Notes(2, [79], 1.8, 0.8, 0.5), Notes(4, [57, 64], 1.4, 0, 0.5), Notes(5.5, [72], 0.4, 0, 0.5),
               Notes(6, [76], 1.8, 1, 0.8), Notes(8, [53, 60, 69], 3, 0.4, 0.5)]),
    FaceSound(8, "Torn Silk", .sun, key: 60, bpm: 112,
              ["osc1.morph": 16, "osc2.level": -9, "osc2.semis": -12, "osc2.fine": 4, "filter1.cutoff": 5200, "filter1.resonance": 12, "filter1.drive": 5, "env2.attack": 0.004,
               "env2.decay": 0.7, "env2.sustain": 25, "amp.attack": 0.006, "amp.decay": 0.6, "amp.sustain": 80, "amp.release": 0.22, "lfo1.rate": 5.2, "lfo1.fade": 0.4,
               "play.glide": 0.07, "delay.mix": 22, "delay.feedback": 34, "reverb.mix": 12, "master.volume": 0],
              choices: ["osc1.shape": "Sync", "osc2.shape": "Saw", "filter1.type": "Low 12", "delay.note": "1/8 dotted", "play.notes": "One", "play.glides": "Tied notes"],
              [way("env2", "osc1.morph", 34), way("press", "osc1.morph", 48), way("slide", "filter1.cutoff", 1.5, both: true), way("lfo1", "voice.pitch", 0.3, both: true, by: "press"),
               way("macro1", "osc1.morph", 80), way("macro2", "filter1.drive", 18)],
              [Notes(0, [48], 1.4, 0.7, 0.5), Notes(1.5, [55], 0.45, 0, 0.5), Notes(2, [58], 1.4, 0.9, 0.7), Notes(3.5, [60], 0.45, 0.2, 0.5), Notes(4, [63], 0.9, 0.5, 0.5),
               Notes(5, [62], 0.45, 0, 0.5), Notes(5.5, [58], 0.45, 0, 0.5), Notes(6, [60], 2.4, 1, 0.9)]),
    FaceSound(9, "Bent Iron", .iris, key: 40, bpm: 90,
              ["osc1.morph": 10, "osc2.morph": 0, "osc2.semis": 12, "osc2.level": -14, "osc2.fine": 5, "sub.level": -10, "filter1.cutoff": 1500, "filter1.resonance": 16,
               "filter1.drive": 8, "filter1.keys": 50, "env2.attack": 0.002, "env2.decay": 0.45, "env2.sustain": 10, "amp.attack": 0.003, "amp.decay": 1.2, "amp.sustain": 55,
               "amp.release": 0.16, "lfo1.rate": 0.6, "reverb.mix": 10, "reverb.size": 12, "reverb.decay": 1.4, "master.volume": 3],
              choices: ["osc1.shape": "Fold", "osc2.shape": "Fold", "filter1.type": "Low 24", "lfo1.start": "Free"],
              [way("env2", "osc1.morph", 26, by: "strike"), way("press", "osc1.morph", 45), way("slide", "osc2.morph", 60), way("lfo1", "osc1.morph", 5, both: true),
               way("env2", "filter1.cutoff", 1.4), way("macro1", "osc1.morph", 70), way("macro2", "filter1.resonance", 40)],
              [Notes(0, [33], 0.9, 0.2, 0.5), Notes(1, [33], 0.2, 0, 0.5), Notes(1.5, [40], 0.45, 0.4, 0.5), Notes(2, [43], 1.4, 1, 0.5), Notes(3.5, [38], 0.4, 0, 0.5),
               Notes(4, [36], 0.9, 0.3, 0.9), Notes(5, [36], 0.2, 0, 0.5), Notes(5.5, [45], 0.45, 0.5, 1), Notes(6, [40], 1.9, 1, 1)]),
    FaceSound(10, "Tiny Chapel", .bone, key: 55, bpm: 76,
              ["osc1.morph": 32, "osc2.morph": 10, "osc2.semis": 12, "osc2.level": -12, "osc2.fine": 3, "noise.level": -52, "amp.attack": 0.03, "amp.decay": 0.2, "amp.sustain": 100,
               "amp.release": 0.18, "amp.strike": 10, "lfo1.rate": 5.8, "chorus.mix": 28, "chorus.voices": 2, "chorus.detune": 7, "reverb.mix": 28, "reverb.size": 26,
               "reverb.decay": 3.6, "master.volume": -13],
              choices: ["osc1.shape": "Organ", "osc2.shape": "Organ"],
              [way("slide", "osc1.morph", 60), way("press", "osc2.morph", 80), way("lfo1", "voice.level", 14, both: true, by: "press"), way("macro1", "osc1.morph", 68),
               way("macro2", "reverb.mix", 45)],
              [Notes(0, [43, 55, 62], 1.9, 0, 0.5), Notes(2, [45, 57, 60], 1.9, 0, 0.5), Notes(4, [47, 55, 62], 1.9, 0.3, 0.7), Notes(6, [48, 55, 64], 1.9, 0.6, 1),
               Notes(8, [43, 59, 62, 67], 3.6, 1, 1)]),
    FaceSound(11, "Velvet Taxi", .orchid, key: 60, bpm: 92,
              ["osc1.morph": 7, "osc2.level": -20, "osc2.semis": 12, "osc2.fine": 4, "filter1.cutoff": 3600, "amp.attack": 0.002, "amp.decay": 2.4, "amp.sustain": 12,
               "amp.release": 0.35, "env2.attack": 0.001, "env2.decay": 0.35, "env2.sustain": 0, "drive.mix": 70, "drive.amount": 10, "drive.high_cut": 6500,
               "phaser.mix": 50, "phaser.rate": 0.34, "phaser.sweep": 2.6, "phaser.at": 900, "phaser.notches": 2, "phaser.feedback": 30, "reverb.mix": 16, "reverb.size": 14,
               "reverb.decay": 1.9, "master.volume": 0],
              choices: ["osc1.shape": "Glass", "osc2.shape": "Triangle", "filter1.type": "Low 12", "drive.kind": "Tube"],
              [way("env2", "osc1.morph", 14, by: "strike"), way("press", "drive.amount", 14), way("slide", "phaser.at", 1.6, both: true), way("dice", "voice.pan", 25, both: true),
               way("macro1", "phaser.mix", -50), way("macro2", "drive.amount", 18)],
              [Notes(0, [50, 57, 60, 65], 1.4, 0, 0.5), Notes(1.5, [72], 0.4, 0, 0.5), Notes(2, [55, 59, 65], 1.9, 0.5, 0.5), Notes(4, [48, 55, 59, 64], 1.4, 0, 0.5),
               Notes(5.5, [71], 0.4, 0, 0.5), Notes(6, [45, 55, 60, 64], 2.6, 0.8, 0.9)]),
    FaceSound(12, "Furnace", .sun, key: 33, bpm: 118,
              ["osc2.level": -6, "osc2.fine": 7, "osc2.semis": 0, "sub.level": -8, "filter1.cutoff": 420, "filter1.resonance": 44, "filter1.keys": 50, "env2.attack": 0.001,
               "env2.decay": 0.24, "env2.sustain": 12, "amp.attack": 0.002, "amp.decay": 0.8, "amp.sustain": 88, "amp.release": 0.08, "play.glide": 0.05, "drive.mix": 100,
               "drive.amount": 26, "drive.high_cut": 7500, "eq.low": 3, "eq.low_at": 90, "eq.mid": -5, "eq.mid_at": 380, "eq.mid_width": 1.4, "comp.mix": 100, "comp.threshold": -22,
               "comp.ratio": 4, "comp.attack": 0.02, "comp.release": 0.09, "master.volume": -3.2],
              choices: ["filter1.type": "Low 24", "drive.kind": "Tube", "play.notes": "One", "play.glides": "Tied notes"],
              [way("env2", "filter1.cutoff", 2.4), way("strike", "filter1.cutoff", 0.9), way("press", "filter1.cutoff", 2.2), way("slide", "filter1.resonance", 40),
               way("macro1", "drive.amount", 10), way("macro2", "filter1.cutoff", 3)],
              [Notes(0, [33], 0.4, 0, 0.5), Notes(0.5, [33], 0.2, 0, 0.5), Notes(1, [33], 0.4, 0.3, 0.5), Notes(1.5, [36], 0.4, 0, 0.5), Notes(2, [33], 0.2, 0, 0.5),
               Notes(2.5, [40], 0.4, 0.5, 0.8), Notes(3, [38], 0.9, 0.9, 1), Notes(4, [33], 0.4, 0, 0.5), Notes(4.5, [33], 0.2, 0, 0.5), Notes(5, [33], 0.4, 0.3, 0.5),
               Notes(5.5, [31], 0.4, 0, 0.5), Notes(6, [29], 1.9, 1, 1)]),
    FaceSound(13, "Wire Fence", .iris, key: 45, bpm: 96,
              ["osc1.width": 38, "osc2.level": -4, "osc2.semis": 0, "osc2.fine": 4, "filter1.cutoff": 2400, "filter1.resonance": 6, "env2.decay": 0.5, "env2.sustain": 30,
               "amp.attack": 0.003, "amp.decay": 1.6, "amp.sustain": 70, "amp.release": 0.14, "drive.mix": 100, "drive.amount": 27, "drive.high_cut": 3400, "eq.low": -5,
               "eq.low_at": 130, "eq.mid": 4, "eq.mid_at": 1500, "eq.mid_width": 1.2, "delay.mix": 18, "delay.feedback": 28, "reverb.mix": 14, "reverb.size": 18,
               "reverb.decay": 1.8, "master.volume": -5.5],
              choices: ["osc1.shape": "Pulse", "osc2.shape": "Saw", "filter1.type": "Low 12", "drive.kind": "Hard", "delay.note": "1/8 dotted"],
              [way("press", "drive.amount", 9), way("press", "filter1.cutoff", 1.2), way("slide", "eq.mid_at", 1.5, both: true), way("macro1", "drive.amount", -20),
               way("macro2", "delay.mix", 50)],
              [Notes(0, [40, 47], 1.4, 0.4, 0.5), Notes(1.5, [40, 47], 0.4, 0, 0.5), Notes(2, [43, 50], 1.4, 0.8, 0.5), Notes(3.5, [45, 52], 0.4, 0, 0.5),
               Notes(4, [38, 45], 1.4, 0.4, 0.8), Notes(5.5, [38, 45], 0.4, 0, 0.5), Notes(6, [36, 43, 48], 2.6, 1, 1)]),
    FaceSound(14, "Static Bloom", .orchid, key: 57, bpm: 70,
              // (the room comes first, and the drive and the compressor work on the whole of it)
              ["osc2.level": -3, "osc2.fine": 8, "osc1.fine": -7, "filter1.cutoff": 1500, "filter1.resonance": 8, "amp.attack": 0.12, "amp.decay": 1.2, "amp.sustain": 80,
               "amp.release": 0.8, "lfo1.rate": 0.2, "chorus.mix": 35, "chorus.voices": 3, "chorus.detune": 12, "reverb.mix": 46, "reverb.size": 34, "reverb.decay": 4.5,
               "drive.mix": 85, "drive.amount": 17, "drive.high_cut": 7000, "eq.low": -4, "eq.low_at": 160, "eq.mid": -3, "eq.mid_at": 420, "comp.mix": 100, "comp.threshold": -26,
               "comp.ratio": 5, "comp.attack": 0.03, "comp.release": 0.3, "chorus.place": 1, "reverb.place": 2, "drive.place": 3, "eq.place": 4, "comp.place": 5, "phaser.place": 6,
               "delay.place": 7, "master.volume": -6],
              choices: ["osc1.shape": "Triangle", "filter1.type": "Low 12", "drive.kind": "Soft", "lfo1.shape": "Drift"],
              [way("press", "filter1.cutoff", 2), way("lfo1", "filter1.cutoff", 0.5, both: true), way("slide", "drive.amount", 10, both: true), way("strike", "filter1.cutoff", 0.7),
               way("macro1", "drive.amount", 19), way("macro2", "reverb.mix", 40)],
              [Notes(0, [45, 57, 60, 64], 3.6, 0.7, 0.5), Notes(4, [41, 57, 60, 65], 3.6, 0.9, 0.8), Notes(8, [48, 55, 60, 67], 3.6, 0.4, 0.5), Notes(12, [43, 55, 59, 62], 3.4, 1, 0.9)]),
    FaceSound(15, "Slow Comet", .sky, key: 52, bpm: 60,
              ["osc2.level": -2, "osc2.fine": 6, "osc1.fine": -6, "osc2.semis": -12, "noise.level": -27, "filter1.cutoff": 4200, "filter1.resonance": 5, "amp.attack": 0.7,
               "amp.decay": 2, "amp.sustain": 85, "amp.release": 1.8, "phaser.mix": 50, "phaser.rate": 0.07, "phaser.sweep": 4.4, "phaser.at": 900, "phaser.notches": 4,
               "phaser.feedback": 74, "delay.mix": 14, "reverb.mix": 26, "reverb.size": 40, "reverb.decay": 5.5, "master.volume": -11],
              choices: ["filter1.type": "Low 12", "delay.note": "1/4", "delay.way": "Ping-pong"],
              [way("press", "phaser.at", 1.8), way("slide", "filter1.cutoff", 2, both: true), way("strike", "voice.level", 20), way("dice", "voice.pan", 50, both: true),
               way("macro1", "phaser.mix", -50), way("macro2", "noise.level", 40)],
              [Notes(0, [40, 47, 56, 59], 4.6, 0.8, 0.5), Notes(5, [45, 52, 57, 61], 4.6, 0.3, 0.9), Notes(10, [42, 49, 57, 61], 4.6, 1, 0.5)]),
    FaceSound(16, "Hundred Kites", .sky, key: 60, bpm: 104,
              // (leaning in opens them wide: the copies move apart, and the filter with them)
              ["osc1.unison": 7, "osc1.spread": 16, "osc1.apart": 100, "osc2.unison": 5, "osc2.spread": 11, "osc2.apart": 85, "osc2.semis": 12, "osc2.level": -7,
               "sub.level": -14, "filter1.cutoff": 2600, "filter1.resonance": 6, "env2.attack": 0.002, "env2.decay": 0.5, "env2.sustain": 40, "amp.attack": 0.004,
               "amp.decay": 1.2, "amp.sustain": 82, "amp.release": 0.35, "eq.low": -3, "eq.low_at": 180, "eq.high": 2, "eq.high_at": 7000, "delay.mix": 16, "delay.feedback": 32,
               "delay.low_cut": 300, "reverb.mix": 20, "reverb.size": 26, "reverb.decay": 2.6, "comp.mix": 60, "comp.threshold": -20, "comp.ratio": 3, "master.volume": -3],
              choices: ["filter1.type": "Low 12", "delay.note": "1/8 dotted", "delay.way": "Ping-pong"],
              [way("env2", "filter1.cutoff", 1.6, by: "strike"), way("press", "osc1.spread", 26), way("press", "filter1.cutoff", 1.6), way("slide", "filter1.cutoff", 1.2, both: true),
               way("macro1", "osc1.spread", 45), way("macro2", "reverb.mix", 45)],
              [Notes(0, [50, 57, 62, 66], 1.4, 0, 0.5), Notes(1.5, [50, 57, 62, 66], 0.4, 0, 0.5), Notes(2, [55, 59, 62, 69], 1.9, 0.8, 0.5),
               Notes(4, [47, 54, 62, 66], 1.4, 0, 0.5), Notes(5.5, [47, 54, 62, 66], 0.4, 0, 0.6), Notes(6, [45, 57, 61, 64], 2.8, 1, 0.9)]),
    FaceSound(17, "Undertow", .iris, key: 33, bpm: 86,
              ["osc1.unison": 3, "osc1.spread": 7, "osc1.apart": 45, "osc1.morph": 38, "osc2.level": -10, "osc2.unison": 2, "osc2.spread": 5, "osc2.apart": 60, "osc2.semis": 12,
               "sub.level": -6, "filter1.cutoff": 520, "filter1.resonance": 22, "filter1.keys": 60, "filter1.drive": 8, "env2.attack": 0.003, "env2.decay": 0.5, "env2.sustain": 8,
               "amp.attack": 0.004, "amp.decay": 1.5, "amp.sustain": 80, "amp.release": 0.16, "lfo1.rate": 0.35, "drive.mix": 65, "drive.amount": 14, "drive.high_cut": 5200,
               "eq.low": 2, "eq.low_at": 80, "comp.mix": 80, "comp.threshold": -20, "comp.ratio": 4, "master.volume": -2],
              choices: ["osc1.shape": "Fold", "osc2.shape": "Pulse", "filter1.type": "Low 24", "drive.kind": "Tube", "lfo1.shape": "Triangle"],
              [way("env2", "filter1.cutoff", 2.1), way("strike", "filter1.cutoff", 0.8), way("press", "filter1.cutoff", 2.6), way("press", "osc1.spread", 22),
               way("lfo1", "osc1.morph", 16, both: true), way("macro1", "drive.amount", 16), way("macro2", "osc1.spread", 40)],
              [Notes(0, [33], 1.4, 0, 0.5), Notes(1.5, [33], 0.4, 0, 0.5), Notes(2, [36], 0.9, 0.5, 0.5), Notes(3, [31], 0.9, 0, 0.5), Notes(4, [29], 1.4, 0.2, 0.5),
               Notes(5.5, [29], 0.4, 0, 0.5), Notes(6, [28], 2.4, 1, 0.8)]),
    FaceSound(18, "Beehive", .sun, key: 57, bpm: 66,
              // (sixteen copies far out of tune with each other, and leaning in calls them together into one note)
              ["osc1.unison": 8, "osc1.spread": 88, "osc1.apart": 90, "osc1.morph": 30, "osc2.level": -4, "osc2.unison": 8, "osc2.spread": 64, "osc2.apart": 100, "osc2.semis": 0,
               "filter1.cutoff": 1500, "filter1.resonance": 26, "filter1.keys": 70, "amp.attack": 0.35, "amp.decay": 1.5, "amp.sustain": 88, "amp.release": 0.7, "lfo1.rate": 0.6,
               "lfo2.rate": 5.2, "lfo2.fade": 0.8, "chorus.mix": 20, "reverb.mix": 24, "reverb.size": 22, "reverb.decay": 2.8, "master.volume": 1],
              choices: ["osc1.shape": "Voice", "filter1.type": "Band", "lfo1.shape": "Drift", "lfo2.shape": "Sine"],
              [way("press", "osc1.spread", -86), way("press", "osc2.spread", -62), way("press", "filter1.cutoff", 1.2), way("lfo1", "filter1.cutoff", 0.7, both: true),
               way("slide", "osc1.morph", 60, both: true), way("lfo2", "voice.pitch", 0.14, both: true, by: "press"), way("macro1", "reverb.mix", 45)],
              [Notes(0, [57], 3.6, 1, 0.5), Notes(4, [45, 57, 64], 3.6, 1, 0.9), Notes(8, [41, 60, 65], 3.6, 0.9, 0.3), Notes(12, [40, 56, 59, 64], 3.8, 1, 0.5)]),
    FaceSound(19, "Snow Globe", .bone, key: 72, bpm: 78,
              ["osc1.unison": 4, "osc1.spread": 9, "osc1.apart": 100, "osc1.morph": 34, "osc2.level": -14, "osc2.unison": 3, "osc2.spread": 14, "osc2.apart": 100, "osc2.semis": 19,
               "filter1.cutoff": 7000, "filter1.keys": 30, "env2.attack": 0.001, "env2.decay": 0.7, "env2.sustain": 0, "amp.attack": 0.001, "amp.decay": 2.6, "amp.sustain": 0,
               "amp.release": 1.6, "delay.mix": 26, "delay.feedback": 46, "delay.low_cut": 400, "delay.high_cut": 6000, "reverb.mix": 32, "reverb.size": 30, "reverb.decay": 4.2,
               "master.volume": 3],
              choices: ["osc1.shape": "Glass", "osc2.shape": "Sine", "filter1.type": "Low 12", "delay.note": "1/8 dotted", "delay.way": "Ping-pong"],
              [way("env2", "osc1.morph", 30, by: "strike"), way("press", "osc1.spread", 30), way("dice", "voice.pan", 40, both: true), way("slide", "osc1.morph", 25, both: true),
               way("macro1", "osc1.spread", 60), way("macro2", "delay.mix", 40)],
              [Notes(0, [48, 72], 0.9, 0, 0.5), Notes(1, [67], 0.4, 0, 0.5), Notes(1.5, [76], 0.9, 0, 0.5), Notes(2.5, [74], 0.4, 0, 0.5), Notes(3, [79], 0.9, 0, 0.5),
               Notes(4, [45, 71], 0.9, 0, 0.5), Notes(5, [64], 0.4, 0, 0.5), Notes(5.5, [76], 0.9, 0, 0.5), Notes(6.5, [72], 0.4, 0, 0.5), Notes(7, [83], 1.9, 0.8, 0.5)]),
    FaceSound(20, "Lighthouse", .orchid, key: 57, bpm: 112,
              // (one LFO lets it breathe in beats, the other lets a light through in eighths; both stand where the song stands)
              ["osc1.unison": 5, "osc1.spread": 13, "osc1.apart": 90, "osc2.level": -8, "osc2.unison": 3, "osc2.spread": 8, "osc2.apart": 80, "osc2.semis": 12, "osc2.width": 32,
               "sub.level": -10, "filter1.cutoff": 900, "filter1.resonance": 30, "filter1.keys": 40, "amp.attack": 0.02, "amp.decay": 1, "amp.sustain": 90, "amp.release": 0.5,
               "delay.mix": 18, "delay.feedback": 40, "delay.low_cut": 350, "delay.high_cut": 5000, "reverb.mix": 24, "reverb.size": 28, "reverb.decay": 3,
               "master.volume": -6],
              choices: ["osc2.shape": "Pulse", "filter1.type": "Low 24", "lfo1.shape": "Saw", "lfo1.note": "1/4", "lfo1.start": "Free", "lfo2.shape": "Steps", "lfo2.note": "1/8",
                        "lfo2.start": "Free", "delay.note": "1/8 dotted", "delay.way": "Ping-pong"],
              [way("lfo1", "voice.level", 75, both: true), way("lfo2", "filter1.cutoff", 1.3, both: true), way("press", "filter1.cutoff", 2.2), way("slide", "filter1.resonance", 40),
               way("strike", "filter1.cutoff", 0.5), way("macro1", "filter1.cutoff", 2), way("macro2", "reverb.mix", 45)],
              [Notes(0, [45, 57, 60, 64], 3.9, 0.3, 0.5), Notes(4, [41, 57, 60, 65], 3.9, 0.5, 0.5), Notes(8, [48, 55, 60, 64], 3.9, 0.7, 0.6), Notes(12, [43, 55, 59, 62], 3.9, 1, 0.8)]),
    FaceSound(21, "Long Road", .sun, key: 64, bpm: 80,
              // (one breath: keys that overlap are tied, and each slides into the next)
              ["osc1.fine": -4, "osc2.fine": 5, "osc2.level": -5, "osc2.width": 36, "sub.level": -20, "filter1.cutoff": 1500, "filter1.resonance": 14, "filter1.keys": 60,
               "filter1.drive": 5, "env2.attack": 0.03, "env2.decay": 0.9, "env2.sustain": 45, "amp.attack": 0.03, "amp.decay": 0.8, "amp.sustain": 88, "amp.release": 0.3,
               "lfo1.rate": 5.3, "lfo1.fade": 0.45, "play.glide": 0.14, "delay.mix": 26, "delay.feedback": 38, "delay.low_cut": 300, "delay.high_cut": 4500, "reverb.mix": 22,
               "reverb.size": 30, "reverb.decay": 3.4, "master.volume": 0],
              choices: ["osc2.shape": "Pulse", "filter1.type": "Low 24", "delay.note": "1/8 dotted", "delay.way": "Ping-pong", "play.notes": "Tied"],
              [way("env2", "filter1.cutoff", 1.2), way("press", "filter1.cutoff", 1.9), way("lfo1", "voice.pitch", 0.4, both: true, by: "press"),
               way("slide", "osc2.level", 30, both: true), way("macro1", "filter1.cutoff", 2), way("macro2", "delay.mix", 45)],
              [Notes(0, [57], 1.6, 0.6, 0.5), Notes(1.5, [64], 1.6, 0.9, 0.5), Notes(3, [62], 0.6, 0.3, 0.5), Notes(3.5, [60], 0.6, 0.2, 0.5), Notes(4, [59], 1.1, 0.4, 0.5),
               Notes(5, [55], 1.1, 0.3, 0.5), Notes(6, [57], 2, 1, 0.8)]),
    FaceSound(22, "Quicksilver", .sky, key: 36, bpm: 128,
              // (the old silver box's trick: only keys that overlap slide, so the fingers decide which)
              ["osc2.level": -60, "filter1.cutoff": 210, "filter1.resonance": 68, "filter1.keys": 30, "filter1.drive": 9, "env2.attack": 0.001, "env2.decay": 0.22, "env2.sustain": 0,
               "amp.attack": 0.001, "amp.decay": 1.6, "amp.sustain": 30, "amp.release": 0.03, "amp.strike": 40, "play.glide": 0.09, "drive.mix": 60, "drive.amount": 16, "drive.high_cut": 9000,
               "delay.mix": 16, "delay.feedback": 36, "delay.low_cut": 500, "reverb.mix": 8, "master.volume": 3],
              choices: ["filter1.type": "Low 24", "drive.kind": "Soft", "delay.note": "1/8 dotted", "delay.way": "Ping-pong", "play.notes": "Tied", "play.glides": "Tied notes"],
              [way("env2", "filter1.cutoff", 2.6), way("strike", "filter1.cutoff", 1.4), way("press", "filter1.cutoff", 1.6), way("slide", "filter1.resonance", 25, both: true),
               way("macro1", "filter1.cutoff", 3), way("macro2", "drive.amount", 18)],
              [Notes(0, [33], 0.2, 0, 0.5), Notes(0.25, [33], 0.2, 0, 0.5), Notes(0.5, [45], 0.3, 0, 0.5), Notes(0.75, [33], 0.2, 0, 0.5), Notes(1, [36], 0.2, 0, 0.5),
               Notes(1.5, [40], 0.3, 0.3, 0.5), Notes(1.75, [43], 0.4, 0.3, 0.5), Notes(2.25, [33], 0.2, 0, 0.5), Notes(2.5, [33], 0.3, 0, 0.5), Notes(2.75, [45], 0.3, 0, 0.5),
               Notes(3, [43], 0.2, 0, 0.5), Notes(3.5, [31], 0.2, 0, 0.5), Notes(3.75, [32], 0.3, 0, 0.5), Notes(4, [33], 0.2, 0, 0.5), Notes(4.25, [33], 0.2, 0, 0.5),
               Notes(4.5, [45], 0.3, 0.3, 0.5), Notes(4.75, [48], 0.3, 0.5, 0.5), Notes(5, [40], 0.2, 0, 0.5), Notes(5.5, [36], 0.3, 0.3, 0.6), Notes(5.75, [38], 0.3, 0.5, 0.7),
               Notes(6, [40], 1.4, 1, 0.9)]),
    FaceSound(23, "Melting Clocks", .iris, key: 52, bpm: 58,
              // (many notes, and all of them slide: one chord melts into the next)
              ["osc1.unison": 3, "osc1.spread": 9, "osc1.apart": 90, "osc1.morph": 22, "osc2.level": -6, "osc2.fine": 5, "osc2.semis": 0, "sub.level": -18, "filter1.cutoff": 1300,
               "filter1.resonance": 12, "filter1.keys": 40, "amp.attack": 0.4, "amp.decay": 2, "amp.sustain": 85, "amp.release": 1.6, "lfo1.rate": 0.22, "play.glide": 1.1, "chorus.mix": 30,
               "chorus.detune": 8, "phaser.mix": 25, "phaser.rate": 0.1, "reverb.mix": 34, "reverb.size": 40, "reverb.decay": 5.5, "master.volume": -7],
              choices: ["osc1.shape": "Organ", "osc2.shape": "Triangle", "filter1.type": "Low 12", "lfo1.shape": "Drift"],
              [way("press", "filter1.cutoff", 2.2), way("lfo1", "filter1.cutoff", 0.6, both: true), way("slide", "osc1.morph", 40, both: true), way("strike", "voice.level", 20),
               way("macro1", "osc1.morph", 60), way("macro2", "reverb.mix", 45)],
              [Notes(0, [45, 52, 60, 64], 3.8, 0.6, 0.5), Notes(4, [44, 52, 59, 64], 3.8, 0.4, 0.5), Notes(8, [43, 50, 59, 62], 3.8, 0.7, 0.6), Notes(12, [42, 57, 60, 66], 3.8, 1, 0.8)]),
    FaceSound(5, "Start here", .bone, key: 55, bpm: 100, ["master.volume": 0], [],
              [Notes(0, [48], 0.9, 0, 0.5), Notes(1, [55], 0.9, 0, 0.5), Notes(2, [60], 0.9, 0, 0.5), Notes(3, [64], 1.9, 0, 0.5)])
  ]
}
