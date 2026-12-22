// AFTERGLOW for the iPhone – the grid you play: NOISE's 5 x 5 (a kit's 4 x 4) in the sound's colours, drawn with Metal
// at the display's own rate, every finger a note of its own that bends, slides and presses as on a Lightpad (MPE).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// The touch is read as the iPad page reads it (ipad/core/surface.js), so the two play alike:
//   STRIKE  a Pencil: its force at the start; a finger: how wide it lands (iOS reports a touch's size in coarse steps,
//           so the grid learns the smallest and the largest it sees), read over the first 20 ms.
//   PRESS   the Pencil's force, or the finger's size against what it landed with.
//   GLIDE   sideways from where it landed: one pad across is one semitone, with a small dead zone (a rolling finger stays
//           in tune). Pitch bend, 48 semitones a full bend (MPE's own).
//   SLIDE   up and down from where it landed (CC 74, 64 there, a pad away all the way), as a Lightpad sends it.
//   LIFT    left to the engine, which reads it from how hard the finger still pressed just before it left.
// A light tap always sounds: the velocity never falls under 18. An iPhone follows five fingers; a sixth cancels all of
// them, and each lets its note go.

import MetalKit
import UIKit

/// One shape for the GPU (App/Grid.metal Shape: the same layout, 48 bytes).
struct GridShape {
  var centre: SIMD2<Float>
  var extent: SIMD2<Float>
  var colour: SIMD4<Float>
  var radius: Float = 0
  var kind: Float = 0
  var line: Float = 0
  var spare: Float = 0
}

/// The frame for the GPU (App/Grid.metal Frame).
struct GridFrame {
  var size: SIMD2<Float>
  var scale: Float
  var spare: Float = 0
}

final class GridSurface: MTKView, MTKViewDelegate {
  static let velocityFloor = 18.0
  static let strikeWait = 0.020
  static let glideDead = 0.18
  static let bendRange = 48.0
  static let maxShapes = 320

  /// What the grid shows; a change is drawn at once.
  var look = GridLook() {
    didSet {
      if look != oldValue {
        if look.side != oldValue.side { releaseAll() }
        place()
        wake()
      }
    }
  }
  /// What plays (the pads it lights). Read as it draws.
  weak var live: Live?
  /// A MIDI message for the engine: status, data 1, data 2.
  var emit: ((Int, Int, Int) -> Void)?

  private final class Finger {
    let id: ObjectIdentifier
    let column: Int
    let row: Int
    let note: Int
    let x0: CGFloat
    let y0: CGFloat
    var x: CGFloat
    var y: CGFloat
    let r0: CGFloat
    var r: CGFloat
    var rMax: CGFloat
    var force: CGFloat
    var forceMax: CGFloat
    let started: CFTimeInterval
    var on = true
    var sounding = false
    var channel = 0
    var bend = 8192
    var cc = 64
    var press = 0
    var dirty = false

    init(id: ObjectIdentifier, column: Int, row: Int, note: Int, x: CGFloat, y: CGFloat, r: CGFloat, force: CGFloat) {
      self.id = id
      self.column = column
      self.row = row
      self.note = note
      x0 = x
      y0 = y
      self.x = x
      self.y = y
      r0 = r
      self.r = r
      rMax = r
      self.force = force
      forceMax = force
      started = CACurrentMediaTime()
    }
  }

  private struct Channel {
    let number: Int
    var busy: Finger?
    var freed: CFTimeInterval = 0
  }

  private struct Trail {
    let x: CGFloat
    let y: CGFloat
    var alpha: Float
    let size: Float
  }

  private var fingers: [ObjectIdentifier: Finger] = [:]
  private var channels = (1...15).map { Channel(number: $0) }
  private var smallest = CGFloat.infinity
  private var largest: CGFloat = 0
  private var trails: [Trail] = []
  private var dim: Float = 0
  private var lastDraw: CFTimeInterval = 0
  private var stillSince: CFTimeInterval = 0
  private var drawnGlow: [Float] = []

  // where the pads are: a square as large as the view allows, in its middle
  private var gx: CGFloat = 0
  private var gy: CGFloat = 0
  private var side: CGFloat = 0
  private var cell: CGFloat = 1

  // the GPU
  private var queue: MTLCommandQueue?
  private var pipeline: MTLRenderPipelineState?
  private var buffers: [MTLBuffer] = []
  private var turn = 0
  private let inFlight = DispatchSemaphore(value: 3)
  private var shapes: [GridShape] = []

