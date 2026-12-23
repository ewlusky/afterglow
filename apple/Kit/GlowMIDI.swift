// GlowKit – Core MIDI: every source there is (USB, Bluetooth, the network, other apps) plays the engine, and ROLI's
// instruments are driven: a Lightpad shows the screen's grid, a LUMI keyboard lights AFTERGLOW's key and scale.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// What a source sends is handed to the engine on Core MIDI's own thread by C (AU/glow_au.m glow_au_source_in), with
// the time Core MIDI gave it; a ROLI instrument's SysEx is put together there too and waits for the main thread.
// Everything that decides what an instrument is sent is C as well (Core/glow_roli.c, tested against pretend
// instruments): this class keeps the list of sources, connects them, finds each one's way back, and, while one of
// ROLI's instruments is there to be driven, every 10 ms carries bytes between Core MIDI and the drivers (with none
// there is nothing to carry, and no timer runs). Main thread only.

import CoreMIDI
import Foundation
import GlowAU
import GlowCore

public final class GlowMIDI {
  /// What a source is, by its name.
  public enum Kind: Equatable {
    /// A ROLI Lightpad: every channel is a finger; it is given AFTERGLOW's grid.
    case lightpad
    /// A LUMI keyboard (the ROLI Piano M): its keys' lights follow AFTERGLOW's key, scale and sound.
    case lumi
    /// Another of ROLI's surfaces (a Seaboard Block): every channel is a finger; it is left as it is.
    case surface
    /// Any other MIDI instrument: channel 1 keys, channels 2 to 16 fingers.
    case keyboard
  }

  /// What an instrument's own lights show (Core/include/glow_roli.h GLOW_SHOWS_*).
  public enum Shows: Int32, Equatable {
    case nothing = 0
    /// It is being set up; it plays meanwhile.
    case wait = 1
    /// Its lights are AFTERGLOW's.
    case lit = 2
    /// It plays, with its own lights.
    case plays = 3
  }

  public struct Source: Identifiable, Equatable {
    public let id: Int32
    public let name: String
    public let kind: Kind
    public let shows: Shows
    /// A line about it for a person: where its set-up is, what it said of itself.
    public let detail: String
    /// Every channel it sends on is a finger.
    public var isPad: Bool { kind == .lightpad || kind == .surface }
  }

  public private(set) var sources: [Source] = []
  /// Called on the main thread when sources came or went, or what one shows changed.
  public var onChange: (() -> Void)?
  /// Called on the main thread when the Lightpad's side button was tapped: the app's next track.
  public var onSide: (() -> Void)?
  /// How many tracks the app has (a new track sweeps onto the Lightpad from the side it came from).
  public var tracks = 4

  /// One connected source: what Core MIDI's thread knows of it, and what drives the instruments on it if any is ROLI's.
  private final class Link {
    let endpoint: MIDIEndpointRef
    let id: Int32
    let name: String
    let kind: Kind
    /// What the receiving thread is given (the connection's own value); kept a good while after the source went.
    let context: UnsafeMutablePointer<glow_au_source>
    /// Where its SysEx waits for the main thread (glow_sx); nil for a source that is not driven.
    let wire: OpaquePointer?
    /// The way back to it; 0 when none was found.
    var destination: MIDIEndpointRef = 0
    /// Its number for the engine (glow_midi_from): its fingers keep off every other source's.
    let from: Int32
    /// What finds and drives the blocks behind it (glow_cable); nil for a source that is not ROLI's.
    let cable: OpaquePointer?
    var attached = false
    /// The LUMI whose settings are kept already, by its serial.
    var remembered = ""

    init(endpoint: MIDIEndpointRef, id: Int32, name: String, kind: Kind, context: UnsafeMutablePointer<glow_au_source>, wire: OpaquePointer?, from: Int32, cable: OpaquePointer?) {
      self.endpoint = endpoint
      self.id = id
      self.name = name
      self.kind = kind
      self.context = context
      self.wire = wire
      self.from = from
      self.cable = cable
    }
  }

