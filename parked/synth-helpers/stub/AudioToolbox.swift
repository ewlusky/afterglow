@_exported import Foundation
public typealias AUParameterAddress = UInt64
public typealias AUEventSampleTime = Int64
public let AUEventSampleTimeImmediate: AUEventSampleTime = 0
public enum AUParameterAutomationEventType: UInt32 { case value = 0, touch, release }
public class AUParameter: NSObject { public func setValue(_ v: Float, originator: UnsafeMutableRawPointer?, atHostTime: UInt64, eventType: AUParameterAutomationEventType) {} }
public class AUParameterTree: NSObject { public func parameter(withAddress: AUParameterAddress) -> AUParameter? { nil } }
open class AUAudioUnit: NSObject { public var parameterTree: AUParameterTree? { nil }; public var scheduleMIDIEventBlock: ((AUEventSampleTime, UInt8, Int, UnsafePointer<UInt8>) -> Void)? { nil }; open func reset() {} }
public struct AudioComponentDescription { public init() {} }
