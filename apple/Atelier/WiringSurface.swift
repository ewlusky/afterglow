// ATELIER for the iPad – the view that draws the wiring table's light: the frame is made in plain Swift (WiringLight.swift),
// drawn by the GPU (WiringLight.metal) at the display's own rate, and at rest once nothing on the table moves.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).

import MetalKit
import UIKit

/// The frame for the GPU (WiringLight.metal TableFrame).
private struct TableFrame {
  var size: SIMD2<Float>
  var scale: Float
}

/// What every such view shares: the device, its queue and the one pipeline.
private final class TableGPU {
  static let shared = TableGPU()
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
    d.label = "table light"
    d.vertexFunction = library.makeFunction(name: "table_vertex")
    d.fragmentFunction = library.makeFunction(name: "table_fragment")
    let c = d.colorAttachments[0]!
    c.pixelFormat = TableGPU.format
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

final class WiringSurface: MTKView, MTKViewDelegate {
  /// The frame as it is made.
  private var light: TableLight
  /// Makes the next frame into the light it is handed (empty when this is called) for a view of this many points,
  /// so many seconds after the last one. True when nothing in it moves: after a quarter of a second of that the view
  /// rests until `wake`.
  var compose: ((inout TableLight, CGSize, Double) -> Bool)?

  private var corners: [MTLBuffer] = []
  private var triangles: [MTLBuffer] = []
  private var turn = 0
  private let inFlight = DispatchSemaphore(value: 3)
  private var lastDraw: CFTimeInterval = 0
  private var stillSince: CFTimeInterval = 0

  init(room: Int = 48000, rate: Int = 60) {
    light = TableLight(room: room)
    super.init(frame: .zero, device: TableGPU.shared.device)
    colorPixelFormat = TableGPU.format
    framebufferOnly = true
    preferredFramesPerSecond = rate
    enableSetNeedsDisplay = true
    isPaused = true
    delegate = self
    isOpaque = true
    let g = TableLight.ground
    backgroundColor = UIColor(red: CGFloat(g.r), green: CGFloat(g.g), blue: CGFloat(g.b), alpha: 1)
    clearColor = MTLClearColor(red: g.r, green: g.g, blue: g.b, alpha: 1)
    // (a corner is nine words; no frame has more than three triangle corners for each of its own)
    let word = MemoryLayout<UInt32>.stride
    corners = (0..<3).compactMap { _ in device?.makeBuffer(length: word * TableLight.words * room, options: .storageModeShared) }
    triangles = (0..<3).compactMap { _ in device?.makeBuffer(length: word * 3 * room, options: .storageModeShared) }
  }

  required init(coder: NSCoder) { fatalError("made in code") }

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
    light.clear()
    if compose?(&light, bounds.size, dt) ?? true {
      if stillSince == 0 { stillSince = now } else if now - stillSince > 0.25 { isPaused = true }
    } else {
      stillSince = 0
    }

    guard let pipeline = TableGPU.shared.pipeline, let queue = TableGPU.shared.queue, corners.count == 3, triangles.count == 3,
          let pass = currentRenderPassDescriptor, let drawable = currentDrawable else { return }
    inFlight.wait()
    let cornerBuffer = corners[turn], triangleBuffer = triangles[turn]
    turn = (turn + 1) % 3
    let word = MemoryLayout<UInt32>.stride
    let cornerWords = min(light.corners.count, cornerBuffer.length / word), triangleWords = min(light.triangles.count, triangleBuffer.length / word) / 3 * 3
    light.corners.withUnsafeBytes { raw in
      if let base = raw.baseAddress, cornerWords > 0 { cornerBuffer.contents().copyMemory(from: base, byteCount: word * cornerWords) }
    }
    light.triangles.withUnsafeBytes { raw in
      if let base = raw.baseAddress, triangleWords > 0 { triangleBuffer.contents().copyMemory(from: base, byteCount: word * triangleWords) }
    }
    let scale = bounds.width > 0 ? Float(drawableSize.width / bounds.width) : 1
    var frame = TableFrame(size: SIMD2(Float(bounds.width), Float(bounds.height)), scale: max(1, scale))
    guard let commands = queue.makeCommandBuffer(), let enc = commands.makeRenderCommandEncoder(descriptor: pass) else {
      inFlight.signal()
      return
    }
    enc.setRenderPipelineState(pipeline)
    enc.setVertexBuffer(cornerBuffer, offset: 0, index: 0)
    enc.setVertexBytes(&frame, length: MemoryLayout<TableFrame>.stride, index: 1)
    if triangleWords > 0 {
      enc.drawIndexedPrimitives(type: .triangle, indexCount: triangleWords, indexType: .uint32, indexBuffer: triangleBuffer, indexBufferOffset: 0)
    }
    enc.endEncoding()
    let done = inFlight
    commands.addCompletedHandler { _ in done.signal() }
    commands.present(drawable)
    commands.commit()
  }
}
