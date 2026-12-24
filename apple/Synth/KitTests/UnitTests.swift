// SynthKit's tests - the Audio Unit as a host holds it: its parameters, its sound, what a project keeps.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import XCTest
import AVFoundation
import CoreMIDI
import SynthCore
@testable import SynthKit

/// A unit with its render resources, its render block and room for the sound.
private final class Rig {
  static let cap = 4096
  let unit: SynthAudioUnit
  private let render: AURenderBlock
  private let list = AudioBufferList.allocate(maximumBuffers: 2)
  private(set) var position = 0
  /// The host's, which the unit asks for: beats a minute, the song's beat at the next sound, and whether it runs (1).
  let host: UnsafeMutablePointer<Double>
  let l = UnsafeMutablePointer<Float>.allocate(capacity: Rig.cap)
  let r = UnsafeMutablePointer<Float>.allocate(capacity: Rig.cap)

  /// `change`: what this host does otherwise than others, before anything sounds.
  init(_ unit: SynthAudioUnit, _ change: () -> Void = {}) throws {
    self.unit = unit
    let says = UnsafeMutablePointer<Double>.allocate(capacity: 3)
    for (i, v) in [120.0, 0, 0].enumerated() { (says + i).initialize(to: v) }
    host = says
    unit.musicalContextBlock = { bpm, _, _, beat, _, _ in
      bpm?.pointee = says[0]
      beat?.pointee = says[1]
      return true
    }
    unit.transportStateBlock = { flags, _, _, _ in
      flags?.pointee = says[2] == 1 ? .moving : []
      return true
    }
    change()
    try unit.allocateRenderResources()
    render = unit.renderBlock
  }

  convenience init() throws { try self.init(SynthAudioUnit(componentDescription: SynthAudioUnit.component, options: [])) }

  deinit {
    unit.deallocateRenderResources()
    free(list.unsafeMutablePointer)
    host.deallocate()
    l.deallocate()
    r.deallocate()
  }

  /// The next frames of sound into l and r.
  func make(_ frames: Int) -> OSStatus {
    var stamp = AudioTimeStamp()
    stamp.mSampleTime = Float64(position)
    stamp.mFlags = .sampleTimeValid
    var flags = AudioUnitRenderActionFlags()
    list.count = 2
    list[0] = AudioBuffer(mNumberChannels: 1, mDataByteSize: UInt32(frames * 4), mData: UnsafeMutableRawPointer(l))
    list[1] = AudioBuffer(mNumberChannels: 1, mDataByteSize: UInt32(frames * 4), mData: UnsafeMutableRawPointer(r))
    let status = render(&flags, &stamp, AUAudioFrameCount(frames), 0, list.unsafeMutablePointer, nil)
    position += frames
    if host[2] == 1 { host[1] += Double(frames) * host[0] / (60 * unit.engine.sampleRate) }
    return status
  }

  /// The loudest sample of the next frames, and that they were made.
  func loudest(_ frames: Int) -> Float {
    XCTAssertEqual(make(frames), noErr)
    return (0..<frames).reduce(Float(0)) { max($0, abs(l[$1]), abs(r[$1])) }
  }

  /// A MIDI message into the unit's own list, `offset` frames into the next sound.
  func midi(_ bytes: [UInt8], in offset: Int = 0) {
    unit.scheduleMIDIEventBlock?(AUEventSampleTime(position + offset), 0, bytes.count, bytes)
  }
}

final class UnitTests: XCTestCase {
  func testAHostSeesTheTable() throws {
    let unit = try SynthAudioUnit(componentDescription: SynthAudioUnit.component, options: [])
    let tree = try XCTUnwrap(unit.parameterTree)
    XCTAssertEqual(tree.allParameters.count, SynthParam.all.count)
    for p in SynthParam.all {
      let found = try XCTUnwrap(tree.parameter(withAddress: AUParameterAddress(p.id)), p.key)
      XCTAssertEqual(found.keyPath, p.key, "the name a host's project keeps")
      XCTAssertEqual(found.displayName, p.fullName)
      XCTAssertEqual(found.minValue...found.maxValue, p.range, p.key)
      XCTAssertEqual(found.value, p.start, p.key)
      XCTAssertEqual(found.valueStrings ?? [], p.choices, p.key)
      XCTAssertEqual(found.string(fromValue: nil), p.text(p.start), p.key)
      // a value set by the host is the engine's, and the engine's own is what the host reads
      for knob in [Float(0), 0.3, 1] {
        found.value = p.turn(knob)
        XCTAssertEqual(unit.engine.value(p.id), p.turn(knob), p.key)
      }
      found.value = p.start
      XCTAssertEqual(unit.engine.value(p.id), p.start, p.key)
    }
    XCTAssertTrue(unit.supportsMPE)
  }

