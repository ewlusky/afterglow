import Foundation
public typealias CFTimeInterval = Double
public func CACurrentMediaTime() -> CFTimeInterval { 0 }
open class CALayer: NSObject {}
public class CAMetalLayer: CALayer { public var maximumDrawableCount = 3 }
public struct Selector { public init(_ s: String) {} }
public struct CAFrameRateRange { public init(minimum: Float, maximum: Float, preferred: Float? = nil) {} }
public class CADisplayLink: NSObject { public init(target: Any, selector: Selector) {}; public var isPaused = false; public var preferredFrameRateRange = CAFrameRateRange(minimum: 1, maximum: 1); public func invalidate() {}; public func add(to: RunLoop, forMode: RunLoop.Mode) {} }
