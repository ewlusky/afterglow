// The look of both apps – what the screens are made of: letters, buttons, faders of dots, the record button, and any
// picture made of shapes that stands still.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

extension RGB {
  var color: Color { Color(red: r, green: g, blue: b) }
}

// MARK: letters

/// Instrument Sans (Look/Fonts, SIL Open Font License), in the four weights the screens use.
enum Letters {
  case text, medium, strong, title

  var name: String {
    switch self {
    case .text: return "InstrumentSans-Regular"
    case .medium: return "InstrumentSans-Medium"
    case .strong: return "InstrumentSans-SemiBold"
    case .title: return "InstrumentSans-Bold"
    }
  }
}

extension Font {
  /// A size for the device's usual text; it follows a person's own text size, as far as the screen allows it.
  static func look(_ size: CGFloat, _ letters: Letters = .strong) -> Font { .custom(letters.name, size: size, relativeTo: .body) }
}

/// Names as the engine writes them (BRASS SWELL, GLOW 808) as a screen says them.
enum Said {
  static func name(_ s: String) -> String {
    guard s == s.uppercased() else { return s }        // (a person's own pack writes its names itself)
    return s.split(separator: " ").map { word -> String in
      if word.contains(where: { $0.isNumber }) || ["EP", "FM", "PWM", "LFO", "FX", "DX", "SID"].contains(String(word)) { return String(word) }
      return word.prefix(1) + word.dropFirst().lowercased()
    }.joined(separator: " ")
  }

  /// A key as a player reads it: A#: B♭.
  static func key(_ s: String) -> String {
    let flats = ["A#": "B♭", "D#": "E♭", "G#": "A♭", "Bb": "B♭", "Eb": "E♭", "Ab": "A♭", "A♯": "B♭", "D♯": "E♭", "G♯": "A♭"]
    return flats[s] ?? s.replacingOccurrences(of: "#", with: "♯")
  }

  /// A scale, in full (the engine writes some short, for the FM-1's screen): Harmonic minor.
  static func scale(_ s: String) -> String {
    let long = ["MIXOLYD": "Mixolydian", "HARM MIN": "Harmonic minor", "PENTA MAJ": "Major pentatonic", "PENTA MIN": "Minor pentatonic",
                "PENTA NEUT": "Neutral pentatonic", "SPANISH 8": "Spanish 8", "WHOLE TONE": "Whole tone"]
    return long[s] ?? name(s)
  }
}

// MARK: buttons

/// A button on a page: rounded, with no edge; lit in a colour when it is on.
struct Chip: ButtonStyle {
  var on = false
  var fill = Ink.raised
  var lit = Ink.cream
  var height: CGFloat = 44
  var size: CGFloat = 15
  /// As wide as the room it is given (else as wide as its words).
  var wide = true
  /// Its words are never made smaller: where buttons share a row, one with a longer word takes a little from the others.
  var whole = false
  var round: CGFloat = 14
  var padding: CGFloat = 12
  @Environment(\.isEnabled) private var enabled

  func makeBody(configuration: Configuration) -> some View { face(configuration.label, pressed: configuration.isPressed, enabled: enabled) }

  /// The same look for what is no Button.
  func face<Words: View>(_ words: Words, pressed: Bool, enabled: Bool) -> some View {
    words
      .font(.look(size))
      .lineLimit(1)
      .minimumScaleFactor(0.75)
      .fixedSize(horizontal: whole, vertical: false)
      .foregroundColor((on ? Ink.onLight : Ink.cream).color)
      .padding(.horizontal, padding)
      .frame(maxWidth: wide ? .infinity : nil, minHeight: height, maxHeight: height)
      .background(RoundedRectangle(cornerRadius: round, style: .continuous).fill((on ? lit : fill).color))
      .opacity(!enabled ? 0.42 : pressed ? 0.7 : 1)
      .contentShape(Rectangle())
      .animation(.easeOut(duration: 0.12), value: on)
      .modifier(Sinks(pressed: pressed))
  }
}

/// What is pressed gives way a little, and springs back.
struct Sinks: ViewModifier {
  let pressed: Bool
  @Environment(\.accessibilityReduceMotion) private var calm
  func body(content: Content) -> some View {
    content.scaleEffect(pressed && !calm ? 0.97 : 1).animation(calm ? nil : pressed ? .easeOut(duration: 0.08) : .spring(response: 0.25, dampingFraction: 0.55), value: pressed)
  }
}

