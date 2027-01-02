// A stand-in for Metal and MetalKit: the signatures the wiring table's view calls, written down by hand from Apple's
// documentation. It shows that the view's own code holds together, not that Apple spells its calls so.
@_exported import UIKit
@_exported import QuartzCore
import Foundation

public enum MTLPixelFormat { case bgra8Unorm }
public enum MTLBlendOperation { case add }
public enum MTLBlendFactor { case one, oneMinusSourceAlpha }
public enum MTLPrimitiveType { case triangle, triangleStrip }
public enum MTLIndexType { case uint16, uint32 }
public struct MTLResourceOptions: OptionSet { public let rawValue: UInt; public init(rawValue: UInt) { self.rawValue = rawValue }; public static let storageModeShared: MTLResourceOptions = [] }
public struct MTLClearColor { public init(red: Double, green: Double, blue: Double, alpha: Double) {} }
public protocol MTLFunction: AnyObject {}
public protocol MTLLibrary: AnyObject { func makeFunction(name: String) -> MTLFunction? }
public protocol MTLBuffer: AnyObject { func contents() -> UnsafeMutableRawPointer; var length: Int { get } }
public protocol MTLRenderPipelineState: AnyObject {}
public protocol MTLDrawable: AnyObject {}
public protocol CAMetalDrawable: MTLDrawable {}
public class MTLRenderPassDescriptor {}
public class MTLRenderPipelineColorAttachmentDescriptor {
  public var pixelFormat = MTLPixelFormat.bgra8Unorm; public var isBlendingEnabled = false
  public var rgbBlendOperation = MTLBlendOperation.add, alphaBlendOperation = MTLBlendOperation.add
  public var sourceRGBBlendFactor = MTLBlendFactor.one, sourceAlphaBlendFactor = MTLBlendFactor.one
  public var destinationRGBBlendFactor = MTLBlendFactor.one, destinationAlphaBlendFactor = MTLBlendFactor.one
}
public class MTLRenderPipelineColorAttachmentDescriptorArray { public subscript(i: Int) -> MTLRenderPipelineColorAttachmentDescriptor! { get { nil } set {} } }
public class MTLRenderPipelineDescriptor {
  public init() {}
  public var label: String?; public var vertexFunction: MTLFunction?; public var fragmentFunction: MTLFunction?
  public var colorAttachments = MTLRenderPipelineColorAttachmentDescriptorArray()
}
public protocol MTLRenderCommandEncoder: AnyObject {
  func setRenderPipelineState(_ s: MTLRenderPipelineState)
  func setVertexBuffer(_ b: MTLBuffer?, offset: Int, index: Int)
  func setVertexBytes(_ bytes: UnsafeRawPointer, length: Int, index: Int)
  func drawPrimitives(type: MTLPrimitiveType, vertexStart: Int, vertexCount: Int, instanceCount: Int)
  func drawIndexedPrimitives(type: MTLPrimitiveType, indexCount: Int, indexType: MTLIndexType, indexBuffer: MTLBuffer, indexBufferOffset: Int)
  func endEncoding()
}
public protocol MTLCommandBuffer: AnyObject {
  func makeRenderCommandEncoder(descriptor: MTLRenderPassDescriptor) -> MTLRenderCommandEncoder?
  func addCompletedHandler(_ h: @escaping (MTLCommandBuffer) -> Void)
  func present(_ d: MTLDrawable)
  func commit()
}
public protocol MTLCommandQueue: AnyObject { func makeCommandBuffer() -> MTLCommandBuffer? }
public protocol MTLDevice: AnyObject {
  func makeCommandQueue() -> MTLCommandQueue?
  func makeDefaultLibrary() -> MTLLibrary?
  func makeRenderPipelineState(descriptor: MTLRenderPipelineDescriptor) throws -> MTLRenderPipelineState
  func makeBuffer(length: Int, options: MTLResourceOptions) -> MTLBuffer?
}
public func MTLCreateSystemDefaultDevice() -> MTLDevice? { nil }
public protocol MTKViewDelegate: AnyObject {
  func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize)
  func draw(in view: MTKView)
}
open class MTKView: UIView {
  public init(frame: CGRect, device: MTLDevice?) { super.init(frame: frame) }
  public required init(coder: NSCoder) { fatalError() }
  public var device: MTLDevice?; public var colorPixelFormat = MTLPixelFormat.bgra8Unorm; public var framebufferOnly = true
  public var preferredFramesPerSecond = 60; public var enableSetNeedsDisplay = false; public var isPaused = false
  public weak var delegate: MTKViewDelegate?; public var clearColor = MTLClearColor(red: 0, green: 0, blue: 0, alpha: 1)
  public var currentRenderPassDescriptor: MTLRenderPassDescriptor? { nil }; public var currentDrawable: CAMetalDrawable? { nil }
  public var drawableSize = CGSize.zero
  open func draw() {}
}
