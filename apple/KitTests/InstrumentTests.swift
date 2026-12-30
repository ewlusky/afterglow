// GlowKit's tests – a module's own files (GlowInstrument.swift): every module of modules/ is read, and what is no module is not.
// Needs nothing of Apple's: it runs on Linux too (linux.sh).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation
import XCTest
import GlowKit

final class InstrumentTests: XCTestCase {
  private var folder: URL {
    URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("modules")
  }
  private func read(_ id: String) throws -> GlowInstrument? {
    let at = folder.appendingPathComponent(id)
    return GlowInstrument(module: try Data(contentsOf: at.appendingPathComponent("module.json")), sounds: try Data(contentsOf: at.appendingPathComponent("sounds.json")))
  }

  func testTheExampleIsRead() throws {
    let m = try XCTUnwrap(try read("atelier.syn.example"))
    XCTAssertEqual(m.id, "atelier.syn.example")
    XCTAssertEqual(m.sounds.map { $0.name }, ["Glass Organ", "Small Bell", "Slow Breath", "Rubber Bass"])
    let ratio = try XCTUnwrap(m.rows.firstIndex { $0.key == "ratio" }), level = try XCTUnwrap(m.rows.firstIndex { $0.key == "level" })
    XCTAssertEqual(m.sounds[1].knobs[ratio], 3.5)
    XCTAssertEqual(m.sounds[1].knobs[level], m.rows[level].def, "what a sound does not say is as the row has it")
    XCTAssertEqual(m.sounds[1].family, "pluck")
    XCTAssertFalse(m.sounds[0].tags.contains("bell"), "what is said of the whole module is not said of each sound: a search would find them all")
    XCTAssertEqual(m.macros.count, 3)
    XCTAssertTrue(m.macros.allSatisfy { $0 < 0 || !m.rows[$0].steps })
    XCTAssertEqual(m.colours.count, 2)
  }

  func testEveryModuleIsRead() throws {
    let all = try FileManager.default.contentsOfDirectory(atPath: folder.path).filter { FileManager.default.fileExists(atPath: folder.appendingPathComponent($0 + "/module.json").path) }
    XCTAssertFalse(all.isEmpty)
    for id in all {
      let text = try String(contentsOf: folder.appendingPathComponent(id + "/module.json"), encoding: .utf8)
      let m = try read(id)
      if text.range(of: "\"kind\"\\s*:\\s*\"sound\"\\s*,\\s*\"family\"", options: .regularExpression) != nil { XCTAssertNotNil(m, id) }
      for s in m?.sounds ?? [] { XCTAssertEqual(s.knobs.count, m?.rows.count, id) }
    }
  }

  func testWhatIsNoModuleIsNotRead() {
    XCTAssertNil(GlowInstrument(module: Data("{}".utf8), sounds: Data("{}".utf8)))
    XCTAssertNil(GlowInstrument(module: Data(), sounds: Data()))
  }
}
