// SynthKit's tests - the plug-in as AUM or GarageBand opens it: found by its component, run by iOS in a process of its
// own, played and saved from here.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import XCTest
import AVFoundation
import CoreAudioKit
@testable import SynthKit

final class PluginTests: XCTestCase {
  func testAHostOpensThePlugin() throws {
    // iOS looks through a freshly installed app for plug-ins in its own time
    let manager = AVAudioUnitComponentManager.shared()
    let found = expectation(for: NSPredicate { _, _ in !manager.components(matching: SynthAudioUnit.component).isEmpty }, evaluatedWith: nil)
    wait(for: [found], timeout: 120)
    let component = try XCTUnwrap(manager.components(matching: SynthAudioUnit.component).first)
    XCTAssertEqual(component.name, "ATELIER Synth")
    XCTAssertEqual(component.manufacturerName, "Evan Lusky")
    XCTAssertTrue(component.hasMIDIInput)

    let made = expectation(description: "the plug-in opens")
    var opened: Result<AVAudioUnit, Error>?
    AVAudioUnit.instantiate(with: SynthAudioUnit.component, options: .loadOutOfProcess) { node, error in
      opened = node.map { .success($0) } ?? .failure(error ?? CocoaError(.featureUnsupported))
      made.fulfill()
    }
    wait(for: [made], timeout: 60)
    let node = try XCTUnwrap(opened).get(), unit = node.auAudioUnit
    XCTAssertFalse(unit is SynthAudioUnit, "it runs in the extension's process, not in this one")

    // its parameters, from there
    let tree = try XCTUnwrap(unit.parameterTree)
    XCTAssertEqual(tree.allParameters.map(\.keyPath), SynthParam.all.map(\.key))
    XCTAssertEqual(tree.allParameters.map(\.value), SynthParam.all.map(\.start))
    XCTAssertTrue(unit.supportsMPE)

    // a note
    let engine = AVAudioEngine()
    engine.attach(node)
    engine.connect(node, to: engine.outputNode, format: SynthAudioUnit.format)
    try engine.enableManualRenderingMode(.offline, format: SynthAudioUnit.format, maximumFrameCount: 512)
    try engine.start()
    let buffer = try XCTUnwrap(AVAudioPCMBuffer(pcmFormat: engine.manualRenderingFormat, frameCapacity: 512))
    func loudest(_ blocks: Int) throws -> Float {
      var most: Float = 0
      for _ in 0..<blocks {
        XCTAssertEqual(try engine.renderOffline(512, to: buffer), .success)
        for i in 0..<Int(buffer.frameLength) { most = max(most, abs(buffer.floatChannelData![0][i])) }
      }
      return most
    }
    XCTAssertEqual(try loudest(4), 0)
    let midi = try XCTUnwrap(unit.scheduleMIDIEventBlock)
    midi(AUEventSampleTimeImmediate, 0, 3, [0x90, 69, 127])
    XCTAssertGreaterThan(try loudest(40), 0.01, "it sounds")
    midi(AUEventSampleTimeImmediate, 0, 3, [0x80, 69, 0])
    _ = try loudest(100)
    XCTAssertEqual(try loudest(4), 0, "and ends")

    // what a project keeps, there and back
    var patch = SynthPatch(name: "Kept", values: SynthParam.all.map { $0.turn(0.25) })
    patch.routes[3] = SynthRoute(try XCTUnwrap(SynthSource.named("press")), to: try XCTUnwrap(SynthTarget.named("filter1.cutoff")), depth: 2.5)
    var state = try XCTUnwrap(unit.fullState)
    let key = "synth-patch"
    XCTAssertEqual(try SynthPatch(data: try XCTUnwrap(state[key] as? Data)), SynthPatch())
    state[key] = patch.data()
    unit.fullState = state
    XCTAssertEqual(try SynthPatch(data: try XCTUnwrap(unit.fullState?[key] as? Data)), patch)

    // its sounds in the host's own list: ours, and those that a person keeps from there
    XCTAssertEqual(unit.factoryPresets?.map(\.name), FaceSound.all.map(\.name))
    func plays(_ name: String) { wait(for: [expectation(for: NSPredicate { _, _ in (unit.fullState?[key] as? Data).flatMap { try? SynthPatch(data: $0) }?.name == name }, evaluatedWith: nil)], timeout: 30) }
    unit.currentPreset = unit.factoryPresets?[1]
    plays("Copper Bass")
    XCTAssertTrue(unit.supportsUserPresets)
    let kept = AUAudioUnitPreset()
    (kept.name, kept.number) = ("From a host", -1)
    try unit.saveUserPreset(kept)
    let there = try XCTUnwrap(unit.userPresets.first { $0.name == "From a host" }, "\(unit.userPresets.map(\.name))")
    XCTAssertLessThan(there.number, 0)
    unit.currentPreset = unit.factoryPresets?[0]
    plays("Slow Weather")
    unit.currentPreset = there
    plays("From a host")
    try unit.deleteUserPreset(there)
    XCTAssertFalse(unit.userPresets.contains { $0.name == "From a host" })

    // its screen
    let shown = expectation(description: "the plug-in's screen")
    unit.requestViewController { screen in
      XCTAssertNotNil(screen)
      shown.fulfill()
    }
    wait(for: [shown], timeout: 60)
    engine.stop()
  }
}