/// A page comes up out of the dark, in an eighth of a second; a finger can play it from the first moment.
struct Arrives: ViewModifier {
  @State private var there = false
  @Environment(\.accessibilityReduceMotion) private var calm
  func body(content: Content) -> some View {
    content.opacity(there ? 1 : 0.15).offset(y: there || calm ? 0 : 5)
      .onAppear { withAnimation(.easeOut(duration: 0.12)) { there = true } }
  }
}

/// A wave, once up and once down: the effects.
struct Wave: Shape {
  func path(in r: CGRect) -> Path {
    var p = Path()
    for i in 0...32 {
      let u = CGFloat(i) / 32, at = CGPoint(x: r.minX + u * r.width, y: r.midY - r.height / 2 * sin(u * 2.5 * 2 * .pi / 2 + 0.2))
      if i == 0 { p.move(to: at) } else { p.addLine(to: at) }
    }
    return p
  }
}

/// The way back, beside the message it belongs to.
struct OfferButton: View {
  let offer: LineOffer
  var fill = Ink.raised
  let act: () -> Void
  var body: some View {
    Button(action: act) { Text(offer.words).monospacedDigit() }
      .buttonStyle(Chip(fill: fill, wide: false, whole: true, round: 22, padding: 16))
      .accessibilityHint(offer.hint)
  }
}

/// A picture with a word under it: the bar at the foot of a screen.
struct FootButton: View {
  /// A symbol of the system's; "wave" is our own (Wave).
  var icon = ""
  /// Or one of our own signs (Signs.swift).
  var sign: Sign?
  let word: String
  let act: () -> Void
  @Environment(\.fewWords) private var few
  var body: some View {
    Button(action: act) {
      VStack(spacing: 6) {
        Group {
          if let sign = sign {
            SignView(sign, size: 28).accessibilityHidden(true)
          } else if icon == "wave" {
            Wave().stroke(Ink.cream.color, style: StrokeStyle(lineWidth: 2.6, lineCap: .round, lineJoin: .round)).frame(width: 23, height: 15)
          } else {
            Image(systemName: icon).font(.system(size: 22, weight: .semibold))
          }
        }
        .frame(height: 28)
        if !few { Text(word).font(.look(13)).lineLimit(1).minimumScaleFactor(0.8) }
      }
      .foregroundColor(Ink.cream.color)
      .frame(maxWidth: .infinity, minHeight: 66)
      .contentShape(Rectangle())
    }
    .buttonStyle(Dims())
    .accessibilityLabel(word)
  }
}

/// A button over light: it brightens a little under the finger.
struct Pressed: ButtonStyle {
  func makeBody(configuration: Configuration) -> some View {
    configuration.label
      .background(RoundedRectangle(cornerRadius: 15, style: .continuous).fill(Color.white.opacity(configuration.isPressed ? 0.14 : 0)))
      .contentShape(Rectangle())
  }
}

/// A loop that is not the one its instrument plays, over its light: a tap does what it does there, and a finger that rests on
/// it is asked whether the loop shall go.
struct WaitingLoop: View {
  let tap: () -> Void
  let clear: () -> Void
  var body: some View {
    Menu {
      Button(role: .destructive, action: clear) { Label("Clear this loop", systemImage: "trash") }
    } label: { Color.clear.contentShape(Rectangle()) } primaryAction: { tap() }
      .menuStyle(.button)
      .buttonStyle(Pressed())
  }
}

/// The number of a part of the song: lit while all of its loops play, ringed while they are on their way.
struct PartNumber: View {
  let row: Int
  let plays: Bool
  let comes: Bool
  var body: some View {
    Text("\(row + 1)")
      .font(.look(20, .title).monospacedDigit())
      .foregroundColor((plays ? Ink.onLight : Ink.cream).color)
      .frame(maxWidth: .infinity, maxHeight: .infinity)
      .background(RoundedRectangle(cornerRadius: 15, style: .continuous).fill((plays ? Ink.cream : Ink.raised).color))
      .overlay { if comes { RoundedRectangle(cornerRadius: 15, style: .continuous).strokeBorder(Ink.cream.color, lineWidth: 2) } }
  }
}

