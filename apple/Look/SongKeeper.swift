// The look of both apps – more than one song: which is open, and one opened in place of another.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// No order of ending may lose a song. The open one is kept as it is played, in the app's settings and the loops' file. To
// open another: the open one goes whole onto the shelf (SongShelf.swift), and when that fails nothing else happens; then it
// is noted which song is coming; its loops and settings take their places; and when the loops' file has it, the note goes.
// An app that was ended in between finds the note when it starts, and does what was still to do (SongShelf.rest).
// Nothing of Apple's here: tested on Linux too, ended after every step (KitTests/LookTests.swift). Main thread only.

import Foundation
import GlowKit

/// The app, as its songs need it.
protocol SongHome: AnyObject {
  /// The open song as it is now, but for its loops; nil: the sound has not started.
  var songNow: SongBody? { get }
  /// A new song, with the sounds the app comes with; nil: as above.
  func songNew() -> SongBody?
  /// A loop is being recorded: the song stays open.
  var recordsLoop: Bool { get }
  /// Another song comes in a moment: what goes on only in this one ends.
  func songLeaves()
  /// The loops as their file has them, once it has them all; nil when they could not all be kept.
  func keepLoops(_ done: @escaping (Data?) -> Void)
  /// The same, if it is so now.
  var loopsKept: Data? { get }
  /// Another song in place of this one: its loops, stopped, then its settings and sounds, kept at once. `next` is asked for
  /// them once the loops are in, while this song's own still stand. `done(false)`: its loops could not be put in, or there are
  /// newer ones here than `old`, which were put away; nothing has changed.
  func wear(loops: Data, old: Data?, _ next: @escaping () -> SongBody, _ done: @escaping (Bool) -> Void)
  func say(_ words: String)
}

/// Where a few words outlive the app.
protocol SongNotes: AnyObject {
  func string(forKey name: String) -> String?
  func set(_ value: Any?, forKey name: String)
  func removeObject(forKey name: String)
}
extension UserDefaults: SongNotes {}

final class SongKeeper {
  /// The open song's name.
  private(set) var name = "Song 1" { didSet { changed?() } }
  /// The others, the last one played first.
  private(set) var others: [SavedSong] = [] { didSet { changed?() } }
  /// One is being put away or opened.
  private(set) var busy = false { didSet { changed?() } }
  var changed: (() -> Void)?

  private(set) var id = UUID()
  private weak var home: SongHome?
  private let shelf: SongShelf
  private let store: SongNotes
  private static let idKey = "afterglow.song.id", nameKey = "afterglow.song.name", comingKey = "afterglow.song.coming"
  private static let beforeKey = "afterglow.song.before"

  init(shelf: SongShelf = SongShelf(folder: SongShelf.home() ?? FileManager.default.temporaryDirectory), store: SongNotes = UserDefaults.standard) {
    self.shelf = shelf
    self.store = store
  }

  /// The app has its sound, its settings and its loops.
  func follow(_ home: SongHome) {
    guard self.home == nil else { return }
    self.home = home
    if let s = store.string(forKey: SongKeeper.idKey), let was = UUID(uuidString: s) {
      id = was
      name = store.string(forKey: SongKeeper.nameKey) ?? name
    } else {
      look()
      name = SongShelf.newName(beside: others.map { $0.name })
      note()
    }
    look()
    // (the app was ended while a song was being opened: it is on the shelf, and so is the one before it)
    guard let c = store.string(forKey: SongKeeper.comingKey) else { return }
    guard let coming = UUID(uuidString: c), let song = shelf.read(coming) else { return astray() }
    busy = true
    finish(song)
  }

