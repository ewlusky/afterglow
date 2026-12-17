// GlowKit – Core MIDI in: every source there is (USB, Bluetooth, the network, other apps) plays the engine.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// What a source sends is handed to the engine on Core MIDI's own thread by C (AU/glow_au.m glow_au_midi_in), with the
// time Core MIDI gave it. This class only keeps the list of sources and connects them; main thread only.
// (This is plain MIDI: the ROLI instruments' own protocol, which lights them, comes with their drivers.)

import CoreMIDI
import Foundation
import GlowAU

public final class GlowMIDI {
  public struct Source: Identifiable, Equatable {
    public let id: Int32
    public let name: String
    /// A pad: every channel is a finger. Else a keyboard: channel 1 keys, channels 2 to 16 fingers.
    public let isPad: Bool
  }

  public private(set) var sources: [Source] = []
  /// Called on the main thread when sources came or went.
  public var onChange: (() -> Void)?

  private let engine: GlowEngine
  private var client: MIDIClientRef = 0
  private var port: MIDIPortRef = 0
  private var connected: [MIDIEndpointRef] = []

  /// Nil when Core MIDI gives no client or no port.
  public init?(engine: GlowEngine) {
    self.engine = engine
    var c: MIDIClientRef = 0
    let made = MIDIClientCreateWithBlock("AFTERGLOW" as CFString, &c) { [weak self] _ in
      DispatchQueue.main.async { self?.rescan() }
    }
    guard made == noErr else { return nil }
    client = c
    let g = engine.raw
    let midiPort = GlowPort.midi.rawValue
    var p: MIDIPortRef = 0
    let opened = MIDIInputPortCreateWithProtocol(c, "AFTERGLOW in" as CFString, ._1_0, &p) { list, source in
      _ = glow_au_midi_in(g, midiPort, source != nil ? 1 : 0, list)
    }
    guard opened == noErr else { MIDIClientDispose(c); client = 0; return nil }
    port = p
    rescan()
  }

  deinit {
    if client != 0 { MIDIClientDispose(client) }
  }

  /// Connects every source there is now.
  public func rescan() {
    for e in connected { MIDIPortDisconnectSource(port, e) }
    connected = []
    var found: [Source] = []
    for i in 0..<MIDIGetNumberOfSources() {
      let e = MIDIGetSource(i)
      if e == 0 { continue }
      let name = GlowMIDI.name(of: e)
      let pad = name.range(of: "lightpad", options: .caseInsensitive) != nil
      // (the connection's own value is all the receiving thread learns about the source: non-null says "a pad")
      if MIDIPortConnectSource(port, e, pad ? UnsafeMutableRawPointer(bitPattern: 1) : nil) == noErr {
        connected.append(e)
        var uid: Int32 = 0
        MIDIObjectGetIntegerProperty(e, kMIDIPropertyUniqueID, &uid)
        found.append(Source(id: uid != 0 ? uid : Int32(truncatingIfNeeded: i + 1), name: name, isPad: pad))
      }
    }
    if found != sources {
      sources = found
      onChange?()
    }
  }

  private static func name(of endpoint: MIDIEndpointRef) -> String {
    var s: Unmanaged<CFString>?
    if MIDIObjectGetStringProperty(endpoint, kMIDIPropertyDisplayName, &s) == noErr, let s = s {
      return s.takeRetainedValue() as String
    }
    return "MIDI source"
  }
}
