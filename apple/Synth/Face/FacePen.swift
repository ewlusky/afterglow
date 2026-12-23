// The synth's face - what it is drawn with: boxes, dots of light (Look/Shapes.swift), and words with their widths.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's is needed for the face up to here: where everything lies, what a finger does and how it looks is
// worked out in plain Swift, runs on Linux too, and is tested there (KitTests/FaceTests.swift). The view on a device
// (Kit/SynthFaceView.swift) only shows it and brings the fingers.

import Foundation

struct FaceBox: Equatable {
  var x = 0.0
  var y = 0.0
  var w = 0.0
  var h = 0.0

  init(_ x: Double, _ y: Double, _ w: Double, _ h: Double) {
    self.x = x
    self.y = y
    self.w = max(0, w)
    self.h = max(0, h)
  }

  var right: Double { x + w }
  var bottom: Double { y + h }
  var midX: Double { x + w / 2 }
  var midY: Double { y + h / 2 }

  func holds(_ px: Double, _ py: Double) -> Bool { px >= x && px < right && py >= y && py < bottom }
  func inset(_ dx: Double, _ dy: Double) -> FaceBox { FaceBox(x + dx, y + dy, w - 2 * dx, h - 2 * dy) }
  /// What the two share.
  func cut(_ o: FaceBox) -> FaceBox {
    let a = max(x, o.x), b = max(y, o.y)
    return FaceBox(a, b, min(right, o.right) - a, min(bottom, o.bottom) - b)
  }
  func apart(from o: FaceBox) -> Bool { x >= o.right || o.x >= right || y >= o.bottom || o.y >= bottom }
  func top(_ height: Double) -> FaceBox { FaceBox(x, y, w, height) }

  /// Itself in parts from top to bottom (or from left to right). A part is points if over 0; one below 0 is a share of
  /// what is left.
  func rows(_ parts: [Double], gap: Double = 0) -> [FaceBox] {
    let sizes = FaceBox.share(h, parts, gap)
    var at = y
    return sizes.map { s in
      defer { at += s + gap }
      return FaceBox(x, at, w, s)
    }
  }
  func columns(_ parts: [Double], gap: Double = 0) -> [FaceBox] {
    let sizes = FaceBox.share(w, parts, gap)
    var at = x
    return sizes.map { s in
      defer { at += s + gap }
      return FaceBox(at, y, s, h)
    }
  }
  private static func share(_ whole: Double, _ parts: [Double], _ gap: Double) -> [Double] {
    let fixed = parts.reduce(0) { $0 + max(0, $1) }, shares = parts.reduce(0) { $0 - min(0, $1) }
    let left = max(0, whole - fixed - gap * Double(max(0, parts.count - 1)))
    return parts.map { $0 >= 0 ? $0 : left * -$0 / shares }
  }
}

/// A line of words on the screen, or one of the system's symbols.
struct FaceText: Equatable {
  enum Side { case left, middle, right }
  enum Weight: Int { case medium, semibold, bold }

  var string: String
  /// `string` is a symbol's name (SF Symbols).
  var symbol = false
  var box: FaceBox
  /// Only this much of the screen shows it.
  var clip: FaceBox
  var size: Double
  var weight: Weight
  var colour: RGB
  var alpha = 1.0
  var side: Side
  /// How many lines it may take.
  var lines = 1
}

