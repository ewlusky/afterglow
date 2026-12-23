// GlowKit's tests – the Audio Unit makes the sound the page's engine made, to the last bit.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// The scripts and their expectations are Core/test/golden (made by the page's engine: Core/test/golden.mjs). The C
// tests (Core/test/run.sh) play them through GlowCore alone; here they go the way a host goes: through the Audio
// Unit's render block, with MIDI in the unit's own event list, and through an AVAudioEngine rendering offline.

import XCTest
import AVFoundation
import AudioToolbox
import GlowKit

struct Op {
  var op: Character
  var a = 0, b = 0, c = 0
  var bits: UInt32 = 0
  var name = ""
}

/// golden.mjs's hash of the sound so far, and the level since the last checkpoint.
struct Heard {
  var h1: UInt32 = 2_166_136_261
  var h2: UInt32 = 0x1234_5678
  var sum = 0.0
  var peak = 0.0
  var count = 0

  mutating func add(_ l: UnsafePointer<Float>, _ r: UnsafePointer<Float>, _ frames: Int) {
    var a = h1, b = h2, s = sum, p = peak
    for i in 0..<frames {
      let x = l[i], y = r[i]
      var w = x.bitPattern
      a = (a ^ w) &* 16_777_619
      b = (((b << 5) | (b >> 27)) ^ w) &* 0x85EB_CA6B
      w = y.bitPattern
      a = (a ^ w) &* 16_777_619
      b = (((b << 5) | (b >> 27)) ^ w) &* 0x85EB_CA6B
      let dx = Double(x), dy = Double(y)
      s += dx * dx
      s += dy * dy
      p = max(p, abs(dx), abs(dy))
    }
    h1 = a; h2 = b; sum = s; peak = p
    count += frames * 2
  }

  /// "name hash": what must equal the page's engine's line, bit for bit.
  mutating func checkpoint(_ name: String) -> String {
    sum = 0; peak = 0; count = 0
    return name + " " + String(format: "%08x%08x", h1, h2)
  }
}

struct Script {
  var ops: [Op] = []
  var expect: [String] = []                 // "name hash" of each checkpoint

  init(_ name: String) throws {
    let bundle = Bundle(for: GoldenTests.self)
    guard let script = bundle.url(forResource: name, withExtension: "txt"),
          let lines = bundle.url(forResource: name, withExtension: "expect") else {
      throw NSError(domain: "GoldenTests", code: 1, userInfo: [NSLocalizedDescriptionKey: "\(name): no script in the test bundle"])
    }
    for line in try String(contentsOf: script, encoding: .utf8).split(separator: "\n") {
      guard let op = line.first else { continue }
      let f = line.dropFirst().split(separator: " ").map(String.init)
      func n(_ i: Int) -> Int { i < f.count ? Int(f[i]) ?? 0 : 0 }
      switch op {
      case "i", "r": ops.append(Op(op: op, a: n(0)))
      case "s": ops.append(Op(op: op, a: n(0), b: n(1), bits: f.count > 2 ? UInt32(f[2], radix: 16) ?? 0 : 0))
      case "e", "m", "p": ops.append(Op(op: op, a: n(0), b: n(1), c: n(2)))
      case "c": ops.append(Op(op: op, a: n(1), name: f.first ?? ""))
      default: continue
      }
    }
    expect = try String(contentsOf: lines, encoding: .utf8).split(separator: "\n").map { line in
      line.split(separator: " ").prefix(2).joined(separator: " ")
    }
  }
}

/// An Audio Unit as a host holds it: its render block and its MIDI block.
final class Rig {
  let unit: GlowAudioUnit
  let render: AURenderBlock
  let schedule: AUScheduleMIDIEventBlock
  let list: UnsafeMutableAudioBufferListPointer
  let l: UnsafeMutablePointer<Float>
  let r: UnsafeMutablePointer<Float>
  static let cap = 4096

  /// A unit of its own (its engine makes `quantum` frames at a time: 0 for the usual 32).
  convenience init(quantum: Int) throws {
    GlowAudioUnit.register()
    GlowAudioUnit.quantum = quantum
    let made = Result(catching: { try GlowAudioUnit(componentDescription: GlowAudioUnit.componentDescription, options: []) })
    GlowAudioUnit.quantum = 0
    try self.init(unit: try made.get())
  }

