// The synth's face - six sounds of ours to begin with, each with its colour and a phrase that shows it; and a person's own.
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
    patch = p
    ink = like?.ink ?? FaceSound.ink(of: p.name)
    key = like?.key ?? 60
    bpm = p.tempo ?? like?.bpm ?? 120
    phrase = (like ?? FaceSound.all.last!).phrase
  }

  private typealias Way = (from: String, to: String, depth: Float, both: Bool, by: String?)
  private static func way(_ from: String, _ to: String, _ depth: Float, both: Bool = false, by: String? = nil) -> Way { (from, to, depth, both, by) }

  private init(_ name: String, _ ink: Ink, key: Int, bpm: Double, _ set: [String: Float], choices: [String: String] = [:], _ ways: [Way], _ phrase: [Notes]) {
    var p = SynthPatch(name: name)
    for (k, v) in set { p.values[FaceTable.at(k)] = FaceTable.params[FaceTable.at(k)].fit(v) }
    for (k, v) in choices { p.values[FaceTable.at(k)] = Float(FaceTable.params[FaceTable.at(k)].choices.firstIndex(of: v)!) }
    for (i, w) in ways.enumerated() {
      p.routes[i] = SynthRoute(SynthSource.named(w.from)!, bothWays: w.both, by: w.by.flatMap(SynthSource.named), to: SynthTarget.named(w.to)!, depth: w.depth)
    }
    patch = p
    self.ink = ink
    self.key = key
    self.bpm = bpm
    self.phrase = phrase
  }

  static let all: [FaceSound] = [
    FaceSound("Slow Weather", .orchid, key: 48, bpm: 72,
              ["osc2.level": 0, "osc2.fine": 9, "osc1.fine": -6, "sub.level": -14, "noise.level": -34, "filter1.cutoff": 620, "filter1.resonance": 18,
               "amp.attack": 0.5, "amp.decay": 2, "amp.sustain": 78, "amp.release": 2.2, "lfo1.rate": 0.35, "chorus.mix": 45, "chorus.voices": 4,
               "chorus.detune": 11, "reverb.mix": 34, "reverb.size": 42, "reverb.decay": 6.5, "master.volume": -9],
              choices: ["filter1.type": "Low 24", "lfo1.shape": "Drift"],
              [way("press", "filter1.cutoff", 2.6), way("lfo1", "filter1.cutoff", 0.7, both: true), way("slide", "osc2.pitch", 0.12),
               way("strike", "filter1.cutoff", 0.8), way("macro1", "reverb.mix", 40), way("macro2", "osc2.pitch", 12)],
              [Notes(0, [45, 52, 60, 64], 3.6, 0.8, 0.5), Notes(4, [41, 53, 57, 60], 3.6, 0.3, 0.8), Notes(8, [48, 55, 59, 64], 3.6, 1, 0.5),
               Notes(12, [43, 50, 59, 62], 3.4, 0.1, 0.5)]),
    FaceSound("Copper Bass", .sun, key: 36, bpm: 104,
              ["osc1.width": 32, "osc2.level": -5, "osc2.semis": 0, "osc2.fine": 5, "sub.level": -6, "filter1.cutoff": 180, "filter1.resonance": 34,
               "filter1.drive": 11, "filter1.keys": 40, "env2.decay": 0.32, "env2.sustain": 8, "amp.attack": 0.002, "amp.decay": 0.8, "amp.sustain": 62,
               "amp.release": 0.12, "delay.mix": 0, "master.volume": 0],
              choices: ["osc1.shape": "Pulse", "filter1.type": "Low 24"],
              [way("env2", "filter1.cutoff", 2.9), way("strike", "filter1.cutoff", 1.1), way("press", "filter1.cutoff", 1.8), way("slide", "osc1.width", 30),
               way("macro1", "filter1.drive", 16), way("macro2", "filter1.resonance", 45)],
              [Notes(0, [36], 0.7, 0, 0.5), Notes(0.75, [36], 0.2, 0, 0.5), Notes(1.5, [39], 0.45, 0.5, 0.5), Notes(2, [43], 0.9, 0.9, 0.8),
               Notes(3, [41], 0.4, 0, 0.5), Notes(3.5, [34], 0.4, 0.3, 0.5), Notes(4, [36], 0.7, 0, 0.5), Notes(4.75, [48], 0.2, 0, 0.5),
               Notes(5.5, [46], 0.45, 0.5, 0.5), Notes(6, [43], 1.6, 1, 1)]),
    FaceSound("Paper Lanterns", .sky, key: 60, bpm: 96,
              ["osc2.level": -9, "osc2.semis": 19, "osc2.fine": 0, "noise.level": -38, "filter1.cutoff": 2600, "filter1.resonance": 8, "env2.decay": 0.18,
               "env2.sustain": 0, "amp.attack": 0.002, "amp.decay": 1.3, "amp.sustain": 0, "amp.release": 0.9, "delay.mix": 34, "delay.feedback": 46,
               "reverb.mix": 22, "reverb.size": 24, "reverb.decay": 3.2, "master.volume": 0],
              choices: ["osc1.shape": "Triangle", "osc2.shape": "Sine", "filter1.type": "Low 12", "delay.note": "1/8 dotted", "delay.way": "Ping-pong"],
              [way("env2", "osc2.level", 45), way("strike", "osc2.level", 30), way("press", "delay.mix", 45), way("dice", "voice.pan", 55, both: true),
               way("slide", "filter1.cutoff", 1.8, both: true), way("macro1", "delay.feedback", 45), way("macro2", "reverb.mix", 50)],
              [Notes(0, [64], 0.3, 0, 0.5), Notes(0.5, [71], 0.3, 0, 0.5), Notes(1, [67], 0.3, 0, 0.5), Notes(1.5, [76], 0.8, 0.8, 0.9),
               Notes(2.5, [74], 0.3, 0, 0.5), Notes(3, [67], 0.3, 0, 0.5), Notes(4, [62], 0.3, 0, 0.5), Notes(4.5, [69], 0.3, 0, 0.5),
               Notes(5, [66], 0.3, 0, 0.5), Notes(5.5, [74], 1.6, 1, 0.5)]),
    FaceSound("Night Tram", .iris, key: 55, bpm: 120,
              ["osc1.width": 50, "osc2.level": -4, "osc2.semis": 7, "osc2.fine": 3, "filter1.cutoff": 900, "filter1.resonance": 30, "filter1.drive": 6,
               "lfo1.rate": 4, "lfo2.rate": 0.3, "amp.attack": 0.01, "amp.decay": 0.5, "amp.sustain": 80, "amp.release": 0.4, "chorus.mix": 30,
               "delay.mix": 20, "reverb.mix": 14, "master.volume": -5],
              choices: ["osc1.shape": "Pulse", "osc2.shape": "Saw", "filter1.type": "Band", "lfo1.shape": "Steps", "lfo1.start": "Free", "delay.note": "1/8 triplet"],
              [way("lfo1", "filter1.cutoff", 1.6, both: true), way("lfo2", "osc1.width", 35, both: true), way("press", "filter1.resonance", 45),
               way("slide", "lfo1.rate", 2, both: true), way("macro1", "filter1.cutoff", 2), way("macro2", "chorus.mix", 60)],
              [Notes(0, [43, 58, 62], 3.7, 0.9, 0.5), Notes(4, [46, 58, 65], 3.7, 0.4, 0.9), Notes(8, [41, 57, 60], 3.7, 1, 0.2),
               Notes(12, [48, 60, 63], 3.4, 0.2, 0.5)]),
    FaceSound("Tin Whistler", .sun, key: 67, bpm: 88,
              ["osc2.level": -14, "osc2.semis": 12, "noise.level": -24, "filter1.cutoff": 3200, "filter1.keys": 60, "amp.attack": 0.05, "amp.decay": 0.4,
               "amp.sustain": 85, "amp.release": 0.25, "lfo1.rate": 5.4, "lfo1.fade": 0.5, "reverb.mix": 26, "reverb.size": 14, "reverb.decay": 1.8,
               "master.volume": -3],
              choices: ["osc1.shape": "Sine", "osc2.shape": "Triangle", "filter1.type": "Low 12"],
              [way("lfo1", "voice.pitch", 0.35, both: true, by: "press"), way("press", "osc2.level", 35), way("slide", "noise.level", 12),
               way("env2", "voice.pitch", -0.8), way("macro1", "noise.level", 20)],
              [Notes(0, [67], 1.4, 0.8, 0.5), Notes(1.5, [69], 0.45, 0, 0.5), Notes(2, [71], 1.9, 1, 0.8), Notes(4, [74], 0.9, 0.3, 0.5),
               Notes(5, [71], 0.9, 0, 0.5), Notes(6, [67], 2.6, 0.9, 0.5)]),
    FaceSound("Start here", .bone, key: 55, bpm: 100, ["master.volume": 0], [],
              [Notes(0, [48], 0.9, 0, 0.5), Notes(1, [55], 0.9, 0, 0.5), Notes(2, [60], 0.9, 0, 0.5), Notes(3, [64], 1.9, 0, 0.5)])
  ]
}
