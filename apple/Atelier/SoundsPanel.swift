// ATELIER for the iPad – every sound for the player in front, each by its picture: a tap puts it on, and the instrument
// itself plays it at once. Beside the field to find one: the way to add a pack of a person's own, whatever is on view.
// The kinds are the thirteen shelves of Look/Packs.swift, and a pack that is on has its sounds on them. Mine: those packs by their
// covers, each turned on or off, and with a way to take one out (Look/PacksView.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

struct SoundsPanel: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  /// It is a module of the bench: a narrow list with no title. Told when a person is done with it.
  var module = false
  var done: (() -> Void)?
  @Environment(\.soundRows) private var rows
  /// What is on view: everything, a person's own, or one shelf.
  private enum Kind: Hashable { case all, loved, recent, instruments, effects, mine, addOns, shelf(Shelf) }
  @State private var kind = Kind.all
  @State private var pack = ""
  @State private var search = ""
  @State private var removing: PackCard?
  /// What the player in front had when it came there.
  @State private var before = ""

  var body: some View {
    let ink = Ink.track(desk.front)
    VStack(spacing: 6) {
      if !module { PanelTitle(words: desk.names[desk.front], note: "on \(Seats.the(desk.front))").padding(.horizontal, 24) }
      HStack(spacing: 8) {
        HeartButton(on: desk.finds.loved.contains(ref), name: desk.names[desk.front]) { desk.shelve { $0.love(ref) } }
        SearchField(text: $search).frame(maxWidth: 420)
        // (always there, not only among a person's own packs: nobody found it under "Mine")
        Button { desk.addingPack = true } label: { if module { Image(systemName: "plus") } else { Label("Add a pack", systemImage: "plus") } }
          .buttonStyle(Chip(fill: ink.button, size: 16, wide: false, round: 22, padding: module ? 14 : 16)).fixedSize()
          .accessibilityLabel("Add a pack")
        Spacer(minLength: 0)
        if !module { TwoPlaces(track: desk.front) }
      }
      .padding(.horizontal, module ? 0 : 22)
      if module { TwoPlaces(track: desk.front).frame(maxWidth: .infinity, alignment: .leading) }
      kinds(ink)
      ScrollViewReader { reader in
        ScrollView {
          if searching || kind == .loved || kind == .recent {
            FoundSounds(sounds: found, columns: columns, ink: ink, on: ref, loading: model.loading.map { SoundShelf.mine(GlowPackSound.base(of: $0)) }, none: nothing).padding(.horizontal, module ? 0 : 16).padding(.bottom, 10).id("found")
          } else if kind == .instruments || kind == .effects { instruments(ink) } else if kind == .mine { mine(ink) } else if kind == .addOns { addOns(ink) } else { library(ink) }
        }
          .scrollIndicators(.hidden)
          .scrollDismissesKeyboard(.immediately)
          // (what is found stands where a longer list was scrolled down)
          .onChange(of: search) { _, _ in DispatchQueue.main.async { reader.scrollTo("found", anchor: .top) } }
          .onAppear {
            #if DEBUG
            if ProcessInfo.processInfo.environment["ATELIER_SHOT"]?.hasSuffix("found") ?? false { search = "bass" }
            #endif
            if let id = model.packSound(track: desk.front).map({ GlowPackSound.base(of: $0) }) {
              kind = !GlowPackSound.isInstrument(id) ? .mine : desk.synth(desk.front)?.of.isEffect ?? false ? .effects : .instruments
              pack = model.cards.first { $0.sounds.contains { $0.id == id } }?.id ?? ""
              DispatchQueue.main.async { reader.scrollTo(id, anchor: .center) }
            } else if let s = desk.strip(desk.front) {
              reader.scrollTo(s.sound, anchor: .center)
            }
            // (it came up because a pack is being added: see below)
            if desk.addingPack { kind = .mine }
            #if DEBUG
            if let shot = ProcessInfo.processInfo.environment["ATELIER_SHOT"]?.split(separator: "-"), shot.contains("packs") || shot.contains("pack") {
              kind = .mine
              pack = shot.contains("pack") ? "first-light" : ""
            }
            #endif
          }
      }
      HStack(spacing: 14) {
        TryPads(notes: desk.tryNotes(), ink: ink) { desk.tries($0, finger: $1, on: $2) }
        Button(action: surprise) { if module { Image(systemName: "dice") } else { Label("Surprise me", systemImage: "dice") } }
          .buttonStyle(Chip(fill: ink.button, height: module ? 52 : 60, size: 16, wide: false, round: 18, padding: module ? 14 : 20)).fixedSize()
          .accessibilityLabel("Surprise me")
      }
      .frame(height: module ? 52 : 60)
      .padding(.horizontal, module ? 0 : 24)
    }
    .padding(.top, module ? 0 : 10)
    .padding(.bottom, module ? 0 : 14)
    .ignoresSafeArea(.keyboard, edges: .bottom)
    .environment(\.packHost, model)
    // (a pack is being added, from here or from anywhere else (StageFrame has the files): a person's own packs are on view,
    // where it says how far that is and where its sounds will stand)
    .onChange(of: desk.addingPack) { _, on in
      guard on else { return }
      kind = .mine
      pack = ""
      search = ""
    }
    .confirmationDialog("Remove this pack?", isPresented: Binding(get: { removing != nil }, set: { if !$0 { removing = nil } }), titleVisibility: .visible) {
      Button("Remove", role: .destructive) {
        if let p = removing { model.remove(p) }
        removing = nil
        pack = ""
      }
    } message: {
      Text("\(removing?.file ?? "") leaves Atelier’s folder on this device. A player that has one of its sounds keeps it until the app closes.")
    }
    .onDisappear {
      model.hush()
      desk.stopTrying()
      desk.shelve { $0.stayed(with: given(desk.front)) }
    }
    .onAppear { before = ref }
    // (the next player's turn, while this stays open: the one that was in front stays with what it was given)
    .onChange(of: desk.front) { old, _ in
      let left = given(old)
      if left != before { desk.shelve { $0.stayed(with: left) } }
      before = ref
    }
  }

  /// A tap on a sound: it goes on. On the bench a tap on the one that is on, or every tap for who wants it so, says: done.
  private func pick(_ id: String, _ put: () -> Void) {
    if let done = done, id == ref, !desk.isEmpty(desk.front), model.loading == nil { return done() }
    put()
    if desk.bench.quick { done?() }
  }

  // MARK: what is found

  private var searching: Bool { !search.trimmingCharacters(in: .whitespaces).isEmpty }
  /// The sound of the player in front by its name on the shelf.
  private var ref: String { ref(desk.front) }
  private func ref(_ t: Int) -> String {
    if let id = model.packSound(track: t) { return SoundShelf.mine(GlowPackSound.base(of: id)) }
    return SoundShelf.own(model.engine?.soundName(desk.strip(t)?.sound ?? 0) ?? "")
  }
  /// The same, or a pack's that is still on its way to that player.
  private func given(_ t: Int) -> String {
    model.soonOn(t).map { SoundShelf.mine(GlowPackSound.base(of: $0)) } ?? ref(t)
  }
  /// Every sound there is, the app's own first.
  private var every: [FoundSound] {
    guard let engine = model.engine else { return [] }
    return builtIns().map { s in
      FoundSound(id: SoundShelf.own(engine.soundName(s)), name: Said.name(engine.soundName(s)), about: shelf(s).rawValue, key: .builtIn(s), kit: engine.soundIsKit(s) && s != GlowEngine.punchIns) { pick(SoundShelf.own(engine.soundName(s))) { desk.choose(s) } }
    } + (GlowLibrary.instruments + packs).flatMap { $0.sounds }.map { s in
      FoundSound(id: SoundShelf.mine(s.id), name: s.name, about: "\(s.pack) \(model.lines[s.id]?.shelf.rawValue ?? word(s.category)) \(s.tags) \(model.lines[s.id]?.engine ?? "")", key: .mine(s.id), kit: s.isKit, choose: { pick(SoundShelf.mine(s.id)) { desk.choose(s) } },
                 seen: { if !s.isTropic { desk.pictures.want(s) } })
    }
  }
  private var found: [FoundSound] {
    let all = every
    if searching { return SoundFinder.find(search, in: all.map { ($0.name, $0.about) }).map { all[$0] } }
    let by = Dictionary(all.map { ($0.id, $0) }, uniquingKeysWith: { a, _ in a })
    return (kind == .loved ? desk.finds.loved : desk.finds.recent).compactMap { by[$0] }
  }
  private var nothing: String {
    searching ? "No sound of that name. A pack’s name or a kind, like bass, finds them too." : kind == .loved ? "Tap the heart, and the sound you hear stands here." : "The sounds you stay with stand here."
  }

  // MARK: what there is

  private static let words = ["KEYS": "Keys", "PLUCK": "Plucks", "BASS": "Bass", "LEAD": "Leads", "PAD": "Pads", "FX": "Effects", "DRUMS": "Drums"]
  static func word(_ category: String) -> String { words[category] ?? Said.name(category) }
  private func word(_ c: Int) -> String { model.engine.map { SoundsPanel.word($0.categoryName(c)) } ?? "" }
  /// The engine's own sounds: all, or those of one shelf.
  private func builtIns(_ c: Shelf? = nil) -> [Int] {
    guard let engine = model.engine else { return [] }
    return engine.ownSounds.filter { c == nil || shelf($0) == c }
  }
  private func shelf(_ s: Int) -> Shelf { model.engine.map { Shelf.own($0.soundName(s), category: $0.soundCategory(s)) } ?? .textures }
  /// What stands beside them there: the modules' sounds, then those of the packs that are on, in each pack's order.
  private func made(_ c: Shelf) -> [GlowPackSound] {
    modules(effects: false).flatMap { $0.sounds }.filter { Shelf.synth($0.instrument?.of.id ?? "", category: $0.category) == c } + (model.shelved[c] ?? [])
  }
  private var used: [Shelf] { Shelf.allCases.filter { !builtIns($0).isEmpty || !made($0).isEmpty } }

  private func kinds(_ ink: Ink) -> some View {
    ScrollView(.horizontal, showsIndicators: false) {
      HStack(spacing: 8) {
        chip("All", .all, ink)
        chip("Loved", .loved, ink)
        chip("Recent", .recent, ink)
        if !modules(effects: false).isEmpty { chip("Synths", .instruments, ink) }
        if !modules(effects: true).isEmpty { chip("Effect modules", .effects, ink) }
        chip("Mine", .mine, ink)
        if !model.modules.isEmpty { chip("Add-ons", .addOns, ink) }
        ForEach(used, id: \.self) { c in chip(c.rawValue, .shelf(c), ink) }
      }
      .padding(.horizontal, module ? 0 : 22)
    }
  }

  private func chip(_ s: String, _ k: Kind, _ ink: Ink) -> some View {
    Button {
      kind = k
      search = ""
    } label: { Text(s) }
      .buttonStyle(Chip(on: kind == k && !searching, fill: ink.button, size: 15.5, wide: false, round: 22, padding: 18))
      .fixedSize()
      .accessibilityAddTraits(kind == k ? .isSelected : [])
  }

  private var columns: [GridItem] { [GridItem(.adaptive(minimum: rows ? 280 : module ? 104 : 164), spacing: 8, alignment: .top)] }

  private func title(_ s: String) -> some View { Text(s).font(.look(17)).foregroundColor(Ink.cream.color).padding(.leading, module ? 0 : 8).padding(.top, 8).accessibilityAddTraits(.isHeader) }

  private func library(_ ink: Ink) -> some View {
    let own = model.packSound(track: desk.front) == nil, now = desk.strip(desk.front)?.sound ?? -1
    return LazyVGrid(columns: columns, alignment: .leading, spacing: 4) {
      ForEach(used.filter { kind == .all || kind == .shelf($0) }, id: \.self) { c in
        Section {
          ForEach(builtIns(c), id: \.self) { s in
            Button { pick(SoundShelf.own(model.engine?.soundName(s) ?? "")) { desk.choose(s) } } label: {
              SoundTile(name: Said.name(model.engine?.soundName(s) ?? ""), key: .builtIn(s), ink: ink, kit: s != GlowEngine.punchIns && model.engine?.soundIsKit(s) ?? false, chosen: own && s == now, loading: false)
            }
            .buttonStyle(Dims())
            .id(s)
          }
          ForEach(made(c)) { s in tile(s, ink) }
        } header: { if kind == .all { title(c.rawValue) } }
        // (one shelf asked for: the sounds of that kind of the plain zips too, pack by pack. There may be thousands)
        if kind != .all {
          ForEach(packs.filter { !$0.id.hasPrefix(GlowPackFile.shelf) }) { p in
            let of = p.sounds.filter { Shelf(category: $0.category) == c }
            if !of.isEmpty { Section { ForEach(of) { s in tile(s, ink) } } header: { title(p.name) } }
          }
        }
      }
    }
    .padding(.horizontal, module ? 0 : 16)
    .padding(.bottom, 10)
  }

  private func modules(effects: Bool) -> [GlowPack] { GlowLibrary.instruments.filter { ($0.sounds.first?.isEffect ?? false) == effects } }

  /// The instruments that are modules, or the effects: each with what it is good for, and its sounds.
  private func instruments(_ ink: Ink) -> some View {
    LazyVGrid(columns: columns, alignment: .leading, spacing: 4) {
      ForEach(modules(effects: kind == .effects)) { p in
        Section {
          ForEach(p.sounds) { s in tile(s, ink) }
        } header: {
          VStack(alignment: .leading, spacing: 2) {
            title(p.name)
            if let about = p.sounds.first?.about { small(about, ink).padding(.leading, module ? 0 : -16) }
          }
        }
      }
    }
    .padding(.horizontal, module ? 0 : 16)
    .padding(.bottom, 10)
  }
  private func tile(_ s: GlowPackSound, _ ink: Ink) -> some View {
    Button { pick(SoundShelf.mine(s.id)) { desk.choose(s) } } label: {
      SoundTile(name: s.name, key: .mine(s.id), ink: ink, kit: s.isKit, chosen: ref == SoundShelf.mine(s.id), loading: model.loading.map { GlowPackSound.base(of: $0) == s.id } ?? false)
    }
    .buttonStyle(Dims())
    .id(s.id)
    .onAppear { if !s.isTropic { desk.pictures.want(s) } }   // (thousands of presets: drawn once one is on a track)
  }

  // MARK: a person's own

  private var packs: [GlowPack] { model.packs.filter { !$0.sounds.isEmpty }.sorted { $0.name < $1.name } }

  /// The library's effects, curves and modulators, for the sound of the player in front.
  private func addOns(_ ink: Ink) -> some View {
    VStack(alignment: .leading, spacing: 8) {
      if !model.note.isEmpty { small(model.note, ink) }
      AddOns(sound: desk.mineOn(desk.front), all: model.modules, ink: ink, busy: model.loading != nil) { desk.change(to: $0) }
    }
  }

  private func mine(_ ink: Ink) -> some View {
    let all = model.cards, one = all.first { $0.id == pack }
    return VStack(alignment: .leading, spacing: 8) {
      // (the way to add one is beside the field to find a sound, on every view)
      if one != nil {
        Button { pack = "" } label: { Label("All packs", systemImage: "chevron.left") }
          .buttonStyle(Chip(fill: ink.button, size: 14.5, wide: false, round: 22, padding: 14)).fixedSize().padding(.horizontal, module ? 0 : 22)
      }
      if model.adding || !model.note.isEmpty {
        HStack(spacing: 8) {
          if model.adding { ProgressView().tint(Ink.cream.color).padding(.leading, module ? 0 : 24) }
          small(model.note, ink)
        }
      }
      if all.isEmpty, !model.adding {
        NoPacks(app: "Atelier", ink: ink).padding(.horizontal, module ? 0 : 24).padding(.top, 8)
      }
      UnreadPacks(files: model.unread.map { ($0.id, $0.why) }, ink: ink).padding(.horizontal, module ? 0 : 24)
      if let p = one {
        PackInside(card: p, side: module ? 96 : 150, tile: { s in tile(s, ink) }, remove: { removing = p })
      } else {
        PackShelf(cards: all, side: module ? 92 : 168) { pack = $0 }.padding(.horizontal, module ? 0 : 16)
        // (what the sounds ask of this iPad, for as long as that is being found out; a block that came too late is counted
        // from the app's start, so that a crack heard while playing can be looked up afterwards)
        TimelineView(.periodic(from: .now, by: 2)) { _ in
          let load = GlowAudioUnit.engineLoad(), late = GlowAudioUnit.engineLate()
          VStack(alignment: .leading, spacing: 8) {
            small("The sound engine uses \(Int((load.now * 100).rounded())) % of its time, at worst \(Int((load.worst * 100).rounded())) %. Too late since the app opened: \(late == 0 ? "never" : late == 1 ? "once" : "\(late) times")", ink)
            small(model.memoryWords, ink)
          }
        }
      }
    }
    .padding(.bottom, 10)
  }

  private func small(_ s: String, _ ink: Ink) -> some View { Text(s).font(.look(14, .medium)).foregroundColor(ink.say.color).padding(.horizontal, module ? 0 : 24) }

  /// Any other sound of what is on view.
  private func surprise() {
    if searching || kind == .loved || kind == .recent {
      found.filter { $0.id != ref }.randomElement()?.choose()
      return
    }
    if kind == .instruments || kind == .effects {
      if let s = modules(effects: kind == .effects).flatMap({ $0.sounds }).filter({ SoundShelf.mine($0.id) != ref }).randomElement() { desk.choose(s) }
      return
    }
    if kind == .mine || kind == .addOns {
      let on = model.packSound(track: desk.front).map { GlowPackSound.base(of: $0) }, file = model.cards.first { $0.id == pack }?.file, from = packs.filter { file == nil || $0.file == file }.flatMap { $0.sounds }.filter { $0.id != on }
      if let s = from.randomElement() { desk.choose(s) }
      return
    }
    let shelves = used.filter { kind == .all || kind == .shelf($0) }
    // (not the punch-ins: where a sound was, there would be silence)
    let own = shelves.flatMap { builtIns($0) }.filter { SoundShelf.own(model.engine?.soundName($0) ?? "") != ref && $0 != GlowEngine.punchIns }
    let others = shelves.flatMap { made($0) }.filter { SoundShelf.mine($0.id) != ref }
    guard let n = (0..<(own.count + others.count)).randomElement() else { return }
    if n < own.count { desk.choose(own[n]) } else { desk.choose(others[n - own.count]) }
  }
}
