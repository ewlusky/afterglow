// ATELIER for the iPad – the Modules page: what each of the four players has, and every module there is to put in its place.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// What is listed and found: Hub.swift.

import SwiftUI
import GlowKit

struct HubPage: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let layout: StageLayout
  /// What is on view.
  private enum Kind: Hashable { case all, loved, shelf(HubShelf) }
  @State private var kind = Kind.all
  @State private var search = ""
  @State private var list = HubList()
  /// The module that is looked at.
  @State private var picked: String?
  /// What the players had when the page was opened.
  @State private var came: [String] = []

  var body: some View {
    let now = (0..<GlowStage.tracks).map { desk.shelfName($0) }, one = list.item(picked)
    VStack(spacing: 10) {
      HStack(spacing: 10) {
        ForEach(0..<GlowStage.tracks, id: \.self) { t in
          HubPlace(track: t, module: list.item(with: now[t])?.name ?? "") {
            desk.step(to: t)
            picked = list.item(with: now[t])?.id
          }
        }
      }
      .frame(height: 108)
      if layout.wide {
        HStack(spacing: 12) {
          catalogue(now)
          detail(one, now).frame(width: min(400, layout.width * 0.35))
        }
      } else {
        VStack(spacing: 10) {
          catalogue(now)
          detail(one, now).frame(height: layout.height * 0.36)
        }
      }
    }
    .padding(.top, 8)
    .padding(.horizontal, layout.margin)
    .ignoresSafeArea(.keyboard, edges: .bottom)
    .onAppear {
      came = now
      fill()
      if picked == nil { picked = list.item(with: now[desk.front])?.id ?? list.items.first?.id }
    }
    .onChange(of: model.packs.map { $0.id }) { _, _ in fill() }
    .onDisappear {
      desk.stopTrying()
      let left = (0..<GlowStage.tracks).map { desk.shelfName($0) }.filter { !came.contains($0) }
      if !left.isEmpty { desk.shelve { s in for x in left { s.stayed(with: x) } } }
    }
    .fullScreenCover(isPresented: $desk.synthFace) { SynthFacePage().environmentObject(desk) }
  }

  @ViewBuilder private func detail(_ one: HubItem?, _ now: [String]) -> some View {
    if let i = one {
      HubDetail(item: i, here: list.players(with: i, now).contains(desk.front), now: now, search: search).id(i.id)
    } else {
      Text("Tap a module to see what it is and what sounds it has.").font(.look(16, .medium)).foregroundColor(Ink.quiet.color).multilineTextAlignment(.center)
        .padding(24).frame(maxWidth: .infinity, maxHeight: .infinity).background(CutPanel().fill(Ink.board.color))
    }
  }

  // MARK: every module

  private func catalogue(_ now: [String]) -> some View {
    let shown = self.shown
    return VStack(spacing: 8) {
      HStack(spacing: 10) {
        SearchField(text: $search, words: "Find a module or a sound").frame(maxWidth: 280)
        ScrollView(.horizontal) {
          HStack(spacing: 6) {
            chip("All", .all)
            chip("Loved", .loved)
            ForEach(list.shelves, id: \.self) { s in chip(s.title, .shelf(s)) }
          }
        }
        .scrollIndicators(.hidden)
      }
      ScrollView {
        LazyVGrid(columns: [GridItem(.adaptive(minimum: 172), spacing: 10, alignment: .top)], alignment: .leading, spacing: 10) {
          if searching || kind != .all {
            ForEach(shown) { card($0, now) }
          } else {
            ForEach(list.shelves, id: \.self) { s in
              Section {
                ForEach(shown.filter { $0.shelf == s }) { card($0, now) }
              } header: { Text(s.title).font(.look(17)).foregroundColor(Ink.cream.color).padding(.top, 4).accessibilityAddTraits(.isHeader) }
            }
          }
        }
        .padding(.bottom, 10)
        if shown.isEmpty {
          Text(searching ? "Nothing of that name. A kind, like bass or echo, finds modules too." : "Tap the heart beside a sound, and its module stands here.")
            .font(.look(16, .medium)).foregroundColor(Ink.quiet.color).frame(maxWidth: .infinity, alignment: .leading).padding(.top, 10)
        }
      }
      .scrollIndicators(.hidden)
      .scrollDismissesKeyboard(.immediately)
    }
  }

  private var searching: Bool { !search.trimmingCharacters(in: .whitespaces).isEmpty }
  private var shown: [HubItem] {
    if searching { return list.shown(typed: search) }
    switch kind {
    case .all: return list.shown()
    case .loved: return list.shown(loved: desk.finds.loved)
    case .shelf(let s): return list.shown(on: s)
    }
  }

  private func chip(_ s: String, _ k: Kind) -> some View {
    Button {
      kind = k
      search = ""
    } label: { Text(s) }
      .buttonStyle(Chip(on: kind == k && !searching, size: 15, wide: false, round: 22, padding: 16))
      .fixedSize()
      .accessibilityAddTraits(kind == k && !searching ? .isSelected : [])
  }

  private func card(_ i: HubItem, _ now: [String]) -> some View {
    Button { picked = i.id } label: { HubCard(item: i, players: list.players(with: i, now), chosen: i.id == picked) }
      .buttonStyle(Dims())
      .accessibilityAddTraits(i.id == picked ? .isSelected : [])
  }

  /// What there is, as entries. (The sounds of all packs are thousands: read when the page opens and when a pack comes, not
  /// each time it is drawn.)
  private func fill() {
    var all: [HubItem] = GlowLibrary.instruments.compactMap { p in
      guard let of = p.sounds.first?.instrument?.of else { return nil }
      let drums = of.sounds.allSatisfy { $0.family == "drums" }
      return HubItem(id: p.id, shelf: of.isEffect ? .effects : drums ? .drums : .synths, name: p.name, about: of.about,
                     sounds: zip(p.sounds, of.sounds).map { s, o in HubItem.Sound(id: SoundShelf.mine(s.id), name: s.name, words: o.family + " " + o.tags.joined(separator: " ")) })
    }
    if let engine = model.engine {
      for c in 0..<GlowEngine.categoryCount {
        let mine = engine.ownSounds.filter { engine.soundCategory($0) == c }, word = SoundsPanel.word(engine.categoryName(c))
        if mine.isEmpty { continue }
        all.append(HubItem(id: "house/\(c)", shelf: .house, name: word, about: "They are always here, and shaped by three knobs.",
                           sounds: mine.map { HubItem.Sound(id: SoundShelf.own(engine.soundName($0)), name: Said.name(engine.soundName($0)), words: word, number: $0) }))
      }
      for p in model.packs.sorted(by: { $0.name.localizedStandardCompare($1.name) == .orderedAscending }) where !p.sounds.isEmpty {
        all.append(HubItem(id: "pack/" + p.id, shelf: .packs, name: p.name, about: "A pack of your own.",
                           sounds: p.sounds.map { HubItem.Sound(id: SoundShelf.mine($0.id), name: $0.name, words: SoundsPanel.word(engine.categoryName($0.category)) + " " + $0.tags) }))
      }
    }
    list = HubList(items: all + HubItem.tools(BenchModule.here))
  }
}

