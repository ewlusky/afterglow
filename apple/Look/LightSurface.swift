// The look of both apps – a view that draws light: shapes from Swift (Shapes.swift), drawn by the GPU (Light.metal) at the
// display's own rate, and at rest once nothing in it moves.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import MetalKit
import UIKit

/// The frame for the GPU (Look/Light.metal Frame).
private struct LightFrame {
  var size: SIMD2<Float>
  var scale: Float
  var grain: Float = 0
}

/// What every such view shares: the device, its queue and the one pipeline.
private final class LightGPU {
  static let shared = LightGPU()
  let device = MTLCreateSystemDefaultDevice()
  let queue: MTLCommandQueue?
  let pipeline: MTLRenderPipelineState?
  static let format = MTLPixelFormat.bgra8Unorm

  private init() {
    queue = device?.makeCommandQueue()
    guard let device = device, let library = device.makeDefaultLibrary() else {
      pipeline = nil
      return
    }
    let d = MTLRenderPipelineDescriptor()
    d.label = "light"
    d.vertexFunction = library.makeFunction(name: "light_vertex")
    d.fragmentFunction = library.makeFunction(name: "light_fragment")
    let c = d.colorAttachments[0]!
    c.pixelFormat = LightGPU.format
    c.isBlendingEnabled = true
    c.rgbBlendOperation = .add
    c.alphaBlendOperation = .add
    c.sourceRGBBlendFactor = .one
    c.sourceAlphaBlendFactor = .one
    c.destinationRGBBlendFactor = .oneMinusSourceAlpha
    c.destinationAlphaBlendFactor = .oneMinusSourceAlpha
    pipeline = try? device.makeRenderPipelineState(descriptor: d)
  }
}

class LightSurface: MTKView, MTKViewDelegate {
  /// The picture as it is made.
  var list: LightList
  /// How grainy it is, like a printed picture: how much lighter or darker its specks are (0: smooth).
  var grain: Float = 0
  /// The colour it stands on; nil: what is behind the view shows through.
  var ground: RGB? {
    didSet {
      guard ground != oldValue else { return }
      paint()
      wake()
    }
  }

  private var buffers: [MTLBuffer] = []
  private var turn = 0
  private let inFlight = DispatchSemaphore(value: 3)
  private var lastDraw: CFTimeInterval = 0
  private var stillSince: CFTimeInterval = 0

  init(room: Int, rate: Int, ground: RGB?) {
    list = LightList(room: room)
    self.ground = ground
    super.init(frame: .zero, device: LightGPU.shared.device)
    colorPixelFormat = LightGPU.format
    framebufferOnly = true
    preferredFramesPerSecond = rate
    enableSetNeedsDisplay = true
    isPaused = true
    delegate = self
    let bytes = MemoryLayout<LightShape>.stride * room
    buffers = (0..<3).compactMap { _ in device?.makeBuffer(length: bytes, options: .storageModeShared) }
    paint()
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  private func paint() {
    if let g = ground {
      isOpaque = true
      backgroundColor = UIColor(red: CGFloat(g.r), green: CGFloat(g.g), blue: CGFloat(g.b), alpha: 1)
      clearColor = MTLClearColor(red: g.r, green: g.g, blue: g.b, alpha: 1)
    } else {
      isOpaque = false
      backgroundColor = .clear
      clearColor = MTLClearColor(red: 0, green: 0, blue: 0, alpha: 0)
    }
  }

  /// The next picture into `list` (empty when this is called), `dt` seconds after the last one. True when nothing in it
  /// moves: after a quarter of a second of that the view rests until `wake`.
  func compose(now: CFTimeInterval, dt: Double) -> Bool { true }

  /// Draws until everything has settled, then rests.
  func wake() {
    stillSince = 0
    if isPaused {
      lastDraw = CACurrentMediaTime()
      isPaused = false
    }
  }

  override func layoutSubviews() {
    super.layoutSubviews()
    wake()
  }

  func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) { wake() }

  func draw(in view: MTKView) {
    let now = CACurrentMediaTime()
    let dt = lastDraw > 0 ? min(0.1, now - lastDraw) : 1.0 / 60
    lastDraw = now
    list.clear()
    if compose(now: now, dt: dt) {
      if stillSince == 0 { stillSince = now } else if now - stillSince > 0.25 { isPaused = true }
    } else {
      stillSince = 0
    }

    guard let pipeline = LightGPU.shared.pipeline, let queue = LightGPU.shared.queue, buffers.count == 3,
          let pass = currentRenderPassDescriptor, let drawable = currentDrawable else { return }
    inFlight.wait()
    let buffer = buffers[turn]
    turn = (turn + 1) % 3
    let count = min(list.shapes.count, list.room)
    list.shapes.withUnsafeBytes { raw in
      if let base = raw.baseAddress, count > 0 {
        buffer.contents().copyMemory(from: base, byteCount: MemoryLayout<LightShape>.stride * count)
      }
    }
    let scale = bounds.width > 0 ? Float(drawableSize.width / bounds.width) : 1
    var frame = LightFrame(size: SIMD2(Float(bounds.width), Float(bounds.height)), scale: max(1, scale), grain: grain)
    guard let commands = queue.makeCommandBuffer(), let enc = commands.makeRenderCommandEncoder(descriptor: pass) else {
      inFlight.signal()
      return
    }
    enc.setRenderPipelineState(pipeline)
    enc.setVertexBuffer(buffer, offset: 0, index: 0)
    enc.setVertexBytes(&frame, length: MemoryLayout<LightFrame>.stride, index: 1)
    if count > 0 { enc.drawPrimitives(type: .triangleStrip, vertexStart: 0, vertexCount: 4, instanceCount: count) }
    enc.endEncoding()
    let done = inFlight
    commands.addCompletedHandler { _ in done.signal() }
    commands.present(drawable)
    commands.commit()
  }
}
