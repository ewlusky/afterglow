// ATELIER for the iPad – "Show me": the app's own finger plays the player in front (Look/ShowMe.swift has what it does).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import UIKit
import GlowKit

extension StageDesk {
  // MARK: "Show me"

  /// The app's own finger plays the player in front on its seat, a line for each touch.
  func show() {
    if shows { return stopShowing() }
    guard let model = model, model.picture.recording < 0 else { return }
    panel = nil
    page = .stage
    letGo()
    if model.turned.contains(front) { model.turnOver(front) }      // (it shows the sound on the pad's own pads)
    shows = true
    hit = -1
    showLine = nil
    showAt = CACurrentMediaTime() + 0.25             // (the stage may have to come up first)
    let link = CADisplayLink(target: ShowTicker(self), selector: #selector(ShowTicker.tick))
    link.add(to: .main, forMode: .common)
    showTimer = link
  }

  func stopShowing() {
    guard shows else { return }
    showTimer?.invalidate()
    showTimer = nil
    shows = false
    showLine = nil
    for s in seats.values { (s.it as? FingerSurface)?.show(point: nil, press: 0) }
    speak()
  }

  func showStep() {
    let t = CACurrentMediaTime() - showAt, seat = front == 3 ? 1 : front
    guard t >= 0 else { return }
    guard let v = seats[seat]?.it as? FingerSurface, v.window != nil, !v.played else { return stopShowing() }
    func tell(_ big: String, _ small: String) {
      let l = Line(big: big, small: small, tone: .strong)
      if l != showLine {
        showLine = l
        speak()
      }
    }
    if strip(front)?.kit ?? false {
      let punches = strip(front)?.sound == GlowEngine.punchIns
      guard let k = punches ? ShowMe.punches(t) : ShowMe.kit(t) else { return stopShowing() }
      tell(k.big, k.small)
      if hit != k.hit {
        v.show(point: nil, press: 0)
        hit = k.hit
      }
      v.show(point: k.down ? v.drum(k.pad) : nil, press: punches ? 0.3 : 0.55)
      return
    }
    guard let home = v.home(), let s = ShowMe.note(t, right: true) else { return stopShowing() }
    tell(s.big, s.small)
    v.show(point: s.finger.map { CGPoint(x: home.at.x + CGFloat($0.right) * home.step.width, y: home.at.y - CGFloat($0.up) * home.step.height) }, press: CGFloat(s.finger?.press ?? 0))
  }
}

/// The display link holds its target strongly: this holds the desk weakly.
private final class ShowTicker: NSObject {
  weak var desk: StageDesk?
  init(_ desk: StageDesk) { self.desk = desk }
  @objc func tick(_ link: CADisplayLink) {
    if let desk = desk { desk.showStep() } else { link.invalidate() }
  }
}
