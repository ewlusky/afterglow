// AFTERGLOW for the iPhone – more than one song: which is open, and one opened in place of another.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// No order of ending may lose a song. The open one is kept as it is played, in the app's settings and the loops' file. To
// open another: the open one goes whole onto the shelf (App/SongShelf.swift), and when that fails nothing else happens;
// then it is noted which song is coming; its loops and settings take their places; and when the loops' file has it, the
// note goes. An app that was ended in between finds the note when it starts, and does what was still to do (SongShelf.rest).

import SwiftUI
import GlowKit

final class Songs: ObservableObject {
  /// The open song's name.
  @Published private(set) var name = "Song 1"
  /// The others, the last one played first.
  @Published private(set) var others: [SavedSong] = []
  /// One is being put away or opened.
  @Published private(set) var busy = false

  private var id = UUID()
  private weak var app: Afterglow?
  private weak var desk: Desk?
  private let shelf = SongShelf(folder: SongShelf.home() ?? FileManager.default.temporaryDirectory)
  private let store = UserDefaults.standard
  private static let idKey = "afterglow.song.id", nameKey = "afterglow.song.name", comingKey = "afterglow.song.coming"
  private static let beforeKey = "afterglow.song.before"

  func follow(_ app: Afterglow, _ desk: Desk) {
    guard self.app == nil else { return }
    self.app = app
    self.desk = desk
    if let s = store.string(forKey: Songs.idKey), let was = UUID(uuidString: s) {
      id = was
      name = store.string(forKey: Songs.nameKey) ?? name
    } else {
      look()
      name = SongShelf.newName(beside: others.map { $0.name })
      note()
    }
    look()
    // (the app was ended while a song was being opened: it is on the shelf, and so is the one before it)
    guard let c = store.string(forKey: Songs.comingKey) else { return }
    guard let coming = UUID(uuidString: c), let song = shelf.read(coming) else { return astray() }
    busy = true
    finish(song)
  }

