// ATELIER for the iPad – the Modules page: what each of the four players has, the effects each of them and everything goes
// through, and every module there is to put in their places.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// It is a rack: a player's sound runs along its row as a strand of light, through the effects that stand in it. Modules are
// cartridges on shelves; the one that is picked lies in the hand. A tap does everything; a module that is held can also be carried
// to its place. What is listed and found: Hub.swift. Where the rack's parts stand: Rack.swift. The parts and the light: RackView.swift.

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
  /// Whose chain an effect goes into: a player's, or everything's.
  @State private var into = 0
  /// The empty place that was tapped: the next effect goes there.
  @State private var aim: Int?
  /// What the players had when the page was opened.
  @State private var came: [String] = []

  var body: some View {
    let now = (0..<GlowStage.tracks).map { desk.placeName($0) }, one = list.item(picked), at = (0..<GlowStage.tracks).map { desk.atSecond($0) }
    Group {
      if layout.wide {
        HStack(spacing: 10) {
          GeometryReader { geo in
            VStack(spacing: 8) {
              rack(now).frame(height: min(420, max(RackPlan.least, geo.size.height * 0.53)))
              shelves(now)
            }
          }
          detail(one, now).frame(width: min(400, max(300, layout.width * 0.29)))
        }
      } else {
        GeometryReader { geo in
          VStack(spacing: 8) {
            rack(now).frame(height: min(380, max(RackPlan.least, geo.size.height * 0.34)))
            shelves(now)
            detail(one, now).frame(height: geo.size.height * 0.35)
          }
        }
      }
    }
    .padding(.top, 8)
    .padding(.horizontal, max(8, layout.margin - 6))
    .ignoresSafeArea(.keyboard, edges: .bottom)
    .onAppear {
      came = everySound
      into = desk.front
      fill()
      if picked == nil { picked = module(of: desk.front)?.id ?? list.items.first?.id }
    }
    .onChange(of: desk.front) { _, t in into = t }
    .onChange(of: at) { old, new in
      // (the player in front went to its other sound: that one's module is looked at)
      let t = desk.front
      if old[t] != new[t], let i = list.item(with: desk.placeName(t)) { picked = i.id }
    }
    .onChange(of: into) { _, c in if let a = aim, EffectChains.chain(of: a) != c { aim = nil } }
    .onChange(of: model.packs.map { $0.id }) { _, _ in fill() }
    .onDisappear {
      desk.stopTrying()
      let left = everySound.filter { !came.contains($0) }
      if !left.isEmpty { desk.shelve { s in for x in left { s.stayed(with: x) } } }
    }
    .fullScreenCover(isPresented: $desk.synthFace) { SynthFacePage().environmentObject(desk) }
  }

  /// The module a player has at its place, or while nothing sounds there the one it plays meanwhile.
  private func module(of t: Int) -> HubItem? { list.item(with: desk.placeName(t)) ?? desk.otherName(t).flatMap { list.item(with: $0) } }
  /// What the players have, in both their places.
  private var everySound: [String] { (0..<GlowStage.tracks).flatMap { [desk.placeName($0), desk.otherName($0) ?? ""] }.filter { !$0.isEmpty } }

  // MARK: the rack

  private func rack(_ now: [String]) -> some View {
    GeometryReader { geo in
      let plan = RackPlan(width: Double(geo.size.width), height: Double(geo.size.height))
      ZStack(alignment: .topLeading) {
        RackPart(name: "plate", corner: 30)
        ForEach(0..<GlowStage.tracks, id: \.self) { t in
          RackPlayer(track: t, module: list.item(with: now[t])?.name ?? "", chosen: desk.front == t, tap: { tapped(player: t) }, drop: { drop($0, player: t) }).standing(plan.players[t])
        }
        RackWhole(chosen: into == EffectChains.everything) { fillChain(EffectChains.everything) }.standing(plan.all)
        ForEach(0..<EffectChains.places, id: \.self) { p in
          RackPlace(place: p, waits: aim == p, chosen: into == EffectChains.chain(of: p) && showsEffects, tap: { tapped(place: p) }, drop: { drop($0, place: p) }).standing(plan.places[p])
        }
        RackLight(plan: plan, turns: turns)
        RackNames(plan: plan)
      }
    }
  }

  /// What each effect that is on does to its strand.
  private var turns: [Int: Strand.Turn] {
    desk.chains.of.reduce(into: [:]) { all, o in
      if !o.value.off, let of = desk.effect(at: o.key)?.of { all[o.key] = Strand.Turn(name: of.name, about: of.about) }
    }
  }

  /// The chain that the shelf puts things on, of a player or of everything; the player steps to the front.
  private func face(_ c: Int) {
    if c < GlowStage.tracks { desk.step(to: c) }
    into = c
    aim = nil
  }
  private func tapped(player t: Int) {
    face(t)
    if let i = module(of: t) { picked = i.id }
  }
  private func tapped(place p: Int) {
    if desk.chains[p] != nil { return desk.open(place: p) }
    fillChain(EffectChains.chain(of: p))
    aim = p
  }
  /// The effects, to put one in; or the ready-made chains, when those are what is being looked at.
  private func fillChain(_ c: Int) {
    face(c)
    search = ""
    let shelf = kind == .shelf(.chains) ? HubShelf.chains : .effects
    kind = .shelf(shelf)
    if list.item(picked)?.shelf != shelf { picked = list.shown(on: shelf).first?.id }
  }
  private var showsEffects: Bool { list.item(picked)?.fitsPlace ?? false }

  /// An effect into the place that was tapped, else into the first empty one.
  private func add(_ sound: String, to c: Int) {
    into = c
    if let a = aim, EffectChains.chain(of: a) == c, desk.chains[a] == nil { desk.change { $0.put(sound, at: a) } } else { desk.add(effect: sound, to: c) }
    aim = nil
  }

  // MARK: what a finger carries

  private func drop(_ load: RackLoad, place p: Int) -> Bool {
    let c = EffectChains.chain(of: p)
    switch load {
    case .place(let from):
      guard from != p, desk.chains[from] != nil else { return false }
      desk.change { $0.trade(from, p) }
    case .module(let id):
      guard let i = list.item(id), i.fitsPlace else { return false }
      if let chain = i.chain { desk.wear(chain, on: c) } else if let s = i.first(loved: desk.finds.loved) {
        let id = SoundShelf.id(s.id)
        if desk.chains[p] != nil { desk.replace(p, with: id) } else { desk.change { $0.put(id, at: p) } }
      }
      picked = id
    }
    face(c)
    return true
  }
  private func drop(_ load: RackLoad, player t: Int) -> Bool {
    guard case .module(let id) = load, let i = list.item(id), i.fitsPlayer, let s = i.first(loved: desk.finds.loved) else { return false }
    face(t)
    picked = id
    desk.put(s)
    return true
  }

  @ViewBuilder private func detail(_ one: HubItem?, _ now: [String]) -> some View {
    if let i = one {
      HubDetail(item: i, turns: i.turns(named), here: list.players(with: i, now).contains(desk.front), now: now, search: search, tall: layout.wide, into: $into, add: add).id(i.id)
    } else {
      Text("Tap a module to see what it is and what sounds it has.").font(.look(16, .medium)).foregroundColor(Ink.quiet.color).multilineTextAlignment(.center)
        .padding(24).frame(maxWidth: .infinity, maxHeight: .infinity).background(RackPart(name: "tray", corner: 26))
    }
  }

  // MARK: every module

  private func shelves(_ now: [String]) -> some View {
    let shown = self.shown
    return VStack(spacing: 2) {
      ScrollViewReader { reader in
        ScrollView(.horizontal) {
          HStack(spacing: 7) {
            SearchField(text: $search, words: "Find a module or a sound").frame(width: 236)
            chip("All", .all)
            chip("Loved", .loved)
            ForEach(list.shelves, id: \.self) { s in chip(s.title, .shelf(s)) }
          }
          .padding(.horizontal, 4)
        }
        .scrollIndicators(.hidden)
        .onChange(of: kind) { _, k in withAnimation { reader.scrollTo(k, anchor: .center) } }
      }
      .frame(height: 46)
      GeometryReader { geo in
        let boards = HubBoard.boards(shown, across: Int((Double(geo.size.width) - 6) / hubBoardStep))
        ScrollViewReader { reader in
          ScrollView {
            LazyVStack(spacing: 3) {
              ForEach(boards) { b in HubBoardView(board: b) { card($0, now) } }
            }
            .padding(.bottom, 8)
            if shown.isEmpty {
              Text(searching ? "Nothing of that name. A kind, like bass or echo, finds modules too." : "Tap the heart beside a sound, and its module stands here.")
                .font(.look(16, .medium)).foregroundColor(Ink.quiet.color).frame(maxWidth: .infinity, alignment: .leading).padding(10)
            }
          }
          .scrollIndicators(.hidden)
          .scrollDismissesKeyboard(.immediately)
          .onChange(of: kind) { _, _ in if let first = boards.first { reader.scrollTo(first.id, anchor: .top) } }
        }
      }
    }
    .padding(10)
    .background(RackPart(name: "tray", corner: 26))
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
      .buttonStyle(RackButton(lit: kind == k && !searching, height: 44, size: 15, wide: false))
      .fixedSize()
      .id(k)
      .accessibilityAddTraits(kind == k && !searching ? .isSelected : [])
  }

  private func card(_ i: HubItem, _ now: [String]) -> some View {
    Button { picked = i.id } label: { HubCard(item: i, turns: i.turns(named), players: list.players(with: i, now, (0..<GlowStage.tracks).map { desk.otherName($0) }), chains: list.chains(with: i, desk.chains), chosen: i.id == picked) }
      .buttonStyle(Dims())
      .draggable(RackLoad.module(i.id).words) { HubCard(item: i, turns: i.turns(named), players: [], chains: [], chosen: true).frame(width: 90, height: 84) }
      .accessibilityAddTraits(i.id == picked ? .isSelected : [])
  }
  /// An effect of a ready-made chain, by its module's name.
  private func named(_ module: String) -> HubItem? { list.item("/module/" + module) }

  private static let ready: [ReadyChain] = Bundle.main.resourceURL.flatMap { try? Data(contentsOf: $0.appendingPathComponent("modules/chains.json")) }.map(ReadyChain.read) ?? []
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
    list = HubList(items: all + HubItem.chains(HubPage.ready) + HubItem.tools(BenchModule.here))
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
    case .chains: return "link"
    case .packs: return "shippingbox"
    case .tools: return "slider.horizontal.3"
    }
  }
}