/// How wide words are in Instrument Sans (Look/Fonts), so that they are laid out before any system draws them.
enum FaceFont {
  /// Thousandths of the size, for the characters from space to "~", read from the font. (A minus is as wide as a plus.)
  private static let widths: [[Int]] = [
    [197, 284, 417, 721, 623, 786, 761, 244, 423, 423, 419, 538, 265, 499, 265, 444, 671, 389, 551, 577, 607, 578, 607, 546, 590, 615, 265, 265, 538,
     538, 538, 574, 860, 731, 640, 744, 753, 634, 598, 764, 731, 254, 441, 702, 589, 902, 731, 790, 661, 796, 660, 623, 656, 708, 731, 1088, 697, 688,
     627, 423, 444, 423, 538, 446, 354, 546, 613, 543, 613, 567, 362, 613, 606, 250, 250, 546, 250, 931, 606, 591, 613, 613, 383, 483, 392, 596, 530,
     783, 569, 530, 505, 423, 238, 423, 538],
    [193, 295, 449, 727, 637, 786, 768, 256, 439, 439, 430, 544, 275, 493, 275, 444, 677, 387, 557, 579, 615, 581, 615, 561, 598, 619, 275, 275, 544,
     544, 544, 580, 867, 733, 645, 747, 755, 630, 594, 764, 725, 254, 427, 712, 589, 898, 725, 794, 667, 806, 664, 637, 664, 704, 733, 1087, 707, 700,
     631, 439, 444, 439, 544, 466, 354, 558, 621, 552, 621, 571, 370, 621, 612, 260, 260, 558, 260, 941, 612, 597, 621, 621, 390, 494, 406, 604, 536,
     800, 587, 536, 513, 439, 234, 439, 544],
    [190, 306, 482, 732, 652, 786, 774, 268, 456, 456, 441, 551, 285, 486, 285, 445, 682, 385, 563, 582, 622, 585, 623, 575, 606, 624, 285, 285, 551,
     551, 551, 587, 874, 736, 649, 750, 756, 626, 590, 763, 720, 254, 413, 722, 590, 894, 720, 798, 672, 815, 668, 652, 672, 700, 736, 1086, 716, 712,
     635, 456, 445, 456, 551, 486, 354, 571, 628, 562, 628, 574, 378, 628, 619, 270, 270, 569, 270, 950, 619, 604, 628, 628, 398, 504, 421, 611, 543,
     816, 605, 543, 522, 456, 230, 456, 551]
  ]

  static func width(_ s: String, _ size: Double, _ weight: FaceText.Weight) -> Double {
    let w = widths[weight.rawValue]
    return s.unicodeScalars.reduce(0.0) { sum, c in
      let i = Int(c.value) - 32
      // (letters that the font does not have, in a name somebody has given: the system's own, about as wide as this)
      let one = w.indices.contains(i) ? w[i] : c == "−" ? w[11] : c == "’" ? 270 : c == "→" ? 870 : c == "…" ? 770 : c.value < 0x2E80 ? 640 : c.value < 0x1F000 ? 1000 : 1300
      return sum + Double(one)
    } * size / 1000
  }

  /// A name somebody else has given, which may be longer than there is room for.
  static func cut(_ s: String, _ size: Double, _ weight: FaceText.Weight, in room: Double) -> String {
    guard width(s, size, weight) > room else { return s }
    var short = s
    while !short.isEmpty, width(short + "…", size, weight) > room { short.removeLast() }
    while short.last == " " { short.removeLast() }
    return short + "…"
  }

  /// A sentence in lines that fit so much room.
  static func wrapped(_ s: String, _ size: Double, _ weight: FaceText.Weight, in room: Double) -> [String] {
    var out: [String] = []
    for word in s.split(separator: " ").map(String.init) {
      if let last = out.last, width(last + " " + word, size, weight) <= room { out[out.count - 1] = last + " " + word } else { out.append(word) }
    }
    return out
  }
  static func line(_ size: Double) -> Double { (size * 1.3).rounded(.up) }

  /// A sentence in as many lines as it needs, all about as long: no word is left alone in the last.
  static func balanced(_ s: String, _ size: Double, _ weight: FaceText.Weight, in room: Double) -> String {
    let n = wrapped(s, size, weight, in: room).count
    guard n > 1 else { return s }
    // (the narrowest room that still needs no line more)
    var least = room / Double(n), most = room
    for _ in 0..<12 {
      let half = (least + most) / 2
      if wrapped(s, size, weight, in: half).count > n { least = half } else { most = half }
    }
    return wrapped(s, size, weight, in: most).joined(separator: "\n")
  }
}

