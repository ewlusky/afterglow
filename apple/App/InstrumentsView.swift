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
  /// (one for all: a publisher made in the body starts afresh with every beat of the loops, and never comes to its time)
  private static let half = Timer.publish(every: 0.5, on: .main, in: .common).autoconnect()

  var body: some View {
    let ink = Ink.track(app.song.selected)
    ScrollView {
      VStack(alignment: .leading, spacing: 10) {
        HStack {
          Text("Instruments").font(.look(28, .title)).tracking(-0.4).foregroundColor(Ink.cream.color).accessibilityAddTraits(.isHeader)
          Spacer()
          Button { dismiss() } label: {
            Image(systemName: "xmark").font(.system(size: 18, weight: .semibold)).foregroundColor(Ink.cream.color).frame(width: 44, height: 44)
          }
          .buttonStyle(Dims())
          .accessibilityLabel("Done")
        }
        if app.sources.isEmpty {
          Text("Nothing is connected yet. Plug in a Lightpad or a keyboard, or find one over Bluetooth. A Lightpad lights up with the same pads you see here, and its side button goes to the next instrument. LUMI keys light the notes of your scale.")
            .font(.look(16, .medium)).lineSpacing(3).foregroundColor(Ink.quiet.color).padding(.bottom, 4)
        }
        ForEach(app.sources) { source in row(source, ink) }
        HStack(spacing: 8) {
          Button { bluetooth = true } label: { Text("Find over Bluetooth") }
            .buttonStyle(Chip(on: app.sources.isEmpty, height: 48, size: 16, round: 24))
          Button { app.rescan() } label: { Text("Look again") }
            .buttonStyle(Chip(height: 48, size: 16, round: 24))
        }
        .padding(.top, 2)
        Text("What this device reports").font(.look(17)).foregroundColor(Ink.cream.color).padding(.top, 18).accessibilityAddTraits(.isHeader)
        ForEach(Array(app.facts.enumerated()), id: \.offset) { _, fact in
          HStack(alignment: .firstTextBaseline) {
            Text(fact.0).foregroundColor(Ink.quiet.color)
            Spacer()
            Text(fact.1).monospacedDigit().foregroundColor(Ink.cream.color).multilineTextAlignment(.trailing)
          }
          .font(.look(15, .medium))
          .accessibilityElement(children: .combine)
        }
      }
      .padding(.horizontal, 20)
      .padding(.vertical, 14)
    }
    .background(Ink.ground.color.ignoresSafeArea())
    .dynamicTypeSize(...DynamicTypeSize.xLarge)
    .preferredColorScheme(.dark)
    .sheet(isPresented: $bluetooth, onDismiss: { app.rescan() }) {
      BluetoothMIDI().ignoresSafeArea()
    }
    .onAppear { app.watchFacts(true) }
    .onDisappear { app.watchFacts(false) }
    .onReceive(InstrumentsView.half) { _ in app.readFacts() }
  }

  private func row(_ source: GlowMIDI.Source, _ ink: Ink) -> some View {
    HStack(spacing: 12) {
      VStack(alignment: .leading, spacing: 2) {
        Text(source.name).font(.look(17)).foregroundColor(Ink.cream.color)
        if !source.detail.isEmpty { Text(source.detail).font(.look(14.5, .medium)).foregroundColor(Ink.quiet.color) }
      }
      Spacer(minLength: 0)
      Text(InstrumentsView.word(for: source)).font(.look(15)).foregroundColor((source.shows == .lit ? ink.say : Ink.quiet).color)
    }
    .padding(.horizontal, 16)
    .padding(.vertical, 12)
    .frame(minHeight: 60)
    .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(Ink.board.color))
    .accessibilityElement(children: .combine)
  }

  /// What the list says of a source: what it is, and whether its own lights are AFTERGLOW's.
  static func word(for source: GlowMIDI.Source) -> String {
    let what: String
    switch source.kind {
    case .lightpad: what = "Lightpad"
    case .lumi: what = "LUMI"
    case .surface: what = "Pad"
    case .keyboard: what = "Keys"
    }
    switch source.shows {
    case .lit: return what + ", lit"
    case .wait: return what + ", on its way"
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