  init() {
    super.init(frame: .zero, device: MTLCreateSystemDefaultDevice())
    isMultipleTouchEnabled = true
    isExclusiveTouch = false
    backgroundColor = UIColor(red: CGFloat(Palette.ground.r), green: CGFloat(Palette.ground.g), blue: CGFloat(Palette.ground.b), alpha: 1)
    colorPixelFormat = .bgra8Unorm
    clearColor = MTLClearColor(red: Palette.ground.r, green: Palette.ground.g, blue: Palette.ground.b, alpha: 1)
    framebufferOnly = true
    preferredFramesPerSecond = 120
    enableSetNeedsDisplay = true
    isPaused = true
    delegate = self
    isAccessibilityElement = true
    accessibilityLabel = "Playing grid"
    accessibilityTraits = .allowsDirectInteraction
    shapes.reserveCapacity(GridSurface.maxShapes)
    build()
  }

  required init(coder: NSCoder) { fatalError("the grid is made in code") }

  private func build() {
    guard let device = device, let library = device.makeDefaultLibrary() else { return }
    let d = MTLRenderPipelineDescriptor()
    d.label = "grid"
    d.vertexFunction = library.makeFunction(name: "grid_vertex")
    d.fragmentFunction = library.makeFunction(name: "grid_fragment")
    let c = d.colorAttachments[0]!
    c.pixelFormat = colorPixelFormat
    c.isBlendingEnabled = true
    c.rgbBlendOperation = .add
    c.alphaBlendOperation = .add
    c.sourceRGBBlendFactor = .one
    c.sourceAlphaBlendFactor = .one
    c.destinationRGBBlendFactor = .oneMinusSourceAlpha
    c.destinationAlphaBlendFactor = .oneMinusSourceAlpha
    pipeline = try? device.makeRenderPipelineState(descriptor: d)
    queue = device.makeCommandQueue()
    let bytes = MemoryLayout<GridShape>.stride * GridSurface.maxShapes
    buffers = (0..<3).compactMap { _ in device.makeBuffer(length: bytes, options: .storageModeShared) }
  }

  override func layoutSubviews() {
    super.layoutSubviews()
    place()
    wake()
  }

  override func willMove(toWindow newWindow: UIWindow?) {
    super.willMove(toWindow: newWindow)
    if newWindow == nil { releaseAll() }
  }

  private func place() {
    let w = bounds.width, h = bounds.height
    side = min(w, h)
    gx = (w - side) / 2
    gy = (h - side) / 2
    cell = side / CGFloat(max(1, look.side))
  }

  /// Draws until everything has settled, then rests.
  func wake() {
    stillSince = 0
    if isPaused {
      lastDraw = CACurrentMediaTime()
      isPaused = false
    }
  }

  // MARK: touch

  private func pad(at p: CGPoint) -> (column: Int, row: Int)? {
    let c = Int(floor((p.x - gx) / cell)), r = Int(floor((gy + side - p.y) / cell))
    guard c >= 0, r >= 0, c < look.side, r < look.side else { return nil }
    return (c, r)
  }

  private static func force(of t: UITouch) -> CGFloat {
    t.type == .pencil && t.maximumPossibleForce > 0 ? t.force / t.maximumPossibleForce : 0
  }

