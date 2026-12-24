// SynthKit - the synth's screen on a device: it gives FaceScene (Face/) its size, its fingers and its time, draws what
// FaceScene says with the GPU and with letters, and says it aloud.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// One clock for all of it, which stands still while nothing moves: a synth that is only looked at uses no battery.

import QuartzCore
import UIKit

final class SynthFaceView: UIView, UITextFieldDelegate {
  let scene: FaceScene
  let model: SynthModel
  private let still: FacePane
  private let live: FacePane
  /// Only while a card is open: a pane as large as the screen is memory a plug-in has little of.
  private var card: FacePane?
  private var link: CADisplayLink?
  private var field: UITextField?
  private var asked: (card: FaceCard?, sheet: FaceSheet?, mover: String?) = (nil, nil, nil)
  private var watching: [NSObjectProtocol] = []
  private(set) lazy var files = FaceFiles(self)

  init(model: SynthModel, find: (() -> Void)? = nil) {
    SynthLetters.open()
    self.model = model
    scene = FaceScene(model)
    still = FacePane(.still, scene)
    live = FacePane(.live, scene)
    super.init(frame: .zero)
    backgroundColor = Ink.table.uiColor
    isMultipleTouchEnabled = true
    layoutMargins = .zero                            // (so that UIKit's margins are what the device keeps for itself)
    addSubview(still)
    addSubview(live)
    scene.wake = { [weak self] layer in self?.stale(layer) }
    scene.type = { [weak self] in self?.write() }
    scene.typed = { [weak self] in self?.field?.text }
    scene.calm = UIAccessibility.isReduceMotionEnabled
    model.changed = { [weak self] in self?.scene.refresh() }
    model.beat = { [weak self] in self?.beat() }
    model.quiet = { [weak self] in self?.scene.leave(now: CACurrentMediaTime()) }
    model.plugged = { [weak self] in self?.scene.instruments = self?.model.instruments ?? [] }
    model.come = { [weak self] in self?.scene.load(named: $0) }
    scene.find = find
    _ = files                                        // (it says what the scene is to do for a file, and takes what is dropped)
    scene.tick(CACurrentMediaTime())
    model.plugged()
    watch(UIAccessibility.reduceMotionStatusDidChangeNotification) { $0.scene.calm = UIAccessibility.isReduceMotionEnabled }
    // (the GPU is nobody's in the background, and no finger is on the screen there)
    for gone in [UIApplication.didEnterBackgroundNotification, .NSExtensionHostDidEnterBackground] { watch(gone) { $0.rest() } }
    for back in [UIApplication.willEnterForegroundNotification, .NSExtensionHostWillEnterForeground] { watch(back) { $0.stir() } }
    // (a letter that comes up in front of another window is said to that one)
    watch(UIApplication.willResignActiveNotification) { $0.scene.lettersUp() }
    registerForTraitChanges([UITraitActiveAppearance.self]) { (view: SynthFaceView, _: UITraitCollection) in
      if view.traitCollection.activeAppearance == .inactive { view.scene.lettersUp() }
    }
  }

  required init?(coder: NSCoder) { fatalError("made in code") }

  deinit {
    link?.invalidate()
    watching.forEach { NotificationCenter.default.removeObserver($0) }
  }

  private func watch(_ name: Notification.Name, _ what: @escaping (SynthFaceView) -> Void) {
    watching.append(NotificationCenter.default.addObserver(forName: name, object: nil, queue: .main) { [weak self] _ in
      if let self = self { what(self) }
    })
  }

  // MARK: its size, and its clock

  override func layoutSubviews() {
    super.layoutSubviews()
    var top = safeAreaInsets.top
    // (an iPad's window has its buttons in the corner)
    if #available(iOS 26.0, *) { top = max(top, layoutGuide(for: .margins(cornerAdaptation: .vertical)).layoutFrame.minY) }
    let s = safeAreaInsets
    scene.screen = FaceScreen(w: Double(bounds.width), h: Double(bounds.height), top: Double(top), left: Double(s.left), bottom: Double(s.bottom), right: Double(s.right))
    for pane in [still, live, card].compactMap({ $0 }) { pane.frame = bounds }
  }
  override func safeAreaInsetsDidChange() {
    super.safeAreaInsetsDidChange()
    setNeedsLayout()
  }

  override func didMoveToWindow() {
    super.didMoveToWindow()
    guard window != nil else { return rest() }
    stir()
    becomeFirstResponder()
  }

  /// Its clock stands still.
  var resting: Bool { link?.isPaused ?? true }
  /// How often the clock has struck since the screen was opened.
  private(set) var frames = 0