/// A button that is only its picture: it dims while it is pressed.
struct Dims: ButtonStyle {
  @Environment(\.isEnabled) private var enabled
  func makeBody(configuration: Configuration) -> some View {
    configuration.label.opacity(!enabled ? 0.42 : configuration.isPressed ? 0.55 : 1).contentShape(Rectangle()).modifier(Sinks(pressed: configuration.isPressed))
  }
}

/// The record button has three shapes, not only three colours: a ring with a red dot; a number, while it counts in; a
/// red disc with a square: end it here.
struct RecordFace: View {
  enum State: Equatable { case ready, counts(Int), records }
  let state: State
  var size: CGFloat = 48

  var body: some View {
    ZStack {
      switch state {
      case .ready:
        Circle().strokeBorder(Ink.cream.color, lineWidth: size * 0.045)
        Circle().fill(Ink.red.color).frame(width: size * 0.4, height: size * 0.4)
      case .counts(let n):
        Circle().strokeBorder(Ink.cream.color, style: StrokeStyle(lineWidth: size * 0.05, lineCap: .round, dash: [0.1, size * 0.147]))
        Text(n > 0 ? "\(n)" : "").font(.look(size * 0.46, .title)).foregroundColor(Ink.cream.color)
      case .records:
        Circle().fill(Ink.red.color)
        RoundedRectangle(cornerRadius: size * 0.06, style: .continuous).fill(Color.white).frame(width: size * 0.3, height: size * 0.3)
      }
    }
    .frame(width: size, height: size)
  }
}

// MARK: a fader of dots

/// How much, readable from a dot's size as well as from its place: dots that grow along the way, a cream one where it
/// stands. Two quick taps put it back where it was made.
struct DotFader: View {
  let label: String
  let value: Double
  var ink = Ink.bone
  /// What two quick taps put it back to.
  var reset: Double?
  var upright = false
  var steps = 13
  /// What sounds now, 0 ... 1 of the way: the light in the dots. Read as it draws.
  var live: (() -> Double)?
  /// Nothing sounds: the light in the dots rests.
  var rests = false
  var quiet = false
  let set: (Double) -> Void
  @State private var lastDown = Date.distantPast
  @State private var from: Double?
  @GestureState private var touching = false

  var body: some View {
    GeometryReader { geo in
      Group {
        if let live = live {
          TimelineView(.animation(minimumInterval: 1.0 / 30, paused: rests)) { _ in
            Canvas { gc, size in draw(gc, size, now: live()) }
          }
        } else {
          Canvas { gc, size in draw(gc, size, now: nil) }
        }
      }
      .contentShape(Rectangle())
      .gesture(
        DragGesture(minimumDistance: 0)
          .updating($touching) { _, state, _ in state = true }
          .onChanged { v in drag(v, geo.size) }
          .onEnded { _ in from = nil }
      )
      .onChange(of: touching) { _, now in if !now { from = nil } }
    }
    .accessibilityElement()
    .accessibilityLabel(label)
    .accessibilityValue("\(Int((value * 100).rounded())) percent")
    .accessibilityAdjustableAction { d in set(min(1, max(0, value + (d == .increment ? 0.05 : -0.05)))) }
  }

  private func drag(_ v: DragGesture.Value, _ size: CGSize) {
    let along = Double(upright ? 1 - v.location.y / max(1, size.height) : v.location.x / max(1, size.width))
    if from == nil {
      let now = Date()
      if let reset = reset, now.timeIntervalSince(lastDown) < 0.3 {
        lastDown = .distantPast
        from = .nan                                    // (the second tap: it stays there until the finger lifts)
        set(reset)
        return
      }
      lastDown = now
      from = along
    }
    if from?.isNaN ?? false { return }
    set(min(1, max(0, along)))
  }

