// The look of both apps – the chord in front: its name, which a thumb pulls up and down through the kinds and sideways
// through the inversions, and the piano that shows its very notes and takes others.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

/// The chord that was touched last. One hand holds it, the other thumb changes it here as it sounds.
struct ChordHead: View {
  let wheel: ChordWheel
  let spot: ChordWheel.Spot
  let ink: Ink
  /// A loop is being laid that keeps only the chords the instrument makes by itself.
  var closed = false
  /// The piano stands under the chords.
  let piano: Bool
  let edit: (ChordEdit) -> Void
  let turnPiano: () -> Void

  /// Where the finger took hold: the shapes and the place among them, the steps it has gone, and the way it goes.
  @State private var hold: (ladder: [ChordShape], from: Int, gone: Int, upright: Bool)?
  @State private var all = false
  private let click = UISelectionFeedbackGenerator()

  var body: some View {
    HStack(spacing: 8) {
      title
      Button { edit(.turn) } label: { PillFace(title: "Inversion", value: ChordHead.inversion(spot), ink: ink, on: (spot.inversion ?? 0) > 0) }
        .buttonStyle(Dims())
        .frame(width: 84)
        .disabled(closed)
        .accessibilityLabel("Inversion")
        .accessibilityValue(ChordHead.inversion(spot))
        .accessibilityHint("Turns to the next")
      Button(action: turnPiano) { Image(systemName: piano ? (wheel.inKey ? "guitars.fill" : "xmark") : "pianokeys").font(.system(size: 19, weight: .bold)) }
        .buttonStyle(Chip(fill: ink.button, height: 50, size: 18, wide: false, round: 16, padding: 14))
        .fixedSize()
        .accessibilityLabel(piano ? (wheel.inKey ? "Show the strings" : "Hide the piano") : "Show the piano")
    }
    .frame(height: 50)
  }

  /// Where the chord is among them; one built by hand, or given the shape it has anyway: as its own.
  private func place(_ l: [ChordShape]) -> Int { (spot.made == nil ? l.firstIndex(of: spot.shape) : nil) ?? l.firstIndex(of: .own) ?? 0 }

  static func inversion(_ s: ChordWheel.Spot) -> String {
    let words = ["Root", "1st", "2nd", "3rd", "4th", "5th"]
    guard let i = s.inversion else { return "Free" }
    return words[min(i, words.count - 1)]
  }

  private var title: some View {
    let says = wheel.says(spot), words = spot.words(says)
    return HStack(spacing: 10) {
      VStack(spacing: 3) {
        Image(systemName: "chevron.up")
        Image(systemName: "chevron.down")
      }
      .font(.system(size: 11, weight: .heavy))
      .foregroundColor((hold?.upright ?? false ? Ink.cream : ink.say).color)
      VStack(alignment: .leading, spacing: 0) {
        Text(words).font(.look(24, .title)).foregroundColor(Ink.cream.color)
        Text(spot.said(says)).font(.look(13.5, .medium)).foregroundColor(ink.say.mix(.white, 0.3).color)
      }
      .lineLimit(1)
      .minimumScaleFactor(0.5)
      Spacer(minLength: 0)
    }
    .padding(.horizontal, 12)
    .frame(maxWidth: .infinity, minHeight: 50, maxHeight: 50)
    .background(RoundedRectangle(cornerRadius: 18, style: .continuous)
      .fill(LinearGradient(colors: [ink.button.mix(ink.main, hold == nil ? 0.1 : 0.3).color, ink.button.color], startPoint: .top, endPoint: .bottom)))
    .contentShape(Rectangle())
    .opacity(closed ? 0.42 : 1)
    .gesture(pull)
    .simultaneousGesture(TapGesture().onEnded { if !closed { all = true } })
    .popover(isPresented: $all) { list.presentationCompactAdaptation(.popover) }
    .accessibilityElement(children: .ignore)
    .accessibilityLabel("The chord \(words)")
    .accessibilityValue(spot.made == nil ? spot.shape.said : "Made by hand")
    .accessibilityHint("Swipe up or down for another kind. Tap for all of them")
    .accessibilityAddTraits(.isButton)
    .accessibilityAdjustableAction { way in
      guard !closed else { return }
      let l = wheel.ladder(spot), i = place(l), to = i + (way == .increment ? 1 : -1)
      if l.indices.contains(to) { edit(.shape(l[to])) }
    }
    .accessibilityAction { if !closed { all = true } }
  }

  /// Up and down through the kinds, sideways through the inversions; the way it sets out decides which.
  private var pull: some Gesture {
    DragGesture(minimumDistance: 8)
      .onChanged { g in
        guard !closed else { return }
        let x = Double(g.translation.width), y = Double(-g.translation.height)
        var h: (ladder: [ChordShape], from: Int, gone: Int, upright: Bool)
        if let now = hold { h = now } else {
          let l = wheel.ladder(spot)
          h = (l, place(l), 0, abs(y) >= abs(x))
          click.prepare()
        }
        // (an inversion only goes on, and comes round to the root again)
        let steps = h.upright ? min(h.ladder.count - 1 - h.from, max(-h.from, Int(y / 26))) : max(h.gone, Int(abs(x) / 44))
        if steps != h.gone {
          if h.upright { edit(.shape(h.ladder[h.from + steps])) } else { edit(.turn) }
          h.gone = steps
          click.selectionChanged()
        }
        hold = h
      }
      .onEnded { _ in hold = nil }
  }