  override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
    for t in touches {
      let p = t.location(in: self)
      guard let at = pad(at: p) else { continue }
      let i = at.row * look.side + at.column
      guard i < look.notes.count else { continue }
      let note = look.notes[i]
      guard note >= 0, note <= 127 else { continue }
      learn(t.majorRadius)
      let f = Finger(id: ObjectIdentifier(t), column: at.column, row: at.row, note: note, x: p.x, y: p.y,
                     r: t.majorRadius, force: GridSurface.force(of: t))
      fingers[f.id] = f
      // (the strike is read over its first moments: a finger's size grows as it lands)
      DispatchQueue.main.asyncAfter(deadline: .now() + GridSurface.strikeWait) { [weak self, weak f] in
        guard let self = self, let f = f else { return }
        self.sound(f)
      }
    }
    wake()
  }

  override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
    for t in touches {
      guard let f = fingers[ObjectIdentifier(t)], f.on else { continue }
      let p = t.location(in: self)
      f.x = p.x
      f.y = p.y
      let r = t.majorRadius
      if r > 0 {
        f.r = r
        f.rMax = max(f.rMax, r)
        learn(r)
      }
      let force = GridSurface.force(of: t)
      if force > 0 || f.force > 0 {
        f.force = force
        f.forceMax = max(f.forceMax, force)
      }
      if f.sounding { f.dirty = true }
      trails.append(Trail(x: p.x, y: p.y, alpha: 1, size: Float(0.35 + 0.65 * Double(pressure(f)) / 127)))
    }
    if trails.count > 160 { trails.removeFirst(trails.count - 160) }
    flush()
    wake()
  }

  override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { end(touches) }
  override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { end(touches) }

  private func end(_ touches: Set<UITouch>) {
    for t in touches {
      guard let f = fingers[ObjectIdentifier(t)] else { continue }
      if !f.sounding { sound(f) }                    // (a very quick tap still plays)
      release(f)
    }
    wake()
  }

  /// Every finger lets its note go (the track or its sound changed, the mixer came up, the app went away).
  func releaseAll() {
    for f in Array(fingers.values) { release(f) }
    wake()
  }

  /// A touch's size as 0 ... 1 between the smallest and largest seen so far.
  private func size01(_ r: CGFloat) -> Double {
    guard r > 0 else { return 0.5 }
    guard largest - smallest >= 2 else { return 0.55 }
    return min(1, max(0, Double((r - smallest) / max(2, largest - smallest))))
  }

  private func learn(_ r: CGFloat) {
    guard r > 0 else { return }
    smallest = min(smallest, r)
    largest = max(largest, r)
  }

  private func velocity(_ f: Finger) -> Int {
    let s = f.forceMax > 0 ? Double(f.forceMax) : size01(max(f.r0, f.rMax))
    let v = GridSurface.velocityFloor + (127 - GridSurface.velocityFloor) * pow(min(1, max(0, s)), 0.8)
    return min(127, max(1, Int(v.rounded())))
  }

  private func pressure(_ f: Finger) -> Int {
    if f.force > 0 { return min(127, max(0, Int((f.force * 127).rounded()))) }
    guard f.r > 0 else { return 40 }
    return min(127, max(0, Int((127 * size01(f.r)).rounded())))
  }

  private func bend(_ f: Finger) -> Int {
    let d = Double((f.x - f.x0) / cell), a = abs(d)
    let semis = a <= GridSurface.glideDead ? 0 : a < 1 ? (d < 0 ? -1 : 1) * (a - GridSurface.glideDead) / (1 - GridSurface.glideDead) : d
    return min(16383, max(0, Int((8192 + semis * 8192 / GridSurface.bendRange).rounded())))
  }

  private func slide(_ f: Finger) -> Int {
    min(127, max(0, Int((64 + Double((f.y0 - f.y) / cell) * 63).rounded())))
  }

  private func takeChannel() -> Int? {
    let now = CACurrentMediaTime()
    var k = channels.firstIndex { $0.busy == nil && now - $0.freed > 0.03 } ?? channels.firstIndex { $0.busy == nil }
    if k == nil {                                    // (all fifteen held: the oldest finger gives its channel up)
      if let old = fingers.values.filter({ $0.sounding }).min(by: { $0.started < $1.started }) { release(old) }
      k = channels.firstIndex { $0.busy == nil }
    }
    return k
  }

  private func sound(_ f: Finger) {
    guard !f.sounding, f.on, let k = takeChannel() else { return }
    channels[k].busy = f
    f.channel = channels[k].number
    f.bend = bend(f)
    f.cc = slide(f)
    f.press = pressure(f)
    let ch = f.channel
    // (bend, slide and pressure before the note, as MPE asks: the note starts where the finger is)
    emit?(0xE0 | ch, f.bend & 127, f.bend >> 7)
    emit?(0xB0 | ch, 74, f.cc)
    emit?(0xD0 | ch, f.press, 0)
    emit?(0x90 | ch, f.note, velocity(f))
    f.sounding = true
  }

  /// At most one bend, slide and pressure a finger for each report of the screen.
  private func flush() {
    for f in fingers.values where f.sounding && f.dirty {
      f.dirty = false
      let b = bend(f), c = slide(f), p = pressure(f), ch = f.channel
      if b != f.bend { emit?(0xE0 | ch, b & 127, b >> 7); f.bend = b }
      if c != f.cc { emit?(0xB0 | ch, 74, c); f.cc = c }
      if p != f.press { emit?(0xD0 | ch, p, 0); f.press = p }
    }
  }

  private func release(_ f: Finger) {
    if f.sounding { emit?(0x80 | f.channel, f.note, 0) }
    if let k = channels.firstIndex(where: { $0.busy === f }) {
      channels[k].busy = nil
      channels[k].freed = CACurrentMediaTime()
    }
    f.on = false
    f.sounding = false
    fingers[f.id] = nil
  }

  // MARK: drawing

  func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) { wake() }

  func draw(in view: MTKView) {
    let now = CACurrentMediaTime()
    let dt = lastDraw > 0 ? min(0.1, now - lastDraw) : 1.0 / 60
    lastDraw = now
    let frames = Float(dt * 60)                       // (the page's rates were per frame at 60 a second)

    let held = Set(fingers.values.map { $0.row * look.side + $0.column })
    let target: Float = held.isEmpty ? 0 : 0.42
    let rate: Float = held.isEmpty ? 0.12 : 0.45
    dim += (target - dim) * (1 - pow(1 - rate, frames))
    if abs(dim - target) < 0.004 { dim = target }
    for i in trails.indices { trails[i].alpha *= pow(0.86, frames) }
    trails.removeAll { $0.alpha <= 0.04 }

    let n = look.side
    let glow = live?.glow ?? []
    let glowColour = (live?.glowColour ?? .white).simd
    shapes.removeAll(keepingCapacity: true)
    let gap = max(2, cell * 0.06), rad = Float(min(12, cell * 0.12))
    for r in 0..<n {
      for c in 0..<n {
        let i = r * n + c
        let w = cell - gap
        let x = gx + CGFloat(c) * cell + gap / 2, y = gy + CGFloat(n - 1 - r) * cell + gap / 2
        let centre = SIMD2(Float(x + w / 2), Float(y + w / 2)), half = SIMD2(repeating: Float(w / 2))
        let fill = i < look.fills.count ? look.fills[i].simd : RGB.black.simd
        shapes.append(GridShape(centre: centre, extent: half, colour: fill, radius: rad))
        let on = held.contains(i)
        let gl = i < glow.count ? glow[i] : 0
        if gl > 0.01 && !on {
          var col = glowColour
          col.w = min(0.85, gl)
          shapes.append(GridShape(centre: centre, extent: half, colour: col, radius: rad))
        }
        if on {
          shapes.append(GridShape(centre: centre, extent: half, colour: SIMD4(1, 1, 1, 0.4), radius: rad))
        } else if dim > 0.01 {
          shapes.append(GridShape(centre: centre, extent: half, colour: SIMD4(0, 0, 0, dim), radius: rad))
        }
      }
    }
    for t in trails where shapes.count < GridSurface.maxShapes - 20 {
      let rr = Float(cell) * 0.22 * t.size
      shapes.append(GridShape(centre: SIMD2(Float(t.x), Float(t.y)), extent: SIMD2(repeating: rr), colour: SIMD4(1, 1, 1, t.alpha * 0.5), kind: 1))
    }
    for f in fingers.values where shapes.count < GridSurface.maxShapes {
      let p = Float(pressure(f)) / 127, rr = Float(cell) * (0.12 + 0.2 * p)
      shapes.append(GridShape(centre: SIMD2(Float(f.x), Float(f.y)), extent: SIMD2(repeating: rr), colour: SIMD4(1, 1, 1, 0.9), kind: 2, line: 2))
    }

    // rest once nothing moves: no finger, no trail, the dimming done, the light as last drawn
    let settled = fingers.isEmpty && trails.isEmpty && dim == target && glow == drawnGlow
    drawnGlow = glow
    if settled {
      if stillSince == 0 { stillSince = now } else if now - stillSince > 0.25 { isPaused = true }
    } else {
      stillSince = 0
    }

    guard let pipeline = pipeline, let queue = queue, buffers.count == 3,
          let pass = currentRenderPassDescriptor, let drawable = currentDrawable else { return }
    inFlight.wait()
    let buffer = buffers[turn]
    turn = (turn + 1) % 3
    let count = min(shapes.count, GridSurface.maxShapes)
    shapes.withUnsafeBytes { raw in
      if let base = raw.baseAddress, count > 0 {
        buffer.contents().copyMemory(from: base, byteCount: MemoryLayout<GridShape>.stride * count)
      }
    }
    let scale = bounds.width > 0 ? Float(drawableSize.width / bounds.width) : 1
    var frame = GridFrame(size: SIMD2(Float(bounds.width), Float(bounds.height)), scale: max(1, scale))
    guard let commands = queue.makeCommandBuffer(), let enc = commands.makeRenderCommandEncoder(descriptor: pass) else {
      inFlight.signal()
      return
    }
    enc.setRenderPipelineState(pipeline)
    enc.setVertexBuffer(buffer, offset: 0, index: 0)
    enc.setVertexBytes(&frame, length: MemoryLayout<GridFrame>.stride, index: 1)
    if count > 0 { enc.drawPrimitives(type: .triangleStrip, vertexStart: 0, vertexCount: 4, instanceCount: count) }
    enc.endEncoding()
    let done = inFlight
    commands.addCompletedHandler { _ in done.signal() }
    commands.present(drawable)
    commands.commit()
  }
}
