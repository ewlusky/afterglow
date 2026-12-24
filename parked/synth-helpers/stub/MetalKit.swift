@_exported import UIKit
open class MTKView: UIView { public var isPaused = false; public var enableSetNeedsDisplay = false; open func draw() {} }
public class MTLLibrary { public var functionNames: [String] = [] }
public class MTLDevice { public func makeDefaultLibrary() -> MTLLibrary? { nil } }
public func MTLCreateSystemDefaultDevice() -> MTLDevice? { nil }