  private let engine: GlowEngine
  private var client: MIDIClientRef = 0
  private var inPort: MIDIPortRef = 0
  private var outPort: MIDIPortRef = 0
  private var links: [Link] = []
  /// The Lightpad's driver (glow_pad: one Lightpad an engine), shared by the cables: the first with a Lightpad has it.
  private var pad: OpaquePointer?
  /// The number the last source was given (2 ..< GLOW_SOURCES, the screen has 1): the one longest unused comes next.
  private var lastFrom: Int32 = 1
  private var timer: DispatchSourceTimer?
  /// What Core MIDI's thread was given for sources that have gone. It may still be inside a message of one when the
  /// source is let go of, and nothing says when it is out: so these are kept, the newest 32 of them, and freed when
  /// that many more sources have gone, or with this object, after Core MIDI's client.
  private var retired: [(context: UnsafeMutablePointer<glow_au_source>, wire: OpaquePointer?)] = []
  private var buffer = [UInt8](repeating: 0, count: 512)
  private var published: UInt32 = 0

  /// Nil when Core MIDI gives no client or no port.
  public init?(engine: GlowEngine) {
    self.engine = engine
    var c: MIDIClientRef = 0
    let made = MIDIClientCreateWithBlock("AFTERGLOW" as CFString, &c) { [weak self] _ in
      DispatchQueue.main.async { self?.rescan() }
    }
    guard made == noErr else { return nil }
    client = c
    var p: MIDIPortRef = 0
    // (Core MIDI's thread: no Swift object is touched, the connection's own value says where everything goes)
    let opened = MIDIInputPortCreateWithProtocol(c, "AFTERGLOW in" as CFString, ._1_0, &p) { list, source in
      guard let source = source else { return }
      _ = glow_au_source_in(source.assumingMemoryBound(to: glow_au_source.self), list)
    }
    guard opened == noErr else { MIDIClientDispose(c); client = 0; return nil }
    inPort = p
    var o: MIDIPortRef = 0
    if MIDIOutputPortCreate(c, "AFTERGLOW out" as CFString, &o) == noErr { outPort = o }
    pad = glow_pad_new(engine.raw)
    rescan()
  }

  deinit {
    timer?.cancel()
    if client != 0 { MIDIClientDispose(client) }       // (its ports go with it: nothing more is received)
    for link in links {
      if let cable = link.cable { glow_cable_free(cable) }
      GlowMIDI.release(context: link.context, wire: link.wire)
    }
    for gone in retired { GlowMIDI.release(context: gone.context, wire: gone.wire) }
    if let pad = pad { glow_pad_free(pad) }
  }

  /// The 10 ms timer runs while an instrument is there to be driven, and only then.
  private func keepTime() {
    let wanted = links.contains { $0.wire != nil }
    if wanted, timer == nil {
      let t = DispatchSource.makeTimerSource(queue: .main)
      t.schedule(deadline: .now() + .milliseconds(10), repeating: .milliseconds(10), leeway: .milliseconds(2))
      t.setEventHandler { [weak self] in self?.tick() }
      t.resume()
      timer = t
    } else if !wanted, let t = timer {
      t.cancel()
      timer = nil
    }
  }

  /// Milliseconds on a clock that runs on while the device sleeps: what the drivers count in.
  static func nowMs() -> UInt32 {
    UInt32(truncatingIfNeeded: clock_gettime_nsec_np(CLOCK_MONOTONIC) / 1_000_000)
  }

  /// What a source of this name is taken for, until it has told what it is (glow_cable: a serial tells more than a name).
  public static func kind(of name: String) -> Kind {
    let n = name.lowercased()
    if n.contains("lightpad") { return .lightpad }
    if n.contains("lumi") || n.contains("piano m") { return .lumi }
    if n.contains("seaboard") || n.contains("block") { return .surface }
    return .keyboard
  }

