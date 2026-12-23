// SynthKit's tests - the plug-in as AUM or GarageBand opens it: found by its component, run by iOS in a process of its
// own, played and saved from here. And a picture of its screen.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import XCTest
import AVFoundation
import CoreAudioKit
import SwiftUI
import SynthKit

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

    // its screen
    let shown = expectation(description: "the plug-in's screen")
    unit.requestViewController { screen in
      XCTAssertNotNil(screen)
      shown.fulfill()
    }
    wait(for: [shown], timeout: 60)
    engine.stop()
  }

  /// SYNTH_SHOT=FOLDER: the proof screen as a person sees it, upright and wide, in pictures (synth.yml prints them).
  @MainActor func testAPictureOfTheScreen() throws {
    guard let folder = ProcessInfo.processInfo.environment["SYNTH_SHOT"] else { throw XCTSkip("no folder for pictures") }
    let unit = try SynthAudioUnit(componentDescription: SynthAudioUnit.component, options: [])
    let cutoff = try XCTUnwrap(SynthTarget.named("filter1.cutoff")), pitch = try XCTUnwrap(SynthTarget.named("voice.pitch"))
    unit.set(SynthRoute(try XCTUnwrap(SynthSource.named("press")), to: cutoff, depth: 2.5), at: 0)
    unit.set(SynthRoute(try XCTUnwrap(SynthSource.named("lfo1")), bothWays: true, by: SynthSource.named("press"), to: pitch, depth: 0.5), at: 1)
    let scenes = UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }
    let scene = try XCTUnwrap(scenes.first)
    for (name, size) in [("phone", CGSize(width: 402, height: 874)), ("plugin", CGSize(width: 1024, height: 560))] {
      let window = UIWindow(windowScene: scene)
      window.frame = CGRect(origin: .zero, size: size)
      window.rootViewController = UIHostingController(rootView: SynthView(model: SynthModel(unit: unit)).preferredColorScheme(.dark))
      window.overrideUserInterfaceStyle = .dark
      window.isHidden = false
      RunLoop.main.run(until: Date().addingTimeInterval(1))
      let picture = UIGraphicsImageRenderer(bounds: window.bounds).image { _ in _ = window.drawHierarchy(in: window.bounds, afterScreenUpdates: true) }
      try XCTUnwrap(picture.jpegData(compressionQuality: 0.6)).write(to: URL(fileURLWithPath: folder).appendingPathComponent("\(name).jpg"))
      window.isHidden = true
    }
  }
}
