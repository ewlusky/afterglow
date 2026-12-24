// The synth's face - its words: a plain sentence for everything that can be turned, and who can move what.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import Foundation

/// The core's table with what a screen asks of it.
enum FaceTable {
  static let params = SynthParam.all
  private static let places = Dictionary(uniqueKeysWithValues: SynthParam.all.map { ($0.key, $0.index) })
  static func at(_ key: String) -> Int { places[key]! }

  /// What a mover moves when a parameter is dragged; nil: nothing can.
  static let target: [SynthTarget?] = params.map { p in SynthTarget.named(p.key) }
  static let targets = Dictionary(uniqueKeysWithValues: SynthTarget.all.map { ($0.key, $0) })
  static func groups(_ key: String) -> [SynthParam] { params.filter { $0.groupKey == key } }
  /// How many beats a note value ("1/8 dotted") lasts. nil: it is none.
  static func beats(_ note: String) -> Double? {
    let words = note.split(separator: " "), parts = words[0].split(separator: "/").compactMap { Double(String($0)) }
    guard parts.count == 2 else { return nil }
    return 4 * parts[0] / parts[1] * (words.count < 2 ? 1 : words[1] == "dotted" ? 1.5 : 2.0 / 3)
  }
  /// The least a drag or a step takes a setting to. An LFO's note stays a note: the button beside it lets the time go.
  static func least(_ i: Int) -> Float { params[i].key.hasPrefix("lfo") && params[i].ownKey == "note" ? 1 : params[i].range.lowerBound }

  /// The shape that is a wave of the person's own, and where the shapes of the two oscillators stand.
  static let own = "Own"
  static let shapes = [at("osc1.shape"), at("osc2.shape")]
  static let ownPlace = params[shapes[0]].choices.firstIndex(of: own)!
  static func owns(_ values: [Float], _ osc: Int) -> Bool { values[shapes[osc]] == Float(ownPlace) }
  static func oscillator(_ group: String) -> Int { group == "osc2" ? 1 : 0 }

  /// The effects as the core numbers them (synth_fx.c): where two stand at one place, the sound goes through them so.
  static let effects = ["drive", "eq", "phaser", "chorus", "delay", "reverb", "comp"]
  /// What each has beside its picture, without its sheet.
  static let first: [String: [String]] = [
    "drive": ["drive.mix", "drive.amount", "drive.kind"], "eq": ["eq.low", "eq.mid", "eq.high"], "phaser": ["phaser.mix", "phaser.rate", "phaser.sweep"],
    "chorus": ["chorus.mix", "chorus.detune", "chorus.rate"], "delay": ["delay.mix", "delay.feedback", "delay.high_cut"],
    "reverb": ["reverb.mix", "reverb.decay", "reverb.size"], "comp": ["comp.mix", "comp.attack", "comp.release"]
  ]
}

/// Something that can move the sound, in the order of the row on the screen.
struct FaceMover {
  let source: SynthSource
  let name: String
  let about: String
  /// Dragged onto something, it goes both ways from where that stands.
  let bothWays: Bool
  /// Turned by hand: a macro's parameter, or the wheel.
  let macro: Int?
  var key: String { source.key }
  var isWheel: Bool { key == "wheel" }
  var turns: Bool { isWheel || macro != nil }
  var isLFO: Bool { key.hasPrefix("lfo") }

  static let all: [FaceMover] = [
    make("strike", "Strike", "How hard a finger lands"),
    make("press", "Press", "How hard it leans on the note"),
    make("slide", "Slide", "Up and down on the key"),
    make("bend", "Bend", "Sideways", both: true),
    make("lift", "Lift", "How fast it lets go"),
    make("env2", "Envelope 2", "A curve that runs once for each note"),
    make("lfo1", "LFO 1", "Goes back and forth", both: true),
    make("lfo2", "LFO 2", "Goes back and forth", both: true),
    make("amp", "Loudness", "As loud as the note is"),
    make("macro1", "Macro 1", "Turn it, or let your host turn it"),
    make("macro2", "Macro 2", "Turn it, or let your host turn it"),
    make("macro3", "Macro 3", "Turn it, or let your host turn it"),
    make("macro4", "Macro 4", "Turn it, or let your host turn it"),
    make("key", "Key", "Low keys and high keys", both: true),
    make("dice", "Dice", "Another throw for every note", both: true),
    make("wheel", "Wheel", "The mod wheel")
  ]
  /// The last one of each kind: a little room after it.
  static let ends: Set<Int> = [4, 8, 12]
  static func of(_ source: SynthSource) -> FaceMover { all.first { $0.source == source }! }
  static func place(_ key: String) -> Int { all.firstIndex { $0.key == key }! }

