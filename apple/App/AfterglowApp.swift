// AFTERGLOW for the iPhone – the proof screen.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Not the app yet. One screen that shows the engine playing on the device: the four tracks and their sounds, a grid to
// play with fingers in the colours a Lightpad shows, every MIDI source connected (cable and Bluetooth) with what its
// own lights show (a Lightpad and a LUMI keyboard are driven), and what the hardware and the audio thread report.

import SwiftUI
import GlowKit
import GlowCore

@main
struct AfterglowApp: App {
  @StateObject private var model = ProofModel()

  var body: some Scene {
    WindowGroup {
      ProofView()
        .environmentObject(model)
        .preferredColorScheme(.dark)
    }
  }
}

struct Fact: Identifiable {
  let id: String
  let value: String
}

/// A pad of the grid on the screen: the note it plays and its colour (0xRRGGBB).
struct Pad: Equatable {
  let note: Int
  let fill: UInt32
}

final class ProofModel: ObservableObject {
  static let tracks = 4

  @Published var status = "Starting the sound"
  @Published var sounds: [String] = []
  @Published var track = 0
  @Published var sound = 0
  @Published var grid: [[Pad]] = []          // rows of pads, the highest row first
  @Published var facts: [Fact] = []
  @Published var sources: [GlowMIDI.Source] = []

  private let host = GlowHost()
  private var midi: GlowMIDI?
  private(set) var engine: GlowEngine?
  private var timer: Timer?

  init() {
    // (the tests run inside the app: there it starts nothing, they make their own engines and their own MIDI)
    if ProcessInfo.processInfo.environment["XCTestConfigurationFilePath"] != nil {
      status = "Under test"
      return
    }
    host.start { [weak self] result in
      guard let self = self else { return }
      switch result {
      case .failure(let error):
        self.status = "No sound: \(error.localizedDescription)"
      case .success(let engine):
        self.engine = engine
        self.status = "Playing"
        self.sounds = (0..<engine.soundCount).map { engine.soundName($0) }
        self.choose(track: 0)
        let midi = GlowMIDI(engine: engine)
        midi?.tracks = ProofModel.tracks
        midi?.onChange = { [weak self] in self?.sources = self?.midi?.sources ?? [] }
        midi?.onSide = { [weak self] in
          guard let self = self else { return }
          self.choose(track: (self.track + 1) % ProofModel.tracks)     // the Lightpad's side button: the next track
        }
        self.midi = midi
        self.sources = midi?.sources ?? []
        self.timer = Timer.scheduledTimer(withTimeInterval: 0.25, repeats: true) { [weak self] _ in self?.refresh() }
        self.refresh()
      }
    }
  }

  func choose(track index: Int) {
    guard let engine = engine else { return }
    engine.select(track: index)
    track = index
    sound = Int(engine.get(GS_SOUND, index))
    readGrid()
  }

  func choose(sound index: Int) {
    guard let engine = engine else { return }
    engine.set(GS_SOUND, track, Float(index))
    sound = index
    readGrid()
  }

  func rescan() {
    midi?.rescan()
    sources = midi?.sources ?? []
  }

  func note(on: Bool, note: Int, finger: Int) {
    engine?.midi(.screen, pad: true, (on ? 0x90 : 0x80) | (finger & 15), note, on ? 100 : 0)
  }

  private func readGrid() {
    guard let engine = engine else { return }
    let g = engine.grid()
    var rows: [[Pad]] = []
    for row in stride(from: g.side - 1, through: 0, by: -1) {
      rows.append((0..<g.side).map { Pad(note: engine.gridNote(track: track, column: $0, row: row), fill: g.fills[row * g.side + $0]) })
    }
    grid = rows
  }

  private func refresh() {
    guard let engine = engine else { return }
    engine.pump()
    let r = host.report
    let s = engine.stats
    facts = [
      Fact(id: "Sound", value: r.running ? "running" : "stopped"),
      Fact(id: "Output", value: r.route.isEmpty ? "none" : r.route),
      Fact(id: "Hardware", value: "\(Int(r.sampleRate)) Hz, \(r.bufferFrames) frames (" + String(format: "%.1f", r.bufferMs) + " ms)"),
      Fact(id: "Output latency", value: String(format: "%.1f ms", r.outputLatencyMs)),
      Fact(id: "Engine", value: "\(Int(engine.sampleRate)) Hz, \(engine.quantum) frames at a time"),
      Fact(id: "Longest block asked", value: "\(s.longest) frames"),
      Fact(id: "Blocks", value: "\(s.blocks)"),
      Fact(id: "Events played", value: "\(s.events)"),
      Fact(id: "Events dropped", value: "\(s.dropped)")
    ]
  }
}