/// The module a HubItem stands for, where it has files of its own.
private extension HubItem {
  var instrument: GlowInstrument? { shelf == .synths || shelf == .drums || shelf == .effects ? GlowLibrary.instruments.first { $0.id == id }?.sounds.first?.instrument?.of : nil }
  /// A sign for what has no drawing.
  var sign: String {
    switch shelf {
    case .synths, .house: return "waveform"
    case .drums: return "square.grid.2x2"
    case .effects: return "wand.and.rays"
    case .packs: return "shippingbox"
    case .tools: return "slider.horizontal.3"
    }
  }
}

/// A module's drawing, as much of it as the room shows; else its colours and a sign.
private struct HubArt: View {
  let of: GlowInstrument?
  let sign: String
  let ink: Ink
  var body: some View {
    if let i = of, let f = i.face, let art = f.art {
      Color.clear.overlay { SynthArt(module: i.id, file: art).aspectRatio(CGFloat(1000 / f.height), contentMode: .fill) }.clipped()
    } else {
      LinearGradient(colors: [ink.rest.color, ink.deep.color], startPoint: .topLeading, endPoint: .bottomTrailing)
        .overlay { Image(systemName: sign).font(.system(size: 30, weight: .light)).foregroundColor(ink.high.color.opacity(0.8)) }
    }
  }
}

/// One of the four players: what it has, under its name. A tap brings it to the front.
private struct HubPlace: View {
  @EnvironmentObject private var desk: StageDesk
  @EnvironmentObject private var pictures: SoundPictures
  let track: Int
  let module: String
  let tap: () -> Void