private extension ReadyChain.Effect {
  var of: GlowInstrument? { GlowLibrary.instruments.lazy.compactMap { $0.sounds.first?.instrument?.of }.first { $0.id == module } }
}

/// A module's drawing, as much of it as the room shows; else its colours and a sign.
private struct HubArt: View {
  let of: GlowInstrument?
  let sign: String
  let ink: Ink
  var body: some View {
    if let i = of, let f = i.face, let art = f.art {
      GeometryReader { geo in
        let k = max(Double(geo.size.width) / 1000, Double(geo.size.height) / f.height), still = HubArt.still(i, f)
        ZStack(alignment: .topLeading) {
          SynthArt(module: i.id, file: art).frame(width: 1000 * k, height: f.height * k)
          if f.draws != nil { DrawnStill(of: i).frame(width: 1000 * k, height: f.height * k) }
          ForEach(still.indices, id: \.self) { n in
            let p = still[n].item
            SynthArt(module: i.id, file: p.file).frame(width: p.w * k, height: p.h * k).offset(x: p.x * k, y: p.y * k).opacity(still[n].seen).blendMode(p.adds ? .plusLighter : .normal)
          }
        }
        .compositingGroup()
        .frame(width: 1000 * k, height: f.height * k, alignment: .topLeading)
        .position(x: geo.size.width / 2, y: geo.size.height / 2)
      }
      .clipped()
    } else if let i = of, let f = i.face, f.draws != nil {
      // (a face its module draws, with no drawing under it: as it stands before anything sounds)
      GeometryReader { geo in
        let k = max(Double(geo.size.width) / 1000, Double(geo.size.height) / f.height)
        DrawnStill(of: i).frame(width: 1000 * k, height: f.height * k).position(x: geo.size.width / 2, y: geo.size.height / 2)
      }
      .clipped()
    } else {
      LinearGradient(colors: [ink.rest.color, ink.deep.color], startPoint: .topLeading, endPoint: .bottomTrailing)
        .overlay { Image(systemName: sign).font(.system(size: 30, weight: .light)).foregroundColor(ink.high.color.opacity(0.8)) }
    }
  }