  private static func make(_ key: String, _ name: String, _ about: String, both: Bool = false) -> FaceMover {
    FaceMover(source: SynthSource.named(key)!, name: name, about: about, bothWays: both,
              macro: key.hasPrefix("macro") ? FaceTable.at("macro.m" + key.suffix(1)) : nil)
  }
}

enum FaceWords {
  /// Beats a minute: whole, or to a tenth.
  static func tempo(_ t: Double) -> String {
    let s = String(format: "%.1f", t)
    return s.hasSuffix(".0") ? String(s.dropLast(2)) : s
  }
  /// "A", "A and B", "A, B and C".
  static func list(_ all: [String]) -> String { all.count < 2 ? all.first ?? "" : all.dropLast().joined(separator: ", ") + " and " + all.last! }

  /// One plain sentence for a parameter.
  static func help(_ i: Int) -> String {
    let p = FaceTable.params[i]
    if let said = whole[p.key] { return said }
    if p.groupKey.hasPrefix("osc"), let said = wave[p.ownKey] { return said }
    if p.groupKey.hasPrefix("lfo"), let said = lfo[p.ownKey] { return said }
    if p.ownKey == "place" { return "Where it stands in the row: the sound goes through it from left to right." }
    return p.groupKey == "macro" ? "Turns all that this macro moves." : ""
  }

  /// The same for one choice of it, where each has something to say.
  static func help(_ i: Int, choice c: Int) -> String {
    let p = FaceTable.params[i]
    return (p.groupKey.hasPrefix("osc") && p.ownKey == "shape" ? waves[p.choices[c]] : p.key == "drive.kind" ? bends[p.choices[c]] : p.key == "play.notes" ? notes[p.choices[c]] : nil) ?? help(i)
  }
  private static let bends = [
    "Soft": "Rounds the tops off: warm.", "Tube": "Leans to one side: warm, with an octave above.", "Hard": "Cuts the tops off: rough.",
    "Fold": "Turns the tops back down: from hollow to metal."
  ]
  private static let notes = [
    "Many": "Chords: every key sounds.", "One": "One note at a time, each struck anew. Lift it, and the one before comes back.",
    "Tied": "One note at a time, and those that overlap are one long breath."
  ]
  private static let waves = [
    "Sine": "The softest: one pure tone.", "Triangle": "Soft. Drag it sideways and it leans over.",
    "Saw": "Bright and full: strings and brass begin here.", "Pulse": "Hollow. Drag it sideways to make it thin.",
    "Sync": "A saw torn off with every turn. Drag it sideways: it screams.", "Fold": "A sine folded into itself. Drag it sideways: soft to metal.",
    "Glass": "Drag it sideways: from a flute to a struck bell.", "Organ": "Drag it sideways to pull the stops.",
    "Voice": "Drag it sideways and it sings oo, oh, ah, eh, ee.",
    "Own": "Any sound of yours becomes the wave: a wavetable, or one long note."
  ]
  private static let wave = [
    "shape": "The wave itself: from soft to buzzing.", "semis": "Higher or lower, in semitones.",
    "fine": "A hair out of tune. Two waves apart make it wide.", "width": "Pulse: how narrow, thin and nasal. Triangle: how far it leans.",
    "morph": "The way through Sync, Fold, Glass, Organ, Voice or a wave of your own.",
    "unison": "So many copies of it play at once. One is a clean line, eight are a wall.",
    "spread": "How far out of tune its copies are: from a shimmer to a swarm.", "apart": "How far its copies stand from left to right.",
    "level": "How much of it you hear."
  ]
  private static let lfo = [
    "shape": "The way it moves.", "rate": "How fast it moves.", "phase": "Where in its way it begins.",
    "fade": "How long it takes to set in.", "note": "How long once round takes, in the time of the song.",
    "start": "Begins with each note, or runs on by itself. In time, it then stands where the song stands."
  ]
  private static let whole = [
    "master.volume": "How loud the whole synth is.", "master.balance": "The whole synth, left or right.",
    "play.voices": "How many notes may sound at once.", "play.notes": "Chords, or one note at a time.",
    "play.glide": "How long a note slides from the one before it.", "play.glides": "Every note slides, or only one struck while another is held.",
    "play.bend_note": "How far a finger bends its own note at the end of its way.",
    "play.bend_all": "How far the bend wheel takes all notes.", "play.strike_curve": "How a hard strike turns into a loud one.",
    "amp.strike": "How much louder a hard strike is.", "amp.attack": "How long a note takes to get loud.",
    "amp.decay": "How long it takes to settle.", "amp.sustain": "Where it settles while you hold it.",
    "amp.release": "How long it fades when you let go.",
    "sub.level": "A deep tone an octave below.", "noise.level": "Breath and hiss.",
    "filter1.type": "What the filter lets through.", "filter1.cutoff": "Lower is darker, higher is brighter.",
    "filter1.resonance": "How much it sings at the cutoff.", "filter1.drive": "Pushes the filter until it growls.",
    "filter1.keys": "High notes open the filter further.",
    "env2.attack": "How long it takes to rise.", "env2.decay": "How long it takes to settle.",
    "env2.sustain": "Where it settles while you hold.", "env2.release": "How long it falls when you let go.",
    "drive.mix": "How much of the sound goes through it.", "drive.kind": "How it bends what is too loud for it.",
    "drive.amount": "How hard it is pushed. The sound stays about as loud.", "drive.high_cut": "Takes the edge off again.",
    "eq.low": "The deep end, up or down.", "eq.low_at": "How far up the deep end goes.",
    "eq.mid": "The middle, up or down.", "eq.mid_at": "Where the middle lies: low is body, high is bite.",
    "eq.mid_width": "How much around it goes with it, in octaves.", "eq.high": "The bright end, up or down.", "eq.high_at": "Where the bright end begins.",
    "phaser.mix": "How deep its notches cut. In the middle they are deepest.", "phaser.rate": "How fast they wander.",
    "phaser.sweep": "How far they wander, in octaves.", "phaser.at": "What they wander about.", "phaser.notches": "How many there are.",
    "phaser.feedback": "Sharpens them until they sing. Below 0 they sing elsewhere.",
    "comp.mix": "How much of the held sound you hear, beside the free one.", "comp.threshold": "What is louder than this is held down.",
    "comp.ratio": "How firmly. At 4:1, four decibels more become one.", "comp.attack": "How much of a strike gets past before it holds.",
    "comp.release": "How long it takes to let go.",
    "chorus.mix": "Makes one note sound like several.", "chorus.rate": "How fast the copies drift.",
    "chorus.detune": "How far out of tune they go.", "chorus.voices": "How many copies on each side.",
    "chorus.low_cut": "Keeps the deep tones still.",
    "delay.mix": "How loud the echoes are.", "delay.note": "How far apart the echoes are, in the time of the song.",
    "delay.time": "How far apart they are when they run free.", "delay.feedback": "How many echoes come. At 100 they never end.",
    "delay.way": "Straight, or from ear to ear.", "delay.low_cut": "Each echo loses some of its lows.",
    "delay.high_cut": "Each echo gets darker.",
    "reverb.mix": "How much room you hear.", "reverb.decay": "How long the room rings.",
    "reverb.size": "How large the room is, in metres.", "reverb.before": "A breath of silence before the room answers.",
    "reverb.damp": "Lower: heavy curtains. Higher: bare stone.", "reverb.low_cut": "Keeps the room from booming.",
    "reverb.motion": "The room drifts, so that nothing in it rings."
  ]