  private func draw(_ gc: GraphicsContext, _ size: CGSize, now: Double?) {
    let long = Double(upright ? size.height : size.width), across = Double(upright ? size.width : size.height)
    let q = min((long - 8) / Double(steps), 22), start = (long - q * Double(steps)) / 2
    let k = max(0, min(steps - 1, Int((value * Double(steps) - 0.5).rounded())))
    func at(_ i: Int) -> CGPoint {
      let a = start + q * (Double(i) + 0.5)
      return upright ? CGPoint(x: across / 2, y: long - a) : CGPoint(x: a, y: across / 2)
    }
    func r(_ i: Int) -> Double { q * (0.13 + 0.32 * Double(i) / Double(steps - 1)) }
    func dot(_ i: Int, _ radius: Double, _ c: RGB) {
      let p = at(i)
      gc.fill(Path(ellipseIn: CGRect(x: p.x - radius, y: p.y - radius, width: 2 * radius, height: 2 * radius)), with: .color(c.color))
    }
    for i in 0..<steps {
      let u = (Double(i) + 0.5) / Double(steps)
      var c = i > k ? ink.panel.mix(ink.rest, 0.45) : quiet ? ink.rest : ink.main
      if i <= k, !quiet, let now = now {
        c = ink.rest.mix(ink.main, 0.5)
        if now > 0.02 { c = u < now ? (now - u < 1.2 / Double(steps) ? ink.hot : ink.high) : ink.main }
      }
      dot(i, r(i), c)
    }
    dot(k, r(k) + 3.3, quiet ? RGB(0x8B847C) : Ink.cream)
  }
}

// MARK: pictures that stand still

/// Shapes (Shapes.swift) drawn once, where nothing moves; what moves is drawn by a LightSurface.
struct LightCanvas: View {
  let make: (CGSize, inout LightList) -> Void
  var room = 2000

  var body: some View {
    Canvas { gc, size in
      var list = LightList(room: room)
      make(size, &list)
      LightCanvas.draw(list, gc)
    }
  }

  static func draw(_ list: LightList, _ gc: GraphicsContext) {
    /// Dots of one colour that follow each other go into one path.
    var path = Path(), colour = SIMD4<Float>(repeating: -1)
    func said(_ c: SIMD4<Float>) -> Color { Color(red: Double(c.x), green: Double(c.y), blue: Double(c.z), opacity: Double(c.w)) }
    func flush() {
      if !path.isEmpty { gc.fill(path, with: .color(said(colour))) }
      path = Path()
    }
    for s in list.shapes {
      let box = CGRect(x: CGFloat(s.centre.x - s.extent.x), y: CGFloat(s.centre.y - s.extent.y), width: CGFloat(2 * s.extent.x), height: CGFloat(2 * s.extent.y))
      if s.kind == LightShape.dot {
        if s.colour != colour {
          flush()
          colour = s.colour
        }
        path.addEllipse(in: box)
        continue
      }
      flush()
      let c = said(s.colour)
      if s.kind == LightShape.glow {
        let stops = [0.0, 0.25, 0.5, 0.75, 1.0].map { Gradient.Stop(color: c.opacity((1 - $0) * (1 - $0)), location: $0) }
        gc.fill(Path(ellipseIn: box), with: .radialGradient(Gradient(stops: stops), center: CGPoint(x: box.midX, y: box.midY), startRadius: 0, endRadius: box.width / 2))
      } else if s.kind == LightShape.ring {
        let inset = CGFloat(s.line) / 2
        gc.stroke(Path(ellipseIn: box.insetBy(dx: inset, dy: inset)), with: .color(c), lineWidth: CGFloat(s.line))
      } else if s.kind == LightShape.string {
        let r = CGFloat(s.radius), b = box.insetBy(dx: r, dy: r)
        gc.stroke(Path { p in
          p.move(to: CGPoint(x: b.minX, y: s.lift < 0 ? b.maxY : b.minY))
          p.addLine(to: CGPoint(x: b.maxX, y: s.lift < 0 ? b.minY : b.maxY))
        }, with: .color(c), style: StrokeStyle(lineWidth: 2 * r, lineCap: .round))
      } else {
        gc.fill(Path(roundedRect: box, cornerRadius: CGFloat(s.radius)), with: .color(c))
      }
    }
    flush()
  }
}

/// A sound's picture, at rest or lit.
struct SoundFace: View {
  let picture: SoundPicture?
  let ink: Ink
  var lit = false

  var body: some View {
    LightCanvas(make: { size, list in
      let r = Double(min(size.width, size.height)) / 2, x = Double(size.width) / 2, y = Double(size.height) / 2
      guard let picture = picture else {
        list.dot(x, y, 2, ink.faint)                   // (not measured yet: its place is kept)
        return
      }
      PictureLight.draw(picture.dots(rings: SoundPicture.rings(radius: r)), in: &list, x: x, y: y, radius: r * 0.98, ink: ink, at: lit ? 0.3 : nil)
    })
    .accessibilityHidden(true)
  }
}
