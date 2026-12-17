// AFTERGLOW for the iPhone – step 1: the proof screen's views.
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
            HStack {
              Text(source.name)
              Spacer()
              Text(source.isPad ? "pad" : "keys").foregroundStyle(.secondary)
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

struct PadGrid: View {
  @EnvironmentObject private var model: ProofModel

  var body: some View {
    VStack(spacing: 6) {
      ForEach(Array(model.grid.enumerated()), id: \.offset) { row, notes in
        HStack(spacing: 6) {
          ForEach(Array(notes.enumerated()), id: \.offset) { column, note in
            PadCell(note: note, finger: 1 + (row * notes.count + column) % 15, root: model.roots.contains(note))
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
  let root: Bool
  @State private var down = false

  var body: some View {
    RoundedRectangle(cornerRadius: 10)
      .fill(down ? Color.orange : (root ? Color(white: 0.32) : Color(white: 0.18)))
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
