// GlowKit – Core MIDI: every source there is (USB, Bluetooth, the network, other apps) plays the engine, and ROLI's
// instruments are driven: a Lightpad shows a grid of AFTERGLOW's, a LUMI keyboard lights AFTERGLOW's key and scale.
// An engine of more views than one (a stage) has a driver for a Lightpad in each view after the first, so two
// Lightpads show two tracks at once; `play` gives an instrument a track of its own.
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
  /// What the screens are told of an instrument (GlowSources.swift, where there is no Core MIDI).
  public typealias Kind = GlowSourceKind
  public typealias Shows = GlowShows
  public typealias Source = GlowSource

  public private(set) var sources: [Source] = []
  /// Called on the main thread when sources came or went, or what one shows changed.
  public var onChange: (() -> Void)?
  /// Called on the main thread when the Lightpad's side button was tapped: the app's next track.
  public var onSide: (() -> Void)?
  /// The same, with the Lightpad it was (a stage: REC for the loop of that pad's own track). When this is set and
  /// the pad is known, `onSide` is not called.
  public var onSideOf: ((Source) -> Void)?
  /// The chord pad, for an app that has one: every Lightpad can be turned over to it (`turn`). Then a side button that is
  /// held for half a second is `onHoldOf` while it is still down, and what is `onSide` or `onSideOf` is a shorter press, told
  /// as it is let go.
  public var quads: GlowQuads? {
    didSet { for pad in pads { glow_pad_quads(pad, quads?.raw) } }
  }
  /// What Lightpads move knobs with (`steer`): kept as long as the pads are.
  public var steers: [GlowSteer] = []
  /// (with nil for a pad that has not told which one it is)
  public var onHoldOf: ((Source?) -> Void)?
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
    /// The driver Core MIDI names for its device ("" none): says whether it comes by cable or by Bluetooth.
    let driver: String

    init(endpoint: MIDIEndpointRef, id: Int32, name: String, kind: Kind, context: UnsafeMutablePointer<glow_au_source>, wire: OpaquePointer?, from: Int32, cable: OpaquePointer?,
         driver: String) {
      self.endpoint = endpoint
      self.id = id
      self.name = name
      self.kind = kind
      self.context = context
      self.wire = wire
      self.from = from
      self.cable = cable
      self.driver = driver
    }
  }

  private let engine: GlowEngine
  private var client: MIDIClientRef = 0
  private var inPort: MIDIPortRef = 0
  private var outPort: MIDIPortRef = 0
  private var links: [Link] = []
  /// The Lightpads' drivers (glow_pad: one Lightpad a view of the engine), shared by the cables: a cable takes one
  /// for each Lightpad it finds. An engine of one view has one, in that view, and the pad shows the screen's grid;
  /// an engine of more has one in every view but the first, which stays the screens' own.
  private var pads: [OpaquePointer] = []
  /// The number the last source was given (2 up to the screen's own surfaces, GlowEngine.surfaceSources; the screen
  /// has 1): the one longest unused comes next.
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
    let views = engine.views > 1 ? Array(1..<engine.views) : [0]
    for view in views {
      if let pad = glow_pad_new_at(engine.raw, Int32(view)) { pads.append(pad) }
    }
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
    for pad in pads { glow_pad_free(pad) }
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
    // (the number may have been another instrument's, with a track of its own: this one starts on the selected track)
    glow_source_track(engine.raw, from, -1)
    // (how long its notes wait is counted under the link it comes over: a cable's apart from Bluetooth's)
    let driver = GlowMIDI.driver(of: e)
    engine.source(from, link: GlowMIDI.link(ofDriver: driver))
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
      cable = glow_cable_new(engine.raw, pads.first, from, Int32(named))
      if let cable = cable {
        for pad in pads.dropFirst() { glow_cable_more(cable, pad) }
      }
    }
    var uid: Int32 = 0
    MIDIObjectGetIntegerProperty(e, kMIDIPropertyUniqueID, &uid)
    links.append(Link(endpoint: e, id: uid != 0 ? uid : Int32(truncatingIfNeeded: index + 1), name: name, kind: kind, context: context, wire: wire, from: from, cable: cable,
                      driver: driver))
  }

  /// The driver that owns a source's device, as Core MIDI names it ("com.apple.AppleMIDIUSBDriver" ...); "" for a
  /// port that has none (another app's).
  private static func driver(of endpoint: MIDIEndpointRef) -> String {
    var s: Unmanaged<CFString>?
    if MIDIObjectGetStringProperty(endpoint, kMIDIPropertyDriverOwner, &s) == noErr, let s = s {
      return s.takeRetainedValue() as String
    }
    return ""
  }

  /// What a driver of that name brings its notes over.
  public static func link(ofDriver driver: String) -> GlowEngine.Link {
    let d = driver.lowercased()
    if d.contains("bluetooth") { return .bluetooth }
    if d.contains("usb") { return .cable }
    return .other
  }

  /// Every source with the driver Core MIDI names for it and the link its notes are counted under: for a screen
  /// that says what the device reports.
  public var drivers: [String] {
    links.map { link in
      let over = GlowMIDI.link(ofDriver: link.driver)
      return link.name + ": " + (link.driver.isEmpty ? "no driver named" : link.driver) + (over == .cable ? " (cable)" : over == .bluetooth ? " (Bluetooth)" : " (other)")
    }
  }

  /// A number no source has, the one that was given up longest ago. (More sources at once than there are numbers
  /// share the last.)
  private func nextFrom() -> Int32 {
    let last = GlowEngine.surfaceSources.lowerBound - 1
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
      if flags & Int32(GLOW_PAD_SIDE) != 0 { sideButton(link, cable) }
      if flags & Int32(GLOW_PAD_HELD) != 0 { sideHeld(link, cable) }
      if flags & Int32(GLOW_PAD_CHANGED) != 0 { changed = true }
      if let keys = glow_cable_keys(cable), Int32(glow_keys_state(keys)) == Int32(GLOW_KEYS_ON) {
        let serial = String(cString: glow_keys_serial(keys))
        if link.remembered != serial {
          link.remembered = serial
          GlowMIDI.remember(keys)
        }
      }
    }
    quads?.look()                                      // (fingers on a Lightpad may have altered it)
    for s in steers { s.look() }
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
    GlowSource.found(on: link.cable, attached: link.attached, wayBack: link.destination != 0, id: link.id, name: link.name, kind: link.kind,
                     port: link.from)
  }

  /// A side button on this port was tapped: each Lightpad it was is told of, by the place of its driver on the cable.
  private func sideButton(_ link: Link, _ cable: OpaquePointer) {
    guard let told = onSideOf else {
      onSide?()
      return
    }
    let which = whose(glow_cable_sided(cable), on: link, cable)
    which.forEach(told)
    if which.isEmpty { onSide?() }
  }

  private func sideHeld(_ link: Link, _ cable: OpaquePointer) {
    let which = whose(glow_cable_held(cable), on: link, cable)
    if which.isEmpty { onHoldOf?(nil) } else { which.forEach { onHoldOf?($0) } }
  }

  /// The Lightpads of a cable's drivers, a bit each.
  private func whose(_ which: Int32, on link: Link, _ cable: OpaquePointer) -> [Source] {
    let now = GlowMIDI.instruments(on: link)
    return (0..<Int32(GLOW_CABLE_PADS)).filter { which & (1 << $0) != 0 }.compactMap { GlowSource.sided(now, port: link.from, cable: cable, place: $0) }
  }

  /// A Lightpad shows the chord pad (`quads`) in place of its grid, or its grid again.
  public func turn(_ source: Source, on: Bool) {
    GlowSource.turn(source, on: on, cable: links.first { $0.from == source.port }?.cable)
  }

  /// Behind a Lightpad's grid lies one of `steers`, or the chord pad again.
  public func steer(_ source: Source, by steer: GlowSteer?) {
    GlowSource.steer(source, by: steer?.raw, cable: links.first { $0.from == source.port }?.cable)
  }

  /// An instrument plays `track` from now on, whichever track is selected, and shows it on its own lights; nil: the
  /// selected track again (`selected` says which that is). GlowStage's `seat` is given this.
  public func play(_ source: Source, track: Int?, selected: Int) {
    GlowSource.play(source, track: track, selected: selected, engine: engine.raw, cable: links.first { $0.from == source.port }?.cable)
  }

  /// An instrument becomes a control for hardware (AG_HUB, ADR-001 D7): its notes do not play; its bend, CC 74 and
  /// pressure drive the three AGM_* destinations (app/glow_hub.gen.h; -1: an axis not used; all -1: its notes play
  /// again). GlowStage's `drive` is given this.
  public func drive(_ source: Source, x: Int = -1, y: Int = -1, z: Int = -1) {
    GlowSource.drive(source, x: x, y: y, z: z, engine: engine.raw)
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