  /// The rest of an opening that was cut short. (While the loops' file cannot be read nobody knows what that is.)
  private func finish(_ s: SavedSong) {
    home?.keepLoops { [weak self] kept in
      guard let self = self, let home = self.home else { return }
      guard let kept = kept else {
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) { self.finish(s) }
        return
      }
      let before = self.store.string(forKey: SongKeeper.beforeKey).flatMap { UUID(uuidString: $0) }.flatMap { self.shelf.read($0)?.loops }
      switch SongShelf.rest(open: self.id, coming: s.id, kept: kept, before: before) {
      case .all: self.land(s, over: kept) { [weak self] ok in if !ok { self?.astray() } }
      case .loops:
        home.wear(loops: s.loops, old: kept, { [weak home] in home?.songNow ?? s.body }) { [weak self] ok in
          self?.busy = false
          if ok { self?.arrived(s.id) } else { self?.astray() }
        }
      case .nothing:
        self.busy = false
        self.store.removeObject(forKey: SongKeeper.comingKey)
      }
    }
  }

  func new() {
    guard let body = home?.songNew(), !busy else { return }
    open(SavedSong(id: UUID(), name: SongShelf.newName(beside: names), body: body, loops: GlowLoops.empty), fresh: true)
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
      if loops != nil { self?.home?.say("“\(name)” is in your songs.") }
    }
  }

  func rename(_ typed: String) {
    guard !busy, let new = SongShelf.tidy(typed) else { return }
    name = new
    note()
  }

  func remove(_ s: SavedSong) {
    guard !busy, s.id != id else { return }
    // (until the open one's loops are in their file, only the one before it says whose the loops there are)
    guard store.string(forKey: SongKeeper.comingKey) == nil || store.string(forKey: SongKeeper.beforeKey) != s.id.uuidString else {
      home?.say("Your loops are still being saved. Try again in a moment.")
      return
    }
    do { try shelf.remove(s.id) } catch { home?.say("“\(s.name)” could not be deleted: \(error.localizedDescription)") }
    look()
  }

  // MARK: one in place of another

  private var names: [String] { [name] + others.map { $0.name } }

  private func look() {
    let mine = id
    others = shelf.all().filter { $0.id != mine }
  }

  /// (the name first: it is the new one's from the moment the settings are said to be, and until then it is noted once more)
  private func note() {
    store.set(name, forKey: SongKeeper.nameKey)
    store.set(id.uuidString, forKey: SongKeeper.idKey)
  }

  private func open(_ s: SavedSong, fresh: Bool) {
    guard let home = home, !busy, s.id != id else { return }
    guard !home.recordsLoop else { return home.say("Close the loop you are recording first.") }
    busy = true
    home.songLeaves()
    putAway(as: id, name) { [weak self] loops in
      guard let self = self else { return }
      guard let loops = loops else {
        self.busy = false
        return
      }
      if fresh {
        do { try self.shelf.write(s) } catch {
          self.busy = false
          return home.say("A new song could not be made: \(error.localizedDescription)")
        }
      }
      self.land(s, over: loops, putAway: true) { [weak self] ok in
        guard !ok, let self = self else { return }
        if fresh { try? self.shelf.remove(s.id) }
        self.look()
        home.say("“\(s.name)” could not be opened. Your song is as it was.")
      }
    }
  }

  /// The open song onto the shelf, with every loop: those that went. nil: it could not all be kept, a person was told, and
  /// it stays open.
  private func putAway(as id: UUID, _ name: String, _ done: @escaping (Data?) -> Void) {
    home?.keepLoops { [weak self] loops in
      guard let self = self, let home = self.home else { return done(nil) }
      guard let loops = loops, let body = home.songNow else {
        home.say("Your loops are not all saved yet, so this song stays open. Try again in a moment.")
        return done(nil)
      }
      do {
        try self.shelf.write(SavedSong(id: id, name: name, body: body, loops: loops))
        done(loops)
      } catch {
        home.say("This song could not be put away, so it stays open: \(error.localizedDescription)")
        done(nil)
      }
    }
  }

  /// A song that is on the shelf takes the open one's place. `putAway`: that one went onto the shelf a moment ago, and what was
  /// turned since then is its too. (Not after a launch: its settings may be half the other's by then.)
  private func land(_ s: SavedSong, over old: Data?, putAway: Bool = false, _ done: @escaping (Bool) -> Void) {
    guard let home = home else { return done(false) }
    store.set(id.uuidString, forKey: SongKeeper.beforeKey)
    store.set(s.id.uuidString, forKey: SongKeeper.comingKey)
    home.wear(loops: s.loops, old: old, { [weak self] in
      if putAway, let self = self, let loops = old, let now = self.home?.songNow { try? self.shelf.write(SavedSong(id: self.id, name: self.name, body: now, loops: loops)) }
      return s.body
    }) { [weak self] ok in
      guard let self = self else { return done(false) }
      self.busy = false
      guard ok else {
        self.store.removeObject(forKey: SongKeeper.comingKey)
        return done(false)
      }
      self.id = s.id
      self.name = s.name
      self.note()
      self.look()
      self.arrived(s.id)
      done(true)
    }
  }

  /// The note goes once the loops' file has the song that came (another look every half second: the device may be full). If
  /// the next one is on its way by then, the note is that one's.
  private func arrived(_ came: UUID) {
    DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) { [weak self] in
      guard let self = self, let home = self.home, self.store.string(forKey: SongKeeper.comingKey) == came.uuidString else { return }
      if home.loopsKept == nil { self.arrived(came) } else { self.store.removeObject(forKey: SongKeeper.comingKey) }
    }
  }

  /// Nobody knows whose the loops in the app are: they become a song of their own, so that they take no other's place.
  private func astray() {
    id = UUID()
    look()
    name = SongShelf.newName(beside: others.map { $0.name })
    note()
    store.removeObject(forKey: SongKeeper.comingKey)
    home?.say("Your songs are safe. What was open is now “\(name)”.")
  }
}