  var body: some View {
    let on = desk.front == track, ink = Ink.track(track), of = desk.synth(track)?.of
    Button(action: tap) {
      ZStack(alignment: .bottomLeading) {
        if of?.face?.art != nil {
          HubArt(of: of, sign: "", ink: ink)
          LinearGradient(colors: [.clear, Ink.board.color.opacity(0.92)], startPoint: .top, endPoint: .bottom)
        } else {
          ink.panel.color
          SoundFace(picture: pictures.all[desk.key(track)], ink: ink, lit: on).frame(width: 74, height: 74).frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topTrailing).padding(6)
        }
        VStack(alignment: .leading, spacing: 1) {
          Text(desk.names[track]).font(.look(17)).foregroundColor(Ink.cream.color)
          Text(under(of)).font(.look(13.5, .medium)).foregroundColor(ink.say.color)
        }
        .lineLimit(1).minimumScaleFactor(0.75)
        .padding(10)
        Text(Seats.name(track)).font(.look(13)).foregroundColor(ink.main.light ? RGB.black.color : Color.white).lineLimit(1)
          .padding(.horizontal, 9).frame(height: 22).background(Capsule().fill(ink.main.color))
          .padding(8).frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        if desk.isAway(track) { ProgressView().tint(Ink.cream.color).frame(maxWidth: .infinity, maxHeight: .infinity) }
      }
      .frame(maxWidth: .infinity, maxHeight: .infinity)
      .clipShape(CutPanel())
      .overlay(CutPanel().stroke((on ? ink.main : Ink.edge).color, lineWidth: on ? 3 : 1.2))
      .contentShape(Rectangle())
    }
    .buttonStyle(Dims())
    .accessibilityElement(children: .ignore)
    .accessibilityLabel("\(Seats.name(track)): \(desk.names[track]), \(under(of))")
    .accessibilityAddTraits(on ? [.isButton, .isSelected] : .isButton)
  }

  /// Its module; for an effect also what it works on.
  private func under(_ of: GlowInstrument?) -> String {
    guard of?.isEffect ?? false else { return module }
    let aim = desk.dials.aim(track)
    return module + (aim == 0 ? " on everything" : " on \(Seats.the(aim - 1))")
  }
}

private struct HubCard: View {
  let item: HubItem
  let players: [Int]
  let chosen: Bool

  var body: some View {
    let of = item.instrument, look = of?.look, ink = look.map { Ink($0) } ?? Ink.bone, words = look.map { RGB($0.ink) } ?? Ink.cream
    VStack(alignment: .leading, spacing: 0) {
      HubArt(of: of, sign: item.sign, ink: ink).frame(height: 78)
        .overlay(alignment: .topTrailing) {
          HStack(spacing: 4) { ForEach(players, id: \.self) { t in Circle().fill(Ink.track(t).main.color).frame(width: 14, height: 14).overlay(Circle().stroke(Ink.table.color, lineWidth: 2)) } }.padding(7)
        }
      VStack(alignment: .leading, spacing: 2) {
        Text(item.name).font(SynthFace.font(17, of?.letters ?? "")).foregroundColor(words.color).lineLimit(1).minimumScaleFactor(0.7)
        Text(item.about).font(.look(13, .medium)).foregroundColor(words.mix(ink.panel, 0.25).color).lineLimit(2, reservesSpace: true).multilineTextAlignment(.leading)
      }
      .padding(10)
    }
    .frame(maxWidth: .infinity, alignment: .leading)
    .background(ink.panel.color)
    .clipShape(CutPanel(cut: 12, round: 8))
    .overlay(CutPanel(cut: 12, round: 8).stroke((chosen ? Ink.cream : ink.rest).color, lineWidth: chosen ? 2.5 : 1))
    .contentShape(Rectangle())
    .accessibilityElement(children: .ignore)
    .accessibilityLabel("\(item.name). \(item.about)")
    .accessibilityValue(players.isEmpty ? "" : "on " + players.map { Seats.the($0) }.joined(separator: " and "))
  }
}