  /// The pictures that lie on the drawing before anything sounds, as its first sound has its knobs: some faces are mostly those.
  private static func still(_ i: GlowInstrument, _ f: GlowInstrument.Face) -> [(item: GlowInstrument.Item, seen: Double)] {
    guard let knobs = i.sounds.first?.knobs else { return [] }
    return f.items.compactMap { p in
      guard p.what == .picture, p.by == nil, ["", "show", "fade"].contains(p.move) else { return nil }
      let seen = p.rows.first.map { r in p.seen(p.moved(i.rows[r], knobs[r])) } ?? 1
      return seen > 0.02 ? (item: p, seen: seen) : nil
    }
  }
}

private extension View {
  /// In its box of the rack.
  func standing(_ b: RackPlan.Box) -> some View { frame(width: b.w, height: b.h).position(x: b.midX, y: b.midY) }
}

/// One of the four players: what it has, under its name. A tap brings it to the front.
private struct RackPlayer: View {
  @EnvironmentObject private var desk: StageDesk
  @EnvironmentObject private var pictures: SoundPictures
  let track: Int
  let module: String
  let chosen: Bool
  let tap: () -> Void
  let drop: (RackLoad) -> Bool
  @State private var over = false

  var body: some View {
    let ink = Ink.track(track), of = desk.synth(track)?.of, two = desk.atSecond(track) || (desk.strip(track)?.hasSecond ?? false)
    Button(action: tap) {
      Cartridge(colour: over ? .white : chosen ? ink.main : of?.look.map { Ink($0).main } ?? ink.rest.mix(Ink.edge, 0.5)) {
        ZStack(alignment: .bottomLeading) {
          if of?.face?.art != nil || of?.face?.draws != nil {
            HubArt(of: of, sign: "", ink: ink)
          } else {
            ink.panel.color
            SoundFace(picture: pictures.all[desk.key(track)], ink: ink, lit: chosen).frame(width: 58, height: 58).frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .trailing).padding(.trailing, 4)
          }
          LinearGradient(colors: [.clear, Ink.ground.color.opacity(0.9)], startPoint: .center, endPoint: .bottom)
        }
      }
      .overlay(alignment: .topLeading) {
        Text(Seats.name(track)).font(.look(12)).foregroundColor(ink.main.light ? RGB.black.color : Color.white).lineLimit(1).minimumScaleFactor(0.7)
          .padding(.horizontal, 8).frame(height: 18).background(Capsule().fill(ink.main.color)).padding(.leading, 12).padding(.trailing, two ? 52 : 12).padding(.vertical, 9)
      }
      .overlay(alignment: .bottomLeading) {
        VStack(alignment: .leading, spacing: 0) {
          Text(desk.names[track]).font(.look(15)).foregroundColor(Ink.cream.color)
          if of?.isEffect ?? false { Text(under(of)).font(.look(11.5, .medium)).foregroundColor(ink.say.color) }
        }
        .lineLimit(1).minimumScaleFactor(0.7).shadow(color: .black, radius: 3).padding(.horizontal, 13).padding(.bottom, 10)
      }
      .overlay { if desk.isAway(track) { ProgressView().tint(Ink.cream.color) } }
      .shadow(color: ink.main.color.opacity(chosen ? 0.55 : 0), radius: 9)
      .contentShape(Rectangle())
    }
    .buttonStyle(Dims())
    .takesModules($over, drop)
    .accessibilityElement(children: .ignore)
    .accessibilityLabel("\(Seats.name(track)): \(desk.names[track]), \(under(of))")
    .accessibilityAddTraits(desk.front == track ? [.isButton, .isSelected] : .isButton)
    .overlay(alignment: .topTrailing) {
      if two { FlipButton(track: track).background(Capsule().fill(Ink.ground.color.opacity(0.75)).frame(height: 22)).padding(.trailing, 9) }
    }
  }

  /// Its module; for an effect also what it works on.
  private func under(_ of: GlowInstrument?) -> String {
    guard of?.isEffect ?? false else { return module }
    let aim = desk.dials.aim(track)
    return module + (aim == 0 ? " on everything" : " on \(Seats.the(aim - 1))")
  }
}