  /// A controller that is plugged in sends its bend range (RPN 0). It is heard at once; the host's tree, which keeps its
  /// values itself, learns of it when the unit catches up, and so do a screen and a project.
  func testAHostLearnsOfAControllersBendRange() throws {
    let rig = try Rig()
    let tree = try XCTUnwrap(rig.unit.parameterTree)
    let finger = try XCTUnwrap(SynthParam.named("play.bend_note")), all = try XCTUnwrap(SynthParam.named("play.bend_all"))
    func shown(_ p: SynthParam) -> Float? { tree.parameter(withAddress: AUParameterAddress(p.id))?.value }
    func send(_ range: UInt8, channel: UInt8) {
      for (number, value) in [(101, 0), (100, 0), (6, range)] as [(UInt8, UInt8)] { rig.midi([0xB0 | channel, number, value]) }
      XCTAssertEqual(rig.make(64), noErr)
    }
    send(24, channel: 1)
    XCTAssertEqual(rig.unit.engine.value(finger.id), 24)
    rig.unit.catchUp()
    XCTAssertEqual(shown(finger), 24)
    XCTAssertEqual(shown(all), all.start)
    XCTAssertEqual(rig.unit.engine.value(finger.id), 24, "what the host is told does not come back as another value")

    send(12, channel: 0)
    let state = try XCTUnwrap(rig.unit.fullState)
    XCTAssertEqual(shown(all), 12, "a project is saved with what is played")
    let again = try SynthAudioUnit(componentDescription: SynthAudioUnit.component, options: [])
    again.fullState = state
    XCTAssertEqual(again.engine.value(finger.id), 24)
    XCTAssertEqual(again.engine.value(all.id), 12)

    // (a screen that opens later shows it, and one that is open learns of it)
    let screen = SynthModel(unit: rig.unit)
    XCTAssertEqual(screen.values[finger.index], 24)
    send(36, channel: 1)
    wait(for: [expectation(for: NSPredicate { _, _ in screen.values[finger.index] == 36 }, evaluatedWith: nil)], timeout: 30)
  }

  /// The core's own script (apple/Core/synth/test/golden.txt says how it reads) through the unit's render block: the
  /// sound in blocks of any length, notes and automation in the host's own list. It plays to the last bit as on the
  /// bench, so every event was heard, on its own frame.
  func testTheCoresScriptThroughARenderBlock() throws {
    let file = try XCTUnwrap(Bundle(for: UnitTests.self).url(forResource: "golden", withExtension: "txt"))
    let lines = try String(contentsOf: file, encoding: .utf8).split(separator: "\n")
    for (blocks, seed) in [(1...4096, UInt32(0)), (1...700, 11), (32...32, 0)] {
      let rig = try Rig()
      let automate = rig.unit.scheduleParameterBlock
      var sum: UInt64 = 14_695_981_039_346_656_037
      var random = seed
      var waiting: [(at: Int, give: (AUEventSampleTime) -> Void)] = []
      var checks = 0
      for line in lines {
        let f = line.split(separator: " ").map(String.init)
        switch f[0] {
        case "p": rig.unit.engine.set(UInt32(f[1])!, Float(f[2])!)
        case "t": rig.host[0] = Double(Float(f[1])!)
        case "s": (rig.host[1], rig.host[2]) = (Double(f[1])!, Double(f[2])!)
        case "w":
          let route = SynthSource.named(f[2]).map {
            SynthRoute($0, bothWays: f[3] == "2", by: SynthSource.named(f[4]), byBothWays: f[5] == "2", to: SynthTarget.named(f[6])!, depth: Float(f[7])!)
          }
          rig.unit.set(route, at: Int(f[1])!)
        case "m":
          let status = UInt8(f[2], radix: 16)!, two = status & 0xF0 == 0xC0 || status & 0xF0 == 0xD0
          let bytes = [status, UInt8(f[3], radix: 16)!] + (two ? [] : [UInt8(f[4], radix: 16)!])
          waiting.append((Int(f[1])!, { rig.unit.scheduleMIDIEventBlock?($0, 0, bytes.count, bytes) }))
        case "a": waiting.append((Int(f[1])!, { automate($0, UInt32(f[4])!, AUParameterAddress(f[2])!, Float(f[3])!) }))
        case "r":
          let start = rig.position, frames = Int(f[1])!
          while rig.position < start + frames {
            random = random &* 1_664_525 &+ 1_013_904_223
            let wanted = seed == 0 ? blocks.upperBound : blocks.lowerBound + Int(random >> 8) % blocks.count
            let n = min(wanted, start + frames - rig.position)
            while let next = waiting.first, start + next.at < rig.position + n {
              next.give(AUEventSampleTime(start + next.at))
              waiting.removeFirst()
            }
            XCTAssertEqual(rig.make(n), noErr)
            for i in 0..<n {
              sum = (sum ^ UInt64(rig.l[i].bitPattern)) &* 1_099_511_628_211
              sum = (sum ^ UInt64(rig.r[i].bitPattern)) &* 1_099_511_628_211
            }
          }
          XCTAssertTrue(waiting.isEmpty)
        case "h":
          checks += 1
          XCTAssertEqual(String(format: "%016llx", sum), f[1], "checkpoint \(checks), blocks of \(blocks)")
        default: break
        }
      }
      XCTAssertGreaterThan(checks, 3)
    }
  }

