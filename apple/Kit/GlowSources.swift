// GlowKit – the instruments that are connected, as the screens are told of them.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// GlowMIDI (Core MIDI) keeps the ports; what stands behind a port is read here from what drives it (Core/glow_roli.c
// glow_cable): one instrument, or each of ROLI's blocks that are snapped together and share the port. Nothing here
// is Apple's, so this file is also compiled and run where there is no Core MIDI. Main thread only.

import Foundation
import GlowCore

/// What a source is, by its name or, for one of ROLI's blocks, by its serial.
public enum GlowSourceKind: Equatable {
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
public enum GlowShows: Int32, Equatable {
  case nothing = 0
  /// It is being set up; it plays meanwhile.
  case wait = 1
  /// Its lights are AFTERGLOW's.
  case lit = 2
  /// It plays, with its own lights.
  case plays = 3
}

public struct GlowSource: Identifiable, Equatable {
  public let id: Int32
  public let name: String
  public let kind: GlowSourceKind
  public let shows: GlowShows
  /// A line about it for a person: where its set-up is, what it said of itself.
  public let detail: String
  /// Its port's number for the engine (glow_midi_from). Blocks that are snapped together share a port, and so a number.
  public let port: Int32
  /// One of ROLI's blocks says its serial; "" for any other instrument, and until a block has told.
  public let serial: String
  /// More than one instrument plays through its port (blocks snapped together): what they play comes in as one
  /// instrument's, so they all play the same track.
  public let shared: Bool
  /// Snapped to a keyboard: -1 on its left, 1 on its right; 0 not known.
  public let side: Int
  /// A Lightpad that is driven: the view of the engine its driver is in (the pad shows the track that view shows).
  /// -1: not driven.
  public let view: Int
  /// One of ROLI's blocks says how full its battery is, 0 ... 100, and whether it is being charged; -1: it has not
  /// told, or it is no block. The blocks on a cable are asked twice a minute (glow_roli.c CB_AGAIN_MS), and a level
  /// that changed comes as any change of the list does: it is half a minute old at most.
  public let battery: Int
  public let charging: Bool

  public init(id: Int32, name: String, kind: GlowSourceKind, shows: GlowShows, detail: String, port: Int32 = 0, serial: String = "",
              shared: Bool = false, side: Int = 0, view: Int = -1, battery: Int = -1, charging: Bool = false) {
    self.id = id
    self.name = name
    self.kind = kind
    self.shows = shows
    self.detail = detail
    self.port = port
    self.serial = serial
    self.shared = shared
    self.side = side
    self.view = view
    self.battery = battery
    self.charging = charging
  }

  /// Every channel it sends on is a finger.
  public var isPad: Bool { kind == .lightpad || kind == .surface }
  /// What is remembered of it is kept under this: its serial when it told one, else its name.
  public var key: String { serial.isEmpty ? "name:" + name : serial }
}

extension GlowSource {
  /// The instruments a port stands for: one, or each of the blocks snapped together behind it. `cable`: what drives
  /// the blocks on it (glow_cable), nil for a port that is not ROLI's; `attached`: the cable has been given the way
  /// back to it (`wayBack`: there is one). GlowMIDI calls this for each of its ports; so may a host that carries a
  /// port's bytes itself.
  public static func found(on cable: OpaquePointer?, attached: Bool, wayBack: Bool, id: Int32, name: String, kind: GlowSourceKind, port: Int32) -> [GlowSource] {
    guard let cable = cable, attached else {
      let detail = kind == .keyboard ? "" : wayBack ? "" : "no way back to it: its own lights"
      return [GlowSource(id: id, name: name, kind: kind, shows: .plays, detail: detail, port: port)]
    }
    let count = glow_cable_blocks(cable)
    if count == 0 { return [instrument(cable, kind: kind, id: id, name: name, port: port, serial: "", shared: false, side: 0, battery: -1, charging: false)] }
    var all: [GlowSource] = []
    for i in 0..<count {
      var block = glow_block()
      guard glow_cable_block(cable, i, &block) != 0 else { continue }
      let what: GlowSourceKind = block.kind == Int32(GLOW_BLOCK_LIGHTPAD) ? .lightpad : block.kind == Int32(GLOW_BLOCK_LUMI) ? .lumi : .surface
      let word = what == .lightpad ? "Lightpad" : what == .lumi ? "LUMI" : "block"
      // (the port has the name of the block on the cable, ROLI's list has that one first)
      let called = i == 0 ? name : "\(word) on \(name)"
      let number = i == 0 ? id : id &+ (block.index &+ 1) &* 7919
      all.append(instrument(cable, kind: what, id: number, name: called, port: port, serial: text(block.serial), shared: count > 1,
                            side: Int(glow_cable_side(cable, i)), battery: percent(Int(block.battery)), charging: block.charging != 0))
    }
    return all
  }

  /// A block's battery as it tells it (0 ... 31) in hundredths; -1 for anything else.
  static func percent(_ told: Int) -> Int { told >= 0 && told <= 31 ? told * 100 / 31 : -1 }

