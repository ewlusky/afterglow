// SynthKit's tests - the synth's screen on a device: its letters, its light, its fingers and what it says aloud. And
// pictures of it. What it does whatever draws it is in FaceTests.swift.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import XCTest
import MetalKit
import SwiftUI
import SynthCore
@testable import SynthKit

@MainActor final class ScreenTests: XCTestCase {
  private var window: UIWindow!

  /// The screen in a window of its own, as the app and the plug-in show it, playing `sound`.
  private func open(_ size: CGSize, sound: Int = 0, shelf: SynthShelf? = nil, app: Bool = false, find: (() -> Void)? = nil) throws -> (unit: SynthAudioUnit, view: SynthFaceView) {
    let unit = try SynthAudioUnit(componentDescription: app ? SynthAudioUnit.inApp : SynthAudioUnit.component, options: [])
    unit.patch = FaceSound.all[sound].patch
    unit.shelf = shelf ?? SynthShelf(FileManager.default.temporaryDirectory.appendingPathComponent("synth-no-sounds"))
    let scene = try XCTUnwrap(UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }.first)
    window = UIWindow(windowScene: scene)
    window.frame = CGRect(origin: .zero, size: size)
    window.rootViewController = UIHostingController(rootView: SynthView(model: SynthModel(unit: unit), find: find).preferredColorScheme(.dark))
    window.overrideUserInterfaceStyle = .dark
    window.isHidden = false
    wait(0.3)
    func shown(_ v: UIView) -> SynthFaceView? { v as? SynthFaceView ?? v.subviews.lazy.compactMap(shown).first }
    return (unit, try XCTUnwrap(shown(window)))
  }
  private func wait(_ seconds: Double) { RunLoop.main.run(until: Date().addingTimeInterval(seconds)) }
  /// -> how long it took
  @discardableResult private func until(_ seconds: Double, _ what: String, _ there: () -> Bool) -> Double {
    let from = Date()
    while !there(), Date().timeIntervalSince(from) < seconds { wait(0.05) }
    XCTAssertTrue(there(), what)
    return Date().timeIntervalSince(from)
  }
  /// Until the sound's picture has been measured, and after it those in the list.
  private func settle(_ view: SynthFaceView) {
    until(60, "the sound has a picture") { view.scene.unseenSound == nil && view.scene.dots.contains(where: \.on) }
    wait(0.5)
  }
  override func tearDown() async throws {
    window?.isHidden = true
    window?.rootViewController = nil
    window = nil
  }

  /// Everything is laid out by a table of the letters' widths: here is the font that a device draws them with.
  func testTheLettersAreAsWideAsTheTableSays() throws {
    SynthLetters.open()
    for (weight, name) in SynthLetters.names { XCTAssertEqual(SynthLetters.font(14, weight).fontName, name) }
    for (name, screen) in [("ipad", FacePerson.iPad), ("phone", FacePerson.phone), ("flat", FacePerson.flat)] {
      let p = FacePerson(screen, sound: 2)
      for s in [nil, .waves, .note, .effects] as [FaceSheet?] {
        p.scene.open(s)
        for layer in FaceLayer.allCases {
          for t in p.drawn(layer).texts {
            if t.symbol {
              XCTAssertNotNil(UIImage(systemName: t.string), t.string)
              continue
            }
            for line in t.string.split(separator: "\n") {
              let real = (String(line) as NSString).size(withAttributes: [.font: SynthLetters.font(t.size, t.weight)]).width
              XCTAssertEqual(Double(real), FaceFont.width(String(line), t.size, t.weight), accuracy: 1.5 + 0.03 * Double(real), "\(name): “\(line)”")
            }
          }
        }
      }
    }
  }

  func testTheLightHasItsShader() throws {
    let device = try XCTUnwrap(MTLCreateSystemDefaultDevice(), "no GPU")
    let names = try XCTUnwrap(device.makeDefaultLibrary(), "no shaders in the app").functionNames
    XCTAssertTrue(Set(names).isSuperset(of: ["light_vertex", "light_fragment"]), "\(names)")
  }

  func testItIsSaidAloud() throws {
    let (_, view) = try open(CGSize(width: 1194, height: 834), sound: FaceSound.all.firstIndex { $0.name == "Start here" }!)
    let all = try XCTUnwrap(view.accessibilityElements as? [UIAccessibilityElement])
    XCTAssertGreaterThan(all.count, 50)
    for e in all { XCTAssertFalse(e.accessibilityLabel?.isEmpty ?? true) }
    // (a mover that is chosen stands over the sound's column too, as a heading)
    func named(_ s: String) throws -> UIAccessibilityElement {
      try XCTUnwrap((view.accessibilityElements as? [UIAccessibilityElement])?.first { $0.accessibilityLabel == s && $0.accessibilityTraits != .staticText }, s)
    }
    let mix = try named("Reverb, mix")
    XCTAssertTrue(mix.accessibilityTraits.contains(.adjustable))
    let was = mix.accessibilityValue
    mix.accessibilityIncrement()
    XCTAssertNotEqual(mix.accessibilityValue, was)
    XCTAssertEqual(try named("Keys").accessibilityTraits, .allowsDirectInteraction)
    XCTAssertTrue(try named("Press").accessibilityActivate())
    XCTAssertEqual(view.scene.mover?.key, "press")
    XCTAssertTrue(try named("Press").accessibilityTraits.contains(.selected))
    XCTAssertTrue(view.accessibilityPerformEscape())
    XCTAssertNil(view.scene.mover)
  }

  func testANumberIsWritten() throws {
    let (unit, view) = try open(CGSize(width: 402, height: 874))
    let drive = try XCTUnwrap(SynthParam.named("filter1.drive"))
    view.scene.open(FaceCard.exact(drive.index))
    wait(0.2)
    view.scene.tap(.field)
    let field = try XCTUnwrap(view.subviews.compactMap { $0 as? UITextField }.first)
    XCTAssertEqual(field.text, "0")
    field.text = "7,5"
    XCTAssertFalse(view.textFieldShouldReturn(field))
    XCTAssertEqual(unit.engine.value(drive.id), 7.5)
    XCTAssertNil(view.scene.card)
    until(5, "the field goes with its card") { view.subviews.compactMap { $0 as? UITextField }.isEmpty }
  }

  /// A sound is kept under a name, on the shelf that the plug-in or the app has.
  func testASoundIsKept() throws {
    let shelf = SynthShelf(FileManager.default.temporaryDirectory.appendingPathComponent("synth-screen-\(UUID().uuidString)"))
    defer { try? FileManager.default.removeItem(at: shelf.folder) }
    let (unit, view) = try open(CGSize(width: 402, height: 874), sound: 3, shelf: shelf)
    view.scene.open(FaceCard.sounds)
    wait(0.2)
    view.scene.tap(.button(.keep))
    let field = try XCTUnwrap(view.subviews.compactMap { $0 as? UITextField }.first)
    XCTAssertEqual(field.text, "\(FaceSound.all[3].name) 2")
    field.text = "By the sea"
    field.sendActions(for: .editingChanged)
    XCTAssertEqual(view.scene.naming, "By the sea")
    XCTAssertFalse(view.textFieldShouldReturn(field))
    XCTAssertEqual(shelf.sounds.map(\.name), ["By the sea"])
    XCTAssertEqual(unit.patchName, "By the sea")
    XCTAssertEqual(unit.currentPreset?.name, "By the sea")
    until(5, "the field goes with its card") { view.subviews.compactMap { $0 as? UITextField }.isEmpty }
    view.scene.tap(.button(.undo))
    XCTAssertEqual(shelf.sounds.count, 0)
    XCTAssertEqual(unit.patchName, FaceSound.all[3].name)
  }

  /// The window with the person's files, and a file out of it that becomes a wave.
  func testAFileBecomesAWave() throws {
    let (unit, view) = try open(CGSize(width: 1194, height: 834))
    let there = { self.window.rootViewController?.presentedViewController ?? view.window?.rootViewController?.presentedViewController }
    view.scene.fetch?(0)
    view.scene.fetch?(1)                             // (too soon: the first window is still on its way, and stays the only one)
    until(10, "the window with the files opens") { there() != nil }
    let files = try XCTUnwrap(there() as? UIDocumentPickerViewController)

    let url = FileManager.default.temporaryDirectory.appendingPathComponent("Plucked \(UUID().uuidString.prefix(4)).wav"), name = url.deletingPathExtension().lastPathComponent
    try MadeWave.wav(MadeWave.note(220)).write(to: url)
    view.files.documentPicker(files, didPickDocumentsAt: [url])
    XCTAssertEqual(view.scene.listening, [0: name], "it is for the wave whose button was tapped")
    files.dismiss(animated: false)
    until(10, "the window with the files closes") { there() == nil }
    until(20, "it is a wave") { view.model.waves[0] != nil }
    XCTAssertEqual(unit.patch.waves[0]?.name, name)
    XCTAssertTrue(view.scene.words.contains("its note is A"), view.scene.words)
    XCTAssertEqual(view.scene.edit.choice("osc1.shape"), "Own")
    XCTAssertFalse(FileManager.default.fileExists(atPath: url.path), "the copy is thrown away")

    // of two, one after the other, the second counts, however long each takes
    let slow = FileManager.default.temporaryDirectory.appendingPathComponent("Slow.wav"), quick = FileManager.default.temporaryDirectory.appendingPathComponent("Quick.wav")
    try MadeWave.wav(MadeWave.note(110, seconds: 12)).write(to: slow)
    try MadeWave.wav(MadeWave.table(4), mark: "<!>2048 00000000").write(to: quick)
    view.files.open(slow, for: 0, copy: true)
    view.files.open(quick, for: 0, copy: true)
    until(30, "the second is there") { view.scene.listening.isEmpty }
    wait(1)
    XCTAssertEqual(unit.patch.waves[0]?.name, "Quick")
    view.scene.tap(.button(.undo))
    XCTAssertEqual(unit.patch.waves[0]?.name, name)
  }

  /// The screen stands still while nothing moves, and wakes when a host's note sounds.
  func testItRestsAndWakes() throws {
    let (unit, view) = try open(CGSize(width: 800, height: 560), sound: FaceSound.all.firstIndex { $0.name == "Start here" }!)
    let first = until(60, "the sound has a picture") { view.scene.dots.contains(where: \.on) }
    let measured = until(60, "and so has every sound of ours") { view.scene.unseenSound == nil }, busy = view.frames
    let rests = until(20, "it rests") { view.resting }, drawn = view.frames
    wait(2)
    XCTAssertLessThanOrEqual(view.frames - drawn, 5, "nothing moves, and it draws")
    let made = UnsafeMutablePointer<Float>.allocate(capacity: 1024)
    defer { made.deallocate() }
    synth_midi(unit.engine.raw, 0x90, 60, 100)
    synth_render(unit.engine.raw, made, made + 512, 512)
    let wakes = until(10, "it wakes") { !view.resting && view.scene.sounding }
    print(String(format: "SynthScreen: the sound measured after %.1f s, all of ours %.1f s later; at rest %.1f s and %d frames later, awake after %.2f s", first, measured, rests, drawn - busy, wakes))
  }

  /// The letters of a computer's keyboard are keys in the app; in a host they are the host's.
  func testAComputersKeyboardPlaysTheApp() throws {
    let (_, app) = try open(CGSize(width: 1194, height: 834), app: true)
    XCTAssertTrue(app.isFirstResponder)
    let a = Pressed(), d = Pressed(), q = Pressed(), command = Pressed(), copy = Pressed()
    d.letter.code = .keyboardD
    q.letter.code = .keyboardQ
    command.letter.code = .keyboardLeftGUI
    copy.letter.with = .command
    app.pressesBegan([a, q], with: nil)
    app.pressesBegan([d], with: nil)
    XCTAssertEqual(app.scene.player.notes.values.map(\.key).sorted(), [48, 52])
    app.pressesEnded([a, q], with: nil)
    XCTAssertEqual(app.scene.player.notes.values.map(\.key), [52])
    // with Command down nobody says that a letter came up, nor once another window is in front
    app.pressesBegan([command], with: nil)
    XCTAssertTrue(app.scene.player.notes.isEmpty)
    app.pressesBegan([copy], with: nil)
    XCTAssertTrue(app.scene.player.notes.isEmpty)
    app.pressesEnded([command, copy], with: nil)
    app.pressesBegan([d], with: nil)
    XCTAssertEqual(app.scene.player.notes.values.map(\.key), [52])
    NotificationCenter.default.post(name: UIApplication.willResignActiveNotification, object: nil)
    XCTAssertTrue(app.scene.player.notes.isEmpty)
    app.pressesBegan([d], with: nil)
    // a name is written with the same letters
    app.scene.open(FaceCard.exact(try XCTUnwrap(SynthParam.named("filter1.drive")).index))
    wait(0.2)
    app.scene.tap(.field)
    XCTAssertTrue(app.scene.player.notes.isEmpty)
    let field = try XCTUnwrap(app.subviews.compactMap { $0 as? UITextField }.first)
    XCTAssertTrue(field.isFirstResponder)
    XCTAssertFalse(app.textFieldShouldReturn(field))
    until(5, "the letters are keys again") { app.isFirstResponder }

    let (_, plugged) = try open(CGSize(width: 1194, height: 834))
    XCTAssertFalse(plugged.canBecomeFirstResponder)
  }
  private final class Letter: UIKey {
    var code = UIKeyboardHIDUsage.keyboardA, with: UIKeyModifierFlags = []
    override var keyCode: UIKeyboardHIDUsage { code }
    override var modifierFlags: UIKeyModifierFlags { with }
  }
  private final class Pressed: UIPress {
    let letter = Letter()
    override var key: UIKey? { letter }
  }

  /// The app has a button for instruments, and says who has come; in a host both are the host's.
  func testInstrumentsHaveAButtonInTheApp() throws {
    var asked = 0
    let (_, app) = try open(CGSize(width: 1194, height: 834), find: { asked += 1 })
    XCTAssertNotNil(app.scene.layout.box(.button(.find)))
    app.scene.tap(.button(.find))
    XCTAssertEqual(asked, 1)
    app.model.instruments = ["Pretend Keys"]
    XCTAssertEqual(app.scene.instruments, ["Pretend Keys"])
    let spoken = try XCTUnwrap(app.accessibilityElements as? [UIAccessibilityElement]).first { $0.accessibilityLabel == "Instruments" }
    XCTAssertEqual(spoken?.accessibilityValue, "Pretend Keys")
    window.isHidden = true
    XCTAssertNil(try open(CGSize(width: 1194, height: 834)).view.scene.layout.box(.button(.find)))
  }

  /// SYNTH_SHOT=FOLDER: the screen as a person sees it, in pictures (synth.yml prints them).
  func testPicturesOfTheScreen() throws {
    guard let folder = ProcessInfo.processInfo.environment["SYNTH_SHOT"] else { throw XCTSkip("no folder for pictures") }
    let ipad = CGSize(width: 1194, height: 834)
    let shots: [(String, CGSize, Int, (SynthFaceView) -> Void)] = [
      ("ipad", ipad, 0, { v in
        guard let own = try? SynthWave.read(MadeWave.wav(MadeWave.note(110)), name: "Attic guitar") else { return }
        v.scene.took(.success(own), for: 0, from: "Attic guitar")
      }),
      ("ipad-press", ipad, 0, { v in
        v.scene.choose(FaceMover.all[FaceMover.place("press")])
        guard let keys = v.scene.layout.box(.keys) else { return }
        for (i, x) in [0.2, 0.36, 0.52].enumerated() {
          v.scene.began(i, keys.x + keys.w * x, keys.bottom - 20, now: CACurrentMediaTime())
          for up in [30.0, 90] { v.scene.moved(i, keys.x + keys.w * x, keys.bottom - 20 - up, now: CACurrentMediaTime()) }
        }
      }),
      ("ipad-effects", ipad, 2, { v in
        v.scene.open(FaceSheet.effects)
        v.scene.open(FaceCard.choices(FaceTable.at("delay.note")))
      }),
      ("phone", CGSize(width: 402, height: 874), FaceSound.all.firstIndex { $0.name == "Long Road" }!, { $0.scene.tap(.tab(.note)) }),
      ("plugin", CGSize(width: 800, height: 560), 3, { $0.scene.open(FaceCard.sounds) }),
      ("flat", CGSize(width: 1000, height: 334), 4, { _ in })
    ]
    let shelf = SynthShelf(FileManager.default.temporaryDirectory.appendingPathComponent("synth-shot-\(UUID().uuidString)"))
    defer { try? FileManager.default.removeItem(at: shelf.folder) }
    for (name, from) in [("By the sea", 0), ("Night bus", 1), ("Glass for Two", 4)] {
      var kept = FaceSound.all[from].patch
      (kept.name, kept.like) = (name, FaceSound.all[from].name)
      try shelf.keep(kept)
    }
    let format = UIGraphicsImageRendererFormat()
    format.scale = 2
    for (name, size, sound, pose) in shots {
      let (_, view) = try open(size, sound: sound, shelf: name == "plugin" ? shelf : nil, find: name == "plugin" ? nil : {})
      if name == "ipad" { view.model.instruments = ["Pretend Keys"] }
      pose(view)
      settle(view)
      let picture = UIGraphicsImageRenderer(bounds: window.bounds, format: format).image { _ in _ = window.drawHierarchy(in: window.bounds, afterScreenUpdates: true) }
      try XCTUnwrap(picture.jpegData(compressionQuality: 0.6)).write(to: URL(fileURLWithPath: folder).appendingPathComponent("\(name).jpg"))
      window.isHidden = true
    }
  }
}