  /// The rest of an opening that was cut short. (While the loops' file cannot be read nobody knows what that is.)
  private func finish(_ s: SavedSong) {
    app?.keepLoops { [weak self] kept in
      guard let self = self, let app = self.app else { return }
      guard let kept = kept else {
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) { self.finish(s) }
        return
      }
      let before = self.store.string(forKey: Songs.beforeKey).flatMap { UUID(uuidString: $0) }.flatMap { self.shelf.read($0)?.loops }
      switch SongShelf.rest(open: self.id, coming: s.id, kept: kept, before: before) {
      case .all: self.land(s, over: kept) { [weak self] ok in if !ok { self?.astray() } }
      case .loops:
        app.wear(app.song, loops: s.loops, old: kept) { [weak self] ok in
          self?.busy = false
          if ok { self?.arrived(s.id) } else { self?.astray() }
        }
      case .nothing:
        self.busy = false
        self.store.removeObject(forKey: Songs.comingKey)
      }
    }
  }

  /// A new song, with the sounds the app comes with.
  func new() {
    guard let app = app, !busy else { return }
    let s = SavedSong(id: UUID(), name: SongShelf.newName(beside: names), song: app.newSong(), extras: .new, book: ChordBook(), loops: GlowLoops.empty)
    open(s, fresh: true)
  }

  func open(_ s: SavedSong) { open(s, fresh: false) }

  /// The open song once more on the shelf, as it is now; this one stays open.
  func copy() {
    guard !busy else { return }
    busy = true
    let name = SongShelf.copyName(of: self.name, beside: names)
    putAway(as: UUID(), name) { [weak self] loops in
      self?.busy = false
      self?.look()
      if loops != nil { self?.app?.say("“\(name)” is in your songs.") }
    }
  }

  func rename(_ typed: String) {
    guard !busy, let new = SongShelf.tidy(typed) else { return }
    name = new
    note()
  }

  func remove(_ s: SavedSong) {
    guard !busy, s.id != id else { return }
    do { try shelf.remove(s.id) } catch { app?.say("“\(s.name)” could not be deleted: \(error.localizedDescription)") }
    look()
  }

  // MARK: one in place of another

  private var names: [String] { [name] + others.map { $0.name } }

  private func look() {
    let mine = id
    others = shelf.all().filter { $0.id != mine }
  }

  private func note() {
    store.set(id.uuidString, forKey: Songs.idKey)
    store.set(name, forKey: Songs.nameKey)
  }

  private func open(_ s: SavedSong, fresh: Bool) {
    guard let app = app, !busy, s.id != id else { return }
    guard app.transport.recording < 0 else { return app.say("Close the loop you are recording first.") }
    busy = true
    if app.taking { app.endTake() }
    putAway(as: id, name) { [weak self] loops in
      guard let self = self else { return }
      guard let loops = loops else {
        self.busy = false
        return
      }
      if fresh {
        do { try self.shelf.write(s) } catch {
          self.busy = false
          return app.say("A new song could not be made: \(error.localizedDescription)")
        }
      }
      self.land(s, over: loops) { [weak self] ok in
        guard !ok else { return }
        self?.look()
        app.say("“\(s.name)” could not be opened. Your song is as it was.")
      }
    }
  }

  /// The open song onto the shelf, with every loop: those that went. nil: it could not all be kept, a person was told, and
  /// it stays open.
  private func putAway(as id: UUID, _ name: String, _ done: @escaping (Data?) -> Void) {
    app?.keepLoops { [weak self] loops in
      guard let self = self, let app = self.app, let desk = self.desk, let loops = loops else {
        self?.app?.say("Your loops are not all saved yet, so this song stays open. Try again in a moment.")
        return done(nil)
      }
      do {
        try self.shelf.write(SavedSong(id: id, name: name, song: app.song, extras: desk.extras, book: desk.book, loops: loops))
        done(loops)
      } catch {
        app.say("This song could not be put away, so it stays open: \(error.localizedDescription)")
        done(nil)
      }
    }
  }

  /// A song that is on the shelf takes the open one's place.
  private func land(_ s: SavedSong, over old: Data?, _ done: @escaping (Bool) -> Void) {
    guard let app = app else { return done(false) }
    store.set(id.uuidString, forKey: Songs.beforeKey)
    store.set(s.id.uuidString, forKey: Songs.comingKey)
    app.wear(s.song, loops: s.loops, old: old) { [weak self] ok in
      guard let self = self else { return done(false) }
      self.busy = false
      guard ok else {
        self.store.removeObject(forKey: Songs.comingKey)
        return done(false)
      }
      self.desk?.wear(s.extras, s.book)
      self.id = s.id
      self.name = s.name
      self.note()
      self.look()
      self.arrived(s.id)
      done(true)
    }
  }

  /// The note goes once the loops' file has the song that came (another look every half second: the device may be full).
  private func arrived(_ came: UUID) {
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) { [weak self] in
      guard let self = self, self.id == came, let app = self.app else { return }
      if app.loopsKept == nil { self.arrived(came) } else { self.store.removeObject(forKey: Songs.comingKey) }
    }
  }

  /// Nobody knows whose the loops in the app are: they become a song of their own, so that they take no other's place.
  private func astray() {
    store.removeObject(forKey: Songs.comingKey)
    id = UUID()
    look()
    name = SongShelf.newName(beside: others.map { $0.name })
    note()
    app?.say("Your songs are safe. What was open is now “\(name)”.")
  }
}

// MARK: the screens

/// In the song's sheet: its name, a new one, the others, and its sound as a file.
struct SongParts: View {
  @EnvironmentObject private var app: Afterglow
  @EnvironmentObject private var songs: Songs
  /// The sheet closes: what comes next is played.
  let close: () -> Void
  @State private var naming = false
  @State private var typed = ""
  @State private var list = false

  var body: some View {
    VStack(alignment: .leading, spacing: 8) {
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
      .accessibilityLabel("This song is called \(songs.name)")
      .accessibilityHint("Gives it another name")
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
    .alert("Name this song", isPresented: $naming) {
      TextField("Name", text: $typed)
      Button("Save") { songs.rename(typed) }
      Button("Cancel", role: .cancel) {}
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
    let key = app.keyNames.indices.contains(s.song.key) ? Said.key(app.keyNames[s.song.key]) : ""
    let scale = app.scaleNames.indices.contains(s.song.scale) ? Said.scale(app.scaleNames[s.song.scale]).lowercased() : ""
    let loops = s.count == 0 ? "no loops" : s.count == 1 ? "1 loop" : "\(s.count) loops"
    return "\(key) \(scale), \(s.song.tempo) bpm, \(loops)"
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
