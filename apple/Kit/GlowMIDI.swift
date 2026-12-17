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

  /// One connected source: what Core MIDI's thread knows of it, and its driver if it has one.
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
    /// A LUMI's driver (glow_keys).
    var keys: OpaquePointer?
    var attached = false
    var remembered = false

    init(endpoint: MIDIEndpointRef, id: Int32, name: String, kind: Kind, context: UnsafeMutablePointer<glow_au_source>, wire: OpaquePointer?) {
      self.endpoint = endpoint
      self.id = id
      self.name = name
      self.kind = kind
      self.context = context
      self.wire = wire
    }
  }

  private let engine: GlowEngine
  private var client: MIDIClientRef = 0
  private var inPort: MIDIPortRef = 0
  private var outPort: MIDIPortRef = 0
  private var links: [Link] = []
  /// The Lightpad's driver (glow_pad: one Lightpad an engine) and the source it drives.
  private var pad: OpaquePointer?
  private var padLink: Link?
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
      if let keys = link.keys { glow_keys_free(keys) }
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

  /// What a source of this name is taken for.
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
    // one Lightpad is driven (the engine holds one driver): the first there is
    if padLink == nil, let first = links.first(where: { $0.kind == .lightpad && $0.destination != 0 }) { padLink = first }
    if let link = padLink, !link.attached, let pad = pad, outPort != 0 {
      glow_pad_attach(pad, ms)
      link.attached = true
    }
    for link in links where link.kind == .lumi && !link.attached && link.destination != 0 && outPort != 0 {
      if link.keys == nil { link.keys = glow_keys_new(engine.raw) }
      if let keys = link.keys {
        glow_keys_attach(keys, ms)
        link.attached = true
      }
    }
    keepTime()
    publish()
  }

  private func connect(_ e: MIDIEndpointRef, index: Int) {
    let name = GlowMIDI.name(of: e)
    let kind = GlowMIDI.kind(of: name)
    let wire: OpaquePointer? = (kind == .lightpad || kind == .lumi) ? glow_sx_new() : nil
    let context = UnsafeMutablePointer<glow_au_source>.allocate(capacity: 1)
    context.initialize(to: glow_au_source(g: engine.raw, port: GlowPort.midi.rawValue, pad: (kind == .lightpad || kind == .surface) ? 1 : 0, sx: wire))
    guard MIDIPortConnectSource(inPort, e, UnsafeMutableRawPointer(context)) == noErr else {
      if let wire = wire { glow_sx_free(wire) }
      context.deallocate()
      return
    }
    var uid: Int32 = 0
    MIDIObjectGetIntegerProperty(e, kMIDIPropertyUniqueID, &uid)
    links.append(Link(endpoint: e, id: uid != 0 ? uid : Int32(truncatingIfNeeded: index + 1), name: name, kind: kind, context: context, wire: wire))
  }

  private func disconnect(_ link: Link, ms: UInt32) {
    MIDIPortDisconnectSource(inPort, link.endpoint)
    if link === padLink {
      if let pad = pad { glow_pad_detach(pad, ms) }
      padLink = nil
    }
    if let keys = link.keys {
      glow_keys_detach(keys, ms)
      glow_keys_free(keys)
      link.keys = nil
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
      guard let wire = link.wire else { continue }
      while true {
        let n = glow_sx_take(wire, &buffer, room)
        if n <= 0 { break }
        if link === padLink, let pad = pad {
          glow_pad_rx(pad, buffer, n, ms)
        } else if let keys = link.keys {
          glow_keys_rx(keys, buffer, n, ms)
        }
      }
    }
    if let pad = pad {
      if let link = padLink, link.attached {
        for _ in 0..<8 {
          let n = glow_pad_next(pad, ms, &buffer, room)
          if n <= 0 { break }
          _ = glow_au_send(outPort, link.destination, buffer, n)
        }
      }
      let flags = glow_pad_tick(pad, ms, Int32(tracks))
      if flags & Int32(GLOW_PAD_SIDE) != 0 { onSide?() }
      if flags & Int32(GLOW_PAD_CHANGED) != 0 { changed = true }
    }
    for link in links {
      guard let keys = link.keys, link.attached else { continue }
      for _ in 0..<8 {
        let n = glow_keys_next(keys, ms, &buffer, room)
        if n <= 0 { break }
        _ = glow_au_send(outPort, link.destination, buffer, n)
      }
      if glow_keys_tick(keys, ms) != 0 { changed = true }
      if !link.remembered && Int32(glow_keys_state(keys)) == Int32(GLOW_KEYS_ON) {
        link.remembered = true
        GlowMIDI.remember(keys)
      }
    }
    if changed || ms &- published >= 1000 { publish() }
  }

  /// A LUMI keeps what it is given, so what it had when it first linked is kept here: a person's own colours, scale
  /// and modes can be put back from it.
  private static func remember(_ keys: OpaquePointer) {
    let serial = String(cString: glow_keys_serial(keys))
    let key = "lumi.found." + serial
    if serial.isEmpty || UserDefaults.standard.dictionary(forKey: key) != nil { return }
    var found: [String: Int] = [:]
    for item in [2, 3, 20, 22, 27, 34, 35, 100, 107, 114, 121] {
      let v = Int(glow_keys_found(keys, Int32(item)))
      if v != -1000 { found[String(item)] = v }       // (GLOW_KEYS_UNKNOWN: it did not tell)
    }
    if !found.isEmpty { UserDefaults.standard.set(found, forKey: key) }
  }

  private func publish() {
    published = GlowMIDI.nowMs()
    let made = links.map { link -> Source in
      var shows = Shows.plays
      var detail = ""
      switch link.kind {
      case .lightpad:
        if link === padLink, link.attached, let pad = pad {
          shows = Shows(rawValue: Int32(glow_pad_shows(pad))) ?? .plays
          detail = GlowMIDI.padDetail(pad)
        } else {
          detail = link.destination == 0 ? "no way back to it: its own lights" : "a second Lightpad: its own lights for now"
        }
      case .lumi:
        if let keys = link.keys, link.attached {
          shows = Shows(rawValue: Int32(glow_keys_shows(keys))) ?? .plays
          detail = GlowMIDI.keysDetail(keys)
        } else {
          detail = "no way back to it: its own lights"
        }
      case .surface:
        detail = "every channel a finger"
      case .keyboard:
        detail = ""
      }
      return Source(id: link.id, name: link.name, kind: link.kind, shows: shows, detail: detail)
    }
    if made != sources {
      sources = made
      onChange?()
    }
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
