// ATELIER for the iPad – a person's songs (Look/SongKeeper.swift): the open one's name and a new one over the key and the
// speed, and all of them in a panel of their own, each with the faces of its four sounds; under them the recordings
// (Look/TakeViews.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

/// The open song's name, a new one, and the way to the others.
struct SongBar: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  @EnvironmentObject private var songs: Songs

  var body: some View {
    HStack(spacing: 8) {
      SongName()
      Spacer(minLength: 8)
      NewSongButton()
      Button { desk.panel = .songs } label: { Text(songs.others.isEmpty ? "Your songs" : "Your songs (\(songs.others.count + 1))") }
        .buttonStyle(Chip(height: 48, size: 16, wide: false, whole: true, round: 24, padding: 22))
    }
  }
}

/// Another song in place of the open one: the panel goes, and what comes next is played.
private struct NewSongButton: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  @EnvironmentObject private var songs: Songs
  var body: some View {
    Button {
      desk.panel = nil
      songs.new()
    } label: { Text("New song") }
      .buttonStyle(Chip(height: 48, size: 16, wide: false, whole: true, round: 24, padding: 22))
      .disabled(songs.busy || model.picture.recording >= 0)
  }
}

/// The sound into a file, or the end of that: the panel goes, and what is played is in it.
struct RecordSound: View {
  @EnvironmentObject private var desk: StageDesk
  @EnvironmentObject private var songs: Songs
  @EnvironmentObject private var takes: Takes
  var body: some View {
    Button {
      desk.panel = nil
      guard !takes.going else { return takes.end() }
      desk.say("Your recording begins with the first sound.")
      takes.begin(named: songs.name)
    } label: { Label(takes.going ? "Stop recording the sound" : "Record the sound to a file", systemImage: takes.going ? "stop.fill" : "waveform") }
      .buttonStyle(Chip(on: takes.going, height: 56, size: 17, round: 18))
      .disabled(songs.busy)
  }
}

struct SongsPanel: View {
  @EnvironmentObject private var model: AtelierModel
  @EnvironmentObject private var desk: StageDesk
  @EnvironmentObject private var songs: Songs
  @State private var going: SavedSong?

  var body: some View {
    VStack(spacing: 6) {
      PanelTitle(words: "Your songs")
      HStack(spacing: 8) {
        SongName()
        Spacer(minLength: 8)
        NewSongButton()
        Button { songs.copy() } label: { Text("Copy this one") }
          .buttonStyle(Chip(height: 48, size: 16, wide: false, whole: true, round: 24, padding: 22))
          .disabled(songs.busy)
      }
      ScrollView {
        LazyVGrid(columns: [GridItem(.adaptive(minimum: 300), spacing: 12, alignment: .top)], spacing: 12) {
          if let now = desk.songNow {
            SongCard(name: songs.name, about: "Open now", stage: now.stage, open: true).accessibilityElement(children: .combine).accessibilityAddTraits(.isSelected)
          }
          ForEach(songs.others, id: \.id) { s in
            Button {
              desk.panel = nil
              songs.open(s)
            } label: { SongCard(name: s.name, about: about(s), stage: s.body.stage) }
              .buttonStyle(Dims())
              .accessibilityElement(children: .combine)
              .accessibilityHint("Opens it. The song that is open now is kept.")
              .overlay(alignment: .topTrailing) {
                Menu {
                  Button(role: .destructive) { going = s } label: { Label("Delete", systemImage: "trash") }
                } label: { Image(systemName: "ellipsis").font(.system(size: 17, weight: .semibold)).foregroundColor(Ink.quiet.color).frame(width: 52, height: 48) }
                  .accessibilityLabel("More for \(s.name)")
              }
          }
          .disabled(songs.busy || model.picture.recording >= 0)
        }
        .padding(.top, 6)
        TakeList().padding(.bottom, 10)
      }
      .scrollIndicators(.hidden)
    }
    .padding(.horizontal, 24)
    .padding(.top, 10)
    .confirmationDialog("Delete “\(going?.name ?? "")”?", isPresented: Binding(get: { going != nil }, set: { if !$0 { going = nil } }), titleVisibility: .visible, presenting: going) { s in
      Button("Delete the song", role: .destructive) { songs.remove(s) }
      Button("Cancel", role: .cancel) {}
    } message: { _ in Text("Its loops and settings go for good.") }
  }

  private func about(_ s: SavedSong) -> String {
    let d = s.body.dials
    return Songs.says(key: model.engine?.keyName(d.key) ?? "", scale: model.engine?.scaleName(d.scale) ?? "", tempo: Int(d.tempo.rounded()), loops: s.count)
  }
}

/// A song: its four players' faces, its name, and what it is.
private struct SongCard: View {
  @EnvironmentObject private var desk: StageDesk
  @EnvironmentObject private var pictures: SoundPictures
  let name: String
  let about: String
  let stage: GlowStage.Kept
  var open = false

  var body: some View {
    VStack(alignment: .leading, spacing: 4) {
      HStack(spacing: 4) {
        ForEach(0..<GlowStage.tracks, id: \.self) { t in
          SoundFace(picture: key(t).flatMap { pictures.all[$0] }, ink: Ink.track(t), lit: open).frame(width: 58, height: 58)
        }
      }
      .padding(.bottom, 8)
      Text(name).font(.look(18)).foregroundColor(Ink.cream.color).lineLimit(1)
      Text(about).font(.look(14.5, .medium)).foregroundColor((open ? Ink.sun.main : Ink.quiet).color).lineLimit(1).minimumScaleFactor(0.8)
    }
    .frame(maxWidth: .infinity, alignment: .leading)
    .padding(16)
    .background(RoundedRectangle(cornerRadius: 22, style: .continuous).fill(Ink.board.mix(Ink.raised, 0.5).color))
    .overlay(RoundedRectangle(cornerRadius: 22, style: .continuous).strokeBorder(open ? Ink.cream.color : Color.clear, lineWidth: 2))
    .contentShape(Rectangle())
    .onAppear { for t in stage.packs.indices { if let s = desk.mine(stage.packs[t]), !s.isTropic { desk.pictures.want(s) } } }
  }

  private func key(_ t: Int) -> SoundKey? {
    if stage.packs.indices.contains(t), !stage.packs[t].isEmpty { return .mine(stage.packs[t]) }
    return stage.sounds.indices.contains(t) ? .builtIn(stage.sounds[t]) : nil
  }
}
