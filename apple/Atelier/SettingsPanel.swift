// ATELIER for the iPad – what is set for the whole app, behind the cog at the upper right: how the keys on the glass look, when the
// click is heard, and the way to the home note, the scale and the instruments.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

struct SettingsPanel: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk

  var body: some View {
    VStack(spacing: 4) {
      PanelTitle(words: "Settings")
      GeometryReader { geo in
        ScrollView {
          let wide = geo.size.width > 760
          let side = wide ? AnyLayout(HStackLayout(alignment: .top, spacing: 36)) : AnyLayout(VStackLayout(alignment: .leading, spacing: 18))
          side {
            VStack(alignment: .leading, spacing: 10) { keys }.frame(maxWidth: .infinity, alignment: .leading)
            VStack(alignment: .leading, spacing: 10) { rest }.frame(maxWidth: wide ? geo.size.width * 0.38 : .infinity, alignment: .leading)
          }
        }
        .scrollIndicators(.hidden)
        .scrollBounceBehavior(.basedOnSize)
      }
    }
    .padding(.horizontal, 24)
    .padding(.top, 10)
    .padding(.bottom, 12)
  }

  private func heading(_ s: String) -> some View { Text(s).font(.look(17)).foregroundColor(Ink.cream.color).accessibilityAddTraits(.isHeader) }

  private static let colours: [(KeyColours, String)] = [(.octave, "Each octave its own"), (.roots, "Home stands out"), (.rainbow, "Each note its own"), (.one, "One colour"), (.player, "The player’s colour")]
  private static let names: [(KeyNames, String)] = [(.homes, "Each C"), (.all, "All"), (.none, "None")]

  @ViewBuilder private var keys: some View {
    heading("Colours of the keys")
    VStack(spacing: 6) {
      ForEach(SettingsPanel.colours, id: \.0) { c, says in
        let on = desk.keyLook.colours == c
        Button { desk.keyLook.colours = c } label: {
          HStack(spacing: 14) {
            swatch(c)
            Text(says).font(.look(17)).foregroundColor(Ink.cream.color)
            Spacer(minLength: 0)
            if on { Image(systemName: "checkmark").font(.system(size: 16, weight: .bold)).foregroundColor(Ink.cream.color) }
          }
          .padding(.horizontal, 14)
          .frame(height: 54)
          .background(RoundedRectangle(cornerRadius: 16, style: .continuous).fill((on ? Ink.raised : Ink.raised.mix(Ink.board, 0.7)).color))
        }
        .buttonStyle(Dims())
        .accessibilityAddTraits(on ? .isSelected : [])
      }
    }
    heading("Names on the keys").padding(.top, 8)
    HStack(spacing: 6) { ForEach(SettingsPanel.names, id: \.0) { n, says in choice(says, on: desk.keyLook.names == n) { desk.keyLook.names = n } } }
    heading("Rows of keys").padding(.top, 8)
    HStack(spacing: 6) { ForEach(1...KeyLook.mostRows, id: \.self) { n in choice("\(n)", on: desk.keyLook.rows == n) { desk.keyLook.rows = n } } }
  }

  /// Seven keys as they look then.
  private func swatch(_ c: KeyColours) -> some View {
    HStack(spacing: 2) {
      ForEach([0, 2, 4, 5, 7, 9, 11], id: \.self) { n in
        let note = c == .octave ? 36 + n * 6 : 60 + n
        RoundedRectangle(cornerRadius: 3, style: .continuous).fill((c.colour(note, home: 0) ?? Ink.track(desk.front).main).color).frame(width: 13, height: 30)
      }
    }
    .accessibilityHidden(true)
  }

  private func choice(_ says: String, on: Bool, _ act: @escaping () -> Void) -> some View {
    Button(action: act) { Text(says) }.buttonStyle(Chip(on: on, height: 48, size: 16)).accessibilityAddTraits(on ? .isSelected : [])
  }

  @ViewBuilder private var rest: some View {
    heading("The click")
    VStack(spacing: 6) {
      ForEach(ClickMenu.ways.indices, id: \.self) { i in
        let w = ClickMenu.ways[i]
        choice(w.words, on: desk.dials.click == w.mode) { model.setClick(w.mode) }
      }
    }
    heading("More").padding(.top, 8)
    VStack(spacing: 6) {
      Button { desk.panel = .song } label: { Label("Home note, scale and speed", systemImage: "music.note") }.buttonStyle(Chip(height: 48, size: 16))
      Button { desk.panel = .instruments } label: { Label("Instruments", systemImage: "pianokeys") }.buttonStyle(Chip(height: 48, size: 16))
      Button { desk.asMade() } label: { Label("Put \(desk.names[desk.front]) back as it was made", systemImage: "arrow.uturn.backward") }.buttonStyle(Chip(height: 48, size: 16))
    }
  }
}
