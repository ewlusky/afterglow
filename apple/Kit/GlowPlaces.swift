// GlowKit – the effects' own places (Core/include/glowcore.h glow_fx_put): each player has a chain of four effect modules, and
// everything together has one. No player has to stand for them.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation
import GlowCore

/// What stands in which place, on an engine. Somebody says what should stand there (`wear`), and this sees to it: a module is
/// made ready off the main thread, and what stood there is passed by first, so that nothing clicks. Main thread only.
public final class GlowPlaces {
  public static let chain = Int(GLOW_CHAIN)
  public static let count = Int(GLOW_FX_PLACES)

  public struct Want {
    /// A name of its own: the same module can stand in two places with other knobs.
    public let key: String
    public let sound: GlowPackSound
    public let on: Bool
    public init(key: String, sound: GlowPackSound, on: Bool) { (self.key, self.sound, self.on) = (key, sound, on) }
  }

  public let engine: GlowEngine
  /// What a person turned on it, by its key: put on before it is heard.
  public var turned: ((String) -> [String: Double])?
  /// The cables that go into it, by its key: in before it is heard too.
  public var wired: ((String) -> [GlowWire])?
  /// One could not be made: its name and why.
  public var onFailure: ((String, Error) -> Void)?

  private struct Held { let key: String; let hand: GlowHand? }
  private var want = [Want?](repeating: nil, count: GlowPlaces.count)
  private var held = [Held?](repeating: nil, count: GlowPlaces.count)
  /// Being exchanged.
  private var busy = [Bool](repeating: false, count: GlowPlaces.count)
  /// Could not be made: not tried again and again.
  private var failed = Set<String>()
  /// How often the engine had no room for one just then.
  private var refused = [Int](repeating: 0, count: GlowPlaces.count)
  private let work = DispatchQueue(label: "com.evanlusky.glow.places", qos: .userInitiated)
  /// Longer than an effect takes to be passed by (ag_engine.c ins_run: 5 ms), with the buffers between.
  private static let pause = 0.06

  public init(engine: GlowEngine) { self.engine = engine }

  /// Everything as it should stand; places past the end are empty.
  public func wear(_ all: [Want?]) {
    for p in 0..<GlowPlaces.count {
      want[p] = p < all.count ? all[p] : nil
      step(p)
    }
  }

  /// A hand on the one of that name, while it stands.
  public func hand(_ key: String) -> GlowHand? { held.lazy.compactMap { $0 }.first { $0.key == key }?.hand }
  /// Every one's knobs as `turned` says now.
  public func wearKnobs() { for case let h? in held { h.hand?.wear(turned?(h.key) ?? [:]) } }
  /// Every one's cables as `wired` says now.
  public func wire() { for case let h? in held { h.hand?.wire(wired?(h.key) ?? []) } }

  private func step(_ p: Int) {
    guard !busy[p] else { return }
    let next = want[p]
    if next?.key == held[p]?.key {
      if let w = next { engine.set(GS_FX_OFF, p, w.on ? 0 : 1) }
      return
    }
    if let w = next, failed.contains(w.key) { return }
    busy[p] = true
    let was = held[p] != nil
    engine.set(GS_FX_OFF, p, 1)
    let quiet = DispatchTime.now() + (was ? GlowPlaces.pause : 0)
    guard let w = next else {
      DispatchQueue.main.asyncAfter(deadline: quiet) { [weak self] in
        guard let self = self else { return }
        self.engine.clear(place: p)
        self.held[p] = nil
        self.busy[p] = false
        self.step(p)
      }
      return
    }
    work.async { [weak self] in
      let made = Result { try GlowLibrary.prepare(w.sound) }
      DispatchQueue.main.asyncAfter(deadline: max(quiet, .now())) { self?.stand(made, w, p) }
    }
  }

  private func stand(_ made: Result<GlowReady, Error>, _ w: Want, _ p: Int) {
    busy[p] = false
    // (another was wanted meanwhile)
    guard want[p]?.key == w.key else { return step(p) }
    do {
      let ready = try made.get(), hand = ready.hand
      hand?.wear(turned?(w.key) ?? [:])
      hand?.wire(wired?(w.key) ?? [])
      guard engine.put(ready, place: p) else {
        refused[p] += 1
        guard refused[p] < 5 else { throw GlowLibrary.Failure("the engine did not take it") }
        // (too much is on its way to it, or it does not play yet: what stood there still does, and it is asked again)
        DispatchQueue.main.asyncAfter(deadline: .now() + 1) { [weak self] in self?.step(p) }
        return
      }
      held[p] = Held(key: w.key, hand: hand)
      refused[p] = 0
    } catch {
      refused[p] = 0
      failed.insert(w.key)
      engine.clear(place: p)
      held[p] = nil
      onFailure?(w.sound.name, error)
    }
    step(p)
  }
}

public extension GlowEngine {
  /// Nothing in that place any more.
  @discardableResult
  func clear(place: Int) -> Bool { glow_fx_clear(raw, Int32(place)) != 0 }
}