  /// Connects the sources that came, lets go of the ones that went, and finds the way back to each instrument.
  public func rescan() {
    let ms = GlowMIDI.nowMs()
    var there: Set<MIDIEndpointRef> = []
    for i in 0..<MIDIGetNumberOfSources() {
      let e = MIDIGetSource(i)
      if e == 0 { continue }
      there.insert(e)
      if !links.contains(where: { $0.endpoint == e }) { connect(e, index: i) }
    }
    for link in links where !there.contains(link.endpoint) { disconnect(link, ms: ms) }
    links.removeAll { !there.contains($0.endpoint) }
    for link in links where link.destination == 0 && link.wire != nil {
      link.destination = GlowMIDI.destination(of: link.endpoint, named: link.name)
    }
    for link in links where !link.attached && link.destination != 0 && outPort != 0 {
      if let cable = link.cable {
        glow_cable_attach(cable, ms)
        link.attached = true
      }
    }
    keepTime()
    publish()
  }

  private func connect(_ e: MIDIEndpointRef, index: Int) {
    let name = GlowMIDI.name(of: e)
    let kind = GlowMIDI.kind(of: name)
    // (every port of ROLI's is asked what is on it, whatever its name says: blocks are renamed, and snap together)
    let wire: OpaquePointer? = kind != .keyboard ? glow_sx_new() : nil
    let from = nextFrom()
    glow_source(engine.raw, from, 1)
    let context = UnsafeMutablePointer<glow_au_source>.allocate(capacity: 1)
    context.initialize(to: glow_au_source(g: engine.raw, port: GlowPort.midi.rawValue, from: from, pad: (kind == .lightpad || kind == .surface) ? 1 : 0, sx: wire))
    guard MIDIPortConnectSource(inPort, e, UnsafeMutableRawPointer(context)) == noErr else {
      if let wire = wire { glow_sx_free(wire) }
      context.deallocate()
      return
    }
    var cable: OpaquePointer?
    if wire != nil {
      let named = kind == .lightpad ? GLOW_CABLE_LIGHTPAD : kind == .lumi ? GLOW_CABLE_LUMI : GLOW_CABLE_ROLI
      cable = glow_cable_new(engine.raw, pad, from, Int32(named))
    }
    var uid: Int32 = 0
    MIDIObjectGetIntegerProperty(e, kMIDIPropertyUniqueID, &uid)
    links.append(Link(endpoint: e, id: uid != 0 ? uid : Int32(truncatingIfNeeded: index + 1), name: name, kind: kind, context: context, wire: wire, from: from, cable: cable))
  }

  /// A number no source has, the one that was given up longest ago. (More than thirty sources at once share the last.)
  private func nextFrom() -> Int32 {
    let last = Int32(GLOW_SOURCES) - 1
    for _ in 2...last {
      lastFrom = lastFrom >= last ? 2 : lastFrom + 1
      if !links.contains(where: { $0.from == lastFrom }) { break }
    }
    return lastFrom
  }

  private func disconnect(_ link: Link, ms: UInt32) {
    MIDIPortDisconnectSource(inPort, link.endpoint)
    // (the notes it holds let go, and what Core MIDI's thread still brings of it is passed over)
    glow_source(engine.raw, link.from, 0)
    if let cable = link.cable {
      glow_cable_detach(cable, ms)
      _ = glow_cable_tick(cable, ms, Int32(tracks))
      glow_cable_free(cable)
    }
    link.attached = false
    // (Core MIDI's thread may still be in a message of this source: what it was given is kept, see `retired`)
    retired.append((context: link.context, wire: link.wire))
    while retired.count > 32 {
      let old = retired.removeFirst()
      GlowMIDI.release(context: old.context, wire: old.wire)
    }
  }

