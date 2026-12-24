import AudioToolbox
import SynthCore
public final class SynthAudioUnit: AUAudioUnit {
  public let engine = SynthEngine(sampleRate: 48000)!
  public private(set) var patchName = ""
  var alone: Bool { true }
  public var patch: SynthPatch { get { SynthPatch() } set {} }
  public static let component = AudioComponentDescription()
  public static let inApp = AudioComponentDescription()
  public init(componentDescription: AudioComponentDescription, options: [Int] = []) throws {}
  public func catchUp() {}
  public func set(_ r: SynthRoute?, at: Int) {}
  public func set(_ wave: SynthWave?, of osc: Int) {}
  public func keep(tempo: Double) {}
  public func call(_ name: String) { patchName = name }
  var shelf = SynthShelf.own
  var currentPreset: (name: String, number: Int)? { nil }
}