  // a wave of one's own
  /// A name that leaves a sentence its room.
  static func short(_ name: String) -> String { name.count > 16 ? name.prefix(15).trimmingCharacters(in: .whitespaces) + "…" : name }
  static func own(_ w: SynthWave) -> String { "This one is \(short(w.name)). " + (w.forms > 1 ? "Drag it sideways to go through it." : "It has one form.") }
  /// What came of a file: whoever knows its note can hear from this whether it was found.
  static func found(_ f: SynthWave.Found) -> String {
    let many = f.wave.forms == 1 ? "one form" : "\(f.wave.forms) forms", drag = f.wave.forms > 1 ? " Drag it sideways to go through them." : ""
    let name = short(f.wave.name)
    return (f.note.map { "\(name): its note is \(note($0)), followed through \(many)." } ?? "\(name): \(many).") + drag
  }
  static func unfit(_ why: SynthWave.Unfit, _ file: String) -> String {
    let name = short(file)
    switch why {
    case .noFile: return "“\(name)” can’t be read here."
    case .silent: return "“\(name)” is silent."
    case .noNote: return "No note in “\(name)”. One long note works best."
    case .noMemory: return "No memory is left for “\(name)”."
    }
  }
  static func note(_ hz: Double) -> String {
    let n = Int((12 * log2(hz / 440)).rounded())
    return ["A", "B flat", "B", "C", "C sharp", "D", "E flat", "E", "F", "F sharp", "G", "A flat"][((n % 12) + 12) % 12]
  }

