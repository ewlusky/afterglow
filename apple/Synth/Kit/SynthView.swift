// SynthKit - the proof screen: every parameter as a plain control, the routes as a plain list, and a row of keys.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// Not the synth's face yet. It is made from the table of parameters, so whatever the core can do can be tried, in the app
// and in the plug-in alike. It speaks to the Audio Unit the way any host's screen does: values through the parameter
// tree, notes through the unit's own MIDI block. Only the routes, which are no parameters, need the unit itself: a host that
// shows this screen for a unit in another process shows none.

import SwiftUI
import AudioToolbox

/// What the screen shows of one Audio Unit. Main thread.
public final class SynthModel: ObservableObject {
  @Published public fileprivate(set) var values: [Float]
  /// The unit's routes in their places. Nil: this is not the unit itself, and nobody can ask it.
  @Published public private(set) var routes: [SynthRoute?]?
  @Published fileprivate(set) var held: Set<Int> = []
  private let unit: AUAudioUnit
  private var token: AUParameterObserverToken?
  private var watch: Timer?

  public init(unit: AUAudioUnit) {
    self.unit = unit
    let ours = unit as? SynthAudioUnit               // (in another process it is only a stand-in for ours)
    ours?.catchUp()
    routes = ours?.engine.routes
    values = SynthParam.all.map { unit.parameterTree?.parameter(withAddress: AUParameterAddress($0.id))?.value ?? $0.start }
    // (a host's automation, a patch, another screen: told on a thread of the system's)
    token = unit.parameterTree?.token(byAddingParameterObserver: { [weak self] address, value in
      DispatchQueue.main.async {
        guard let p = SynthParam.numbered(UInt32(address)) else { return }
        self?.values[p.index] = value
      }
    })
    if let ours = ours {
      watch = Timer.scheduledTimer(withTimeInterval: 0.25, repeats: true) { [weak self, weak ours] _ in
        guard let ours = ours else { return }
        ours.catchUp()
        // (a host has opened a project, or another patch)
        let now = ours.engine.routes
        if let self = self, self.routes != now { self.routes = now }
      }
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

  public func set(_ route: SynthRoute?, at place: Int) {
    guard let ours = unit as? SynthAudioUnit else { return }
    ours.set(route, at: place)
    routes = ours.engine.routes
  }

  /// A new one in the first free place: the press opens the filter. It does nothing yet, its depth is 0.
  func addRoute() {
    guard let place = routes?.firstIndex(of: nil), let from = SynthSource.named("press"), let to = SynthTarget.named("filter1.cutoff") else { return }
    set(SynthRoute(from, to: to, depth: 0), at: place)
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
          if let routes = model.routes { SynthRoutes(routes: routes, model: model) }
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
        let choice = Picker(p.fullName, selection: Binding(get: { Int(value) }, set: { model.set(p, Float($0)) })) {
          ForEach(p.choices.indices, id: \.self) { Text(p.choices[$0]).tag($0) }
        }
        // (more than a finger can tell apart side by side: a menu)
        if p.choices.count > 7 { choice.pickerStyle(.menu) } else { choice.pickerStyle(.segmented) }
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

private struct SynthRoutes: View {
  let routes: [SynthRoute?]
  let model: SynthModel

  var body: some View {
    VStack(alignment: .leading, spacing: 14) {
      Text("Modulation").font(.headline)
      ForEach(routes.indices.filter { routes[$0] != nil }, id: \.self) { place in
        SynthRouteRow(route: routes[place]!, place: place, model: model)
      }
      Button("Add a route", action: model.addRoute)
        .disabled(!routes.contains(nil))
        .frame(minHeight: 44)
    }
  }
}

/// From, by, to, and the depth.
private struct SynthRouteRow: View {
  let route: SynthRoute
  let place: Int
  let model: SynthModel

  private func bound<V>(_ value: V, _ change: @escaping (inout SynthRoute, V) -> Void) -> Binding<V> {
    Binding(get: { value }, set: { new in
      var changed = route
      change(&changed, new)
      model.set(changed, at: place)
    })
  }

  var body: some View {
    VStack(alignment: .leading, spacing: 4) {
      HStack {
        Picker("From", selection: bound(route.from) { $0.from = $1 }) {
          ForEach(SynthSource.all) { Text($0.name).tag($0) }
        }
        Toggle("Both ways", isOn: bound(route.bothWays) { $0.bothWays = $1 }).fixedSize()
        Spacer()
        Button("Remove") { model.set(nil, at: place) }
      }
      HStack {
        Picker("By", selection: bound(route.by) { $0.by = $1 }) {
          Text("by nothing").tag(SynthSource?.none)
          ForEach(SynthSource.all) { Text("by \($0.name)").tag(SynthSource?.some($0)) }
        }
        if route.by != nil { Toggle("Both ways", isOn: bound(route.byBothWays) { $0.byBothWays = $1 }).fixedSize() }
      }
      HStack {
        // (another target has a depth of another unit: the knob stays where it is)
        Picker("To", selection: bound(route.to) { $0.depth = $1.turn($0.to.knob($0.depth)); $0.to = $1 }) {
          ForEach(SynthTarget.all) { Text("to \($0.fullName)").tag($0) }
        }
        Spacer()
        Text(route.to.text(route.depth)).monospacedDigit().foregroundColor(.secondary).accessibilityHidden(true)
      }
      Slider(value: bound(route.to.knob(route.depth)) { $0.depth = $0.to.turn($1) }, in: -1...1)
        .accessibilityLabel("Depth")
        .accessibilityValue(route.to.text(route.depth))
    }
    .pickerStyle(.menu)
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
