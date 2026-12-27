// The look of both apps – a person's songs on the screen: what tells the views of them (SongKeeper.swift opens them), the open
// one's name, and what a list says of one.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

final class Songs: ObservableObject {
  private let keeper = SongKeeper()
  private var home: SongHome?

  init() { keeper.changed = { [weak self] in self?.objectWillChange.send() } }

  var name: String { keeper.name }
  /// The others, the last one played first.
  var others: [SavedSong] { keeper.others }
  /// One is being put away or opened.
  var busy: Bool { keeper.busy }

  /// The app has its sound, its settings and its loops.
  func follow(_ home: SongHome) {
    guard self.home == nil else { return }
    self.home = home
    keeper.follow(home)
  }

  func new() { keeper.new() }
  func open(_ s: SavedSong) { keeper.open(s) }
  func copy() { keeper.copy() }
  func rename(_ typed: String) { keeper.rename(typed) }
  func remove(_ s: SavedSong) { keeper.remove(s) }

  /// "A minor, 100 bpm, 3 loops": the key and the scale as the engine writes them.
  static func says(key: String, scale: String, tempo: Int, loops n: Int) -> String {
    let words = [Said.key(key), Said.scale(scale).lowercased()].filter { !$0.isEmpty }.joined(separator: " ")
    return "\(words), \(tempo) bpm, " + (n == 0 ? "no loops" : n == 1 ? "1 loop" : "\(n) loops")
  }
}

/// The open song's name; a tap gives it another.
struct SongName: View {
  @EnvironmentObject private var songs: Songs
  @State private var naming = false
  @State private var typed = ""

  var body: some View {
    Button {
      typed = songs.name
      naming = true
    } label: {
      HStack(spacing: 8) {
        Text(songs.name).font(.look(20)).foregroundColor(Ink.cream.color).lineLimit(1)
        Image(systemName: "pencil").font(.system(size: 15, weight: .semibold)).foregroundColor(Ink.quiet.color)
      }
      .frame(minHeight: 44)
    }
    .buttonStyle(Dims())
    .disabled(songs.busy)
    .accessibilityLabel("This song is called \(songs.name)")
    .accessibilityHint("Gives it another name")
    .alert("Name this song", isPresented: $naming) {
      TextField("Name", text: $typed)
      Button("Save") { songs.rename(typed) }
      Button("Cancel", role: .cancel) {}
    }
  }
}
