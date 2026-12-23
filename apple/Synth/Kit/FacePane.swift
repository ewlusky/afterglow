// SynthKit - one layer of the synth's screen: its light, drawn by the GPU (Look/LightSurface.swift), and its letters over it.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import CoreText
import MetalKit
import UIKit

final class FacePane: UIView {
  /// It has to be drawn again.
  var stale = true
  private let light: FaceLight
  private let letters = FaceLetters(frame: .zero)

  init(_ layer: FaceLayer, _ scene: FaceScene) {
    light = FaceLight(layer, scene)
    super.init(frame: .zero)
    isUserInteractionEnabled = false
    addSubview(light)
    addSubview(letters)
    light.wrote = { [weak self] in self?.letters.show($0) }
    light.woken = { [weak self] in self?.stale = true }
  }
  required init?(coder: NSCoder) { fatalError("made in code") }

  override func layoutSubviews() {
    super.layoutSubviews()
    light.frame = bounds
    letters.frame = bounds
    stale = true
  }

  func draw() {
    guard bounds.width > 0, bounds.height > 0 else { return }
    layoutIfNeeded()
    stale = false
    light.draw()
  }
}

/// It draws when it is told to and has no clock of its own.
private final class FaceLight: LightSurface {
  private let part: FaceLayer
  private unowned let scene: FaceScene
  private var pen = FacePen(room: 0)
  var wrote: ([FaceText]) -> Void = { _ in }
  var woken: () -> Void = {}

  init(_ part: FaceLayer, _ scene: FaceScene) {
    self.part = part
    self.scene = scene
    super.init(room: FaceScene.room(part), rate: 60, ground: part == .still ? Ink.table : nil)
    enableSetNeedsDisplay = false
    // (three pictures as large as the screen for each layer would be more than a plug-in may have)
    if part != .live { (layer as? CAMetalLayer)?.maximumDrawableCount = 2 }
  }
  required init(coder: NSCoder) { fatalError("made in code") }

  override func wake() { woken() }

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    pen.clear()
    swap(&pen.list, &list)                           // (not a copy: `list` is empty now, and has the room)
    scene.draw(part, &pen)
    swap(&pen.list, &list)
    wrote(pen.texts)
    return true
  }
}

/// Words and symbols, each in its place; what is scrolled out of its frame is cut off there.
private final class FaceLetters: UIView {
  private var last: [FaceText] = []
  private var rooms: [Room] = []

  /// All words with the same frame.
  private final class Room: UIView {
    private var slots: [Slot] = []
    func show(_ clip: FaceBox, _ texts: [FaceText]) {
      frame = clip.rect
      while slots.count < texts.count {
        let s = Slot()
        addSubview(s)
        slots.append(s)
      }
      for (i, s) in slots.enumerated() { s.show(i < texts.count ? texts[i] : nil) }
    }
  }

  private final class Slot: UIView {
    private var shown: FaceText?
    private var label: UILabel?
    private var symbol: UIImageView?

    func show(_ text: FaceText?) {
      guard text != shown else { return }
      shown = text
      isHidden = text == nil
      guard let t = text else { return }
      frame = FaceBox(t.box.x - t.clip.x, t.box.y - t.clip.y, t.box.w, t.box.h).rect
      alpha = CGFloat(t.alpha)
      label?.isHidden = t.symbol
      symbol?.isHidden = !t.symbol
      if t.symbol { draw(symbol: t) } else { write(t) }
    }

    private func write(_ t: FaceText) {
      let l = label ?? UILabel()
      if label == nil {
        addSubview(l)
        label = l
      }
      l.font = SynthLetters.font(t.size, t.weight)
      l.textColor = t.colour.uiColor
      l.textAlignment = t.side == .left ? .left : t.side == .right ? .right : .center
      l.numberOfLines = t.lines
      // (the letters' widths are known beforehand, FaceFont; should a system draw them wider, they shrink by a hair)
      l.adjustsFontSizeToFitWidth = t.lines == 1
      l.minimumScaleFactor = 0.85
      l.text = t.string
      l.frame = bounds
    }

    private func draw(symbol t: FaceText) {
      let v = symbol ?? UIImageView()
      if symbol == nil {
        v.contentMode = .center
        addSubview(v)
        symbol = v
      }
      v.image = SynthLetters.symbol(t.string, t.size)
      v.tintColor = t.colour.uiColor
      let wide = v.image?.size.width ?? 0, room = bounds.width
      v.frame = CGRect(x: t.side == .left ? 0 : t.side == .right ? room - wide : (room - wide) / 2, y: 0, width: wide, height: bounds.height)
    }
  }

  override init(frame: CGRect) {
    super.init(frame: frame)
    isUserInteractionEnabled = false
  }
  required init?(coder: NSCoder) { fatalError("made in code") }

  func show(_ texts: [FaceText]) {
    guard texts != last else { return }
    last = texts
    var clips: [FaceBox] = [], groups: [[FaceText]] = []
    for t in texts {
      if let i = clips.firstIndex(of: t.clip) { groups[i].append(t) } else {
        clips.append(t.clip)
        groups.append([t])
      }
    }
    while rooms.count < clips.count {
      let r = Room()
      r.clipsToBounds = true
      addSubview(r)
      rooms.append(r)
    }
    for (i, r) in rooms.enumerated() {
      r.isHidden = i >= clips.count
      if i < clips.count { r.show(clips[i], groups[i]) }
    }
  }
}

/// Instrument Sans (Look/Fonts, SIL Open Font License). It lies in this framework, so that the app and the plug-in have it.
enum SynthLetters {
  static let names: [FaceText.Weight: String] = [.medium: "InstrumentSans-Medium", .semibold: "InstrumentSans-SemiBold", .bold: "InstrumentSans-Bold"]

  /// Once for each process, before the first word is drawn.
  static func open() { _ = opened }
  private static let opened: Void = {
    for name in names.values {
      if let url = Bundle(for: SynthModel.self).url(forResource: name, withExtension: "ttf") { CTFontManagerRegisterFontsForURL(url as CFURL, .process, nil) }
    }
  }()

  static func font(_ size: Double, _ weight: FaceText.Weight) -> UIFont {
    let id = Int(size * 4) * 4 + weight.rawValue
    if let f = made[id] { return f }
    let f = UIFont(name: names[weight]!, size: CGFloat(size)) ?? .systemFont(ofSize: CGFloat(size), weight: weight == .medium ? .medium : weight == .bold ? .bold : .semibold)
    made[id] = f
    return f
  }
  private static var made: [Int: UIFont] = [:]

  /// One of the system's symbols (SF Symbols), to be tinted.
  static func symbol(_ name: String, _ size: Double) -> UIImage? {
    if let s = symbols["\(name) \(size)"] { return s }
    let s = UIImage(systemName: name, withConfiguration: UIImage.SymbolConfiguration(pointSize: CGFloat(size), weight: .semibold))?.withRenderingMode(.alwaysTemplate)
    symbols["\(name) \(size)"] = s
    return s
  }
  private static var symbols: [String: UIImage] = [:]
}

extension FaceBox {
  var rect: CGRect { CGRect(x: x, y: y, width: max(0, w), height: max(0, h)) }
}

extension RGB {
  var uiColor: UIColor { UIColor(red: CGFloat(r), green: CGFloat(g), blue: CGFloat(b), alpha: 1) }
}