  /// A unit there is, whose render resources are not allocated yet: they are here, as a host does it.
  init(unit made: GlowAudioUnit) throws {
    unit = made
    try unit.allocateRenderResources()
    render = unit.renderBlock
    guard let midi = unit.scheduleMIDIEventBlock else {
      throw NSError(domain: "GoldenTests", code: 2, userInfo: [NSLocalizedDescriptionKey: "the unit takes no MIDI"])
    }
    schedule = midi
    list = AudioBufferList.allocate(maximumBuffers: 2)
    l = UnsafeMutablePointer<Float>.allocate(capacity: Rig.cap)
    r = UnsafeMutablePointer<Float>.allocate(capacity: Rig.cap)
    l.initialize(repeating: 0, count: Rig.cap)
    r.initialize(repeating: 0, count: Rig.cap)
  }

  deinit {
    unit.deallocateRenderResources()
    free(list.unsafeMutablePointer)
    l.deallocate()
    r.deallocate()
  }

  /// frames of sound into l and r; position: the sample time of the first one.
  func make(_ frames: Int, at position: Int) -> OSStatus {
    var stamp = AudioTimeStamp()
    stamp.mSampleTime = Float64(position)
    stamp.mFlags = .sampleTimeValid
    var flags = AudioUnitRenderActionFlags()
    list.count = 2
    list[0] = AudioBuffer(mNumberChannels: 1, mDataByteSize: UInt32(frames * 4), mData: UnsafeMutableRawPointer(l))
    list[1] = AudioBuffer(mNumberChannels: 1, mDataByteSize: UInt32(frames * 4), mData: UnsafeMutableRawPointer(r))
    return render(&flags, &stamp, AUAudioFrameCount(frames), 0, list.unsafeMutablePointer, nil)
  }

  /// A MIDI message into the unit's own event list, to play at a sample time. A pad's go on cable 1.
  func midi(_ o: Op, at sampleTime: Int) {
    let two = (o.a & 0xF0) == 0xC0 || (o.a & 0xF0) == 0xD0
    let bytes: [UInt8] = [UInt8(o.a & 0xFF), UInt8(o.b & 0x7F), UInt8(o.c & 0x7F)]
    schedule(AUEventSampleTime(sampleTime), o.op == "p" ? 1 : 0, two ? 2 : 3, bytes)
  }
}

final class GoldenTests: XCTestCase {
  static let scripts = ["sounds", "player", "fx", "loops", "drums", "slides"]
  enum Mode { case chunks, host }

  private var seed: UInt32 = 1
  private func random() -> UInt32 {
    seed = seed &* 1_664_525 &+ 1_013_904_223
    return seed >> 8
  }

  private func send(_ o: Op, to engine: GlowEngine) {
    switch o.op {
    case "s": engine.set(o.a, o.b, Float(bitPattern: o.bits))
    case "e": engine.post(.screen, o.a, o.b, o.c)
    // (from 0, as what stands in the unit's own list: a script is one player, and its fingers must not be told apart)
    default: engine.midi(.screen, from: 0, pad: o.op == "p", o.a, o.b, o.c)
    }
  }

  /// A script through the Audio Unit's render block, as Core/test/glowtest.c plays it through GlowCore: the sound in
  /// blocks of any length and (host) the MIDI that falls inside a stretch of sound in the unit's own event list.
  private func play(_ script: Script, mode: Mode, seed start: UInt32) throws -> [String] {
    var lines: [String] = []
    var heard = Heard()
    var rig: Rig?
    var position = 0
    seed = start
    let ops = script.ops
    var i = 0
    while i < ops.count {
      let o = ops[i]
      if o.op == "i" {
        rig = nil
        rig = try Rig(quantum: 128)
        position = 0
        i += 1
        continue
      }
      guard let host = rig else { XCTFail("a script starts with its sample rate"); return lines }
      if o.op == "c" {
        lines.append(heard.checkpoint(o.name))
        i += 1
        continue
      }
      // a window: what happens before any sound of it, then sound with (host) the MIDI that falls inside it
      var j = i
      var frames = 0
      var inside: [(at: Int, op: Op, index: Int)] = []
      while j < ops.count {
        let q = ops[j]
        if q.op == "c" || q.op == "i" { break }
        if q.op == "r" { frames += q.a; j += 1; continue }
        if frames == 0 { send(q, to: host.unit.engine); j += 1; continue }
        if mode == .chunks || q.op == "s" || q.op == "e" || inside.count == 400 || frames > 6000 { break }
        inside.append((frames, q, j))
        j += 1
      }
      // a message at the very end of the window's sound has no frame of this window to fall in: it opens the next
      while let last = inside.last, last.at == frames {
        inside.removeLast()
        j = last.index
      }
      var next = 0
      var done = 0
      while done < frames {
        let n = min(1 + Int(random() % 700), frames - done)
        while next < inside.count && inside[next].at < done + n {
          host.midi(inside[next].op, at: position + inside[next].at)
          next += 1
        }
        let status = host.make(n, at: position + done)
        if status != noErr { XCTFail("the unit's render gave \(status)"); return lines }
        heard.add(host.l, host.r, n)
        done += n
      }
      position += frames
      i = j
    }
    if let last = rig {
      XCTAssertEqual(last.unit.engine.stats.dropped, 0, "no event was dropped")
    }
    return lines
  }

