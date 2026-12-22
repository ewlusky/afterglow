// AFTERGLOW for the iPhone – the proof screen.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Not the app yet. One screen that shows the engine playing on the device: the four tracks and their sounds, a grid to
// play with fingers in the colours a Lightpad shows, a person's own sound packs (the zips in the app's folder: any of
// their sounds goes onto a track), every MIDI source connected (cable and Bluetooth) with what its own lights show (a
// Lightpad and a LUMI keyboard are driven), and what the hardware and the audio thread report.

import SwiftUI
import UIKit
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
        .onOpenURL { model.add([$0]) }             // (a zip opened with AFTERGLOW from Files or another app)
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

/// A sound a track can be given: a built-in one, or one of a pack that the engine holds. `id` is the engine's number.
struct Choice: Identifiable, Equatable {
  let id: Int
  let name: String
}

final class ProofModel: ObservableObject {
  static let tracks = 4

  @Published var status = "Starting the sound"
  @Published var sounds: [Choice] = []
  @Published var track = 0
  @Published var sound = 0
  @Published var grid: [[Pad]] = []          // rows of pads, the highest row first
  @Published var facts: [Fact] = []
  @Published var sources: [GlowMIDI.Source] = []
  @Published var packs: [GlowPack] = []
  @Published var unread: [GlowLibrary.Unread] = []
  /// The ids of the pack sounds the engine holds.
  @Published var held: Set<String> = []
  /// The id of the pack sound that is being decoded.
  @Published var loading: String?
  /// What the library last had to say: a zip that is no pack, a sound that could not be made ready.
  @Published var note = ""
  /// The room dense from its first moment (GS_ROOM_DENSE): off is the room as it was, on the one to be judged by ear.
  @Published var smoothRoom = false {
    didSet { engine?.set(GS_ROOM_DENSE, 0, smoothRoom ? 1 : 0) }
  }

  private let host = GlowHost()
  private let library = GlowLibrary()
  private var slots: GlowSlots?
  private var builtIn: [Choice] = []
  private var watching: [NSObjectProtocol] = []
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
        self.builtIn = (0..<engine.builtinCount).map { Choice(id: $0, name: engine.soundName($0)) }
        self.sounds = self.builtIn
        let slots = GlowSlots(engine: engine)
        slots.tracks = ProofModel.tracks
        slots.onChange = { [weak self] in                 // (iOS was short of memory: sounds no track plays have left)
          self?.readHeld()
          self?.note = "Memory was short: the sounds no track plays were let go"
        }
        self.slots = slots
        self.choose(track: 0)
        self.lookAtLibrary()
        let center = NotificationCenter.default
        // (zips may have come into the folder while the app was away: through the Files app, or over a cable; and
        // nobody reads the facts while it is away, so they are not gathered then)
        self.watching.append(center.addObserver(forName: UIApplication.didBecomeActiveNotification, object: nil, queue: .main) { [weak self] _ in
          self?.lookAtLibrary()
          self?.watchFacts(true)
        })
        self.watching.append(center.addObserver(forName: UIApplication.didEnterBackgroundNotification, object: nil, queue: .main) { [weak self] _ in
          self?.watchFacts(false)
        })
        let midi = GlowMIDI(engine: engine)
        midi?.tracks = ProofModel.tracks
        midi?.onChange = { [weak self] in self?.sources = self?.midi?.sources ?? [] }
        midi?.onSide = { [weak self] in
          guard let self = self else { return }
          self.choose(track: (self.track + 1) % ProofModel.tracks)     // the Lightpad's side button: the next track
        }
        self.midi = midi
        self.sources = midi?.sources ?? []
        // (in the background the sound stays awake while somebody can still play it: GlowHost)
        self.host.instrumentConnected = { [weak self] in !(self?.sources.isEmpty ?? true) }
        self.host.onChange = { [weak self] in self?.refresh() }
        self.watchFacts(true)
      }
    }
  }

  deinit {
    timer?.invalidate()
    watching.forEach { NotificationCenter.default.removeObserver($0) }
  }

  /// The facts are read four times a second while the screen can be seen.
  private func watchFacts(_ on: Bool) {
    timer?.invalidate()
    timer = on ? Timer.scheduledTimer(withTimeInterval: 0.25, repeats: true) { [weak self] _ in self?.refresh() } : nil
    if on { refresh() }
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

  // MARK: a person's own sounds

  /// The folder of zips read again.
  func lookAtLibrary() {
    library.refresh { [weak self] in self?.readLibrary() }
  }

  /// Zips from the Files app's picker, or one opened with AFTERGLOW: copied into the folder and read.
  func add(_ urls: [URL]) {
    guard !urls.isEmpty else { return }
    note = urls.count == 1 ? "Adding \(urls[0].lastPathComponent)" : "Adding \(urls.count) zips"
    library.add(urls) { [weak self] problems in
      guard let self = self else { return }
      self.note = problems.joined(separator: "\n")
      self.readLibrary()
    }
  }

  /// A zip leaves the folder, with every pack in it. What the engine holds of it plays on.
  func remove(_ pack: GlowPack) {
    do {
      try library.remove(file: pack.file)
      note = ""
    } catch {
      note = "\(pack.file): \(error.localizedDescription)"
    }
    readLibrary()
  }

  /// A sound of a pack onto the track on view: decoded if the engine does not hold it yet.
  func play(_ sound: GlowPackSound) {
    guard let slots = slots, loading == nil else { return }
    let track = self.track
    loading = sound.id
    note = ""
    slots.load(sound) { [weak self] result in
      guard let self = self, let engine = self.engine else { return }
      self.loading = nil
      switch result {
      case .failure(let error):
        self.note = "\(sound.name): \(error.localizedDescription)"
      case .success(let number):
        self.readHeld()
        engine.set(GS_SOUND, track, Float(number))
        if track == self.track {
          self.sound = number
          self.readGrid()
        }
      }
    }
  }

  private func readLibrary() {
    packs = library.packs
    unread = library.unread
  }

  /// What the slots hold, for the sound picker and the library's ticks.
  private func readHeld() {
    let all = (slots?.held ?? []).compactMap { $0 }
    held = Set(all.map { $0.id })
    sounds = builtIn + all.map { Choice(id: $0.sound, name: $0.name) }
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
      Fact(id: "Sound", value: r.asleep ? "asleep" : r.running ? "running" : "stopped"),
      Fact(id: "Output", value: r.route.isEmpty ? "none" : r.route),
      Fact(id: "Hardware", value: "\(Int(r.sampleRate)) Hz, \(r.bufferFrames) frames (" + String(format: "%.1f", r.bufferMs) + " ms)"),
      Fact(id: "Output latency", value: String(format: "%.1f ms", r.outputLatencyMs)),
      Fact(id: "Engine", value: "\(Int(engine.sampleRate)) Hz, \(engine.quantum) frames at a time"),
      Fact(id: "Longest block asked", value: "\(s.longest) frames"),
      Fact(id: "Blocks", value: "\(s.blocks)"),
      Fact(id: "Events played", value: "\(s.events)"),
      Fact(id: "Events dropped", value: "\(s.dropped)"),
      Fact(id: "Your sounds", value: "\(engine.soundBytes / 1_048_576) MB held, room for \((slots?.limit ?? 0) / 1_048_576) MB")
    ]
  }
}
