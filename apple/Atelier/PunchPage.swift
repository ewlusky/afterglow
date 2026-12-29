// ATELIER for the iPad – the punch-ins: sixteen pads that do something to all that plays, for as long as a finger is there.
// The pads (`PunchPads`) are a view of their own that stands on the Effects page and at a seat whose player has them; they
// need the desk and nothing of the page they are on.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

/// The sixteen, with their names. `track`: the player whose notes they are; nil: the player whose sound they are, if there is
/// one, else they are the screen's own and no loop records them.
struct PunchPads: View {
  @EnvironmentObject private var desk: StageDesk
  var track: Int?

  var body: some View {
    GeometryReader { geo in
      let board = Punch.Board(width: Double(geo.size.width), height: Double(geo.size.height)), names = desk.punchNames()
      ZStack(alignment: .topLeading) {
        PunchHost(track: track, deal: desk.punchDeal(track))
        ForEach(0..<Punch.count, id: \.self) { p in
          let at = board.corner(p)
          Text(names[p]).font(.look(CGFloat(board.letters))).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.6)
            .frame(width: CGFloat(board.cell.w) - 22, height: CGFloat(board.strip), alignment: .leading)
            .offset(x: CGFloat(at.x) + 13, y: CGFloat(at.y + board.cell.h - board.strip) - 5)
        }
        .allowsHitTesting(false)
        .accessibilityHidden(true)
      }
    }
  }
}

private struct PunchHost: UIViewRepresentable {
  @EnvironmentObject private var desk: StageDesk
  let track: Int?
  let deal: Int

  func makeUIView(context: Context) -> PunchSurface {
    let v = PunchSurface(), t = track
    v.punched = { [weak desk] pad, lean in desk?.punch(pad, lean, track: t) }
    v.holds = { [weak desk] in desk?.model?.live.now.punches ?? GlowStage.Punches() }
    v.loud = { [weak desk] in Double(desk?.model?.live.now.peaks.max() ?? 0) }
    v.onHeld = { [weak desk, weak v] held, _ in if !held.isEmpty, v?.played ?? false { desk?.stopShowing() } }
    // (at a seat "Show me" plays on them; the extra one is played at the keys)
    if let t = t { desk.seat(t == 3 ? 1 : t, v) } else { desk.shows(v) }
    return v
  }

  func updateUIView(_ v: PunchSurface, context: Context) { v.deal = deal }
}

/// The page: the pads, and under them whose they are and the dice.
struct PunchPage: View {
  /// (whose they are is in the stage's picture)
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk

  var body: some View {
    VStack(spacing: 10) {
      PunchPads()
      HStack(spacing: 12) {
        whose
        Spacer(minLength: 0)
        Button { desk.dealPunches() } label: { Label("Deal again", systemImage: "dice") }
          .buttonStyle(Chip(height: 48, size: 15.5, wide: false, round: 18, padding: 18))
          .fixedSize()
          .accessibilityHint("Shuffle and Glitch play another pattern")
      }
      .frame(height: 48)
    }
  }

  /// A loop records them when they are a player's.
  @ViewBuilder private var whose: some View {
    if let t = desk.punchTrack {
      Text("\(Seats.name(t)) has them, so its loop records them.").font(.look(15.5, .medium)).foregroundColor(Ink.quiet.color).lineLimit(2).minimumScaleFactor(0.8)
    } else {
      Menu {
        ForEach(0..<GlowStage.tracks, id: \.self) { t in
          Button("\(Seats.name(t)), in place of \(desk.names[t])") { desk.givePunches(to: t) }
        }
      } label: {
        Text("Give them to a player to loop them").font(.look(15.5)).foregroundColor(Ink.cream.color).lineLimit(1).minimumScaleFactor(0.75)
          .padding(.horizontal, 18)
          .frame(minHeight: 48)
          .background(RoundedRectangle(cornerRadius: 18, style: .continuous).fill(Ink.raised.color))
      }
    }
  }
}
