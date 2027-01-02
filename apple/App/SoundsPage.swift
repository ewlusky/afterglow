// AFTERGLOW for the iPhone – every sound for the instrument in front, each by its picture: a touch puts it on, a few
// pads try it, closing keeps it, and "Put back" brings the one before. Mine: the person's own packs, with a
// way to add more, to turn one on or off and to take one out (PacksView.swift). The synths that are built in stand among the rest, each
// sound under its kind, and by themselves under Synths.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import UniformTypeIdentifiers
import GlowKit

struct SoundsPage: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var desk: Desk
  @Environment(\.dismiss) private var dismiss
  /// What is on view: everything, a person's own, or one shelf.
  private enum Kind: Hashable { case all, loved, recent, synths, mine, addOns, shelf(Shelf) }
  @State private var kind = Kind.all
  @State private var pack = ""
  @State private var search = ""
  @State private var adding = false
  @State private var removing: PackCard?
  /// The instrument's sound and its knobs as they were when this opened.
  @State private var before: TrackSettings?
  /// What the sounds are found by, and what one of them is.
  private enum Known { case own(BuiltIn), mine(GlowPackSound) }
  private typealias Listed = SoundIndex<Known>.Entry
  @State private var index = SoundIndex<Known>()

  var body: some View {
    let t = app.song.selected, ink = Ink.track(t)
    VStack(spacing: 0) {
      header.padding(.leading, 20).padding(.trailing, 12)
      SearchField(text: $search).padding(.horizontal, 16)
      kinds.padding(.vertical, 6)
      ScrollViewReader { reader in
        ScrollView {
          if searching || kind == .loved || kind == .recent {
            FoundSounds(sounds: found, columns: SoundsPage.columns, ink: ink, on: ref(t), loading: app.looks[t].loading ? ref(t) : nil, none: nothing).padding(.horizontal, 12).padding(.bottom, 12)
          } else if kind == .synths { synths } else if kind == .mine { mine } else if kind == .addOns { addOns } else { library }
        }
        .scrollIndicators(.hidden)
        .scrollDismissesKeyboard(.immediately)
        .onAppear {
          if before == nil { before = app.song.tracks[t] }
          #if DEBUG
          if Shots.asked == "packs" { kind = .mine }
          if Shots.asked == "found" {
            search = "bass"
            DispatchQueue.main.asyncAfter(deadline: .now() + 1) { found.first?.choose() }
          }
          #endif
          if let id = app.song.tracks[t].mine.map({ GlowPackSound.base(of: $0) }) {
            kind = GlowPackSound.isInstrument(id) ? .synths : .mine
            pack = app.cards.first { $0.sounds.contains { $0.id == id } }?.id ?? ""
            DispatchQueue.main.async { reader.scrollTo(id, anchor: .center) }
          } else {
            reader.scrollTo(app.song.tracks[t].sound, anchor: .center)
          }
        }
      }
      chosen(ink)
    }
    .ignoresSafeArea(.keyboard, edges: .bottom)
    .background(Ink.ground.color.ignoresSafeArea())
    .dynamicTypeSize(...DynamicTypeSize.xLarge)
    .preferredColorScheme(.dark)
    .environment(\.packHost, app)
    .fileImporter(isPresented: $adding, allowedContentTypes: [UTType.zip], allowsMultipleSelection: true) { result in
      if case .success(let urls) = result { app.add(urls) }
    }
    .confirmationDialog("Remove this pack?", isPresented: Binding(get: { removing != nil }, set: { if !$0 { removing = nil } }), titleVisibility: .visible) {
      Button("Remove", role: .destructive) {
        if let p = removing { app.remove(pack: p.id) }
        removing = nil
        pack = ""
      }
    } message: {
      Text("\(removing?.file ?? "") leaves \(Brand.name)’s folder on this device. An instrument that plays one of its sounds gets a built-in one.")
    }
    .onDisappear {
      app.hush()
      desk.stopTrying()
      desk.shelve { $0.stayed(with: ref(app.song.selected)) }
    }
    // (a Lightpad's side button takes the next instrument, also while this is open: the one left keeps what it plays, and
    // stays with what it was given)
    .onChange(of: app.song.selected) { old, now in
      if changed(old) { desk.shelve { $0.stayed(with: ref(old)) } }
      before = app.song.tracks[now]
      if app.song.tracks[now].mine == nil, kind == .mine || kind == .addOns { kind = .all }
    }
  }

  private var header: some View {
    HStack(spacing: 10) {
      Text("Sounds").font(.look(28, .title)).tracking(-0.4).foregroundColor(Ink.cream.color)
      Spacer(minLength: 0)
      if changed {
        Button { restore(app.song.selected) } label: { Label("Put back \(old)", systemImage: "arrow.uturn.backward").lineLimit(1) }
          .buttonStyle(Chip(size: 14.5, wide: false, round: 22, padding: 14))
      }
      Button { dismiss() } label: {
        Image(systemName: "xmark").font(.system(size: 18, weight: .semibold)).foregroundColor(Ink.cream.color).frame(width: 44, height: 44)
      }
      .buttonStyle(Dims())
      .accessibilityLabel("Close")
    }
    .frame(height: 48)
  }

  /// The sound this opened on.
  private var old: String {
    guard let b = before else { return Said.name(app.looks[app.song.selected].name) }
    if let id = b.mine { return app.mine(id)?.name ?? "yours" }
    return b.sound < app.builtIns.count ? Said.name(app.builtIns[b.sound].name) : ""
  }

  private var changed: Bool { changed(app.song.selected) }
  private func changed(_ t: Int) -> Bool {
    guard let b = before else { return false }
    let now = app.song.tracks[t]
    return now.mine != b.mine || (b.mine == nil && now.sound != b.sound)
  }

  /// The sound from before, with its knobs where they were.
  private func restore(_ t: Int) {
    guard let b = before else { return }
    if changed(t) {
      if let id = b.mine, let s = app.mine(id) {
        for i in 0..<3 { app.setMacro(t, i, b.macros[i]) }
        app.choose(mine: s, track: t, keepMacros: true)
        return
      }
      app.choose(builtIn: b.sound, track: t)
    }
    if app.song.tracks[t].macros != b.macros { for i in 0..<3 { app.setMacro(t, i, b.macros[i]) } }
  }
  /// The sound this opened on, tapped again: it comes back as it was, not as it was made.
  private func isOld(builtIn id: Int) -> Bool { before.map { $0.mine == nil && $0.sound == id } ?? false }
  private func pick(builtIn id: Int) {
    let t = app.song.selected
    guard !app.plays(builtIn: id, track: t) else { return }
    if isOld(builtIn: id) { restore(t) } else { app.choose(builtIn: id) }
  }
  private func pick(mine s: GlowPackSound) {
    let t = app.song.selected
    guard app.song.tracks[t].mine != s.id else { return }
    if before?.mine == s.id { restore(t) } else { app.choose(mine: s) }
  }

  // MARK: what is found

  private var searching: Bool { !search.trimmingCharacters(in: .whitespaces).isEmpty }
  /// The sound of an instrument by its name on the shelf.
  private func ref(_ t: Int) -> String {
    let now = app.song.tracks[t]
    if let id = now.mine { return SoundShelf.mine(GlowPackSound.base(of: id)) }
    return SoundShelf.own(now.sound < app.builtIns.count ? app.builtIns[now.sound].name : "")
  }
  private var found: [FoundSound] {
    // (every sound there is, the app's own first)
    index.read(at: app.libraryAge) {
      let own = app.builtIns.map { Listed(id: SoundShelf.own($0.name), name: Said.name($0.name), about: Shelf.own($0.name, category: $0.category).rawValue, sound: .own($0)) }
      let others = (app.synths + packs).flatMap { $0.sounds }.map { s -> Listed in
        let line = app.lines[s.id], about = [s.pack, line?.shelf.rawValue ?? word(s.category), s.tags, line?.engine ?? ""].joined(separator: " ")
        return Listed(id: SoundShelf.mine(s.id), name: s.name, about: about, sound: .mine(s))
      }
      return own + others
    }
    return (searching ? index.find(search) : index.of(kind == .loved ? desk.finds.loved : desk.finds.recent)).map { e -> FoundSound in
      switch e.sound {
      case .own(let s): return FoundSound(id: e.id, name: e.name, about: e.about, key: .builtIn(s.id), kit: s.isKit) { pick(builtIn: s.id) }
      case .mine(let s): return FoundSound(id: e.id, name: e.name, about: e.about, key: .mine(s.id), kit: s.isKit, choose: { pick(mine: s) }, seen: { see(s) })
      }
    }
  }
  private var nothing: String {
    searching ? "No sound of that name. A pack’s name or a kind, like bass, finds them too." : kind == .loved ? "Tap the heart beside a sound’s name, and it stands here." : "The sounds you stay with stand here."
  }

  // MARK: what there is

  private static let words = ["KEYS": "Keys", "PLUCK": "Plucks", "BASS": "Bass", "LEAD": "Leads", "PAD": "Pads", "FX": "Effects", "DRUMS": "Drums"]
  private func word(_ c: Int) -> String {
    guard c >= 0, c < app.categories.count else { return "" }
    return SoundsPage.words[app.categories[c]] ?? Said.name(app.categories[c])
  }
  /// What stands on a shelf: the built-in sounds, the synths', then those of the packs that are on, in each pack's order.
  private func own(_ s: Shelf) -> [BuiltIn] { app.builtIns.filter { Shelf.own($0.name, category: $0.category) == s } }
  private func made(_ s: Shelf) -> [GlowPackSound] {
    app.synths.flatMap { $0.sounds }.filter { Shelf.synth($0.instrument?.of.id ?? "", category: $0.category) == s } + (app.shelved[s] ?? [])
  }
  private var used: [Shelf] { Shelf.allCases.filter { !own($0).isEmpty || !made($0).isEmpty } }

  private var kinds: some View {
    ScrollView(.horizontal, showsIndicators: false) {
      HStack(spacing: 8) {
        chip("All", .all)
        chip("Loved", .loved)
        chip("Recent", .recent)
        if !app.synths.isEmpty { chip("Synths", .synths) }
        chip("Mine", .mine)
        if !app.modules.isEmpty { chip("Add-ons", .addOns) }
        ForEach(used, id: \.self) { s in chip(s.rawValue, .shelf(s)) }
      }
      .padding(.horizontal, 16)
    }
  }

  private func chip(_ s: String, _ k: Kind) -> some View {
    Button {
      kind = k
      search = ""
    } label: { Text(s) }
      .buttonStyle(Chip(on: kind == k && !searching, wide: false, round: 22, padding: 16))
      .fixedSize()
      .accessibilityAddTraits(kind == k ? .isSelected : [])
  }

  private static let columns = [GridItem(.adaptive(minimum: 104, maximum: 150), spacing: 8, alignment: .top)]

  private var library: some View {
    LazyVGrid(columns: SoundsPage.columns, alignment: .leading, spacing: 4) {
      ForEach(used.filter { kind == .all || kind == .shelf($0) }, id: \.self) { c in
        Section {
          ForEach(own(c)) { s in
            Button { pick(builtIn: s.id) } label: {
              SoundTile(name: Said.name(s.name), key: .builtIn(s.id), ink: Ink.track(app.song.selected), kit: s.isKit, chosen: app.plays(builtIn: s.id, track: app.song.selected), loading: false)
            }
            .buttonStyle(Dims())
            .id(s.id)
          }
          ForEach(made(c)) { s in tile(s) }
        } header: {
          if kind == .all { title(c.rawValue) }
        }
        // (one shelf asked for: the sounds of that kind of the plain zips too, pack by pack. There may be thousands)
        if kind != .all {
          ForEach(packs.filter { !$0.id.hasPrefix(GlowPackFile.shelf) }) { p in
            let of = p.sounds.filter { Shelf(category: $0.category) == c }
            if !of.isEmpty { Section { ForEach(of) { s in tile(s) } } header: { title(p.name) } }
          }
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

  /// The library's effects, curves and modulators, for the sound that is on.
  private var addOns: some View {
    let t = app.song.selected
    return AddOns(sound: app.song.tracks[t].mine.flatMap { app.mine($0) }, all: app.modules, ink: Ink.track(t), busy: app.looks[t].loading) { app.choose(mine: $0, track: t, keepMacros: true) }
  }

  /// A sound of a pack or of a synth.
  private func tile(_ s: GlowPackSound) -> some View {
    let t = app.song.selected, on = app.plays(mine: s.id, track: t)
    return Button { pick(mine: s) } label: {
      SoundTile(name: s.name, key: .mine(s.id), ink: Ink.track(t), kit: s.isKit, chosen: on, loading: app.looks[t].loading && on)
    }
    .buttonStyle(Dims())
    .id(s.id)
    .onAppear { see(s) }
  }
  /// (thousands of presets: one is drawn once it is on a track)
  private func see(_ s: GlowPackSound) { if !s.isTropic { desk.pictures.want(s) } }

  /// The synths, each with what it is and all its sounds.
  private var synths: some View {
    LazyVGrid(columns: SoundsPage.columns, alignment: .leading, spacing: 4) {
      ForEach(app.synths) { p in
        Section {
          ForEach(p.sounds) { s in tile(s) }
        } header: {
          VStack(alignment: .leading, spacing: 2) {
            title(p.name)
            Text(p.sounds.first?.about ?? "").font(.look(15, .medium)).foregroundColor(Ink.quiet.color).fixedSize(horizontal: false, vertical: true).padding(.horizontal, 8).padding(.bottom, 4)
          }
        }
      }
    }
    .padding(.horizontal, 12)
    .padding(.bottom, 12)
  }

  private var mine: some View {
    let all = app.cards, one = all.first { $0.id == pack }, t = app.song.selected
    return VStack(alignment: .leading, spacing: 8) {
      HStack(spacing: 8) {
        if one != nil {
          Button { pack = "" } label: { Label("All packs", systemImage: "chevron.left") }.buttonStyle(Chip(size: 14.5, wide: false, round: 22, padding: 14)).fixedSize()
        }
        Button { adding = true } label: { Label("Add a pack", systemImage: "plus") }
          .buttonStyle(Chip(size: 14.5, wide: false, round: 22, padding: 14)).fixedSize().disabled(app.adding)
      }
      .padding(.horizontal, 16)
      if app.adding || !app.libraryNote.isEmpty {
        HStack(spacing: 8) {
          if app.adding { ProgressView().tint(Ink.cream.color) }
          Text(app.libraryNote).font(.look(15, .medium)).foregroundColor(Ink.quiet.color)
        }
        .padding(.horizontal, 20)
      }
      if all.isEmpty && !app.adding {
        NoPacks(app: Brand.name, ink: Ink.track(t)).padding(.horizontal, 20).padding(.top, 8)
      }
      UnreadPacks(files: app.unread.map { ($0.id, $0.why) }, ink: Ink.track(t)).padding(.horizontal, 20)
      if let p = one {
        PackInside(card: p, tile: { s in tile(s) }, remove: { removing = p })
      } else {
        ForEach(app.wanting, id: \.player) { w in
          Text("\(Said.name(app.looks[w.player].name)) plays in the place of \(w.sound), until its pack \(w.pack) is here again.")
            .font(.look(15, .medium)).foregroundColor(Ink.quiet.color).fixedSize(horizontal: false, vertical: true).padding(.horizontal, 20)
        }
        PackShelf(cards: all) { pack = $0 }.padding(.horizontal, 12)
      }
    }
    .padding(.bottom, 12)
  }

  // MARK: the one that is on

  private func chosen(_ ink: Ink) -> some View {
    let t = app.song.selected, look = app.looks[t]
    return VStack(alignment: .leading, spacing: 10) {
      HStack(spacing: 8) {
        VStack(alignment: .leading, spacing: 1) {
          Text(Said.name(look.name)).font(.look(24, .title)).tracking(-0.3).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.6)
          Text(look.loading ? "On its way" : from(t) ?? (look.isKit ? "Tap a few of its drums." : "Try it here. Press harder and it answers."))
            .font(.look(16, .medium)).foregroundColor(ink.say.color).lineLimit(1).minimumScaleFactor(0.7)
        }
        Spacer(minLength: 0)
        HeartButton(on: desk.finds.loved.contains(ref(t)), name: Said.name(look.name)) { desk.shelve { $0.love(ref(t)) } }
        Button { desk.phrase() } label: { Text(app.transport.phrase ? "Stop" : "Hear it") }
          .buttonStyle(Chip(on: app.transport.phrase, fill: ink.button, lit: ink.high, height: 44, wide: false, round: 22, padding: 15))
          .fixedSize()
          .disabled(app.transport.recording >= 0)
          .accessibilityHint("Plays a phrase on this sound")
      }
      TryPads(notes: desk.tryNotes(), ink: ink) { desk.tries($0, finger: $1, on: $2) }.frame(height: 64)
      HStack(spacing: 8) {
        Button(action: surprise) { Label("Surprise me", systemImage: "dice") }
          .buttonStyle(Chip(fill: ink.button, height: 52, size: 17, round: 26))
        Button { dismiss() } label: { Text("Back to the pads") }
          .buttonStyle(Chip(on: true, height: 52, size: 17, round: 26))
      }
    }
    .padding(.horizontal, 16)
    .padding(.top, 14)
    .padding(.bottom, 8)
    .background(UnevenRoundedRectangle(topLeadingRadius: 24, topTrailingRadius: 24, style: .continuous).fill(ink.panel.color).ignoresSafeArea(edges: .bottom))
  }

  /// Who plays the sound that is on, and which pack it is from: nothing for a built-in one.
  private func from(_ t: Int) -> String? {
    guard let id = app.song.tracks[t].mine.map({ GlowPackSound.base(of: $0) }), let s = app.mine(id) else { return nil }
    guard s.instrument == nil else { return "Played by \(s.pack)" }
    guard let engine = app.rack.line(of: id)?.engine, !engine.isEmpty else { return "From \(s.pack)" }
    return "\(engine), from \(s.pack)"
  }

  /// Any other sound of what is on view.
  private func surprise() {
    let t = app.song.selected
    if searching || kind == .loved || kind == .recent {
      found.filter { $0.id != ref(t) }.randomElement()?.choose()
      return
    }
    if kind == .mine || kind == .addOns {
      let here = app.cards.first { $0.id == pack }?.file, from = (here.map { f in packs.filter { $0.file == f }.flatMap { $0.sounds } } ?? app.mySounds).filter { !app.plays(mine: $0.id, track: t) }
      if let s = from.randomElement() { pick(mine: s) }
      return
    }
    let shelves = used.filter { kind == .all || kind == .shelf($0) }
    let own = shelves.flatMap { self.own($0) }.filter { !app.plays(builtIn: $0.id, track: t) }
    let synths = (kind == .synths ? app.synths.flatMap { $0.sounds } : shelves.flatMap { made($0) }).filter { !app.plays(mine: $0.id, track: t) }
    guard let n = (0..<(own.count + synths.count)).randomElement() else { return }
    if n < own.count { pick(builtIn: own[n].id) } else { pick(mine: synths[n - own.count]) }
  }
}
