// AFTERGLOW for the iPhone – its songs (Look/SongKeeper.swift opens one in place of another): what one is, and their screens.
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
  func songLeaves() { if app?.taking ?? false { app?.endTake() } }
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
        if app.taking { app.endTake() } else { app.beginTake(named: songs.name) }
      } label: { Label(app.taking ? "Stop recording the sound" : "Record the sound to a file", systemImage: app.taking ? "stop.fill" : "waveform") }
        .buttonStyle(Chip(on: app.taking, padding: 6))
        .disabled(songs.busy)
      Text("All you hear, from the first note until you stop: loops, playing and effects, without the click.")
        .font(.look(14, .medium)).foregroundColor(Ink.dim.color)
    }
#if DEBUG
    .onAppear {
      guard Shots.asked == "songs" else { return }
      songs.copy()
      DispatchQueue.main.asyncAfter(deadline: .now() + 2) { list = true }
    }
#endif
    .sheet(isPresented: $list) { SongsList(opened: close).environmentObject(app).environmentObject(songs) }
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
  @State private var files: [URL] = []
  @State private var goingFile: URL?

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
        row(songs.name, "Open now", on: true) {
          Button { songs.copy() } label: { Label("Make a copy", systemImage: "plus.square.on.square") }
        }
        ForEach(songs.others, id: \.id) { s in
          row(s.name, about(s), tap: {
            songs.open(s)
            opened()
          }) { Button(role: .destructive) { going = s } label: { Label("Delete", systemImage: "trash") } }
        }
        .disabled(songs.busy)
        if !files.isEmpty {
          Text("Recordings").font(.look(17)).foregroundColor(Ink.cream.color).padding(.top, 18).accessibilityAddTraits(.isHeader)
          ForEach(files, id: \.self) { f in
            row(f.deletingPathExtension().lastPathComponent, size(f)) {
              ShareLink(item: f) { Label("Share", systemImage: "square.and.arrow.up") }
              Button(role: .destructive) { goingFile = f } label: { Label("Delete", systemImage: "trash") }
            }
          }
          Text("They are in the Files app too, under Cacophony, Recordings.").font(.look(14, .medium)).foregroundColor(Ink.dim.color)
        }
      }
      .padding(.horizontal, 20)
      .padding(.vertical, 18)
    }
    .background(Ink.board.color.ignoresSafeArea())
    .dynamicTypeSize(...DynamicTypeSize.xxLarge)
    .preferredColorScheme(.dark)
    .onAppear(perform: look)
    .confirmationDialog("Delete “\(going?.name ?? "")”?", isPresented: asks($going), titleVisibility: .visible, presenting: going) { s in
      Button("Delete the song", role: .destructive) { songs.remove(s) }
    } message: { _ in Text("Its loops and settings go for good.") }
    .confirmationDialog("Delete this recording?", isPresented: asks($goingFile), titleVisibility: .visible, presenting: goingFile) { f in
      Button("Delete the recording", role: .destructive) {
        do { try FileManager.default.removeItem(at: f) } catch { app.say(error.localizedDescription) }
        look()
      }
    } message: { _ in Text("The file goes for good. Your songs stay.") }
  }

  private func asks<T>(_ what: Binding<T?>) -> Binding<Bool> { Binding(get: { what.wrappedValue != nil }, set: { if !$0 { what.wrappedValue = nil } }) }

  private func row<M: View>(_ name: String, _ about: String, on: Bool = false, tap: (() -> Void)? = nil, @ViewBuilder menu: @escaping () -> M) -> some View {
    let words = VStack(alignment: .leading, spacing: 3) {
      Text(name).font(.look(17)).foregroundColor(Ink.cream.color).lineLimit(2)
      Text(about).font(.look(14, .medium)).foregroundColor((on ? Ink.sun.main : Ink.quiet).color)
    }
    .multilineTextAlignment(.leading)
    .frame(maxWidth: .infinity, minHeight: 44, alignment: .leading)
    return HStack(spacing: 4) {
      if let tap = tap {
        Button(action: tap) { words }.buttonStyle(Dims()).accessibilityHint("Opens it. The song that is open now is kept.")
      } else { words.accessibilityElement(children: .combine) }
      Menu(content: menu) { Image(systemName: "ellipsis").font(.system(size: 17, weight: .semibold)).foregroundColor(Ink.quiet.color).frame(width: 44, height: 44) }
        .accessibilityLabel("More for \(name)")
    }
    .padding(.leading, 16)
    .padding(.trailing, 6)
    .padding(.vertical, 8)
    .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Ink.raised.color))
  }

  private func about(_ s: SavedSong) -> String {
    let song = s.body.song
    return Songs.says(key: app.keyNames.indices.contains(song.key) ? app.keyNames[song.key] : "",
                      scale: app.scaleNames.indices.contains(song.scale) ? app.scaleNames[song.scale] : "", tempo: song.tempo, loops: s.count)
  }

  private func look() {
    let all = (try? FileManager.default.contentsOfDirectory(at: Afterglow.recordings, includingPropertiesForKeys: [.contentModificationDateKey])) ?? []
    func made(_ f: URL) -> Date { (try? f.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast }
    files = all.filter { $0.pathExtension == "wav" }.sorted { made($0) > made($1) }
  }

  private func size(_ f: URL) -> String {
    let n = (try? f.resourceValues(forKeys: [.fileSizeKey]).fileSize) ?? 0
    return TakeButton.time(Double(n) / (48_000 * 6)) + ", " + ByteCountFormatter.string(fromByteCount: Int64(n), countStyle: .file)
  }
}

