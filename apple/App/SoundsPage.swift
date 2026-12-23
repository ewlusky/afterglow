// AFTERGLOW for the iPhone – every sound for the instrument in front, each by its picture: a touch puts it on, a few
// pads try it, "Use this sound" keeps it and closing goes back to the one before. Mine: the person's own packs, with a
// way to add more and to take one out.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import UniformTypeIdentifiers
import GlowKit

struct SoundsPage: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  @Environment(\.dismiss) private var dismiss
  /// What is on view: everything, a person's own, or one of the engine's kinds.
  private enum Kind: Hashable { case all, mine, category(Int) }
  @State private var kind = Kind.all
  @State private var pack = ""
  @State private var adding = false
  @State private var removing: GlowPack?
  /// The instrument's sound and its knobs as they were when this opened.
  @State private var before: TrackSettings?

  var body: some View {
    let t = app.song.selected, ink = Ink.track(t)
    VStack(spacing: 0) {
      header.padding(.leading, 20).padding(.trailing, 12)
      kinds.padding(.vertical, 6)
      ScrollViewReader { reader in
        ScrollView {
          if kind == .mine { mine } else { library }
        }
        .scrollIndicators(.hidden)
        .onAppear {
          if before == nil { before = app.song.tracks[t] }
          if let id = app.song.tracks[t].mine {
            kind = .mine
            DispatchQueue.main.async { reader.scrollTo(id, anchor: .center) }
          } else {
            reader.scrollTo(app.song.tracks[t].sound, anchor: .center)
          }
        }
      }
      chosen(ink)
    }
    .background(Ink.ground.color.ignoresSafeArea())
    .dynamicTypeSize(...DynamicTypeSize.xLarge)
    .preferredColorScheme(.dark)
    .fileImporter(isPresented: $adding, allowedContentTypes: [UTType.zip], allowsMultipleSelection: true) { result in
      if case .success(let urls) = result { app.add(urls) }
    }
    .confirmationDialog("Remove this pack?", isPresented: Binding(get: { removing != nil }, set: { if !$0 { removing = nil } }), titleVisibility: .visible) {
      Button("Remove", role: .destructive) {
        if let p = removing { app.remove(p) }
        removing = nil
        pack = ""
      }
    } message: {
      Text("\(removing?.file ?? "") leaves \(Brand.name)’s folder on this device, with every pack in it. An instrument that plays one of its sounds goes back to its own.")
    }
    .onDisappear { desk.stopTrying() }
  }

  private var header: some View {
    HStack(alignment: .firstTextBaseline, spacing: 10) {
      Text("Sounds").font(.look(28, .title)).tracking(-0.4).foregroundColor(Ink.cream.color)
      Text(changed ? "instead of \(old)" : "for \(old)").font(.look(15, .medium)).foregroundColor(Ink.quiet.color).lineLimit(1)
      Spacer(minLength: 0)
      Button(action: goBack) {
        Image(systemName: "xmark").font(.system(size: 18, weight: .semibold)).foregroundColor(Ink.cream.color).frame(width: 44, height: 44)
      }
      .buttonStyle(Dims())
      .accessibilityLabel(changed ? "Close, and keep \(old)" : "Close")
    }
    .frame(height: 48)
  }

  /// The sound this opened on.
  private var old: String {
    guard let b = before else { return Said.name(app.looks[app.song.selected].name) }
    if let id = b.mine { return app.mySounds.first { $0.id == id }?.name ?? "yours" }
    return b.sound < app.builtIns.count ? Said.name(app.builtIns[b.sound].name) : ""
  }

  private var changed: Bool {
    guard let b = before else { return false }
    let now = app.song.tracks[app.song.selected]
    return now.mine != b.mine || (b.mine == nil && now.sound != b.sound)
  }

  /// Closed without choosing: the sound from before, with its knobs where they were.
  private func goBack() {
    let t = app.song.selected
    if changed, let b = before {
      if let id = b.mine, let s = app.mySounds.first(where: { $0.id == id }) {
        for i in 0..<3 { app.setMacro(t, i, b.macros[i]) }
        app.choose(mine: s, keepMacros: true)
      } else {
        app.choose(builtIn: b.sound)
        for i in 0..<3 { app.setMacro(t, i, b.macros[i]) }
      }
    }
    dismiss()
  }

  // MARK: what there is

  private static let words = ["KEYS": "Keys", "PLUCK": "Plucks", "BASS": "Bass", "LEAD": "Leads", "PAD": "Pads", "FX": "Effects", "DRUMS": "Drums"]
  private func word(_ c: Int) -> String {
    guard c >= 0, c < app.categories.count else { return "" }
    return SoundsPage.words[app.categories[c]] ?? Said.name(app.categories[c])
  }
  private var used: [Int] {
    let have = Set(app.builtIns.map { $0.category })
    return app.categories.indices.filter { have.contains($0) }
  }

  private var kinds: some View {
    ScrollView(.horizontal, showsIndicators: false) {
      HStack(spacing: 8) {
        chip("All", .all)
        chip("Mine", .mine)
        ForEach(used, id: \.self) { c in chip(word(c), .category(c)) }
      }
      .padding(.horizontal, 16)
    }
  }

  private func chip(_ s: String, _ k: Kind) -> some View {
    Button { kind = k } label: { Text(s) }
      .buttonStyle(Chip(on: kind == k, wide: false, round: 22, padding: 16))
      .fixedSize()
      .accessibilityAddTraits(kind == k ? .isSelected : [])
  }

  private static let columns = [GridItem(.adaptive(minimum: 104, maximum: 150), spacing: 8, alignment: .top)]

  private var library: some View {
    LazyVGrid(columns: SoundsPage.columns, alignment: .leading, spacing: 4) {
      ForEach(used.filter { kind == .all || kind == .category($0) }, id: \.self) { c in
        Section {
          ForEach(app.builtIns.filter { $0.category == c }) { s in
            Button { app.choose(builtIn: s.id) } label: {
              SoundTile(name: Said.name(s.name), key: .builtIn(s.id), kit: s.isKit, chosen: app.plays(builtIn: s.id, track: app.song.selected), loading: false)
            }
            .buttonStyle(Dims())
            .id(s.id)
          }
        } header: {
          if kind == .all { title(word(c)) }
        }
      }
    }
    .padding(.horizontal, 12)
    .padding(.bottom, 12)
  }

  private func title(_ s: String) -> some View {
    Text(s).font(.look(17)).foregroundColor(Ink.cream.color).padding(.leading, 8).padding(.top, 8).accessibilityAddTraits(.isHeader)
  }

  private var packs: [GlowPack] { app.packs.filter { !$0.sounds.isEmpty }.sorted { $0.name < $1.name } }

  private var mine: some View {
    let all = packs, one = all.first { $0.id == pack }, t = app.song.selected
    return VStack(alignment: .leading, spacing: 8) {
      ScrollView(.horizontal, showsIndicators: false) {
        HStack(spacing: 8) {
          Button { adding = true } label: { Label("Add a pack", systemImage: "plus") }
            .buttonStyle(Chip(size: 14.5, wide: false, round: 22, padding: 14)).fixedSize().disabled(app.adding)
          if all.count > 1 {
            Button { pack = "" } label: { Text("Every pack") }
              .buttonStyle(Chip(on: one == nil, height: 44, size: 14.5, wide: false, round: 22, padding: 14)).fixedSize()
            ForEach(all) { p in
              Button { pack = p.id } label: { Text(p.name) }
                .buttonStyle(Chip(on: p.id == pack, height: 44, size: 14.5, wide: false, round: 22, padding: 14)).fixedSize()
            }
          }
        }
        .padding(.horizontal, 16)
      }
      if app.adding || !app.libraryNote.isEmpty {
        HStack(spacing: 8) {
          if app.adding { ProgressView().tint(Ink.cream.color) }
          Text(app.libraryNote).font(.look(15, .medium)).foregroundColor(Ink.quiet.color)
        }
        .padding(.horizontal, 20)
      }
      if all.isEmpty && !app.adding {
        Text("Your own sounds go here. Add takes zips from Files, or put them into \(Brand.name)’s folder in the Files app, or bring them over from a computer with a cable. NOISE packs, our own packs, and folders of WAV, FLAC or AIFF recordings all play.")
          .font(.look(16, .medium)).lineSpacing(3).foregroundColor(Ink.quiet.color).padding(.horizontal, 20).padding(.top, 8)
      }
      LazyVGrid(columns: SoundsPage.columns, alignment: .leading, spacing: 4) {
        ForEach(one.map { [$0] } ?? all) { p in
          Section {
            ForEach(p.sounds.sorted { $0.name < $1.name }) { s in
              Button { app.choose(mine: s) } label: {
                SoundTile(name: s.name, key: .mine(s.id), kit: s.isKit, chosen: app.plays(mine: s.id, track: t),
                          loading: app.looks[t].loading && app.plays(mine: s.id, track: t))
              }
              .buttonStyle(Dims())
              .id(s.id)
              .onAppear { desk.pictures.want(s) }
            }
          } header: { title(p.name) }
        }
      }
      .padding(.horizontal, 12)
      if let p = one {
        ForEach(p.skipped) { x in small("\(x.name): \(x.why)") }
        Button(role: .destructive) { removing = p } label: { Text("Remove \(p.file)").font(.look(15)).foregroundColor(Ink.redWord.color) }
          .buttonStyle(Dims()).frame(minHeight: 44).padding(.horizontal, 20)
      }
      ForEach(app.unread) { zip in small("\(zip.id): \(zip.why)") }
    }
    .padding(.bottom, 12)
  }

  private func small(_ s: String) -> some View { Text(s).font(.look(13.5, .medium)).foregroundColor(Ink.dim.color).padding(.horizontal, 20) }

  // MARK: the one that is on

  private func chosen(_ ink: Ink) -> some View {
    let t = app.song.selected, look = app.looks[t]
    return VStack(alignment: .leading, spacing: 10) {
      HStack(spacing: 8) {
        VStack(alignment: .leading, spacing: 1) {
          Text(Said.name(look.name)).font(.look(24, .title)).tracking(-0.3).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.6)
          Text(look.loading ? "On its way" : look.isKit ? "Tap a few of its drums." : "Try it here. Press harder and it answers.")
            .font(.look(16, .medium)).foregroundColor(ink.say.color).lineLimit(1).minimumScaleFactor(0.7)
        }
        Spacer(minLength: 0)
        Button { desk.phrase() } label: { Text(app.transport.phrase ? "Stop" : "Hear it") }
          .buttonStyle(Chip(on: app.transport.phrase, fill: ink.button, lit: ink.high, height: 40, wide: false, round: 20, padding: 15))
          .fixedSize()
          .disabled(app.transport.recording >= 0)
          .accessibilityHint("Plays a phrase on this sound")
      }
      TryPads(ink: ink).frame(height: 64)
      HStack(spacing: 8) {
        Button(action: surprise) { Label("Surprise me", systemImage: "dice") }
          .buttonStyle(Chip(fill: ink.button, height: 52, size: 17, round: 26))
        Button { dismiss() } label: { Text(changed ? "Use this sound" : "Back to the pads") }
          .buttonStyle(Chip(on: true, height: 52, size: 17, round: 26))
      }
    }
    .padding(.horizontal, 16)
    .padding(.top, 14)
    .padding(.bottom, 8)
    .background(UnevenRoundedRectangle(topLeadingRadius: 24, topTrailingRadius: 24, style: .continuous).fill(ink.panel.color).ignoresSafeArea(edges: .bottom))
  }

  /// Any other sound of what is on view.
  private func surprise() {
    let t = app.song.selected
    if kind == .mine {
      let from = (packs.first { $0.id == pack }.map { $0.sounds } ?? app.mySounds).filter { !app.plays(mine: $0.id, track: t) }
      if let s = from.randomElement() { app.choose(mine: s) }
      return
    }
    let from = app.builtIns.filter { (kind == .all || kind == .category($0.category)) && !app.plays(builtIn: $0.id, track: t) }
    if let s = from.randomElement() { app.choose(builtIn: s.id) }
  }
}

