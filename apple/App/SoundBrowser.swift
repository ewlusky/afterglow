// AFTERGLOW for the iPhone – every sound for the track on view: the built-in ones by kind, and MY SOUNDS, the person's
// own packs (the zips in AFTERGLOW's folder, which the Files app shows), with a way to add more and to take one out.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import UniformTypeIdentifiers
import GlowKit

struct SoundBrowser: View {
  @EnvironmentObject private var app: Afterglow
  @Environment(\.dismiss) private var dismiss
  /// The kind on view: a built-in category's number, or `mine`.
  @State private var kind: Int?
  @State private var pack = ""
  @State private var adding = false
  @State private var removing: GlowPack?
  /// The browser started the phrase (HEAR IT).
  @State private var hearing = false
  private static let mine = -1

  var body: some View {
    let t = app.song.selected
    let look = app.looks[t]
    let shown = kind ?? startKind
    VStack(spacing: 0) {
      HStack(spacing: 10) {
        Text("TRACK \(t + 1)")
          .font(.system(size: 13, weight: .heavy))
          .foregroundColor(Color.ground)
          .padding(.horizontal, 10)
          .padding(.vertical, 6)
          .background(RoundedRectangle(cornerRadius: 8).fill(look.colour.color))
        Text(look.name).font(.system(size: 15, weight: .heavy)).foregroundColor(.ink).lineLimit(1)
        Spacer(minLength: 0)
        Button {
          let on = !app.transport.phrase
          if on { hearing = true }
          app.phrase(on)
        } label: { Text(app.transport.phrase ? "■ STOP" : "▶ HEAR IT") }
          .buttonStyle(Pill(on: app.transport.phrase, tint: .ink, height: 34, size: 12))
          .frame(width: 96)
          .accessibilityHint("Plays a phrase on this sound")
        Button { dismiss() } label: { Image(systemName: "xmark") }
          .buttonStyle(Pill(height: 34, size: 13))
          .frame(width: 40)
          .accessibilityLabel("Close")
      }
      .padding(.horizontal, 14)
      .padding(.top, 14)
      .padding(.bottom, 8)

      ScrollView(.horizontal, showsIndicators: false) {
        HStack(spacing: 6) {
          ForEach(kinds, id: \.self) { k in
            Button { kind = k } label: {
              Text(k == SoundBrowser.mine ? "MY SOUNDS" : app.categories[k])
            }
            .buttonStyle(Pill(on: k == shown, tint: k == SoundBrowser.mine ? .chordPink : .switchOn, height: 34, size: 12))
            .fixedSize()
          }
        }
        .padding(.horizontal, 14)
      }
      .padding(.bottom, 8)

      if shown == SoundBrowser.mine {
        MySounds(pack: $pack, adding: $adding, removing: $removing)
      } else {
        List {
          ForEach(app.builtIns.filter { $0.category == shown }) { s in
            Button { app.choose(builtIn: s.id) } label: {
              SoundRow(name: s.name, about: s.isKit ? "KIT · " + s.about : s.about, detail: "", colours: s.colours,
                       chosen: app.plays(builtIn: s.id, track: t), loading: false)
            }
            .listRowBackground(Color.panel)
          }
        }
        .listStyle(.plain)
        .scrollContentBackground(.hidden)
      }
    }
    .background(Color.ground.ignoresSafeArea())
    .preferredColorScheme(.dark)
    .fileImporter(isPresented: $adding, allowedContentTypes: [UTType.zip], allowsMultipleSelection: true) { result in
      if case .success(let urls) = result { app.add(urls) }
    }
    .confirmationDialog("Remove this zip from \(Brand.name)?", isPresented: Binding(get: { removing != nil }, set: { if !$0 { removing = nil } }), titleVisibility: .visible) {
      Button("Remove", role: .destructive) {
        if let p = removing { app.remove(p) }
        removing = nil
        pack = ""
      }
    } message: {
      Text("\(removing?.file ?? "") leaves \(Brand.name)'s folder on this device, with every pack in it. A track that plays one of its sounds goes back to its own.")
    }
    .onDisappear {
      if hearing && app.transport.phrase { app.phrase(false) }   // (the phrase this browser started stops with it)
    }
  }

  /// The built-in kinds that have sounds, then MY SOUNDS.
  private var kinds: [Int] {
    let used = Set(app.builtIns.map { $0.category })
    return (0..<app.categories.count).filter { used.contains($0) } + [SoundBrowser.mine]
  }

  /// The kind the browser opens on: the one of the track's sound.
  private var startKind: Int {
    let t = app.song.selected
    if app.song.tracks[t].mine != nil { return SoundBrowser.mine }
    let s = app.song.tracks[t].sound
    return s < app.builtIns.count ? app.builtIns[s].category : (kinds.first ?? SoundBrowser.mine)
  }
}

/// A sound in a list: its colours, its name, what it is.
struct SoundRow: View {
  let name: String
  let about: String
  let detail: String
  let colours: [RGB]
  let chosen: Bool
  let loading: Bool