  /// A project is saved, and opened again in a host that runs at another rate, which it may say before or after.
  func testAProjectComesBack() throws {
    let first = try SynthAudioUnit(componentDescription: SynthAudioUnit.component, options: [])
    var patch = SynthPatch(name: "Halfway", values: SynthParam.all.map { $0.turn(0.5) })
    patch.routes[4] = try route("lfo1", bothWays: true, by: "press", to: "voice.pitch", depth: 0.5)
    first.patch = patch
    for p in SynthParam.all { XCTAssertEqual(first.parameterTree?.parameter(withAddress: AUParameterAddress(p.id))?.value, patch.values[p.index], p.key) }
    // (a host writes it into a file of its own)
    let file = try PropertyListSerialization.data(fromPropertyList: try XCTUnwrap(first.fullState), format: .binary, options: 0)
    let state = try XCTUnwrap(try PropertyListSerialization.propertyList(from: file, format: nil) as? [String: Any])

    for rateFirst in [true, false] {
      let unit = try SynthAudioUnit(componentDescription: SynthAudioUnit.component, options: [])
      if !rateFirst { unit.fullState = state }
      try unit.outputBusses[0].setFormat(try XCTUnwrap(AVAudioFormat(standardFormatWithSampleRate: 44_100, channels: 2)))
      if rateFirst { unit.fullState = state }
      let rig = try Rig(unit)
      XCTAssertEqual(unit.engine.sampleRate, 44_100)
      XCTAssertEqual(unit.patch, patch)
      for p in SynthParam.all { XCTAssertEqual(unit.parameterTree?.parameter(withAddress: AUParameterAddress(p.id))?.value, patch.values[p.index], p.key) }
      rig.midi([0x90, 69, 127])
      XCTAssertGreaterThan(rig.loudest(4096), 0)
    }

    // a state with no patch of ours in it is read by the parameters' numbers, and nonsense changes nothing
    var numbers = state
    numbers["synth-patch"] = nil
    let unit = try SynthAudioUnit(componentDescription: SynthAudioUnit.component, options: [])
    unit.fullState = numbers
    XCTAssertEqual(unit.engine.values, patch.values)
    unit.fullState = ["synth-patch": Data("no patch".utf8)]
    XCTAssertEqual(unit.engine.values, patch.values)
  }

