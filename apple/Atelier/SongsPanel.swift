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

  /// All that the panel shows. (Not where the loops are: what is in it keeps still while they go round, or a tap in the menu of a
  /// song, and on “Delete”, is lost now and then: Arrange/Steady.swift.)
  private struct Now: Equatable { let name: String, stage: GlowStage.Kept?, others: [SongLine], busy: Bool, records: Bool }

  var body: some View {
    let now = Now(name: songs.name, stage: desk.songNow?.stage, others: songs.others.map { SongLine(id: $0.id, name: $0.name, about: about($0), stage: $0.body.stage) },
                  busy: songs.busy, records: model.picture.recording >= 0)
    Steady(key: now) { SongList(name: now.name, stage: now.stage, others: now.others, busy: now.busy, still: now.busy || now.records) }
  }

  private func about(_ s: SavedSong) -> String {
    let d = s.body.dials
    return Songs.says(key: model.engine?.keyName(d.key) ?? "", scale: model.engine?.scaleName(d.scale) ?? "", tempo: Int(d.tempo.rounded()), loops: s.count)
  }
}

/// What the panel says of one of the others.
private struct SongLine: Equatable { let id: UUID, name: String, about: String, stage: GlowStage.Kept }

/// The songs and the recordings. `still`: none can be opened or deleted now.
private struct SongList: View {
  @EnvironmentObject private var songs: Songs
  let name: String
  let stage: GlowStage.Kept?
  let others: [SongLine]
  let busy: Bool
  let still: Bool
  @State private var going: SongLine?

  var body: some View {
    VStack(spacing: 6) {
      PanelTitle(words: "Your songs")
      HStack(spacing: 8) {
        SongName()
        Spacer(minLength: 8)
        NewSongButton()
        Button { songs.copy() } label: { Text("Copy this one") }
          .buttonStyle(Chip(height: 48, size: 16, wide: false, whole: true, round: 24, padding: 22))
          .disabled(busy)
      }
      ScrollView {
        LazyVGrid(columns: [GridItem(.adaptive(minimum: 300), spacing: 12, alignment: .top)], spacing: 12) {
          if let stage = stage {
            SongCard(name: name, about: "Open now", stage: stage, open: true).accessibilityElement(children: .combine).accessibilityAddTraits(.isSelected)
          }
          ForEach(others, id: \.id) { s in
            OtherSong(line: s) { going = s }
          }
          .disabled(still)
        }
        .padding(.top, 6)
        TakeList().padding(.bottom, 10)
      }
      .scrollIndicators(.hidden)
    }
    .padding(.horizontal, 24)
    .padding(.top, 10)
    .confirmationDialog("Delete “\(going?.name ?? "")”?", isPresented: Binding(get: { going != nil }, set: { if !$0 { going = nil } }), titleVisibility: .visible, presenting: going) { s in
      Button("Delete the song", role: .destructive) { if let one = songs.others.first(where: { $0.id == s.id }) { songs.remove(one) } }
      Button("Cancel", role: .cancel) {}
    } message: { _ in Text("Its loops and settings go for good.") }
  }
}

/// One of the others: a tap opens it, and its menu deletes it.
private struct OtherSong: View {
  let line: SongLine
  let delete: () -> Void

  var body: some View {
    OpenSong(line: line)
      .overlay(alignment: .topTrailing) {
        Menu {
          Button(role: .destructive, action: delete) { Label("Delete", systemImage: "trash") }
        } label: { Image(systemName: "ellipsis").font(.system(size: 17, weight: .semibold)).foregroundColor(Ink.quiet.color).frame(width: 52, height: 48) }
          .accessibilityLabel("More for \(line.name)")
      }
  }
}

/// (a view of its own: it is made again with the desk, and the menu over it is not)
private struct OpenSong: View {
  @EnvironmentObject private var desk: StageDesk
  @EnvironmentObject private var songs: Songs
  let line: SongLine

  var body: some View {
    Button {
      guard let one = songs.others.first(where: { $0.id == line.id }) else { return }
      desk.panel = nil
      songs.open(one)
    } label: { SongCard(name: line.name, about: line.about, stage: line.stage) }
      .buttonStyle(Dims())
      .accessibilityElement(children: .combine)
      .accessibilityHint("Opens it. The song that is open now is kept.")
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
