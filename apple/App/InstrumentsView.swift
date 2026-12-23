// AFTERGLOW for the iPhone – the instruments: every MIDI source connected (cable and Bluetooth), what its own lights
// show (a Lightpad and a LUMI keyboard are driven), and what the device and the audio thread report.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import Combine
import CoreAudioKit
import GlowKit

struct InstrumentsView: View {
  @EnvironmentObject private var app: Afterglow
  @Environment(\.dismiss) private var dismiss
  @State private var bluetooth = false

  var body: some View {
    NavigationStack {
      List {
        Section {
          if app.sources.isEmpty {
            Text("Nothing connected yet. Plug in a Lightpad or a keyboard, or find a Bluetooth one below. A Lightpad lights up with this grid and its side button steps the tracks; LUMI keys light the key's notes.")
              .font(.footnote)
              .foregroundColor(.faint)
          }
          ForEach(app.sources) { source in
            VStack(alignment: .leading, spacing: 2) {
              HStack {
                Text(source.name).foregroundColor(.ink)
                Spacer()
                Text(InstrumentsView.word(for: source))
                  .foregroundColor(source.shows == .lit ? Color.switchOn : Color.faint)
              }
              if !source.detail.isEmpty {
                Text(source.detail).font(.footnote).foregroundColor(.faint)
              }
            }
          }
          Button("Bluetooth MIDI instruments") { bluetooth = true }
          Button("Look again") { app.rescan() }
        } header: {
          Text("Instruments")
        }
        Section {
          ForEach(Array(app.facts.enumerated()), id: \.offset) { _, fact in
            HStack {
              Text(fact.0).foregroundColor(.faint)
              Spacer()
              Text(fact.1).monospacedDigit().foregroundColor(.ink)
            }
            .font(.footnote)
          }
        } header: {
          Text("What the device reports")
        }
      }
      .navigationTitle("Instruments")
      .navigationBarTitleDisplayMode(.inline)
      .toolbar {
        ToolbarItem(placement: .confirmationAction) { Button("Done") { dismiss() } }
      }
    }
    .preferredColorScheme(.dark)
    .sheet(isPresented: $bluetooth, onDismiss: { app.rescan() }) {
      BluetoothMIDI().ignoresSafeArea()
    }
    .onAppear { app.watchFacts(true) }
    .onDisappear { app.watchFacts(false) }
    .onReceive(Timer.publish(every: 0.5, on: .main, in: .common).autoconnect()) { _ in app.readFacts() }
  }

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

/// Apple's own screen for finding and connecting Bluetooth MIDI instruments.
struct BluetoothMIDI: UIViewControllerRepresentable {
  func makeUIViewController(context: Context) -> UINavigationController {
    UINavigationController(rootViewController: CABTMIDICentralViewController())
  }

  func updateUIViewController(_ controller: UINavigationController, context: Context) {}
}