  /// A wave of the person's own is in the project itself: no file is looked for when it is opened.
  func testAProjectHasItsWavesInIt() throws {
    let first = try Rig(), wave = try SynthWave.read(MadeWave.wav(MadeWave.note(220)), name: "Plucked").wave, shape = try XCTUnwrap(SynthParam.named("osc1.shape"))
    var told = 0
    let watch = first.unit.observe(\.allParameterValues) { _, _ in told += 1 }
    first.unit.set(wave, of: 0)
    first.unit.parameterTree?.parameter(withAddress: AUParameterAddress(shape.id))?.value = shape.range.upperBound
    XCTAssertGreaterThan(told, 0, "a host learns that its project is no longer as it was saved")
    watch.invalidate()
    let file = try PropertyListSerialization.data(fromPropertyList: try XCTUnwrap(first.unit.fullState), format: .binary, options: 0)
    let second = try Rig()
    second.unit.fullState = try XCTUnwrap(try PropertyListSerialization.propertyList(from: file, format: nil) as? [String: Any])
    XCTAssertEqual(second.unit.patch.waves, [wave, nil])
    for rig in [first, second] {
      XCTAssertEqual(rig.make(4096), noErr)
      rig.midi([0x90, 57, 100])
    }
    var loud: Float = 0
    for _ in 0..<20 {
      XCTAssertEqual(first.make(4096), noErr)
      XCTAssertEqual(second.make(4096), noErr)
      XCTAssertEqual(memcmp(first.l, second.l, 4 * 4096), 0)
      loud = (0..<4096).reduce(loud) { max($0, abs(first.l[$1])) }
    }
    XCTAssertGreaterThan(loud, 0.01)
  }