  private func compare(_ lines: [String], _ script: Script, _ what: String) {
    XCTAssertEqual(lines.count, script.expect.count, "\(what): as many checkpoints as the page's engine made")
    for (got, want) in zip(lines, script.expect) where got != want {
      XCTFail("\(what): \(got) is not the page's engine's \(want)")
      return
    }
  }

  func testRenderBlockMakesThePagesSound() throws {
    for name in GoldenTests.scripts {
      try autoreleasepool {
        let script = try Script(name)
        XCTAssertFalse(script.expect.isEmpty, "\(name) has checkpoints")
        compare(try play(script, mode: .chunks, seed: 11), script, "\(name), blocks of any length")
      }
    }
  }

  func testMIDIInTheUnitsOwnListLandsOnItsFrame() throws {
    for name in GoldenTests.scripts {
      try autoreleasepool {
        let script = try Script(name)
        compare(try play(script, mode: .host, seed: 23), script, "\(name), MIDI in the host's list")
      }
    }
  }

  /// The way the app runs it: instantiated by AVFoundation, inside an AVAudioEngine (here rendering offline).
  func testAVAudioEngineMakesThePagesSound() throws {
    for name in ["player", "drums"] {
      try autoreleasepool {
        let script = try Script(name)
        var lines: [String] = []
        var heard = Heard()
        seed = 5
        GlowAudioUnit.register()
        GlowAudioUnit.quantum = 128
        let made = expectation(description: "the unit is made")
        var madeNode: AVAudioUnit?
        AVAudioUnit.instantiate(with: GlowAudioUnit.componentDescription, options: []) { unit, _ in
          madeNode = unit
          made.fulfill()
        }
        wait(for: [made], timeout: 30)
        GlowAudioUnit.quantum = 0
        guard let node = madeNode, let unit = node.auAudioUnit as? GlowAudioUnit else {
          XCTFail("AVFoundation made no AFTERGLOW unit")
          return
        }
        XCTAssertEqual(unit.engine.quantum, 128)
        let av = AVAudioEngine()
        let format = GlowAudioUnit.format
        av.attach(node)
        av.connect(node, to: av.outputNode, format: format)
        try av.enableManualRenderingMode(.offline, format: format, maximumFrameCount: 512)
        try av.start()
        guard let buffer = AVAudioPCMBuffer(pcmFormat: av.manualRenderingFormat, frameCapacity: 512) else {
          XCTFail("no buffer")
          return
        }
        for o in script.ops {
          switch o.op {
          case "i": continue
          case "c": lines.append(heard.checkpoint(o.name))
          case "r":
            var left = o.a
            while left > 0 {
              let n = min(1 + Int(random() % 512), left)
              let status = try av.renderOffline(AVAudioFrameCount(n), to: buffer)
              guard status == .success, Int(buffer.frameLength) == n, let data = buffer.floatChannelData else {
                XCTFail("the engine rendered \(buffer.frameLength) of \(n) frames (status \(status.rawValue))")
                return
              }
              heard.add(data[0], data[1], n)
              left -= n
            }
          default: send(o, to: unit.engine)
          }
        }
        av.stop()
        av.detach(node)
        compare(lines, script, "\(name), inside an AVAudioEngine")
      }
    }
  }

  func testTheEngineAnswersTheScreens() {
    autoreleasepool {
      guard let engine = GlowEngine() else { XCTFail("the engine opens"); return }
      XCTAssertEqual(engine.quantum, 32)
      XCTAssertGreaterThanOrEqual(engine.soundCount, 31)
      XCTAssertEqual(engine.soundName(0), "AFTERGLOW")
      engine.view(track: 0)
      XCTAssertEqual(engine.gridSide, 5)
      XCTAssertNotNil(GlowEngine(), "this build holds a second engine")
    }
  }
}
