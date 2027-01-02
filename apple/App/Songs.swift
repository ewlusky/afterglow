// AFTERGLOW for the iPhone – its songs (Look/SongKeeper.swift opens one in place of another): what one is, and their screens,
// with the recordings among them (Look/TakeViews.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

/// The app as its songs see it: the model has the settings, the desk the chords, the arp and the effects.
final class AfterglowHome: SongHome {
  private weak var app: Afterglow?
  private weak var desk: Desk?
  init(_ app: Afterglow, _ desk: Desk) { (self.app, self.desk) = (app, desk) }

  var songNow: SongBody? {
    guard let app = app, let desk = desk else { return nil }
    return SongBody(song: app.song, extras: desk.extras, book: desk.book)
  }
  func songNew() -> SongBody? { app.map { SongBody(song: $0.newSong(), extras: .new, book: ChordBook()) } }
  var recordsLoop: Bool { (app?.transport.recording ?? -1) >= 0 }
  func songLeaves() { if app?.takes.going ?? false { app?.takes.end() } }
  func keepLoops(_ done: @escaping (Data?) -> Void) { if let app = app { app.keepLoops(done) } else { done(nil) } }
  var loopsKept: Data? { app?.loopsKept }
  func wear(loops: Data, old: Data?, _ next: @escaping () -> SongBody, _ done: @escaping (Bool) -> Void) {
    guard let app = app else { return done(false) }
    var body: SongBody?
    app.wear(loops: loops, old: old, {
      let b = next()
      body = b
      return b.song
    }) { [weak self] ok in
      if ok, let b = body { self?.desk?.wear(b.extras, b.book) }
      done(ok)
    }
  }
  func say(_ words: String) { app?.say(words) }
}

// MARK: the screens

/// In the song's sheet: its name, a new one, the others, and its sound as a file.
struct SongParts: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var songs: Songs
  @EnvironmentObject private var takes: Takes
  /// The sheet closes: what comes next is played.
  let close: () -> Void
  @State private var list = false

  var body: some View {
    VStack(alignment: .leading, spacing: 8) {
      SongName()
      HStack(spacing: 6) {
        Button {
          songs.new()
          close()
        } label: { Text("New song") }.buttonStyle(Chip(padding: 6))
        Button { list = true } label: { Text(songs.others.isEmpty ? "Your songs" : "Your songs (\(songs.others.count + 1))") }.buttonStyle(Chip(padding: 6))
      }
      .disabled(songs.busy || app.transport.recording >= 0)
      Button {
        close()
        if takes.going { takes.end() } else { takes.begin(named: songs.name) }
      } label: { Label(takes.going ? "Stop recording the sound" : "Record the sound to a file", systemImage: takes.going ? "stop.fill" : "waveform") }
        .buttonStyle(Chip(on: takes.going, padding: 6))
        .disabled(songs.busy)
      Text(Takes.about).font(.look(14, .medium)).foregroundColor(Ink.dim.color)
    }
#if DEBUG
    .onAppear {
      guard Shots.asked == "songs" else { return }
      songs.copy()
      DispatchQueue.main.asyncAfter(deadline: .now() + 2) { list = true }
    }
#endif
    .sheet(isPresented: $list) { SongsList(opened: close).environmentObject(app).environmentObject(songs).environmentObject(takes) }
  }
}

/// Every song, and every recording.
struct SongsList: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var songs: Songs
  @Environment(\.dismiss) private var dismiss
  /// One was opened: the sheet under this one closes, and this one with it.
  let opened: () -> Void
  @State private var going: SavedSong?

  var body: some View {
    ScrollView {
      VStack(alignment: .leading, spacing: 8) {
        HStack {
          Text("Your songs").font(.look(28, .title)).tracking(-0.4).foregroundColor(Ink.cream.color).accessibilityAddTraits(.isHeader)
          Spacer()
          Button { dismiss() } label: { Image(systemName: "xmark").font(.system(size: 18, weight: .semibold)).foregroundColor(Ink.cream.color).frame(width: 44, height: 44) }
            .buttonStyle(Dims())
            .accessibilityLabel("Close")
        }
        // (the app and its songs have news now and then, a message that goes or a song that was kept: a menu that is open must not notice)
        Steady(key: songs.name) {
          ListRow(name: songs.name, about: "Open now", on: true) { EmptyView() } menu: {
            Button { songs.copy() } label: { Label("Make a copy", systemImage: "plus.square.on.square") }
          }
        }
        ForEach(songs.others, id: \.id) { s in
          Steady(key: ["\(s.changed.timeIntervalSinceReferenceDate)", s.name, about(s)]) {
            ListRow(name: s.name, about: about(s), tap: {
              songs.open(s)
              opened()
            }) { EmptyView() } menu: { Button(role: .destructive) { going = s } label: { Label("Delete", systemImage: "trash") } }
          }
        }
        .disabled(songs.busy)
        TakeList()
      }
      .padding(.horizontal, 20)
      .padding(.vertical, 18)
    }
    .background(Ink.board.color.ignoresSafeArea())
    .dynamicTypeSize(...DynamicTypeSize.xxLarge)
    .preferredColorScheme(.dark)
    .confirmationDialog("Delete “\(going?.name ?? "")”?", isPresented: Binding(get: { going != nil }, set: { if !$0 { going = nil } }), titleVisibility: .visible, presenting: going) { s in
      Button("Delete the song", role: .destructive) { songs.remove(s) }
    } message: { _ in Text("Its loops and settings go for good.") }
  }

  private func about(_ s: SavedSong) -> String {
    let song = s.body.song
    return Songs.says(key: app.keyNames.indices.contains(song.key) ? app.keyNames[song.key] : "",
                      scale: app.scaleNames.indices.contains(song.scale) ? app.scaleNames[song.scale] : "", tempo: song.tempo, loops: s.count)
  }
}