/// Everything together, where the players' strands meet: it has no sound, only effects.
private struct RackWhole: View {
  let chosen: Bool
  let tap: () -> Void
  var body: some View {
    Button(action: tap) {
      Cartridge(colour: chosen ? .white : RGB(0xB4C2CB)) { Color.clear }
        .overlay { Text("Everything").font(.look(15.5)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.6).padding(.horizontal, 12) }
        .shadow(color: .white.opacity(chosen ? 0.4 : 0), radius: 8)
        .contentShape(Rectangle())
    }
    .buttonStyle(Dims())
    .accessibilityElement(children: .ignore)
    .accessibilityLabel("Everything: effects on the whole")
    .accessibilityAddTraits(chosen ? [.isButton, .isSelected] : .isButton)
  }
}

/// One of the places for an effect: a hole in the rack, or the effect that stands in it.
private struct RackPlace: View {
  @EnvironmentObject private var desk: StageDesk
  let place: Int
  /// It was tapped, and waits for an effect.
  let waits: Bool
  /// An effect that is put on goes into this chain.
  let chosen: Bool
  let tap: () -> Void
  let drop: (RackLoad) -> Bool
  @State private var over = false

  var body: some View {
    let o = desk.chains[place], of = desk.effect(at: place)?.of, c = EffectChains.chain(of: place), line = c < GlowStage.tracks ? Ink.track(c).high : Ink.cream
    if let o = o {
      button(o, of, line).draggable(RackLoad.place(place).words) {
        Cartridge(colour: of?.look.map { Ink($0).main } ?? Ink.bone.main, name: of?.name ?? "Effect") { Color.clear }.frame(width: 96, height: 70)
      }
    } else { button(nil, nil, line) }
  }