/// One module, large: what it is, its sounds, and the way onto the player in front or onto the bench.
private struct HubDetail: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let item: HubItem
  /// The player in front has it.
  let here: Bool
  let now: [String]
  let search: String

  var body: some View {
    let of = item.instrument, look = of?.look, ink = look.map { Ink($0) } ?? Ink.track(desk.front), words = look.map { RGB($0.ink) } ?? Ink.cream
    VStack(alignment: .leading, spacing: 10) {
      HStack(alignment: .top, spacing: 10) {
        VStack(alignment: .leading, spacing: 3) {
          Text(item.name).font(SynthFace.font(24, of?.letters ?? "")).foregroundColor(words.color).lineLimit(1).minimumScaleFactor(0.6).accessibilityAddTraits(.isHeader)
          Text(item.about).font(.look(14.5, .medium)).foregroundColor(ink.say.color).fixedSize(horizontal: false, vertical: true)
        }
        Spacer(minLength: 0)
        if here, of?.isEffect ?? false { EffectAim(track: desk.front, ink: ink, words: words) }
      }
      if let m = item.tool { tool(m, ink) } else { player(here, of, ink, words) }
    }
    .padding(14)
    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
    .background(CutPanel().fill(ink.panel.color))
    .overlay(CutPanel().stroke(ink.rest.color, lineWidth: 1.2).allowsHitTesting(false))
  }

  @ViewBuilder private func tool(_ m: BenchModule, _ ink: Ink) -> some View {
    let there = desk.bench.now.has(m)
    Button {
      desk.setBench { $0.change { $0.add(m) } }
      desk.page = .bench
      desk.fold(false)
      desk.benchSeek = m
    } label: { Label(there ? "Show it on the bench" : "Put it on the bench", systemImage: there ? "arrow.right" : "plus") }
      .buttonStyle(Chip(on: !there, fill: ink.button, height: 52, size: 16.5))
  }

  @ViewBuilder private func player(_ here: Bool, _ of: GlowInstrument?, _ ink: Ink, _ words: RGB) -> some View {
    HStack(spacing: 8) {
      if !here {
        Button { if let s = item.first(loved: desk.finds.loved) { put(s) } } label: { Label("Put it on \(Seats.the(desk.front))", systemImage: "plus") }
          .buttonStyle(Chip(on: true, height: 48, size: 16))
      } else if of?.face != nil {
        Button { desk.synthFace = true } label: { Label("Open it", systemImage: "arrow.up.left.and.arrow.down.right") }.buttonStyle(Chip(on: true, height: 48, size: 16))
      } else {
        Button { desk.page = .sound } label: { Label("Shape it", systemImage: "dial.medium") }.buttonStyle(Chip(on: true, height: 48, size: 16))
      }
      if let b = desk.beforeName {
        Button { desk.putBack() } label: { Label(b, systemImage: "arrow.uturn.backward") }.buttonStyle(Chip(fill: ink.button, height: 48, size: 15, wide: false))
          .accessibilityLabel("Back to \(b) on \(Seats.the(desk.front))")
      }
    }
    if !here, of?.isEffect ?? false {
      Text("An effect takes a player’s place. What it works on is yours to choose then.").font(.look(13.5, .medium)).foregroundColor(ink.say.color)
    }
    ScrollViewReader { reader in
      ScrollView {
        LazyVStack(spacing: 2) { ForEach(item.sounds(for: search)) { s in sound(s, ink, words) } }
      }
      .scrollIndicators(.hidden)
      .onAppear { if here { reader.scrollTo(now[desk.front], anchor: .center) } }
    }
    if here, !(of?.isEffect ?? false) { TryPads(notes: desk.tryNotes(), ink: ink) { desk.tries($0, finger: $1, on: $2) }.frame(height: 48).onDisappear { desk.stopTrying() } }
  }

  private func sound(_ s: HubItem.Sound, _ ink: Ink, _ words: RGB) -> some View {
    let on = now[desk.front] == s.id, comes = model.loading.map { SoundShelf.mine(GlowPackSound.base(of: $0)) == s.id } ?? false
    return HStack(spacing: 0) {
      Button { put(s) } label: {
        HStack(spacing: 8) {
          Text(s.name).font(.look(16, on ? .strong : .medium)).foregroundColor(words.color).lineLimit(1).minimumScaleFactor(0.75)
          Spacer(minLength: 0)
          if comes { ProgressView().tint(words.color) } else if on { Image(systemName: "checkmark").font(.system(size: 14, weight: .bold)).foregroundColor(ink.high.color) }
        }
        .padding(.leading, 12)
        .frame(height: 44)
        .contentShape(Rectangle())
      }
      .buttonStyle(Dims())
      .accessibilityAddTraits(on ? .isSelected : [])
      HeartButton(on: desk.finds.loved.contains(s.id), name: s.name) { desk.shelve { $0.love(s.id) } }
    }
    .background(RoundedRectangle(cornerRadius: 10, style: .continuous).fill(on ? ink.button.color : Color.clear))
    .id(s.id)
  }

  private func put(_ s: HubItem.Sound) {
    if let n = s.number { desk.choose(n) } else if let m = desk.mine(SoundShelf.id(s.id)) { desk.choose(m) }
  }
}