  private static func release(context: UnsafeMutablePointer<glow_au_source>, wire: OpaquePointer?) {
    if let wire = wire { glow_sx_free(wire) }
    context.deallocate()
  }

  /// Every 10 ms: what the instruments sent goes to their drivers, what the drivers have for them goes out.
  private func tick() {
    let ms = GlowMIDI.nowMs()
    var changed = false
    let room = Int32(buffer.count)
    for link in links {
      guard let wire = link.wire, let cable = link.cable else { continue }
      while true {
        let n = glow_sx_take(wire, &buffer, room)
        if n <= 0 { break }
        glow_cable_rx(cable, buffer, n, ms)
      }
      guard link.attached else { continue }
      for _ in 0..<8 {
        let n = glow_cable_next(cable, ms, &buffer, room)
        if n <= 0 { break }
        _ = glow_au_send(outPort, link.destination, buffer, n)
      }
      let flags = glow_cable_tick(cable, ms, Int32(tracks))
      if flags & Int32(GLOW_PAD_SIDE) != 0 { onSide?() }
      if flags & Int32(GLOW_PAD_CHANGED) != 0 { changed = true }
      if let keys = glow_cable_keys(cable), Int32(glow_keys_state(keys)) == Int32(GLOW_KEYS_ON) {
        let serial = String(cString: glow_keys_serial(keys))
        if link.remembered != serial {
          link.remembered = serial
          GlowMIDI.remember(keys)
        }
      }
    }
    if changed || ms &- published >= 1000 { publish() }
  }

  /// A LUMI keeps what it is given, so what it had when it first linked is kept here: a person's own colours, scale
  /// and modes, and each mode's switch for its keys' bend and for their pressure, can be put back from it. The
  /// switches were not looked at at first: a keyboard that was remembered without them gets them added, as this
  /// link found them (nothing had written one before), and nothing that is kept is ever written over.
  private static func remember(_ keys: OpaquePointer) {
    let serial = String(cString: glow_keys_serial(keys))
    let key = "lumi.found." + serial
    if serial.isEmpty { return }
    let settings: [Int] = [2, 3, 20, 22, 27, 34, 35, 100, 107, 114, 121]
    let switches: [Int] = [102, 103, 109, 110, 116, 117, 123, 124]
    let before: [String: Any]? = UserDefaults.standard.dictionary(forKey: key)
    var found: [String: Any] = before ?? [:]
    let items: [Int] = before == nil ? settings + switches : switches
    var added = false
    for item in items where found[String(item)] == nil {
      let v = Int(glow_keys_found(keys, Int32(item)))
      if v != -1000 { found[String(item)] = v; added = true }   // (GLOW_KEYS_UNKNOWN: it did not tell)
    }
    if added { UserDefaults.standard.set(found, forKey: key) }
  }

  private func publish() {
    published = GlowMIDI.nowMs()
    let made = links.flatMap { GlowMIDI.instruments(on: $0) }
    if made != sources {
      sources = made
      onChange?()
    }
  }

  /// The instruments a source stands for: one, or each of the blocks snapped together behind it.
  private static func instruments(on link: Link) -> [Source] {
    guard let cable = link.cable, link.attached else {
      let detail = link.kind == .keyboard ? "" : link.destination == 0 ? "no way back to it: its own lights" : ""
      return [Source(id: link.id, name: link.name, kind: link.kind, shows: .plays, detail: detail)]
    }
    let count = glow_cable_blocks(cable)
    if count == 0 { return [instrument(link, cable, kind: link.kind, id: link.id, name: link.name)] }
    var found: [Source] = []
    for i in 0..<count {
      var block = glow_block()
      guard glow_cable_block(cable, i, &block) != 0 else { continue }
      let kind: Kind = block.kind == Int32(GLOW_BLOCK_LIGHTPAD) ? .lightpad : block.kind == Int32(GLOW_BLOCK_LUMI) ? .lumi : .surface
      let word = kind == .lightpad ? "Lightpad" : kind == .lumi ? "LUMI" : "block"
      // (the port has the name of the block on the cable, ROLI's list has that one first)
      let name = i == 0 ? link.name : "\(word) on \(link.name)"
      found.append(instrument(link, cable, kind: kind, id: i == 0 ? link.id : link.id &+ (block.index &+ 1) &* 7919, name: name))
    }
    return found
  }