/// While the sound goes into a file: how long it is, and the way to end it. It stands where the click's button is: a small
/// iPhone has no room for both.
struct TakeButton: View {
  @EnvironmentObject private var app: Afterglow

  var body: some View {
    Button { app.endTake() } label: {
      TimelineView(.periodic(from: .now, by: 0.5)) { _ in
        HStack(spacing: 6) {
          RoundedRectangle(cornerRadius: 3).fill(Color.red).frame(width: 13, height: 13)
          Text(TakeButton.time(app.takeSeconds)).font(.look(15).monospacedDigit()).foregroundColor(Ink.cream.color).fixedSize()
        }
        .padding(.horizontal, 10)
        .frame(height: 44)
        .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Ink.raised.color))
      }
    }
    .buttonStyle(Dims())
    .accessibilityLabel("Stop recording the sound")
  }

  static func time(_ s: Double) -> String { String(format: "%d:%02d", Int(s) / 60, Int(s) % 60) }
}

/// A recording that was just finished.
struct TakenSheet: View {
  @Environment(\.dismiss) private var dismiss
  let taken: Afterglow.Taken

  var body: some View {
    VStack(alignment: .leading, spacing: 12) {
      Text("Your recording").font(.look(28, .title)).tracking(-0.4).foregroundColor(Ink.cream.color).accessibilityAddTraits(.isHeader)
      Text("\(taken.file.deletingPathExtension().lastPathComponent), \(TakeButton.time(taken.seconds))").font(.look(16, .medium)).foregroundColor(Ink.quiet.color)
      ShareLink(item: taken.file) { Label("Share or save", systemImage: "square.and.arrow.up") }
        .buttonStyle(Chip(on: true, height: 50, size: 17))
      Button { dismiss() } label: { Text("Done") }.buttonStyle(Chip(height: 50, size: 17))
      Text("It stays under Your songs, and in the Files app.").font(.look(14, .medium)).foregroundColor(Ink.dim.color)
      Spacer(minLength: 0)
    }
    .padding(20)
    .padding(.top, 10)
    .frame(maxWidth: .infinity, alignment: .leading)
    .background(Ink.board.color.ignoresSafeArea())
    .dynamicTypeSize(...DynamicTypeSize.xLarge)
    .preferredColorScheme(.dark)
    .presentationDetents([.height(320), .large])
  }
}
