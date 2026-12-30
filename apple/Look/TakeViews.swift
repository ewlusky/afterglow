// The look of both apps – what is heard, as a sound file (Kit/GlowTake.swift): the one that is being made, the one that was
// just finished, and all there are. Each app says where its button stands.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI
import GlowKit

final class Takes: ObservableObject {
  struct Made: Identifiable, Equatable {
    var id: String { file.path }
    let file: URL
    let seconds: Double
    /// It ended by itself: no more could be written.
    var cut = false
  }

  /// What the Files app shows.
  static let folder = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0].appendingPathComponent("Recordings", isDirectory: true)
  /// Where one is until it is finished.
  private static let parts = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("Takes", isDirectory: true)

  /// What is heard goes into a file.
  @Published private(set) var going = false
  /// The one that was just finished, until its sheet was seen.
  @Published var made: Made?
  /// The finished ones, the newest first (`look` reads the folder).
  @Published private(set) var files: [URL] = []

  private let host: GlowHost
  private let say: (String) -> Void

  init(_ host: GlowHost, say: @escaping (String) -> Void) {
    self.host = host
    self.say = say
  }

  /// How long the file is so far.
  var seconds: Double { host.take?.seconds ?? 0 }

  /// Everything that is heard, until `end`: loops, playing and effects. The click is heard as ever, and stays out of it.
  func begin(named name: String) {
    guard !going else { return }
    let file = SongShelf.soundFile(name, Date())
    going = true
    let began = host.record(to: Takes.folder.appendingPathComponent(file), by: Takes.parts.appendingPathComponent(file)) { [weak self] result in
      guard let self = self else { return }
      self.going = false
      switch result {
      case .success(let done):
        self.made = Made(file: done.file, seconds: done.seconds, cut: done.cut)
        self.look()
      case .failure(let error): self.say(error.localizedDescription)
      }
    }
    if !began {
      going = false
      say("There is no sound to record just now.")
    }
  }

  func end() { host.endTake() }

  /// At the start: the app was ended while one was being made.
  func rescue() {
    let n = CutTake.rescue(from: Takes.parts, to: Takes.folder)
    if n > 0 { say(n == 1 ? "A recording that was cut off is saved under Your songs." : "\(n) recordings that were cut off are saved under Your songs.") }
  }

  func look() {
    let all = (try? FileManager.default.contentsOfDirectory(at: Takes.folder, includingPropertiesForKeys: [.contentModificationDateKey])) ?? []
    func made(_ f: URL) -> Date { (try? f.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast }
    files = all.filter { $0.pathExtension == "wav" }.sorted { made($0) > made($1) }
  }

  func remove(_ f: URL) {
    do { try FileManager.default.removeItem(at: f) } catch { say(error.localizedDescription) }
    look()
  }

  static let about = "All you hear, from the first note until you stop: loops, playing and effects, without the click."
  static func name(_ f: URL) -> String { f.deletingPathExtension().lastPathComponent }
  static func time(_ s: Double) -> String { String(format: "%d:%02d", Int(s) / 60, Int(s) % 60) }
  /// "3:12, 55 MB".
  static func size(_ f: URL) -> String {
    let n = (try? f.resourceValues(forKeys: [.fileSizeKey]).fileSize) ?? 0
    return time(Double(n) / (48_000 * 6)) + ", " + ByteCountFormatter.string(fromByteCount: Int64(n), countStyle: .file)
  }
}

/// While the sound goes into a file: how long it is, and the way to end it. It stands where the click's button is, where
/// there is no room for both.
struct TakeButton: View {
  @EnvironmentObject private var takes: Takes

  var body: some View {
    Button { takes.end() } label: {
      TimelineView(.periodic(from: .now, by: 0.5)) { _ in
        HStack(spacing: 6) {
          RoundedRectangle(cornerRadius: 3).fill(Color.red).frame(width: 13, height: 13)
          Text(Takes.time(takes.seconds)).font(.look(15).monospacedDigit()).foregroundColor(Ink.cream.color).fixedSize()
        }
        .padding(.horizontal, 10)
        .frame(height: 44)
        .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Ink.raised.color))
      }
    }
    .buttonStyle(Dims())
    .accessibilityLabel("Stop recording the sound")
  }
}