  private static func instrument(_ cable: OpaquePointer, kind: GlowSourceKind, id: Int32, name: String, port: Int32, serial: String, shared: Bool,
                                 side: Int, battery told: Int, charging plugged: Bool) -> GlowSource {
    var shows = GlowShows.plays
    var detail = ""
    var view = -1
    var battery = told
    var charging = plugged
    switch kind {
    case .lightpad:
      if let pad = driver(of: serial, on: cable) {
        shows = GlowShows(rawValue: Int32(glow_pad_shows(pad))) ?? .plays
        detail = padDetail(pad)
        view = Int(glow_pad_view(pad))
      } else {
        detail = "one Lightpad more than is lit here: its own lights"
      }
    case .lumi:
      if let keys = glow_cable_keys(cable) {
        shows = GlowShows(rawValue: Int32(glow_keys_shows(keys))) ?? .plays
        detail = keysDetail(keys)
        if battery < 0 {                                // (a port that told of no blocks: what the keyboard itself answered)
          battery = percent(Int(glow_keys_info(keys, Int32(GLOW_KEYS_BATTERY))))
          charging = battery >= 0 && glow_keys_info(keys, Int32(GLOW_KEYS_CHARGING)) > 0
        }
      }
    case .surface:
      detail = "every channel a finger"
    case .keyboard:
      break
    }
    if battery >= 0 && kind != .lumi {                  // (a LUMI's line has it already)
      detail += (detail.isEmpty ? "" : ", ") + "battery \(battery)%" + (charging ? ", charging" : "")
    }
    if side != 0 { detail += (detail.isEmpty ? "" : ", ") + (side < 0 ? "snapped to the keyboard's left" : "snapped to the keyboard's right") }
    return GlowSource(id: id, name: name, kind: kind, shows: shows, detail: detail, port: port, serial: serial, shared: shared, side: side, view: view,
                      battery: battery, charging: charging)
  }

  /// The driver of the Lightpad with this serial on a cable; "": the cable's first (a port that has not told what is
  /// on it has one Lightpad at most, by its name).
  private static func driver(of serial: String, on cable: OpaquePointer) -> OpaquePointer? {
    if serial.isEmpty { return glow_cable_pad(cable) }
    for place in 0..<Int32(GLOW_CABLE_PADS) {
      if let pad = glow_cable_pad_at(cable, place), String(cString: glow_cable_pad_serial(cable, place)) == serial { return pad }
    }
    return nil
  }

  /// The Lightpad of a port whose side button was tapped, by its place among the cable's drivers
  /// (glow_cable_sided); nil when the list does not have it.
  public static func sided(_ sources: [GlowSource], port: Int32, cable: OpaquePointer, place: Int32) -> GlowSource? {
    let pads = sources.filter { $0.port == port && $0.kind == .lightpad }
    let serial = String(cString: glow_cable_pad_serial(cable, place))
    if let exact = pads.first(where: { !serial.isEmpty && $0.serial == serial }) { return exact }
    return pads.count == 1 ? pads[0] : nil
  }

  /// This instrument plays `track` from now on, and its own lights show it: a Lightpad that track's grid, a LUMI
  /// that track's sound. nil: the selected track again, as every instrument starts (`selected` says which that is
  /// now, for a Lightpad's lights). Blocks that share a port are all given the same.
  public static func play(_ source: GlowSource, track: Int?, selected: Int, engine: OpaquePointer, cable: OpaquePointer?) {
    glow_source_track(engine, source.port, Int32(track ?? -1))
    if source.view >= 0 { glow_view_at(engine, Int32(source.view), Int32(track ?? selected)) }
    if source.kind == .lumi, let cable = cable { glow_cable_keys_track(cable, Int32(track ?? -1)) }
  }

  /// This instrument becomes a control for hardware (AG_HUB, ADR-001 D7): its notes do not play; its bend, CC 74 and
  /// pressure drive the AGM_* destinations x, y, z (-1: that axis is not used; all -1: it plays its notes again).
  /// GlowMIDI's `drive` is given this.
  public static func drive(_ source: GlowSource, x: Int, y: Int, z: Int, engine: OpaquePointer) {
    glow_source_drive(engine, source.port, Int32(x), Int32(y), Int32(z))
  }

  /// A Lightpad that was offered a chord pad (glow_pad_quads) shows it in place of its grid, or its grid again.
  public static func turn(_ source: GlowSource, on: Bool, cable: OpaquePointer?) {
    guard source.kind == .lightpad, let cable = cable, let pad = driver(of: source.serial, on: cable) else { return }
    glow_pad_turn(pad, on ? 1 : 0)
  }

  /// Behind its grid lies Steer (glow_steer.h) in place of the chord pad, or the chord pad again.
  public static func steer(_ source: GlowSource, by steer: OpaquePointer?, cable: OpaquePointer?) {
    guard source.kind == .lightpad, let cable = cable, let pad = driver(of: source.serial, on: cable) else { return }
    glow_pad_steer(pad, steer)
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

  /// A C array of characters (a block's serial) as text.
  private static func text<T>(_ characters: T) -> String {
    withUnsafeBytes(of: characters) { String(decoding: $0.prefix(while: { $0 != 0 }), as: UTF8.self) }
  }
}