/// Draws into a list of shapes and a list of words. What it draws lies in `box`, from its top left, and shows only
/// inside `clip`.
struct FacePen {
  var list: LightList
  private(set) var texts: [FaceText] = []
  private(set) var box = FaceBox(0, 0, 0, 0)
  private(set) var clip = FaceBox(0, 0, 0, 0)
  /// What cannot be used now is faint.
  var alpha = 1.0

  init(room: Int) { list = LightList(room: room) }
  init(list: LightList) { self.list = list }

  mutating func clear() {
    list.clear()
    texts.removeAll(keepingCapacity: true)
  }

  mutating func place(_ box: FaceBox, clip: FaceBox) {
    self.box = box
    self.clip = clip
    alpha = 1
  }

  var w: Double { box.w }
  var h: Double { box.h }

  mutating func dot(_ x: Double, _ y: Double, _ r: Double, _ c: RGB) {
    guard r > 0.15, clip.holds(box.x + x, box.y + y) else { return }
    list.dot(box.x + x, box.y + y, r, c, alpha: alpha)
  }
  mutating func ring(_ x: Double, _ y: Double, _ r: Double, _ c: RGB, line: Double = 3) {
    guard clip.holds(box.x + x, box.y + y) else { return }
    list.ring(box.x + x, box.y + y, r + line / 2, line: line, c, alpha: alpha)
  }
  /// A place on the screen filled with a colour, however much of it shows.
  mutating func fill(_ b: FaceBox, corner: Double = 0, _ c: RGB) {
    let s = b.cut(clip)
    guard s.w > 0, s.h > 0 else { return }
    list.box(x: s.x, y: s.y, width: s.w, height: s.h, corner: corner, c, alpha: alpha)
  }
  mutating func fill(corner: Double = 12, _ c: RGB) { fill(box, corner: corner, c) }

  /// Words in a part of the box (all of it if none is named).
  mutating func write(_ s: String, _ size: Double, _ weight: FaceText.Weight = .semibold, _ c: RGB, _ side: FaceText.Side = .left, in part: FaceBox? = nil,
                      lines: Int = 1, symbol: Bool = false) {
    let b = part ?? box
    guard !s.isEmpty, !b.apart(from: clip) else { return }
    texts.append(FaceText(string: s, symbol: symbol, box: b, clip: clip, size: size, weight: weight, colour: c, alpha: alpha, side: side, lines: lines))
  }

  /// A field of places as near to `step` apart as fits: across and down as shares, where it is, and the largest dot.
  mutating func field(_ step: Double, _ each: (inout FacePen, _ u: Double, _ v: Double, _ x: Double, _ y: Double, _ r: Double) -> Void) {
    let nx = Int((w / step).rounded()), ny = Int((h / step).rounded())
    guard nx > 0, ny > 0 else { return }
    let dx = w / Double(nx), dy = h / Double(ny), r = min(dx, dy) / 2
    for i in 0..<nx {
      for j in 0..<ny {
        let x = (Double(i) + 0.5) * dx, y = (Double(j) + 0.5) * dy
        each(&self, x / w, y / h, x, y, r)
      }
    }
  }
}

/// Colours on an instrument's panel: its ink (Look/Ink.swift), and two strengths more that a picture of dots needs there.
struct FaceInk {
  let ink: Ink
  /// A place where nothing is; a line's dots beyond its value.
  let faint: RGB
  let off: RGB

  init(_ ink: Ink) {
    self.ink = ink
    faint = ink.rest.mix(ink.panel, 0.72)
    off = ink.panel.mix(ink.rest, 0.5)
  }
}

func bounded(_ x: Double, _ a: Double = 0, _ b: Double = 1) -> Double { max(a, min(b, x)) }