  private func button(_ o: EffectChains.One?, _ of: GlowInstrument?, _ line: RGB) -> some View {
    let c = EffectChains.chain(of: place)
    return Button(action: tap) {
      ZStack {
        RackPart(name: "well", corner: 22).brightness(over ? 0.25 : waits ? 0.16 : 0)
        if let o = o {
          let ink = of.ink
          Cartridge(colour: over ? .white : ink.main, off: o.off) { LinearGradient(colors: [ink.panel.color, Ink.ground.color], startPoint: .top, endPoint: .bottom) }.padding(1)
        } else {
          RoundedRectangle(cornerRadius: 9, style: .continuous).stroke(line.color, lineWidth: 2).padding(10).opacity(waits || over ? 1 : 0)
          Image(systemName: "plus").font(.system(size: 14, weight: .semibold)).foregroundColor((waits || over ? Ink.cream : chosen ? line : Ink.dim).color)
            .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: c < GlowStage.tracks ? .bottom : .trailing).padding(c < GlowStage.tracks ? 13 : 17)
        }
      }
      .contentShape(Rectangle())
    }
    .buttonStyle(Dims())
    .contextMenu {
      if let o = o {
        Button { desk.change { $0.pass(place, !o.off) } } label: { Label(o.off ? "Switch it on" : "Switch it off", systemImage: "power") }
        Button(role: .destructive) { desk.takeOut(place) } label: { Label("Take it out", systemImage: "minus.circle") }
      }
    }
    .takesModules($over, drop)
    .accessibilityElement(children: .ignore)
    .accessibilityLabel("\(Seats.whole(c)), effect \(place % EffectChains.long + 1)")
    .accessibilityValue(o.map { (of?.name ?? "not in this version") + ($0.off ? ", off" : "") } ?? "empty")
    .accessibilityAddTraits(.isButton)
  }
}

/// The effects' names, over the light, and the brass ends it goes through.
private struct RackNames: View {
  @EnvironmentObject private var desk: StageDesk
  let plan: RackPlan
  var body: some View {
    ZStack(alignment: .topLeading) {
      ForEach(0..<EffectChains.places, id: \.self) { p in
        let b = plan.places[p], row = EffectChains.chain(of: p)
        if row < GlowStage.tracks {
          Image("rack-pin").resizable().frame(width: 9, height: 17).position(x: b.x - 3.5, y: plan.line(row))
        } else {
          Image("rack-pin").resizable().frame(width: 8, height: 21).rotationEffect(.degrees(90)).position(x: b.midX, y: b.y - 1)
        }
        if let o = desk.chains[p] {
          Text((desk.effect(at: p)?.of.name ?? "Not here") + (o.off ? " off" : "")).font(.look(12)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.65)
            .shadow(color: .black, radius: 2.5).opacity(o.off ? 0.65 : 1)
            // (the light of everything runs down behind it)
            .padding(.horizontal, row < GlowStage.tracks ? 0 : 6).padding(.vertical, row < GlowStage.tracks ? 0 : 2)
            .background(RoundedRectangle(cornerRadius: 7, style: .continuous).fill(Ink.ground.color.opacity(row < GlowStage.tracks ? 0 : 0.8)))
            .frame(width: max(20, b.w - 22), alignment: .leading).position(x: b.midX, y: b.foot - 18)
        }
      }
    }
    .allowsHitTesting(false)
    .accessibilityHidden(true)
  }
}

/// A board of the shelves with cartridges on it, and on its edge what they are.
private struct HubBoardView<Card: View>: View {
  let board: HubBoard
  @ViewBuilder let card: (HubItem) -> Card
  var body: some View {
    ZStack(alignment: .bottomLeading) {
      RackPart(name: "ledge", corner: 7).frame(height: 20).brightness(0.09)
      HStack(spacing: 6) { ForEach(board.items) { card($0).frame(width: 90, height: 84) } }.padding(.leading, 8).padding(.bottom, 15)
      ForEach(board.parts, id: \.at) { p in
        Text(p.shelf.title).font(.look(12, .medium)).foregroundColor(Ink.quiet.color).lineLimit(1).minimumScaleFactor(0.75)
          .frame(width: Double(p.long) * hubBoardStep - 8, height: 16, alignment: .leading).padding(.leading, 12 + Double(p.at) * hubBoardStep)
          .accessibilityAddTraits(.isHeader)
      }
    }
    .frame(maxWidth: .infinity, alignment: .leading)
    .padding(.top, 7)
  }
}
private let hubBoardStep = 96.0

