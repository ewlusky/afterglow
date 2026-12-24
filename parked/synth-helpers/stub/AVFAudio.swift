import Foundation
public typealias AVAudioFrameCount = UInt32
public class AVAudioFormat: NSObject { public init?(standardFormatWithSampleRate: Double, channels: UInt32) {}; public var channelCount: UInt32 { 1 }; public var sampleRate: Double { 48000 } }
public class AVAudioPCMBuffer: NSObject { public init?(pcmFormat: AVAudioFormat, frameCapacity: AVAudioFrameCount) {}; public var frameLength: AVAudioFrameCount = 0; public var floatChannelData: UnsafePointer<UnsafeMutablePointer<Float>>? { nil } }
public class AVAudioFile: NSObject { public init(forReading: URL) throws {}; public init(forWriting: URL, settings: [String: Any]) throws {}; public var processingFormat: AVAudioFormat { AVAudioFormat(standardFormatWithSampleRate: 1, channels: 1)! }; public var length: Int64 { 0 }
  public func read(into: AVAudioPCMBuffer, frameCount: AVAudioFrameCount) throws {}; public func write(from: AVAudioPCMBuffer) throws {} }
public let AVFormatIDKey = "", AVSampleRateKey = "", AVNumberOfChannelsKey = ""