  /// What the core cannot read itself, the system opens.
  func testEveryKindOfSoundFile() throws {
    let folder = FileManager.default.temporaryDirectory.appendingPathComponent("synth-files-\(UUID().uuidString)")
    defer { try? FileManager.default.removeItem(at: folder) }
    try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
    let hz = 196.0, x = MadeWave.note(hz, rate: 44_100)
    let whole: [String: Any] = [AVFormatIDKey: kAudioFormatLinearPCM, AVLinearPCMBitDepthKey: 16, AVLinearPCMIsFloatKey: false]
    let kinds: [(String, [String: Any])] = [("m4a", [AVFormatIDKey: kAudioFormatMPEG4AAC]), ("flac", [AVFormatIDKey: kAudioFormatFLAC, AVLinearPCMBitDepthKey: 16]),
                                            ("caf", whole), ("aif", whole.merging([AVLinearPCMIsBigEndianKey: true]) { $1 }), ("wav", whole)]
    for (ending, kind) in kinds {
      let url = folder.appendingPathComponent("My guitar.\(ending)")
      do {
        // (two channels, one softer: they are heard as one)
        let file = try AVAudioFile(forWriting: url, settings: kind.merging([AVSampleRateKey: 44_100, AVNumberOfChannelsKey: 2]) { $1 })
        let piece = try XCTUnwrap(AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: AVAudioFrameCount(x.count))), to = try XCTUnwrap(piece.floatChannelData)
        for i in x.indices { (to[0][i], to[1][i]) = (x[i], 0.5 * x[i]) }
        piece.frameLength = AVAudioFrameCount(x.count)
        try file.write(from: piece)
      }
      switch SynthWaveFile.read(url, name: "My guitar") {
      case .success(let f):
        XCTAssertEqual(try XCTUnwrap(f.note, ending), hz, accuracy: 0.005 * hz, ending)
        XCTAssertEqual(f.wave.name, "My guitar")
        XCTAssertGreaterThan(f.wave.forms, 4, ending)
      case .failure(let why): XCTFail("\(ending): \(why)")
      }
    }
    for (name, bytes) in [("Notes.txt", Data("Dear diary".utf8)), ("Broken.m4a", Data(repeating: 7, count: 5000)), ("Nothing.wav", Data())] {
      let url = folder.appendingPathComponent(name)
      try bytes.write(to: url)
      guard case .failure(.noFile) = SynthWaveFile.read(url, name: name) else { XCTFail(name); continue }
    }
    guard case .failure(.noFile) = SynthWaveFile.read(folder.appendingPathComponent("gone.wav"), name: "gone") else { return XCTFail("a file that is not there") }
  }

  private func route(_ from: String, bothWays: Bool = false, by: String? = nil, to: String, depth: Float) throws -> SynthRoute {
    SynthRoute(try XCTUnwrap(SynthSource.named(from)), bothWays: bothWays, by: by.flatMap(SynthSource.named), to: try XCTUnwrap(SynthTarget.named(to)), depth: depth)
  }

  /// A route made on the screen is heard, the host is told that its project is no longer as it was saved, and a screen
  /// that is open shows the routes of a project the host opens.
  func testRoutesByHandAndByAProject() throws {
    let rig = try Rig()
    let screen = SynthModel(unit: rig.unit)
    XCTAssertEqual(screen.routes, SynthRoute.none)
    rig.midi([0x90, 69, 100])
    XCTAssertGreaterThan(rig.loudest(4096), 0.01)
    let empty = try XCTUnwrap(rig.unit.fullState)

    let told = expectation(description: "the host is told")
    told.assertForOverFulfill = false
    let watch = rig.unit.observe(\.allParameterValues) { _, _ in told.fulfill() }
    let quiet = try route("key", to: "voice.level", depth: -200)   // (A4 is 0.575 of the keys: 115 % less than its 100 %)
    screen.set(quiet, at: 2)
    wait(for: [told], timeout: 5)
    watch.invalidate()
    XCTAssertEqual(screen.routes[2], quiet)
    XCTAssertEqual(rig.unit.patch.routes[2], quiet)
    _ = rig.loudest(4096)
    XCTAssertLessThan(rig.loudest(4096), 1e-4, "the held note is routed to silence")

    rig.unit.fullState = empty
    _ = rig.loudest(4096)
    XCTAssertGreaterThan(rig.loudest(4096), 0.01, "and is back with the project")
    XCTAssertEqual(rig.unit.engine.routes, SynthRoute.none)
    wait(for: [expectation(for: NSPredicate { _, _ in screen.routes == SynthRoute.none }, evaluatedWith: nil)], timeout: 30)
  }

  func testAHostsQuietAndItsOddBuffers() throws {
    let rig = try Rig()
    XCTAssertEqual(rig.loudest(512), 0, "silent until it is played")
    rig.midi([0x90, 60, 100], in: 100)
    XCTAssertEqual(rig.loudest(100), 0, "a note waits for its frame")
    XCTAssertGreaterThan(rig.loudest(4096), 0.01)
    rig.unit.reset()
    XCTAssertEqual(rig.loudest(512), 0, "a host's reset ends every note")
    rig.unit.reset()
    rig.midi([0x90, 60, 100])
    XCTAssertGreaterThan(rig.loudest(4096), 0.01, "a host jumps, and its next note stands on the very next frame")
  }

  /// The echo of a note keeps the host's time, and the host is told how long to go on.
  func testEchoesKeepTheHostsTime() throws {
    let rig = try Rig()
    let quiet = rig.unit.tailTime
    func set(_ key: String, _ value: Float) throws { rig.unit.engine.set(try XCTUnwrap(SynthParam.named(key)).id, value) }
    try set("delay.mix", 50)
    try set("delay.note", Float(try XCTUnwrap(SynthParam.named("delay.note")?.choices.firstIndex(of: "1/16"))))
    try set("delay.feedback", 50)
    try set("amp.decay", 0.001)
    try set("amp.sustain", 0)
    try set("amp.release", 0.005)
    rig.host[0] = 150                          // (a sixteenth is 0.1 s: 4,800 frames)
    rig.midi([0x90, 69, 127])
    XCTAssertGreaterThan(rig.loudest(1000), 0.01)
    XCTAssertLessThan(rig.loudest(3800), 1e-4)
    XCTAssertGreaterThan(rig.loudest(1000), 0.01, "a sixteenth later, at 150 beats a minute")
    XCTAssertEqual(rig.unit.tailTime, 0.005 + 0.1 * 11, accuracy: 0.1, "ten more echoes until it is 60 dB down")
    XCTAssertLessThan(quiet, 1)
  }

  /// An LFO in time stands where the host's song stands: whoever renders from bar three alone gets bar three as it is in the
  /// whole song. A host that says nothing of its song, or that it stands still, leaves the LFO to itself.
  func testAnLFOStandsWhereTheSongStands() throws {
    func rig(from beat: Double, runs: Bool, _ change: (SynthAudioUnit) -> Void = { _ in }) throws -> Rig {
      let unit = try SynthAudioUnit(componentDescription: SynthAudioUnit.component, options: [])
      let rig = try Rig(unit) { change(unit) }
      for (key, choice) in [("lfo1.note", "2/1"), ("lfo1.start", "Free")] {
        let p = try XCTUnwrap(SynthParam.named(key))
        unit.engine.set(p.id, Float(try XCTUnwrap(p.choices.firstIndex(of: choice))))
      }
      unit.set(try route("lfo1", bothWays: true, by: nil, to: "voice.level", depth: 95), at: 0)
      (rig.host[0], rig.host[1], rig.host[2]) = (120, beat, runs ? 1 : 0)
      rig.midi([0x90, 57, 100])
      return rig
    }
    /// How loud each half beat is: at 120 that is a quarter of a second.
    func halves(_ rig: Rig) -> [Float] { (0..<8).map { _ in (0..<3).map { _ in rig.loudest(4000) }.max()! } }
    let first = halves(try rig(from: 0, runs: true)), second = halves(try rig(from: 4, runs: true)), later = halves(try rig(from: 12, runs: true))
    XCTAssertGreaterThan(first[3], second[3] * 10, "two bars are one turn: the first loud, the second soft")
    for (a, b) in zip(second, later) { XCTAssertEqual(a, b, accuracy: 0.02 * second.max()!, "bar two and bar four") }

    let still = halves(try rig(from: 4, runs: false))
    for (a, b) in zip(still, first) { XCTAssertEqual(a, b, accuracy: 0.02 * first.max()!, "a song that stands still") }
    XCTAssertEqual(halves(try rig(from: 4, runs: true) { $0.transportStateBlock = nil }), still, "a host that does not say whether it runs")
    XCTAssertEqual(halves(try rig(from: 4, runs: true) { $0.musicalContextBlock = { _, _, _, _, _, _ in false } }), still, "a host with no song")
  }

  /// In the app there is no host: the echoes keep the time of the sound that was chosen, whatever an AVAudioEngine says.
  func testInTheAppEchoesKeepTheSoundsTime() throws {
    SynthAudioUnit.register()
    let host = try Rig(), app = try Rig(SynthAudioUnit(componentDescription: SynthAudioUnit.inApp, options: []))
    for rig in [host, app] {
      rig.unit.keep(tempo: 96)
      rig.host[0] = 150
      XCTAssertEqual(rig.make(512), noErr)
    }
    XCTAssertEqual(host.unit.engine.stats.tempo, 150)
    XCTAssertEqual(app.unit.engine.stats.tempo, 96)
  }

  /// A finger on the synth's own screen reaches the host as a finger: it comes, it moves, it goes; and a project that the
  /// host opens is on the screen.
  func testTheScreenAndTheHostTellEachOther() throws {
    let rig = try Rig(), model = SynthModel(unit: rig.unit), scene = FaceScene(model)
    scene.screen = FaceScreen(w: 1194, h: 834, top: 24, bottom: 20)
    model.changed = { scene.refresh() }
    var told: [(UInt64, Float, AUParameterAutomationEventType)] = []
    let token = try XCTUnwrap(rig.unit.parameterTree).token(byAddingParameterAutomationObserver: { n, events in
      let all = UnsafeBufferPointer(start: events, count: n).map { ($0.address, $0.value, $0.eventType) }
      DispatchQueue.main.async { told += all }
    })
    let cutoff = try XCTUnwrap(SynthParam.named("filter1.cutoff")), b = try XCTUnwrap(scene.layout.box(.picture(.filter1)))
    scene.began(1, b.midX, b.midY, now: 1)
    for i in 1...10 { scene.moved(1, b.midX + Double(i) * 8, b.midY, now: 1 + Double(i) / 60) }
    scene.ended(1, now: 1.5)
    XCTAssertGreaterThan(rig.unit.engine.value(cutoff.id), cutoff.start)
    XCTAssertEqual(rig.unit.parameterTree?.parameter(withAddress: AUParameterAddress(cutoff.id))?.value, rig.unit.engine.value(cutoff.id))
    let heard = expectation(for: NSPredicate { _, _ in told.contains { $0.0 == UInt64(cutoff.id) && $0.2 == .release } }, evaluatedWith: nil)
    wait(for: [heard], timeout: 10)
    XCTAssertTrue(told.contains { $0.0 == UInt64(cutoff.id) && $0.2 == .touch })
    rig.unit.parameterTree?.removeParameterObserver(token)

    let other = try SynthAudioUnit(componentDescription: SynthAudioUnit.component, options: [])
    other.patch = FaceSound.all[1].patch
    rig.unit.fullState = other.fullState
    wait(for: [expectation(for: NSPredicate { _, _ in scene.ink.ink == .sun }, evaluatedWith: nil)], timeout: 10)
    XCTAssertEqual(model.values, FaceSound.all[1].patch.values)
    XCTAssertEqual(scene.listed.count, 6)
  }

  /// An instrument that is plugged in is there by its name and plays, through Core MIDI itself; pulled out, it holds no note.
  func testAnInstrumentPlaysThroughCoreMIDI() throws {
    var client: MIDIClientRef = 0, keys: MIDIEndpointRef = 0
    guard MIDIClientCreateWithBlock("Pretend" as CFString, &client, nil) == noErr else { throw XCTSkip("no Core MIDI here") }
    defer { MIDIClientDispose(client) }
    let rig = try Rig(), engine = rig.unit.engine
    try engine.set(XCTUnwrap(SynthParam.named("amp.release")).id, 0.005)
    var names: [String] = []
    let midi = try XCTUnwrap(SynthMIDI(engine: engine) { names = $0 })
    func until(_ what: String, _ there: @escaping () -> Bool) {
      wait(for: [expectation(for: NSPredicate { _, _ in there() }, evaluatedWith: nil, handler: nil)], timeout: 30)
      XCTAssertTrue(there(), what)
    }
    func say(_ word: UInt32) {
      var list = MIDIEventList(), word = word
      withUnsafeMutablePointer(to: &list) { all in
        _ = MIDIEventListAdd(all, MemoryLayout<MIDIEventList>.size, MIDIEventListInit(all, ._1_0), 0, 1, &word)
        XCTAssertEqual(MIDIReceivedEventList(keys, all), noErr)
      }
    }
    _ = rig.loudest(512)
    let made = MIDISourceCreateWithProtocol(client, "Pretend Keys" as CFString, ._1_0, &keys)
    guard made == noErr else { throw XCTSkip("Core MIDI gives this test no instrument of its own (\(made))") }
    until("it is there") { names.contains("Pretend Keys") }
    say(0x2090_457F)                                 // (its channel 1, A4, as hard as can be)
    until("its note arrives") { engine.unheard > 0 }
    XCTAssertGreaterThan(rig.loudest(4096), 0.01)
    XCTAssertTrue(engine.played.holds(69))
    rig.midi([0x80, 69, 0])
    XCTAssertGreaterThan(rig.loudest(4096), 0.01, "it is the instrument's note, and no host lets go of it")
    MIDIEndpointDispose(keys)
    until("it is gone") { !names.contains("Pretend Keys") }
    _ = rig.loudest(4096)
    XCTAssertFalse(engine.played.any)
    XCTAssertLessThan(rig.loudest(4096), 1e-4, "and has let go")
    _ = midi
  }

  /// While nothing makes a sound (a telephone call), what is played on the screen does not wait for it.
  func testNothingWaitsForTheSoundToComeBack() throws {
    let rig = try Rig(), model = SynthModel(unit: rig.unit)
    model.midi([0x90, 69, 127])
    XCTAssertGreaterThan(rig.loudest(4096), 0.01, "a finger on the screen plays")
    model.midi([0x90, 72, 127])
    RunLoop.main.run(until: Date().addingTimeInterval(1))
    XCTAssertEqual(rig.loudest(4096), 0)
    model.midi([0x90, 69, 127])
    XCTAssertGreaterThan(rig.loudest(4096), 0.01, "and plays again")
  }

  /// A host's own list of sounds: ours by numbers that they keep, the person's below 0.
  func testAHostsListOfSounds() throws {
    let unit = try SynthAudioUnit(componentDescription: SynthAudioUnit.component, options: [])
    unit.shelf = SynthShelf(FileManager.default.temporaryDirectory.appendingPathComponent("synth-host-\(UUID().uuidString)"))
    defer { try? FileManager.default.removeItem(at: unit.shelf.folder) }
    XCTAssertEqual(unit.factoryPresets?.map(\.number), FaceSound.all.map(\.number))
    XCTAssertNil(unit.currentPreset, "the sound of a new synth is in no list")
    unit.currentPreset = unit.factoryPresets?[3]
    XCTAssertEqual(unit.patch.values, FaceSound.all[3].patch.values)
    XCTAssertEqual(unit.currentPreset?.number, 3)

    unit.parameterTree?.parameter(withAddress: 201)?.value = 0.25
    let wanted = AUAudioUnitPreset()
    (wanted.name, wanted.number) = ("Mine/1", -1)
    try unit.saveUserPreset(wanted)
    let mine = try XCTUnwrap(unit.userPresets.first)
    XCTAssertEqual(mine.name, "Mine-1")
    XCTAssertEqual(unit.currentPreset?.number, mine.number)
    let kept = unit.patch
    unit.currentPreset = unit.factoryPresets?[0]
    XCTAssertNotEqual(unit.patch, kept)
    unit.currentPreset = mine
    XCTAssertEqual(unit.patch.values, kept.values)
    // the way a host may do it: it asks for the state, and sets that
    let other = try SynthAudioUnit(componentDescription: SynthAudioUnit.component, options: [])
    other.fullState = try unit.presetState(for: mine)
    XCTAssertEqual(other.patch.values, kept.values)
    XCTAssertEqual(other.patchName, "Mine-1")

    let told = expectation(description: "the host hears that the list has changed")
    told.assertForOverFulfill = false
    let watch = (unit as AUAudioUnit).observe(\.userPresets) { _, _ in told.fulfill() }
    defer { watch.invalidate() }
    wanted.name = FaceSound.all[0].name
    try unit.saveUserPreset(wanted)
    wait(for: [told], timeout: 10)
    XCTAssertEqual(unit.userPresets.map(\.name), ["Mine-1", "Slow Weather 2"], "none of ours gives way")
    try unit.deleteUserPreset(mine)
    XCTAssertEqual(unit.userPresets.map(\.name), ["Slow Weather 2"])
    XCTAssertThrowsError(try unit.presetState(for: mine))
  }

  func testAFormatOnlyBetweenRenders() throws {
    let unit = try SynthAudioUnit(componentDescription: SynthAudioUnit.component, options: [])
    let other = try XCTUnwrap(AVAudioFormat(standardFormatWithSampleRate: 44_100, channels: 2))
    XCTAssertThrowsError(try unit.outputBusses[0].setFormat(try XCTUnwrap(AVAudioFormat(standardFormatWithSampleRate: 48_000, channels: 1))), "stereo only")
    try unit.allocateRenderResources()
    XCTAssertThrowsError(try unit.outputBusses[0].setFormat(other), "not while it may render")
    unit.deallocateRenderResources()
    XCTAssertNoThrow(try unit.outputBusses[0].setFormat(other))
  }

  /// The app's own way: the session, an AVAudioEngine, the screen's model. (A machine with no way out for sound says so
  /// in `trouble`; the synth and its screen are there all the same.)
  func testTheAppOpensItsSynth() throws {
    let left = FileManager.default.temporaryDirectory.appendingPathComponent("synth-left-\(UUID().uuidString)")
    defer { [left, left.appendingPathExtension("steady")].forEach { try? FileManager.default.removeItem(at: $0) } }
    let host = SynthHost(left: left)
    host.start()
    let open = expectation(for: NSPredicate { _, _ in host.model != nil }, evaluatedWith: nil)
    wait(for: [open], timeout: 30)
    let trouble = host.trouble
    print("SynthHost:", trouble.isEmpty ? "it plays" : trouble)
    XCTAssertNotNil(host.unit)
    // off the screen, where nobody plays an instrument, it rests, and it is back with the screen
    host.leave()
    XCTAssertFalse(host.awake)
    host.front()
    XCTAssertEqual(host.trouble, trouble)
    // it opens with the sound that was left, and at its tempo
    var patch = FaceSound.all[2].patch
    patch.name = "Left like this"
    host.unit?.patch = patch
    host.model?.keep(tempo: 77)
    XCTAssertEqual(host.model?.steady, false)
    host.model?.steady = true
    host.leave()
    let next = SynthHost(left: left)
    next.start()
    wait(for: [expectation(for: NSPredicate { _, _ in next.model != nil }, evaluatedWith: nil)], timeout: 30)
    XCTAssertEqual(next.unit?.patch, patch)
    XCTAssertEqual(next.model?.tempo, 77)
    // the tempo that is to stay, stays: a sound that is opened with the app does not change it
    XCTAssertEqual(next.model?.steady, true)
    patch.tempo = 140
    next.model?.open(patch)
    XCTAssertEqual(next.model?.tempo, 77)
    next.model?.steady = false
    next.leave()
    XCTAssertFalse(FileManager.default.fileExists(atPath: left.appendingPathExtension("steady").path))
  }
}
