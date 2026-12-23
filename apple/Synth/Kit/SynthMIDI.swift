// SynthKit - Core MIDI for the app: every instrument there is, on a cable or by Bluetooth, plays the synth.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// Each source is a hand of its own (synthcore.h), so that a finger on one instrument never bends a note of another. What it
// sends goes from Core MIDI's thread straight to the engine, in C (AU/synth_au.m): no Swift object is touched there. In a
// host all this is the host's, and the plug-in has none of it. Main thread only.

import CoreMIDI
import Foundation
import SynthRender

final class SynthMIDI {
  /// The instruments that are connected, by name, in Core MIDI's order.
  private(set) var names: [String] = []
  private let engine: SynthEngine
  private let changed: ([String]) -> Void
  private var client: MIDIClientRef = 0
  private var port: MIDIPortRef = 0
  /// What each connection is given: one place for each hand.
  private let places: UnsafeMutablePointer<synth_au_hand>
  private var hands = SynthHands<MIDIEndpointRef>()

  /// Nil when Core MIDI gives no client or no port. `changed`: the names, now and whenever an instrument comes or goes.
  init?(engine: SynthEngine, changed: @escaping ([String]) -> Void) {
    self.engine = engine
    self.changed = changed
    places = .allocate(capacity: Int(SYNTH_HANDS))
    for i in 0..<Int(SYNTH_HANDS) { (places + i).initialize(to: synth_au_hand(s: engine.raw, hand: Int32(i))) }
    let made = MIDIClientCreateWithBlock("ATELIER Synth" as CFString, &client) { [weak self] _ in
      DispatchQueue.main.async { self?.look() }
    }
    guard made == noErr else { return nil }
    let opened = MIDIInputPortCreateWithProtocol(client, "ATELIER Synth in" as CFString, ._1_0, &port) { list, place in
      if let place = place { synth_au_hear(place.assumingMemoryBound(to: synth_au_hand.self), list) }
    }
    guard opened == noErr else { return nil }
    // (whatever stood in the hands before)
    for hand in SynthEngine.instruments { engine.say(hand, [0xFF]) }
    look()
  }

  deinit {
    if client != 0 { MIDIClientDispose(client) }       // (its port goes with it)
    // (nothing says when Core MIDI's thread is out of the last message: what it reads stays a while)
    let (places, engine) = (places, engine)
    DispatchQueue.main.asyncAfter(deadline: .now() + 1) {
      places.deallocate()
      _ = engine
    }
  }

  /// Who has come, who has gone?
  private func look() {
    let there = (0..<MIDIGetNumberOfSources()).map { MIDIGetSource($0) }.filter { $0 != 0 }
    for gone in hands.owners where !there.contains(gone) {
      MIDIPortDisconnectSource(port, gone)
      let hand = hands.leave(gone)
      engine.say(hand, [0xFF])
      // (a note that was on its way when the cable was pulled would sound for ever)
      DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) { [weak self] in
        if let self = self, !self.hands.taken.contains(hand) { self.engine.say(hand, [0xFF]) }
      }
    }
    for new in there where !hands.owners.contains(new) {
      let hand = hands.come(new)
      if MIDIPortConnectSource(port, new, places + hand) != noErr { _ = hands.leave(new) }
    }
    let now = there.filter { hands.owners.contains($0) }.compactMap(SynthMIDI.name)
    names = now.enumerated().filter { now.firstIndex(of: $1) == $0 }.map(\.element)     // (one with two ports is one)
    changed(names)
  }

  /// What a person calls it: the device's name. Nil for the network's own port, which is there on every device.
  private static func name(_ source: MIDIEndpointRef) -> String? {
    func text(_ of: MIDIObjectRef, _ key: CFString) -> String? {
      var s: Unmanaged<CFString>?
      guard MIDIObjectGetStringProperty(of, key, &s) == noErr, let found = s else { return nil }
      return found.takeRetainedValue() as String
    }
    if text(source, kMIDIPropertyDriverOwner)?.contains("RTP") ?? false { return nil }
    var entity: MIDIEntityRef = 0, device: MIDIDeviceRef = 0
    if MIDIEndpointGetEntity(source, &entity) == noErr, MIDIEntityGetDevice(entity, &device) == noErr, let s = text(device, kMIDIPropertyName), !s.isEmpty { return s }
    return text(source, kMIDIPropertyDisplayName) ?? "An instrument"
  }
}