  /// One sentence for an effect.
  static let effects = [
    "drive": "The drive bends the sound until it growls.", "eq": "The equalizer turns lows, middle and highs up or down.",
    "phaser": "The phaser sends hollow places through the sound.", "chorus": "The chorus makes one note sound like several.",
    "delay": "The delay sends echoes after it.", "reverb": "The reverb puts it into a room.",
    "comp": "The compressor holds down what is loud, and lifts what is quiet."
  ]
  static func the(_ effect: String) -> String { "the \(FaceTable.groups(effect)[0].group.lowercased())" }
  /// Where one stands in the row: "The drive comes after the phaser, before the chorus."
  static func stands(_ effect: String, in row: [String]) -> String {
    let i = row.firstIndex(of: effect)!, name = the(effect), it = name.prefix(1).uppercased() + name.dropFirst()
    if i == 0 { return "\(it) comes first, before \(the(row[1]))." }
    return i == row.count - 1 ? "\(it) comes last, after \(the(row[i - 1]))." : "\(it) comes after \(the(row[i - 1])), before \(the(row[i + 1]))."
  }

  /// A parameter's name where no heading stands over it: "Oscillator 2, level".
  static func full(_ i: Int) -> String {
    let p = FaceTable.params[i]
    return ["master", "play", "amp", "filter1", "macro"].contains(p.groupKey) ? p.name : "\(p.group), \(p.name.lowercased())"
  }

  private static let whose = [
    "voice": "the note’s", "osc1": "the first wave’s", "osc2": "the second wave’s", "sub": "the sub’s", "noise": "the noise’s",
    "filter1": "the filter’s", "lfo1": "LFO 1’s", "lfo2": "LFO 2’s", "drive": "the drive’s", "eq": "the equalizer’s", "phaser": "the phaser’s", "chorus": "the chorus’s", "delay": "the delay’s",
    "reverb": "the reverb’s"
  ]
  /// What a mover moves, in the middle of a sentence: "the filter’s cutoff".
  static func what(_ t: SynthTarget) -> String {
    if let said = odd[t.key] { return said.what }
    let group = String(t.key[..<(t.key.firstIndex(of: ".") ?? t.key.endIndex)])
    return "\(whose[group] ?? "the") \(t.name.lowercased())"
  }
  /// Those whose own name says it only beside a number: "Middle at 1.0 kHz".
  private static let odd = ["eq.mid_at": (what: "where the equalizer’s middle lies", short: "Equalizer middle"),
                            "phaser.at": (what: "what the phaser wanders about", short: "Phaser place")]
  /// The same in a list: "Filter cutoff".
  static func short(_ t: SynthTarget) -> String {
    if let said = odd[t.key] { return said.short }
    switch t.group {
    case "Voice": return t.name
    case let g: return "\(g.replacingOccurrences(of: "Oscillator ", with: "Osc ").replacingOccurrences(of: "Filter 1", with: "Filter")) \(t.name.lowercased())"
    }
  }
  static func short(_ m: FaceMover) -> String { m.name.replacingOccurrences(of: "Envelope", with: "Env") }
}

/// The five parts of the sound, from left to right as it is made.
enum FaceStage: Int, CaseIterable {
  case sound, waves, filter, note, effects
  var tab: String { ["Sound", "Waves", "Filter", "Note", "Effects"][rawValue] }
  var title: String { ["The sound", "Waves", "Filter", "Each note", "Effects"][rawValue] }
  /// What its "More" opens.
  var sheet: FaceSheet? { [nil, .waves, .filter, .note, .effects][rawValue] }
}

/// Everything a part has, with its numbers.
struct FaceSheet: Equatable {
  let title: String
  let groups: [String]

  static let waves = FaceSheet(title: "Waves", groups: ["osc1", "osc2", "sub", "noise"])
  static let filter = FaceSheet(title: "Filter", groups: ["filter1"])
  static let note = FaceSheet(title: "Each note", groups: ["amp", "master", "play"])
  static let effects = FaceSheet(title: "Effects", groups: FaceTable.effects)
  static func one(_ group: String) -> FaceSheet { FaceSheet(title: FaceTable.groups(group)[0].group, groups: [group]) }

  /// The picture that a sheet of one part has beside it.
  var picture: FacePicture? { groups.count == 1 ? FacePicture(rawValue: groups[0]) : nil }
}

/// A picture that can be dragged. Its name is its group's; the small ones, a wave's copies, are named after the wave.
enum FacePicture: String, CaseIterable {
  case osc1, osc2, filter1, amp, env2, drive, eq, phaser, chorus, delay, reverb, comp
  case copies1, copies2

  static func copies(_ group: String) -> FacePicture { group == "osc1" ? .copies1 : .copies2 }
  var group: String { self == .copies1 ? "osc1" : self == .copies2 ? "osc2" : rawValue }
  /// A finger on it goes one way at a time.
  var small: Bool { self == .copies1 || self == .copies2 }
}
