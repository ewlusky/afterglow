// AFTERGLOW for the iPhone – step 1: the proof screen.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Not the app yet. One screen that shows the engine playing on the device: the sounds, a grid to play with fingers,
// every MIDI source connected (cable and Bluetooth), and what the hardware and the audio thread report.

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

final class ProofModel: ObservableObject {
  @Published var status = "Starting the sound"
  @Published var sounds: [String] = []
  @Published var sound = 0
  @Published var grid: [[Int]] = []          // rows of notes, the highest row first
  @Published var roots: Set<Int> = []
  @Published var facts: [Fact] = []
  @Published var sources: [GlowMIDI.Source] = []

  private let host = GlowHost()
  private var midi: GlowMIDI?
  private(set) var engine: GlowEngine?
  private var timer: Timer?

  init() {
    host.start { [weak self] result in
      guard let self = self else { return }
      switch result {
      case .failure(let error):
        self.status = "No sound: \(error.localizedDescription)"
      case .success(let engine):
        self.engine = engine
        self.status = "Playing"
        self.sounds = (0..<engine.soundCount).map { engine.soundName($0) }
        self.sound = Int(engine.get(GS_SOUND, 0))
        self.readGrid()
        let midi = GlowMIDI(engine: engine)
        midi?.onChange = { [weak self] in self?.sources = self?.midi?.sources ?? [] }
        self.midi = midi
        self.sources = midi?.sources ?? []
        self.timer = Timer.scheduledTimer(withTimeInterval: 0.25, repeats: true) { [weak self] _ in self?.refresh() }
        self.refresh()
      }
    }
  }

  func choose(sound index: Int) {
    guard let engine = engine else { return }
    engine.set(GS_SOUND, 0, Float(index))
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
    engine.view(track: 0)
    let side = engine.gridSide
    var rows: [[Int]] = []
    var rootNotes: Set<Int> = []
    for row in stride(from: side - 1, through: 0, by: -1) {
      let notes = (0..<side).map { engine.gridNote(track: 0, column: $0, row: row) }
      for n in notes where engine.isRoot(note: n) { rootNotes.insert(n) }
      rows.append(notes)
    }
    grid = rows
    roots = rootNotes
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
