// AFTERGLOW for the iPhone – the proof screen's views.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import CoreAudioKit
import UniformTypeIdentifiers
import GlowKit

struct ProofView: View {
  @EnvironmentObject private var model: ProofModel
  @State private var bluetooth = false
  @State private var adding = false
  @State private var removing: GlowPack?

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
            ForEach(model.sounds) { choice in
              Text(choice.name).tag(choice.id)
            }
          }
          .pickerStyle(.menu)
        }

        Toggle("Smoother room (try both)", isOn: $model.smoothRoom)

        PadGrid()

        VStack(alignment: .leading, spacing: 8) {
          HStack {
            Text("Your sounds").font(.headline)
            Spacer()
            Button("Add a pack") { adding = true }
          }
          if model.packs.isEmpty {
            Text("No pack yet. Add a zip of sounds here, or put it into AFTERGLOW's folder in the Files app.")
              .font(.footnote).foregroundStyle(.secondary)
          }
          if !model.note.isEmpty {
            Text(model.note).font(.footnote).foregroundStyle(.orange)
          }
          ForEach(model.packs) { pack in
            DisclosureGroup {
              VStack(alignment: .leading, spacing: 10) {
                ForEach(pack.sounds) { sound in
                  SoundRow(sound: sound)
                }
                ForEach(pack.skipped) { skipped in
                  Text("\(skipped.name): \(skipped.why)").foregroundStyle(.secondary)
                }
                Button("Remove \(pack.file)", role: .destructive) { removing = pack }
              }
              .font(.footnote)
              .frame(maxWidth: .infinity, alignment: .leading)
              .padding(.top, 6)
            } label: {
              HStack {
                Text(pack.name)
                Spacer()
                Text(pack.sounds.count == 1 ? "1 sound" : "\(pack.sounds.count) sounds").foregroundStyle(.secondary)
              }
              .font(.subheadline)
            }
          }
          ForEach(model.unread) { zip in
            Text("\(zip.id): \(zip.why)").font(.footnote).foregroundStyle(.secondary)
          }
        }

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
    .fileImporter(isPresented: $adding, allowedContentTypes: [UTType.zip], allowsMultipleSelection: true) { result in
      if case .success(let urls) = result { model.add(urls) }
    }
    .confirmationDialog("Remove this zip from AFTERGLOW?", isPresented: Binding(get: { removing != nil }, set: { if !$0 { removing = nil } }), titleVisibility: .visible) {
      Button("Remove", role: .destructive) {
        if let pack = removing { model.remove(pack) }
        removing = nil
      }
    } message: {
      Text("\(removing?.file ?? "") leaves AFTERGLOW's folder on this device, with every pack in it. Sounds of it that are on a track play on until the app closes.")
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

/// A sound of a pack: a tap puts it on the track on view.
struct SoundRow: View {
  @EnvironmentObject private var model: ProofModel
  let sound: GlowPackSound

  private var colour: Color {
    let c = sound.colours.first ?? 0x7199FF
    return Color(red: Double((c >> 16) & 255) / 255, green: Double((c >> 8) & 255) / 255, blue: Double(c & 255) / 255)
  }

  var body: some View {
    Button {
      model.play(sound)
    } label: {
      HStack(spacing: 8) {
        Circle().fill(colour).frame(width: 10, height: 10)
        Text(sound.name)
        if sound.isKit {
          Text("kit").foregroundStyle(.secondary)
        }
        if sound.isSynth {
          Text("synth").foregroundStyle(.secondary)
        }
        Spacer()
        if model.loading == sound.id {
          ProgressView()
        } else if model.held.contains(sound.id) {
          Image(systemName: "checkmark").foregroundStyle(.green)
        }
      }
    }
    .disabled(model.loading != nil)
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
  /// The note this finger started, released as it was: the grid can change under a held finger (a track change).
  @State private var held = 0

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
              held = note
              model.note(on: true, note: note, finger: finger)
            }
          }
          .onEnded { _ in release() }
      )
      .onDisappear { release() }
  }

  private func release() {
    guard down else { return }
    down = false
    model.note(on: false, note: held, finger: finger)
  }
}

/// Apple's own screen for finding and connecting Bluetooth MIDI instruments.
struct BluetoothMIDI: UIViewControllerRepresentable {
  func makeUIViewController(context: Context) -> UINavigationController {
    UINavigationController(rootViewController: CABTMIDICentralViewController())
  }

  func updateUIViewController(_ controller: UINavigationController, context: Context) {}
}
