// SynthKit - the proof screen: every parameter as a plain control, and a row of keys.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// Not the synth's face yet. It is made from the table of parameters, so whatever the core can do can be tried, in the app
// and in the plug-in alike. It speaks to the Audio Unit the way any host's screen does: values through the parameter
// tree, notes through the unit's own MIDI block.

import SwiftUI
import AudioToolbox

/// What the screen shows of one Audio Unit. Main thread.
public final class SynthModel: ObservableObject {
  @Published public fileprivate(set) var values: [Float]
  @Published fileprivate(set) var held: Set<Int> = []
  private let unit: AUAudioUnit
  private var token: AUParameterObserverToken?
  private var watch: Timer?

  public init(unit: AUAudioUnit) {
    self.unit = unit
    let ours = unit as? SynthAudioUnit               // (in another process it is only a stand-in for ours)
    ours?.catchUp()
    values = SynthParam.all.map { unit.parameterTree?.parameter(withAddress: AUParameterAddress($0.id))?.value ?? $0.start }
    // (a host's automation, a patch, another screen: told on a thread of the system's)
    token = unit.parameterTree?.token(byAddingParameterObserver: { [weak self] address, value in
      DispatchQueue.main.async {
        guard let p = SynthParam.numbered(UInt32(address)) else { return }
        self?.values[p.index] = value
      }
    })
    if let ours = ours {
      watch = Timer.scheduledTimer(withTimeInterval: 0.25, repeats: true) { [weak ours] _ in ours?.catchUp() }
    }
  }

  deinit {
    watch?.invalidate()
    if let token = token { unit.parameterTree?.removeParameterObserver(token) }
  }

  func set(_ p: SynthParam, _ value: Float, _ event: AUParameterAutomationEventType = .value) {
    values[p.index] = p.fit(value)
    unit.parameterTree?.parameter(withAddress: AUParameterAddress(p.id))?
      .setValue(p.fit(value), originator: token, atHostTime: 0, eventType: event)
  }

  func key(_ note: Int, down: Bool) {
    guard held.contains(note) != down else { return }
    if down { held.insert(note) } else { held.remove(note) }
    unit.scheduleMIDIEventBlock?(AUEventSampleTimeImmediate, 0, 3, [down ? 0x90 : 0x80, UInt8(note), down ? 100 : 0])
  }

  /// Every note stops, the screen's own among them.
  func hush() {
    held = []
    unit.reset()
  }
}

public struct SynthView: View {
  @ObservedObject private var model: SynthModel

  public init(model: SynthModel) { self.model = model }

  private var groups: [String] {
    SynthParam.all.reduce(into: []) { if $0.last != $1.group { $0.append($1.group) } }
  }

  public var body: some View {
    VStack(spacing: 0) {
      ScrollView {
        LazyVGrid(columns: [GridItem(.adaptive(minimum: 320), spacing: 24, alignment: .top)], alignment: .leading, spacing: 24) {
          ForEach(groups, id: \.self) { group in
            VStack(alignment: .leading, spacing: 14) {
              Text(group).font(.headline)
              ForEach(SynthParam.all.filter { $0.group == group }) { p in
                SynthControl(p: p, model: model)
              }
            }
          }
        }
        .padding(24)
      }
      SynthKeys(model: model)
        .frame(height: 150)
        .padding(12)
    }
  }
}

private struct SynthControl: View {
  let p: SynthParam
  @ObservedObject var model: SynthModel
  private var value: Float { model.values[p.index] }

  var body: some View {
    VStack(alignment: .leading, spacing: 4) {
      HStack {
        Text(p.name)
        Spacer()
        Text(p.text(value)).monospacedDigit().foregroundColor(.secondary)
      }
      .accessibilityHidden(true)
      if p.kind == .choice {
        Picker(p.fullName, selection: Binding(get: { Int(value) }, set: { model.set(p, Float($0)) })) {
          ForEach(p.choices.indices, id: \.self) { Text(p.choices[$0]).tag($0) }
        }
        .pickerStyle(.segmented)
      } else {
        Slider(value: Binding(get: { p.knob(value) }, set: { model.set(p, p.turn($0)) }), in: 0...1) { touched in
          model.set(p, value, touched ? .touch : .release)
        }
        .accessibilityLabel(p.fullName)
        .accessibilityValue(p.text(value))
      }
    }
    .frame(minHeight: 44)
  }
}

/// Two octaves of keys from C3, played by any number of fingers.
private struct SynthKeys: View {
  @ObservedObject var model: SynthModel

  var body: some View {
    HStack(spacing: 3) {
      ForEach(48..<73, id: \.self) { SynthKey(note: $0, model: model) }
    }
  }
}

private struct SynthKey: View {
  let note: Int
  @ObservedObject var model: SynthModel
  // (a gesture's own state goes back by itself when iOS takes the touch away, where onEnded is never called: no note
  // is left sounding)
  @GestureState private var down = false
  private var black: Bool { [1, 3, 6, 8, 10].contains(note % 12) }

  var body: some View {
    RoundedRectangle(cornerRadius: 5)
      .fill(model.held.contains(note) ? Color.accentColor : Color.primary.opacity(black ? 0.25 : 0.75))
      .gesture(DragGesture(minimumDistance: 0).updating($down) { _, state, _ in state = true })
      .onChange(of: down) { _, now in model.key(note, down: now) }
      .onDisappear { model.key(note, down: false) }
      .accessibilityLabel("Key \(note)")
  }
}