  private func stale(_ layer: FaceLayer) {
    switch layer {
    case .still: still.stale = true
    case .live: live.stale = true
    case .card: card?.stale = true
    }
    link?.isPaused = false
  }
  private func stir() {
    guard window != nil else { return }
    if link == nil {
      let l = CADisplayLink(target: FaceClock(self), selector: #selector(FaceClock.tick))
      l.preferredFrameRateRange = CAFrameRateRange(minimum: 30, maximum: 60, preferred: 60)
      l.add(to: .main, forMode: .common)
      link = l
    }
    FaceLayer.allCases.forEach(stale)
  }
  private func rest() {
    scene.leave(now: CACurrentMediaTime())
    link?.invalidate()
    link = nil
  }
  /// The screen goes for good.
  func close() {
    rest()
    model.changed = {}
    model.beat = {}
    model.quiet = {}
    model.plugged = {}
    model.come = nil
  }

  /// Now and then while nothing moves: has a note been struck elsewhere, has the line at the top been read long enough?
  private func beat() {
    guard let link = link, link.isPaused else { return }
    scene.tick(CACurrentMediaTime())
    if scene.moving { link.isPaused = false }
  }

  fileprivate func tick() {
    frames += 1
    model.look()
    scene.tick(CACurrentMediaTime())
    if scene.moving { live.stale = true }
    if (scene.card != nil) != (card != nil) { lay() }
    let panes = [still, live, card].compactMap { $0 }, drawn = panes.contains(where: \.stale)
    for pane in panes where pane.stale { pane.draw() }
    if !scene.typing, field != nil { putAway() }
    picture()
    if drawn { tellOfChange() }
    if !scene.moving, !panes.contains(where: \.stale) { link?.isPaused = true }
  }

  private func lay() {
    if scene.card != nil {
      let pane = FacePane(.card, scene)
      pane.frame = bounds
      addSubview(pane)
      card = pane
    } else {
      card?.removeFromSuperview()
      card = nil
    }
  }

  // MARK: the sound's picture

  /// Measured where it holds nobody up, one at a time: while a finger drags, the next is of the sound as it is then.
  /// (Someone waits for it. As `.utility` work it stood still for a minute on a simulator that was busy starting up)
  private static let desk = DispatchQueue(label: "synth.picture", qos: .userInitiated)
  private var measuring = false

  private func picture() {
    guard !measuring else { return }
    guard let look = scene.look() else { return offer() }
    measuring = true
    SynthFaceView.desk.async { [weak self] in
      let made = look.made().map { (plain: FaceLook.dots($0.plain), with: $0.with.map { FaceLook.dots($0) }) }
      DispatchQueue.main.async { [weak self] in
        guard let self = self else { return }
        self.measuring = false
        if let made = made { self.scene.took(made) }
        self.offer()
      }
    }
  }
  /// The sounds in the list, one after the other, once there is nothing else to measure.
  private func offer() {
    guard !measuring, let next = scene.unseenSound else { return }
    measuring = true
    SynthFaceView.desk.async { [weak self] in
      let dots = FaceLook.small(next)
      DispatchQueue.main.async { [weak self] in
        guard let self = self else { return }
        self.measuring = false
        self.scene.took(next, dots)
        self.picture()
      }
    }
  }

  // MARK: fingers

  private var numbers: [ObjectIdentifier: Int] = [:]
  private var fingers = 0

  override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
    if field == nil, !isFirstResponder { becomeFirstResponder() }
    for t in touches {
      let at = t.location(in: self)
      fingers += 1
      numbers[ObjectIdentifier(t)] = fingers
      scene.began(fingers, Double(at.x), Double(at.y), now: t.timestamp)
    }
  }
  override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
    for t in touches {
      let at = t.location(in: self)
      if let n = numbers[ObjectIdentifier(t)] { scene.moved(n, Double(at.x), Double(at.y), now: t.timestamp) }
    }
  }
  override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { lift(touches, taken: false) }
  override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { lift(touches, taken: true) }
  private func lift(_ touches: Set<UITouch>, taken: Bool) {
    for t in touches { if let n = numbers.removeValue(forKey: ObjectIdentifier(t)) { scene.ended(n, now: t.timestamp, taken: taken) } }
  }

  // MARK: a computer's keyboard

  /// (in a host it is the host's: many have keys of their own on it)
  override var canBecomeFirstResponder: Bool { model.alone }
  override func pressesBegan(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
    letters(presses, down: true) { super.pressesBegan($0, with: event) }
  }
  override func pressesEnded(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
    letters(presses, down: false) { super.pressesEnded($0, with: event) }
  }
  override func pressesCancelled(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
    letters(presses, down: false) { super.pressesCancelled($0, with: event) }
  }
  private func letters(_ presses: Set<UIPress>, down: Bool, others: (Set<UIPress>) -> Void) {
    // (a Mac doesn't say of a letter that it came up while Command was down: a note would stay for ever)
    if down, presses.contains(where: { $0.key.map { $0.modifierFlags.contains(.command) || $0.keyCode == .keyboardLeftGUI || $0.keyCode == .keyboardRightGUI } ?? false }) { scene.lettersUp() }
    let left = presses.filter { p in
      guard let key = p.key, !down || key.modifierFlags.isDisjoint(with: [.command, .control, .alternate]) else { return true }
      return !scene.letter(key.keyCode.rawValue, down: down)
    }
    if !left.isEmpty { others(left) }
  }

  // MARK: a number is written, or a name

  private func write() {
    guard field == nil, let what = scene.writes, let box = scene.layout.box(.field) else { return }
    let f = UITextField(frame: box.rect)
    f.font = SynthLetters.font(20, .semibold)
    f.textColor = Ink.onLight.uiColor
    f.tintColor = Ink.onLight.uiColor
    f.text = what.text
    f.keyboardType = what.number ? .numbersAndPunctuation : .default
    f.autocapitalizationType = what.number ? .none : .words
    f.returnKeyType = .done
    f.autocorrectionType = .no
    f.spellCheckingType = .no
    f.accessibilityLabel = what.label
    f.delegate = self
    f.addAction(UIAction { [weak self, weak f] _ in if !what.number { self?.scene.wrote(f?.text ?? "") } }, for: .editingChanged)
    addSubview(f)
    field = f
    scene.typing = true
    f.becomeFirstResponder()
    f.selectAll(nil)
  }
  private func putAway() {
    let f = field
    field = nil
    f?.resignFirstResponder()
    f?.removeFromSuperview()
    becomeFirstResponder()
  }
  func textFieldShouldReturn(_ f: UITextField) -> Bool {
    scene.entered(f.text ?? "")
    return false
  }
  /// The keyboard was put away by its own key: what is written counts.
  func textFieldDidEndEditing(_ f: UITextField) {
    guard f === field, scene.typing else { return }
    scene.put(f.text ?? "")
    scene.typing = false
  }

  // MARK: said aloud

  private var elements: [FaceItem: FaceElement] = [:]

  override var isAccessibilityElement: Bool {
    get { false }
    set {}
  }
  override var accessibilityElements: [Any]? {
    get {
      var kept: [FaceItem: FaceElement] = [:], all: [Any] = []
      let over = scene.card != nil
      for t in scene.layout.things where t.shown && t.card == over && scene.spoken(t.item) != nil {
        let e = elements[t.item] ?? FaceElement(t.item, self)
        e.accessibilityFrameInContainerSpace = t.box.cut(t.clip).rect
        kept[t.item] = e
        all.append(e)
      }
      elements = kept
      if let f = field { all.append(f) }
      return all
    }
    set {}
  }
  override func accessibilityScroll(_ way: UIAccessibilityScrollDirection) -> Bool {
    let page: String?
    switch way {
    case .left, .next: page = scene.page(across: true, 1)
    case .right, .previous: page = scene.page(across: true, -1)
    case .up: page = scene.page(across: false, 1)
    case .down: page = scene.page(across: false, -1)
    @unknown default: page = nil
    }
    guard let there = page else { return false }
    UIAccessibility.post(notification: .pageScrolled, argument: there)
    return true
  }
  override func accessibilityPerformEscape() -> Bool { scene.back() }

  /// Something has opened or closed: VoiceOver looks round again.
  private func tellOfChange() {
    guard UIAccessibility.isVoiceOverRunning else { return }
    let now = (card: scene.card, sheet: scene.sheet, mover: scene.mover?.key)
    if now.card != asked.card || now.sheet != asked.sheet || now.mover != asked.mover {
      let opened = now.card != nil && now.card != asked.card || now.sheet != nil && now.sheet != asked.sheet
      asked = now
      UIAccessibility.post(notification: .layoutChanged, argument: opened ? accessibilityElements?.first : nil)
    }
  }
}