private struct HubCard: View {
  let item: HubItem
  let turns: [Strand.Turn]
  let players: [Int]
  let chains: [Int]
  let chosen: Bool

  var body: some View {
    let of = item.instrument, ink = of.ink, who = Array(Set(players + chains)).sorted()
    Cartridge(colour: of == nil ? item.plain : ink.main, name: item.name) { HubWindow(item: item, of: of, turns: turns, ink: ink) }
      .overlay(alignment: .topTrailing) {
        HStack(spacing: 3) { ForEach(who, id: \.self) { t in lamp(t < GlowStage.tracks ? Ink.track(t).main : Ink.cream) } }.padding(12)
      }
      .shadow(color: .white.opacity(chosen ? 0.45 : 0), radius: 8)
      .offset(y: chosen ? -6 : 0)
      .contentShape(Rectangle())
      .accessibilityElement(children: .ignore)
      .accessibilityLabel("\(item.name). \(item.about)")
      .accessibilityValue(who.isEmpty ? "" : "on " + who.map { $0 < GlowStage.tracks ? Seats.the($0) : "everything" }.joined(separator: " and "))
  }
  private func lamp(_ c: RGB) -> some View { Circle().fill(c.color).frame(width: 10, height: 10).overlay(Circle().stroke(Ink.ground.color, lineWidth: 1.5)).shadow(color: c.color, radius: 4) }
}

/// What one sees of a module: what it does to a strand of light, or its own drawing.
private struct HubWindow: View {
  let item: HubItem
  let of: GlowInstrument?
  let turns: [Strand.Turn]
  let ink: Ink
  var now: Double?
  var body: some View {
    if turns.isEmpty { HubArt(of: of, sign: item.sign, ink: ink) } else {
      ZStack {
        LinearGradient(colors: [ink.panel.color, Ink.ground.color], startPoint: .top, endPoint: .bottom)
        TurnSign(turns: turns, main: ink.main, high: ink.high, now: now)
      }
    }
  }
}