/// A recording that was just finished.
struct TakenSheet: View {
  @Environment(\.dismiss) private var dismiss
  let made: Takes.Made

  var body: some View {
    VStack(alignment: .leading, spacing: 12) {
      Text("Your recording").font(.look(28, .title)).tracking(-0.4).foregroundColor(Ink.cream.color).accessibilityAddTraits(.isHeader)
      Text("\(Takes.name(made.file)), \(Takes.time(made.seconds))").font(.look(16, .medium)).foregroundColor(Ink.quiet.color)
      ShareLink(item: made.file) { Label("Share or save", systemImage: "square.and.arrow.up") }
        .buttonStyle(Chip(on: true, height: 50, size: 17))
      Button { dismiss() } label: { Text("Done") }.buttonStyle(Chip(height: 50, size: 17))
      Text(made.cut ? "It ended early: this device is full. It stays under Your songs, and in the Files app." : "It stays under Your songs, and in the Files app.").font(.look(14, .medium)).foregroundColor(Ink.dim.color)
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

/// Every recording there is, one beside the other where there is room; nothing when there is none.
struct TakeList: View {
  @EnvironmentObject private var takes: Takes
  @State private var going: URL?

  var body: some View {
    VStack(alignment: .leading, spacing: 8) {
      if !takes.files.isEmpty {
        Text("Recordings").font(.look(17)).foregroundColor(Ink.cream.color).padding(.top, 18).accessibilityAddTraits(.isHeader)
        LazyVGrid(columns: [GridItem(.adaptive(minimum: 300), spacing: 12, alignment: .top)], spacing: 8) {
          ForEach(takes.files, id: \.self) { f in
            ListRow(name: Takes.name(f), about: Takes.size(f)) {
              ShareLink(item: f) { Image(systemName: "square.and.arrow.up").font(.system(size: 17, weight: .semibold)).foregroundColor(Ink.cream.color).frame(width: 44, height: 44) }
                .buttonStyle(Dims())
                .accessibilityLabel("Share \(Takes.name(f))")
            } menu: {
              Button(role: .destructive) { going = f } label: { Label("Delete", systemImage: "trash") }
            }
          }
        }
        Text("They are in the Files app too, in this app’s folder, under Recordings.").font(.look(14, .medium)).foregroundColor(Ink.dim.color)
      }
    }
    .frame(maxWidth: .infinity, alignment: .leading)
    .onAppear { takes.look() }
    .confirmationDialog("Delete this recording?", isPresented: Binding(get: { going != nil }, set: { if !$0 { going = nil } }), titleVisibility: .visible, presenting: going) { f in
      Button("Delete the recording", role: .destructive) { takes.remove(f) }
      Button("Cancel", role: .cancel) {}
    } message: { _ in Text("The file goes for good. Your songs stay.") }
  }
}

/// A song or a recording in a list: its name, what it is, and what else can be done with it.
struct ListRow<More: View, M: View>: View {
  let name: String
  let about: String
  var on = false
  var tap: (() -> Void)?
  @ViewBuilder let more: () -> More
  @ViewBuilder let menu: () -> M

  var body: some View {
    HStack(spacing: 4) {
      if let tap = tap {
        Button(action: tap) { words }.buttonStyle(Dims()).accessibilityHint("Opens it. The song that is open now is kept.")
      } else { words.accessibilityElement(children: .combine) }
      more()
      Menu(content: menu) { Image(systemName: "ellipsis").font(.system(size: 17, weight: .semibold)).foregroundColor(Ink.quiet.color).frame(width: 44, height: 44) }
        .accessibilityLabel("More for \(name)")
    }
    .padding(.leading, 16)
    .padding(.trailing, 6)
    .padding(.vertical, 8)
    .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Ink.raised.color))
  }

  private var words: some View {
    VStack(alignment: .leading, spacing: 3) {
      Text(name).font(.look(17)).foregroundColor(Ink.cream.color).lineLimit(2)
      Text(about).font(.look(14, .medium)).foregroundColor((on ? Ink.sun.main : Ink.quiet).color)
    }
    .multilineTextAlignment(.leading)
    .frame(maxWidth: .infinity, minHeight: 44, alignment: .leading)
  }
}