  private static func instrument(_ link: Link, _ cable: OpaquePointer, kind: Kind, id: Int32, name: String) -> Source {
    var shows = Shows.plays
    var detail = ""
    switch kind {
    case .lightpad:
      if let pad = glow_cable_pad(cable) {
        shows = Shows(rawValue: Int32(glow_pad_shows(pad))) ?? .plays
        detail = padDetail(pad)
      } else {
        detail = "a second Lightpad: its own lights for now"
      }
    case .lumi:
      if let keys = glow_cable_keys(cable) {
        shows = Shows(rawValue: Int32(glow_keys_shows(keys))) ?? .plays
        detail = keysDetail(keys)
      }
    case .surface:
      detail = "every channel a finger"
    case .keyboard:
      break
    }
    return Source(id: id, name: name, kind: kind, shows: shows, detail: detail)
  }

  private static func padDetail(_ pad: OpaquePointer) -> String {
    let words = ["off", "setting it up", "asking for its memory", "loading our grid", "saying hello", "our grid", "it took no program of ours"]
    let state = Int(glow_pad_state(pad))
    var text = state >= 0 && state < words.count ? words[state] : "?"
    if state == Int(GLOW_PAD_ON) {
      text += " (program \(glow_pad_info(pad, Int32(GPAD_VERSION))), \(glow_pad_info(pad, Int32(GPAD_PACKETS))) packets)"
    }
    return text
  }

  private static func keysDetail(_ keys: OpaquePointer) -> String {
    let state = Int32(glow_keys_state(keys))
    if state == Int32(GLOW_KEYS_ASKING) { return "asking what it is" }
    if state == Int32(GLOW_KEYS_SILENT) { return "it answers nothing: its own lights" }
    let serial = String(cString: glow_keys_serial(keys))
    if state == Int32(GLOW_KEYS_OTHER) { return "not a LUMI (\(serial.prefix(3))): left as it is" }
    var text = String(serial.prefix(3))
    let version = String(cString: glow_keys_version(keys))
    if !version.isEmpty { text += " " + version }
    let battery = Int(glow_keys_info(keys, Int32(GLOW_KEYS_BATTERY)))
    if battery >= 0 { text += ", battery \(battery * 100 / 31)%" }
    if state == Int32(GLOW_KEYS_READING) { return text + ", reading its settings" }
    return text + ", \(glow_keys_info(keys, Int32(GLOW_KEYS_WRITTEN))) settings written"
  }

  /// The destination that belongs to a source: the one of its own device, else one of the same name.
  private static func destination(of source: MIDIEndpointRef, named name: String) -> MIDIEndpointRef {
    var entity: MIDIEntityRef = 0
    if MIDIEndpointGetEntity(source, &entity) == noErr, entity != 0, MIDIEntityGetNumberOfDestinations(entity) > 0 {
      let d = MIDIEntityGetDestination(entity, 0)
      if d != 0 { return d }
    }
    for i in 0..<MIDIGetNumberOfDestinations() {
      let d = MIDIGetDestination(i)
      if d != 0 && GlowMIDI.name(of: d) == name { return d }
    }
    return 0
  }

  private static func name(of endpoint: MIDIEndpointRef) -> String {
    var s: Unmanaged<CFString>?
    if MIDIObjectGetStringProperty(endpoint, kMIDIPropertyDisplayName, &s) == noErr, let s = s {
      return s.takeRetainedValue() as String
    }
    return "MIDI source"
  }
}
