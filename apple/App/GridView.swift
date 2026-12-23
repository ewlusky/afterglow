// AFTERGLOW for the iPhone – the grid in the screens: the Metal surface (GridSurface.swift), and a kit's pad names over it.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

struct GridView: View {
  @EnvironmentObject private var app: Afterglow

  var body: some View {
    let look = app.grid
    ZStack {
      GridHost(look: look)
      if look.kit && !look.labels.isEmpty {
        KitLabels(look: look).allowsHitTesting(false)
      }
    }
    .aspectRatio(1, contentMode: .fit)
  }
}

private struct GridHost: UIViewRepresentable {
  @EnvironmentObject private var app: Afterglow
  let look: GridLook

  func makeUIView(context: Context) -> GridSurface {
    let v = GridSurface()
    v.live = app.live
    v.emit = { [weak app] status, d1, d2 in app?.screen(status, d1, d2) }
    app.live.onGlow = { [weak v] in v?.wake() }
    app.onRelease = { [weak v] in v?.releaseAll() }
    v.look = look
    return v
  }

  func updateUIView(_ v: GridSurface, context: Context) {
    v.look = look
  }

  static func dismantleUIView(_ v: GridSurface, coordinator: ()) {
    v.releaseAll()
  }
}

/// What each pad of a kit is, at its bottom left, as the iPad page writes it.
private struct KitLabels: View {
  let look: GridLook

  var body: some View {
    GeometryReader { geo in
      let side = min(geo.size.width, geo.size.height), n = CGFloat(look.side), cell = side / n
      let gx = (geo.size.width - side) / 2, gy = (geo.size.height - side) / 2
      ForEach(0..<(look.side * look.side), id: \.self) { i in
        let c = CGFloat(i % look.side), r = CGFloat(i / look.side)
        let fill = i < look.fills.count ? look.fills[i] : Palette.panel
        Text(i < look.labels.count ? look.labels[i] : "")
          .font(.system(size: max(8, cell * 0.13), weight: .semibold))
          .foregroundColor(fill.light ? Color(red: 0.04, green: 0.04, blue: 0.07) : Color.ink)
          .opacity(0.75)
          .lineLimit(1)
          .minimumScaleFactor(0.6)
          .frame(width: cell * 0.84, alignment: .bottomLeading)
          .position(x: gx + c * cell + cell * 0.5, y: gy + (n - 1 - r) * cell + cell * 0.84)
      }
    }
  }
}