/// A sound: its picture, its name, what it is like.
private struct SoundTile: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var pictures: SoundPictures
  let name: String
  let key: SoundKey
  let kit: Bool
  let chosen: Bool
  let loading: Bool

  var body: some View {
    let ink = Ink.track(app.song.selected)
    VStack(spacing: 3) {
      SoundFace(picture: pictures.all[key], ink: ink, lit: chosen).frame(width: 92, height: 92)
        .overlay { if loading { ProgressView().tint(Ink.cream.color) } }
      Text(name).font(.look(15)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.7)
      Text(kit ? "drum kit" : pictures.characters[key] ?? " ").font(.look(13.5, .medium)).foregroundColor((chosen ? ink.say : Ink.dim).color).lineLimit(1).minimumScaleFactor(0.8)
    }
    .padding(.vertical, 6)
    .padding(.horizontal, 4)
    .frame(maxWidth: .infinity)
    .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(chosen ? Ink.board.mix(ink.deep, 0.85).color : Color.clear))
    .contentShape(Rectangle())
    .accessibilityElement(children: .combine)
    .accessibilityAddTraits(chosen ? [.isButton, .isSelected] : .isButton)
  }
}

/// Eight pads in a row to try a sound with: an octave of the scale, or a kit's first drums. How far up a finger lies on
/// a pad when it lands is how hard it strikes.
struct TryPads: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  let ink: Ink

  var body: some View {
    let notes = desk.tryNotes()
    HStack(spacing: 6) {
      ForEach(notes.indices, id: \.self) { i in
        let n = notes[i]
        HoldButton(changed: { desk.tries(n, finger: i, on: $0) }) { down in
          ZStack {
            RoundedRectangle(cornerRadius: 13, style: .continuous).fill((down ? ink.main : n.home ? ink.rest : ink.deep.mix(ink.rest, 0.42)).color)
            Circle().fill((down ? ink.hot : n.home ? Ink.cream : ink.main.mix(Ink.cream, 0.45)).color).frame(width: n.home ? 24 : 13, height: n.home ? 24 : 13)
          }
        }
        .accessibilityLabel(n.name)
      }
    }
  }
}