/// (a display link holds on to whom it calls)
@MainActor private final class FaceClock: NSObject {
  private weak var view: SynthFaceView?
  init(_ view: SynthFaceView) { self.view = view }
  @objc func tick() { view?.tick() }
}

/// One thing on the screen, for someone who hears it.
private final class FaceElement: UIAccessibilityElement {
  private let item: FaceItem
  private weak var view: SynthFaceView?
  private var spoken: FaceScene.Spoken? { view?.scene.spoken(item) }

  init(_ item: FaceItem, _ view: SynthFaceView) {
    self.item = item
    self.view = view
    super.init(accessibilityContainer: view)
  }

  override var accessibilityLabel: String? {
    get { spoken?.name }
    set {}
  }
  override var accessibilityValue: String? {
    get { spoken?.value }
    set {}
  }
  override var accessibilityHint: String? {
    get { spoken?.hint }
    set {}
  }
  override var accessibilityTraits: UIAccessibilityTraits {
    get {
      guard let s = spoken else { return .none }
      if item == .keys || item == .button(.tap) { return .allowsDirectInteraction }
      var t: UIAccessibilityTraits = s.still ? .staticText : s.turns ? .adjustable : .button
      if s.on { t.insert(.selected) }
      return t
    }
    set {}
  }
  override func accessibilityActivate() -> Bool {
    guard let scene = view?.scene, let s = spoken, !s.still else { return false }
    let was = scene.words
    scene.tap(item)
    // (what the line at the top says now)
    if scene.words != was { UIAccessibility.post(notification: .announcement, argument: scene.words) }
    return true
  }
  override func accessibilityIncrement() { view?.scene.nudge(item, 1) }
  override func accessibilityDecrement() { view?.scene.nudge(item, -1) }
}