  var body: some View {
    HStack(spacing: 10) {
      LinearGradient(colors: colours.map { $0.color }, startPoint: .leading, endPoint: .trailing)
        .frame(width: 34, height: 34)
        .clipShape(RoundedRectangle(cornerRadius: 8))
      VStack(alignment: .leading, spacing: 2) {
        Text(name).font(.system(size: 15, weight: .bold)).foregroundColor(.ink).lineLimit(1)
        if !about.isEmpty {
          Text(about).font(.system(size: 11, weight: .semibold)).foregroundColor(.faint).lineLimit(1)
        }
        if !detail.isEmpty {
          Text(detail).font(.system(size: 11)).foregroundColor(.faint).lineLimit(2)
        }
      }
      Spacer(minLength: 0)
      if loading {
        ProgressView().tint(.switchOn)
      } else if chosen {
        Image(systemName: "checkmark.circle.fill").foregroundColor(.switchOn)
      }
    }
    .padding(.vertical, 4)
    .contentShape(Rectangle())
    .accessibilityElement(children: .combine)
    .accessibilityAddTraits(chosen ? [.isSelected] : [])
  }
}

/// MY SOUNDS: the packs, their sounds, adding and removing.
private struct MySounds: View {
  @EnvironmentObject private var app: Afterglow
  @Binding var pack: String
  @Binding var adding: Bool
  @Binding var removing: GlowPack?

  var body: some View {
    let t = app.song.selected
    let packs = app.packs.filter { !$0.sounds.isEmpty }.sorted { $0.name < $1.name }
    let chosen = packs.first { $0.id == pack }
    VStack(spacing: 8) {
      ScrollView(.horizontal, showsIndicators: false) {
        HStack(spacing: 6) {
          Button { adding = true } label: { Label("ADD", systemImage: "plus") }
            .buttonStyle(Pill(on: true, tint: .chordPink, height: 32, size: 12))
            .fixedSize()
            .disabled(app.adding)
          if !packs.isEmpty {
            Button { pack = "" } label: { Text("ALL") }
              .buttonStyle(Pill(on: chosen == nil, height: 32, size: 12))
              .fixedSize()
          }
          ForEach(packs) { p in
            Button { pack = p.id } label: { Text("\(p.name) (\(p.sounds.count))") }
              .buttonStyle(Pill(on: p.id == pack, height: 32, size: 12))
              .fixedSize()
          }
        }
        .padding(.horizontal, 14)
      }
      if app.adding {
        HStack(spacing: 8) {
          ProgressView().tint(.switchOn)
          Text(app.libraryNote).font(.system(size: 12, weight: .semibold)).foregroundColor(.faint)
        }
      } else if !app.libraryNote.isEmpty {
        Text(app.libraryNote)
          .font(.system(size: 12, weight: .semibold))
          .foregroundColor(.switchOn)
          .frame(maxWidth: .infinity, alignment: .leading)
          .padding(.horizontal, 14)
      }
      List {
        if packs.isEmpty && !app.adding {
          Text("No pack yet. ADD takes zips of sounds from Files; or put them into \(Brand.name)'s folder in the Files app, or from a computer over a cable. NOISE packs, our own packs, and folders of WAV, FLAC or AIFF samples all play.")
            .font(.system(size: 13))
            .foregroundColor(.faint)
            .listRowBackground(Color.clear)
        }
        ForEach(sounds(packs, chosen)) { s in
          Button { app.choose(mine: s) } label: {
            SoundRow(name: s.name,
                     about: s.pack + " · " + (s.isKit ? "KIT" : category(s.category)) + (s.isSynth ? " · SYNTH" : ""),
                     detail: s.about, colours: s.colours.map { RGB($0) },
                     chosen: app.plays(mine: s.id, track: t), loading: app.looks[t].loading && app.plays(mine: s.id, track: t))
          }
          .listRowBackground(Color.panel)
        }
        if let p = chosen {
          ForEach(p.skipped) { x in
            Text("\(x.name): \(x.why)").font(.system(size: 11)).foregroundColor(.faint).listRowBackground(Color.clear)
          }
          Button(role: .destructive) { removing = p } label: { Text("Remove \(p.file)") }
            .listRowBackground(Color.clear)
        }
        ForEach(app.unread) { zip in
          Text("\(zip.id): \(zip.why)").font(.system(size: 11)).foregroundColor(.faint).listRowBackground(Color.clear)
        }
      }
      .listStyle(.plain)
      .scrollContentBackground(.hidden)
    }
  }

  private func sounds(_ packs: [GlowPack], _ chosen: GlowPack?) -> [GlowPackSound] {
    let from = chosen.map { [$0] } ?? packs
    return from.flatMap { $0.sounds }.sorted { ($0.pack, $0.name) < ($1.pack, $1.name) }
  }

  private func category(_ c: Int) -> String {
    c >= 0 && c < app.categories.count ? app.categories[c] : ""
  }
}