/// One module, large: what it is, its sounds, and the way onto the player in front or onto the bench.
private struct HubDetail: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  let item: HubItem
  let turns: [Strand.Turn]
  /// The player in front has it.
  let here: Bool
  let now: [String]
  let search: String
  /// There is room for its picture.
  let tall: Bool
  @Binding var into: Int
  /// An effect's sound onto a chain.
  let add: (String, Int) -> Void
  @Environment(\.accessibilityReduceMotion) private var calm

  var body: some View {
    let of = item.instrument, look = of?.look, ink = look.map { Ink($0) } ?? Ink.track(desk.front), words = look.map { RGB($0.ink) } ?? Ink.cream
    VStack(alignment: .leading, spacing: 10) {
      if tall { picture(of).frame(height: 124) }
      HStack(alignment: .top, spacing: 10) {
        VStack(alignment: .leading, spacing: 3) {
          Text(item.name).font(SynthFace.font(24, of?.letters ?? "")).foregroundColor(words.color).lineLimit(1).minimumScaleFactor(0.6).accessibilityAddTraits(.isHeader)
          Text(item.about).font(.look(14.5, .medium)).foregroundColor(ink.say.color).fixedSize(horizontal: false, vertical: true)
        }
        Spacer(minLength: 0)
        if here, of?.isEffect ?? false { EffectAim(track: desk.front, ink: ink, words: words) }
      }
      if let m = item.tool { tool(m, ink) } else if let c = item.chain { ready(c, ink, words) } else if item.shelf == .effects { effect(ink, words) } else { player(here, of, ink, words) }
    }
    .padding(14)
    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
    .background(RackPart(name: "tray", corner: 26))
  }

  /// It moves while it lies in the hand.
  private func picture(_ of: GlowInstrument?) -> some View {
    let ink = of.ink
    return Cartridge(colour: of == nil ? item.plain : ink.main) {
      if turns.isEmpty { HubWindow(item: item, of: of, turns: turns, ink: ink) } else {
        TimelineView(.animation(minimumInterval: 1.0 / 30, paused: calm || desk.synthFace)) { time in
          HubWindow(item: item, of: of, turns: turns, ink: ink, now: calm ? nil : time.date.timeIntervalSinceReferenceDate.truncatingRemainder(dividingBy: 3600))
        }
      }
    }
    .accessibilityHidden(true)
  }

  @ViewBuilder private func tool(_ m: BenchModule, _ ink: Ink) -> some View {
    let there = desk.bench.now.has(m)
    Button {
      desk.setBench { $0.change { $0.add(m) } }
      desk.page = .bench
      desk.fold(false)
      desk.benchSeek = m
    } label: { Label(there ? "Show it on the bench" : "Put it on the bench", systemImage: there ? "arrow.right" : "plus") }
      .buttonStyle(RackButton(lit: !there, height: 52))
  }

  /// A ready-made chain: what is in it, and the way onto the chosen chain.
  @ViewBuilder private func ready(_ c: ReadyChain, _ ink: Ink, _ words: RGB) -> some View {
    let had = desk.chains.inChain(into).contains { $0 != nil }, back = desk.chainBefore.map { $0.chain == into && $0.id == c.id } ?? false
    HStack(spacing: 8) {
      if back {
        Button { desk.unwear() } label: { Label("Put back what was there", systemImage: "arrow.uturn.backward") }.buttonStyle(RackButton(lit: true))
      } else {
        Button { desk.wear(c, on: into) } label: { Label(had ? "Replace the chain of \(chainName(into))" : "Put it on \(chainName(into))", systemImage: "link") }
          .buttonStyle(RackButton(lit: true))
      }
      Menu {
        ForEach(0...EffectChains.everything, id: \.self) { t in
          Button("Put it on \(chainName(t))") {
            into = t
            desk.wear(c, on: t)
          }
        }
      } label: {
        OtherPlaces(words: words)
      }
      .accessibilityLabel("Other places for it")
    }
    ScrollView {
      VStack(spacing: 6) {
        ForEach(c.effects.indices, id: \.self) { n in
          let e = c.effects[n], of = e.of
          HStack(spacing: 10) {
            chainPart(of).frame(width: 74, height: 44).clipShape(RoundedRectangle(cornerRadius: 9, style: .continuous))
            VStack(alignment: .leading, spacing: 1) {
              Text(of?.name ?? e.module).font(.look(16)).foregroundColor(words.color)
              Text(e.sound).font(.look(13.5, .medium)).foregroundColor(ink.say.color)
            }
            .lineLimit(1).minimumScaleFactor(0.75)
            Spacer(minLength: 0)
          }
          .accessibilityElement(children: .combine)
        }
      }
    }
    .scrollIndicators(.hidden)
  }

  private func chainPart(_ of: GlowInstrument?) -> some View {
    let ink = of.ink
    return TurnSign(turns: [Strand.Turn(name: of?.name ?? "", about: of?.about ?? "")], main: ink.main, high: ink.high).background(Ink.ground.color)
  }

  /// The place in the chosen chain that has a sound of this module.
  private var there: Int? {
    let mine = Set(item.sounds.map { SoundShelf.id($0.id) })
    return (0..<EffectChains.long).map { into * EffectChains.long + $0 }.last { p in desk.chains[p].map { mine.contains($0.sound) } ?? false }
  }

  @ViewBuilder private func effect(_ ink: Ink, _ words: RGB) -> some View {
    let place = there
    HStack(spacing: 8) {
      if let p = place {
        Button { desk.open(place: p) } label: { Label("Open it", systemImage: "arrow.up.left.and.arrow.down.right") }.buttonStyle(RackButton(lit: true))
      } else if here {
        Button { desk.synthFace = true } label: { Label("Open it", systemImage: "arrow.up.left.and.arrow.down.right") }.buttonStyle(RackButton(lit: true))
      } else {
        Button { if let s = item.first(loved: desk.finds.loved) { add(SoundShelf.id(s.id), into) } } label: { Label("Add it to \(chainName(into))", systemImage: "plus") }
          .buttonStyle(RackButton(lit: true))
      }
      Menu {
        ForEach(0...EffectChains.everything, id: \.self) { c in
          Button("Add it to \(chainName(c))") {
            if let s = item.first(loved: desk.finds.loved) { add(SoundShelf.id(s.id), c) }
          }
        }
        Divider()
        // (one that answers to notes is played by a player of its own: its pads, its loops)
        Button("Play it as \(Seats.the(desk.front))") { if let s = item.first(loved: desk.finds.loved) { desk.put(s) } }
      } label: {
        OtherPlaces(words: words)
      }
      .accessibilityLabel("Other places for it")
    }
    // (it was carried onto another one)
    if let b = desk.chainBefore, b.chain == into, item.sounds.contains(where: { SoundShelf.id($0.id) == b.id }) {
      Button { desk.unwear() } label: { Label("Put back what was there", systemImage: "arrow.uturn.backward") }.buttonStyle(RackButton())
    }
    ScrollView {
      LazyVStack(spacing: 2) {
        ForEach(item.sounds(for: search)) { s in
          let id = SoundShelf.id(s.id)
          line(s, on: place.map { desk.chains[$0]?.sound == id } ?? (now[desk.front] == s.id), comes: false, ink, words) {
            if let p = place { desk.exchange(p, for: id) } else if here { desk.put(s) } else { add(id, into) }
          }
        }
      }
    }
    .scrollIndicators(.hidden)
  }
  private func chainName(_ c: Int) -> String { c < GlowStage.tracks ? Seats.the(c) : "everything" }

  @ViewBuilder private func player(_ here: Bool, _ of: GlowInstrument?, _ ink: Ink, _ words: RGB) -> some View {
    // (under each other where there is height for it)
    let rows = tall ? AnyLayout(VStackLayout(alignment: .leading, spacing: 10)) : AnyLayout(HStackLayout(spacing: 10))
    rows {
      TwoPlaces(track: desk.front)
      ways(here, of)
    }
    ScrollViewReader { reader in
      ScrollView {
        LazyVStack(spacing: 2) { ForEach(item.sounds(for: search)) { s in sound(s, ink, words) } }
      }
      .scrollIndicators(.hidden)
      .onAppear { if here { reader.scrollTo(now[desk.front], anchor: .center) } }
      .onChange(of: desk.atSecond(desk.front)) { _, _ in if here { reader.scrollTo(now[desk.front], anchor: .center) } }
    }
    if here { TryPads(notes: desk.tryNotes(), ink: ink) { desk.tries($0, finger: $1, on: $2) }.frame(height: 48).onDisappear { desk.stopTrying() } }
  }

  private func ways(_ here: Bool, _ of: GlowInstrument?) -> some View {
    HStack(spacing: 8) {
      if !here {
        Button { if let s = item.first(loved: desk.finds.loved) { desk.put(s) } } label: { Label("Put it on \(Seats.the(desk.front))", systemImage: "plus") }
          .buttonStyle(RackButton(lit: true))
      } else if of?.face != nil {
        Button { desk.synthFace = true } label: { Label("Open it", systemImage: "arrow.up.left.and.arrow.down.right") }.buttonStyle(RackButton(lit: true))
      } else {
        Button { desk.page = .sound } label: { Label("Shape it", systemImage: "dial.medium") }.buttonStyle(RackButton(lit: true))
      }
      if let b = desk.beforeName {
        Button { desk.putBack() } label: { Label(b, systemImage: "arrow.uturn.backward") }.buttonStyle(RackButton(size: 15, wide: false))
          .accessibilityLabel("Back to \(b) on \(Seats.the(desk.front))")
      }
    }
  }

  private func sound(_ s: HubItem.Sound, _ ink: Ink, _ words: RGB) -> some View {
    let on = now[desk.front] == s.id, comes = model.soonOn(desk.front).map { SoundShelf.mine(GlowPackSound.base(of: $0)) == s.id } ?? false
    return line(s, on: on, comes: comes, ink, words) { desk.put(s) }
  }

  private func line(_ s: HubItem.Sound, on: Bool, comes: Bool, _ ink: Ink, _ words: RGB, _ act: @escaping () -> Void) -> some View {
    HStack(spacing: 0) {
      Button(action: act) {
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
}

private extension StageDesk {
  /// A sound onto the player in front.
  func put(_ s: HubItem.Sound) {
    if let n = s.number { choose(n) } else if let m = mine(SoundShelf.id(s.id)) { choose(m) }
  }
}

private extension View {
  /// A module that is carried here, or another place of the rack.
  func takesModules(_ over: Binding<Bool>, _ drop: @escaping (RackLoad) -> Bool) -> some View {
    dropDestination(for: String.self) { words, _ in words.first.flatMap(RackLoad.init(words:)).map(drop) ?? false } isTargeted: { over.wrappedValue = $0 }
  }
}

/// The knob beside a button that puts something in the usual place.
private struct OtherPlaces: View {
  let words: RGB
  var body: some View {
    Image(systemName: "ellipsis").font(.system(size: 17, weight: .bold)).foregroundColor(words.color).frame(width: 56, height: 48)
      .background(RackPart(name: "knob", corner: 20).colorMultiply(Ink.raised.mix(.white, 0.16).color).padding(-4)).contentShape(Rectangle())
  }
}

private extension Optional where Wrapped == GlowInstrument {
  /// Its own colours; bone for one without any, or one that is not in this version.
  var ink: Ink { self?.look.map { Ink($0) } ?? Ink.bone }
}

private extension HubItem {
  /// The colour of what is no module: a pack, or a chain.
  var plain: RGB { RGB(shelf == .packs ? 0xC79A5B : 0x8496A2) }
}
