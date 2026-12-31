// The look of both apps – what stands on both pages of sounds: the field to type a name in, the sounds that were found, the
// heart, and the packs that could not be read; and the scales, in groups.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

struct SearchField: View {
  @Binding var text: String
  var words = "Find a sound"
  @FocusState private var typing: Bool

  var body: some View {
    HStack(spacing: 8) {
      Image(systemName: "magnifyingglass").font(.system(size: 16, weight: .semibold)).foregroundColor(Ink.quiet.color)
      TextField("", text: $text, prompt: Text(words).foregroundColor(Ink.quiet.color))
        .font(.look(16, .medium)).foregroundColor(Ink.cream.color).tint(Ink.cream.color)
        .focused($typing).submitLabel(.done).autocorrectionDisabled().textInputAutocapitalization(.never)
        .accessibilityLabel(words)
      if !text.isEmpty {
        Button {
          text = ""
          typing = false
        } label: { Image(systemName: "xmark.circle.fill").font(.system(size: 17)).foregroundColor(Ink.quiet.color).frame(width: 44, height: 44) }
          .buttonStyle(Dims())
          .accessibilityLabel("Clear")
      }
    }
    .padding(.leading, 14)
    .padding(.trailing, text.isEmpty ? 14 : 0)
    .frame(height: 44)
    .background(RoundedRectangle(cornerRadius: 22, style: .continuous).fill(Ink.raised.color))
  }
}

/// One sound of either kind, for the pages that show both at once.
struct FoundSound: Identifiable {
  /// Its name on the shelf (SoundShelf).
  let id: String
  let name: String
  /// Its kind and its pack: words it is found by.
  let about: String
  let key: SoundKey
  let kit: Bool
  let choose: () -> Void
  /// It came into sight: its picture is wanted.
  var seen: () -> Void = {}
}

struct FoundSounds: View {
  let sounds: [FoundSound]
  let columns: [GridItem]
  let ink: Ink
  /// The one that is on, and the one that is on its way.
  let on: String
  let loading: String?
  /// What is said when there are none.
  let none: String

  var body: some View {
    if sounds.isEmpty {
      Text(none).font(.look(16, .medium)).lineSpacing(3).foregroundColor(Ink.quiet.color).frame(maxWidth: .infinity, alignment: .leading).padding(.horizontal, 8).padding(.top, 10)
    } else {
      LazyVGrid(columns: columns, alignment: .leading, spacing: 4) {
        ForEach(sounds) { s in
          Button(action: s.choose) { SoundTile(name: s.name, key: s.key, ink: ink, kit: s.kit, chosen: s.id == on, loading: s.id == loading) }
            .buttonStyle(Dims())
            .onAppear(perform: s.seen)
        }
      }
    }
  }
}

/// Loves the sound that is on, or no longer.
struct HeartButton: View {
  let on: Bool
  let name: String
  let action: () -> Void
  var body: some View {
    Button(action: action) {
      Image(systemName: on ? "heart.fill" : "heart").font(.system(size: 20, weight: .semibold)).foregroundColor((on ? Ink.cream : Ink.quiet).color).frame(width: 44, height: 44)
    }
    .buttonStyle(Dims())
    .accessibilityLabel("Love \(name)")
    .accessibilityAddTraits(on ? .isSelected : [])
  }
}

/// The files in the app's folder that could not be read, above the sounds, where they are seen.
struct UnreadPacks: View {
  let files: [(name: String, why: String)]
  let ink: Ink
  @State private var open = false

  var body: some View {
    if !files.isEmpty {
      VStack(alignment: .leading, spacing: 4) {
        Button { open.toggle() } label: {
          HStack(spacing: 8) {
            Image(systemName: "exclamationmark.triangle.fill").font(.system(size: 14))
            Text(files.count == 1 ? "One file could not be read" : "\(files.count) files could not be read").font(.look(15, .medium))
            Image(systemName: open ? "chevron.up" : "chevron.down").font(.system(size: 12, weight: .bold))
          }
          .foregroundColor(Ink.cream.color)
          .frame(minHeight: 44)
        }
        .buttonStyle(Dims())
        if open { ForEach(files, id: \.name) { f in Text("\(f.name): \(f.why)").font(.look(14, .medium)).foregroundColor(ink.say.color) } }
      }
    }
  }
}

/// No pack yet: one sentence, and what can be added for whoever asks.
struct NoPacks: View {
  let app: String
  let ink: Ink
  @State private var open = false

  var body: some View {
    VStack(alignment: .leading, spacing: 4) {
      Text("Your own sounds go here. Tap Add a pack to pick one from Files.").font(.look(17, .medium)).lineSpacing(3).foregroundColor(Ink.cream.color)
      Button { open.toggle() } label: {
        HStack(spacing: 8) {
          Text("What can I add?").font(.look(15, .medium))
          Image(systemName: open ? "chevron.up" : "chevron.down").font(.system(size: 12, weight: .bold))
        }
        .foregroundColor(ink.say.color)
        .frame(minHeight: 44)
      }
      .buttonStyle(Dims())
      if open {
        Text("Zips with NOISE packs, our own packs, or folders of WAV, FLAC or AIFF recordings. You can also put them into \(app)’s folder in the Files app, or bring them over from a computer with a cable.")
          .font(.look(15, .medium)).lineSpacing(3).foregroundColor(ink.say.color)
      }
    }
    .frame(maxWidth: 640, alignment: .leading)
  }
}

/// The scales in their groups; the one that is tapped is on.
struct ScalePicker: View {
  let menu: [Int]
  let name: (Int) -> String
  let now: Int
  let columns: Int
  let pick: (Int) -> Void

  var body: some View {
    ForEach(ScaleGroups.of(menu, name: name), id: \.title) { g in
      Text(g.title).font(.look(14, .medium)).foregroundColor(Ink.quiet.color).accessibilityAddTraits(.isHeader)
      LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 6), count: columns), spacing: 6) {
        ForEach(g.scales, id: \.self) { s in
          Button { pick(s) } label: { Text(Said.scale(name(s))).minimumScaleFactor(0.6) }
            .buttonStyle(Chip(on: now == s, size: 14.5, padding: 6))
            .accessibilityAddTraits(now == s ? .isSelected : [])
        }
      }
    }
  }
}