  /// All of them at once.
  private var list: some View {
    VStack(alignment: .leading, spacing: 10) {
      Text("\(wheel.says(spot)(spot.root)) as").font(.look(19, .title)).foregroundColor(Ink.cream.color)
      LazyVGrid(columns: [GridItem(.adaptive(minimum: 86), spacing: 6)], spacing: 6) {
        ForEach(ChordShape.allCases, id: \.self) { c in
          Button { edit(c == .own ? .reset : .shape(c)) } label: { Text(c.word) }
            .buttonStyle(Chip(on: spot.made == nil && spot.shape == c, fill: ink.button, lit: ink.high))
            .accessibilityLabel(c.said)
            .accessibilityAddTraits(spot.made == nil && spot.shape == c ? .isSelected : [])
        }
      }
    }
    .padding(16)
    .frame(width: 310)
    .background(ink.panel.color)
    .preferredColorScheme(.dark)
  }
}

/// The very notes of the chord on a piano: they light as they sound, and a tap on a key takes its note in or out. A finger
/// that slides moves the piano along.
struct ChordPiano: View {
  let chord: [Int]
  let sounding: [Int]
  let ink: Ink
  let root: Int
  var closed = false
  /// It stays where it is from chord to chord (ChordKeys.board): only a finger moves it.
  var stays = false
  let name: (Int) -> String
  let tap: (Int) -> Void
  @State private var moved = 0
  @State private var from: Int?
  @Environment(\.accessibilityReduceMotion) private var calm

  var body: some View {
    GeometryReader { geo in
      let w = Double(geo.size.width) - 12, h = Double(geo.size.height) - 12
      let board = ChordKeys.board(chord, width: w, moved: moved, stays: stays), one = max(1, w / Double(board.whites))
      ZStack(alignment: .topLeading) {
        RoundedRectangle(cornerRadius: 20, style: .continuous).fill(Ink.ground.mix(ink.panel, 0.4).color)
        ForEach(board.keys(width: w, height: max(1, h)), id: \.note) { k in
          key(k).frame(width: max(1, CGFloat(k.w) - 3), height: CGFloat(k.h)).offset(x: CGFloat(k.x) + 7.5, y: 6)
        }
      }
      .contentShape(Rectangle())
      .gesture(DragGesture(minimumDistance: 0)
        .onChanged { g in
          if from == nil, abs(g.translation.width) > 14 { from = moved }
          if let f = from {
            // (it stops at its last keys, and comes back from there at once)
            let want = f - Int(Double(g.translation.width) / one)
            if ChordKeys.board(chord, width: w, moved: want, stays: stays).low != board.low { moved = want }
          }
        }
        .onEnded { g in
          defer { from = nil }
          guard from == nil, !closed, let k = board.key(atX: Double(g.location.x) - 6, y: Double(g.location.y) - 6, width: w, height: h) else { return }
          tap(k.note)
        })
    }
    .opacity(closed ? 0.45 : 1)
    .onChange(of: root) { moved = 0 }
  }

  private func key(_ k: KeyBoard.Key) -> some View {
    let on = chord.contains(k.note), rings = sounding.contains(k.note), home = k.note % 12 == root
    let rest = k.black ? RGB(0x26222D) : RGB(0xB9AFA6), lit = rings ? ink.hot : home ? Ink.cream : ink.high, fill = on || rings ? lit : rest
    return RoundedRectangle(cornerRadius: k.black ? 6 : 8, style: .continuous)
      .fill(LinearGradient(colors: [fill.mix(.white, k.black && !on ? 0.12 : 0.04).color, fill.darker(on || rings ? 0.96 : 0.86).color], startPoint: .top, endPoint: .bottom))
      .shadow(color: ink.main.color.opacity(rings ? 0.9 : on ? 0.45 : 0), radius: rings ? 12 : 6)
      .overlay(alignment: .bottom) {
        if on { Text(name(k.note)).font(.look(k.black ? 11.5 : 14)).foregroundColor(Ink.onLight.color).lineLimit(1).minimumScaleFactor(0.6).padding(.bottom, 7) }
      }
      .overlay { if k.black { RoundedRectangle(cornerRadius: 6, style: .continuous).strokeBorder(Ink.ground.color, lineWidth: 1.5) } }
      .animation(calm ? nil : .easeOut(duration: rings ? 0.05 : 0.2), value: fill)
      .zIndex(k.black ? 1 : 0)
      .accessibilityElement()
      .accessibilityLabel(name(k.note) + " \(k.note / 12 - 1)")
      .accessibilityAddTraits(on ? [.isButton, .isSelected] : .isButton)
      .accessibilityAction { if !closed { tap(k.note) } }
  }
}

/// The later notes of a strummed chord that is sent note by note: the engine strums only the chords it makes itself.
final class ChordStrum {
  private var waits: [Int: [DispatchWorkItem]] = [:]

  /// -> the notes for now; `then` strikes each of the others in its time.
  func start(_ finger: Int, _ notes: [Int], strum: Int, then: @escaping (Int) -> Void) -> [Int] {
    stop(finger)
    let all = Strikes.strummed(notes, strum)
    guard let first = all.first, all.count > 1, all[1].after > 0 else { return notes }
    for one in all.dropFirst() {
      let w = DispatchWorkItem { then(one.note) }
      waits[finger, default: []].append(w)
      DispatchQueue.main.asyncAfter(deadline: .now() + one.after, execute: w)
    }
    return [first.note]
  }

  func stop(_ finger: Int) { waits.removeValue(forKey: finger)?.forEach { $0.cancel() } }
  func stopAll() { for f in Array(waits.keys) { stop(f) } }
}
