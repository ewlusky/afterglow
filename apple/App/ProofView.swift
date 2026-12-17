// AFTERGLOW for the iPhone – the proof screen's views.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import CoreAudioKit
import GlowKit

struct ProofView: View {
  @EnvironmentObject private var model: ProofModel
  @State private var bluetooth = false

  var body: some View {
    ScrollView {
      VStack(alignment: .leading, spacing: 16) {
        HStack {
          Text("AFTERGLOW").font(.title2.weight(.bold))
          Spacer()
          Text(model.status).font(.footnote).foregroundStyle(.secondary)
        }

        Picker("Track", selection: Binding(get: { model.track }, set: { model.choose(track: $0) })) {
          ForEach(0..<ProofModel.tracks, id: \.self) { index in
            Text("Track \(index + 1)").tag(index)
          }
        }
        .pickerStyle(.segmented)

        if !model.sounds.isEmpty {
          Picker("Sound", selection: Binding(get: { model.sound }, set: { model.choose(sound: $0) })) {
            ForEach(Array(model.sounds.enumerated()), id: \.offset) { index, name in
              Text(name).tag(index)
            }
          }
          .pickerStyle(.menu)
        }

        PadGrid()

        VStack(alignment: .leading, spacing: 8) {
          HStack {
            Text("MIDI in").font(.headline)
            Spacer()
            Button("Bluetooth") { bluetooth = true }
            Button("Look again") { model.rescan() }
          }
          if model.sources.isEmpty {
            Text("No MIDI source yet.").font(.footnote).foregroundStyle(.secondary)
          }
          ForEach(model.sources) { source in
            VStack(alignment: .leading, spacing: 2) {
              HStack {
                Text(source.name)
                Spacer()
                Text(ProofView.word(for: source)).foregroundStyle(source.shows == .lit ? Color.green : Color.secondary)
              }
              if !source.detail.isEmpty {
                Text(source.detail).foregroundStyle(.secondary)
              }
            }
            .font(.footnote)
          }
        }

        VStack(alignment: .leading, spacing: 6) {
          Text("What the device reports").font(.headline)
          ForEach(model.facts) { fact in
            HStack {
              Text(fact.id).foregroundStyle(.secondary)
              Spacer()
              Text(fact.value).monospacedDigit()
            }
            .font(.footnote)
          }
        }
      }
      .padding()
    }
    .sheet(isPresented: $bluetooth, onDismiss: { model.rescan() }) {
      BluetoothMIDI().ignoresSafeArea()
    }
  }
}

extension ProofView {
  /// What the list says of a source: what it is, and whether its own lights are AFTERGLOW's.
  static func word(for source: GlowMIDI.Source) -> String {
    let what: String
    switch source.kind {
    case .lightpad: what = "Lightpad"
    case .lumi: what = "LUMI"
    case .surface: what = "pad"
    case .keyboard: what = "keys"
    }
    switch source.shows {
    case .lit: return what + " ✓"
    case .wait: return what + " …"
    default: return what
    }
  }
}

struct PadGrid: View {
  @EnvironmentObject private var model: ProofModel

  var body: some View {
    VStack(spacing: 6) {
      ForEach(Array(model.grid.enumerated()), id: \.offset) { row, pads in
        HStack(spacing: 6) {
          ForEach(Array(pads.enumerated()), id: \.offset) { column, pad in
            PadCell(note: pad.note, finger: 1 + (row * pads.count + column) % 15, fill: pad.fill)
          }
        }
      }
    }
    .aspectRatio(1, contentMode: .fit)
  }
}

struct PadCell: View {
  @EnvironmentObject private var model: ProofModel
  let note: Int
  let finger: Int
  /// 0xRRGGBB, the colour a Lightpad shows for this pad.
  let fill: UInt32
  @State private var down = false

  private var colour: Color {
    Color(red: Double((fill >> 16) & 255) / 255, green: Double((fill >> 8) & 255) / 255, blue: Double(fill & 255) / 255)
  }

  var body: some View {
    RoundedRectangle(cornerRadius: 10)
      .fill(colour)
      .opacity(down ? 1 : 0.62)
      .overlay(RoundedRectangle(cornerRadius: 10).stroke(Color.white.opacity(down ? 0.9 : 0), lineWidth: 2))
      .gesture(
        DragGesture(minimumDistance: 0)
          .onChanged { _ in
            if !down {
              down = true
              model.note(on: true, note: note, finger: finger)
            }
          }
          .onEnded { _ in
            down = false
            model.note(on: false, note: note, finger: finger)
          }
      )
  }
}

/// Apple's own screen for finding and connecting Bluetooth MIDI instruments.
struct BluetoothMIDI: UIViewControllerRepresentable {
  func makeUIViewController(context: Context) -> UINavigationController {
    UINavigationController(rootViewController: CABTMIDICentralViewController())
  }

  func updateUIViewController(_ controller: UINavigationController, context: Context) {}
}
