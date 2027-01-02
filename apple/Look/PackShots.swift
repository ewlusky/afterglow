// Both apps – two small packs of one's own, made here, with a file of covers that has a picture for one of them: for the pictures that are
// taken of the packs' page (App/Shots.swift, Atelier/DeskPose.swift) and for the tests that tap it. Not in a release build.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

#if DEBUG
import UIKit

enum PackShots {
  /// Three zips: made-up sounds, nobody's recordings.
  static func packs() -> [URL] {
    let folder = FileManager.default.temporaryDirectory.appendingPathComponent("packs-" + UUID().uuidString)
    try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
    func say(_ o: [String: Any]) -> Data { (try? JSONSerialization.data(withJSONObject: o.merging(["glowpack": 1]) { a, _ in a })) ?? Data() }
    func pack(_ id: String, _ name: String, _ line: String, _ colours: [String], _ sounds: [(String, String, Double)]) -> URL? {
      var files = [("glowpack.json", say(["id": id, "name": name, "line": line, "kind": "sounds", "colours": colours, "sounds": sounds.map { ["id": id + "/" + $0.0, "name": $0.0, "category": $0.1] }]))]
      for (s, _, pitch) in sounds {
        files.append(("Sounds/\(s)/\(s).sfz", Data("<region> sample=\(s).wav pitch_keycenter=69 lokey=0 hikey=127\n".utf8)))
        files.append(("Sounds/\(s)/\(s).wav", tone(pitch)))
      }
      return zipped(files, folder.appendingPathComponent(name + ".zip"))
    }
    let picture = UIGraphicsImageRenderer(size: CGSize(width: 256, height: 256)).jpegData(withCompressionQuality: 0.8) { c in
      UIColor(red: 0.10, green: 0.08, blue: 0.20, alpha: 1).setFill()
      c.fill(CGRect(x: 0, y: 0, width: 256, height: 256))
      UIColor(red: 1, green: 0.62, blue: 0.40, alpha: 1).setFill()
      c.cgContext.fillEllipse(in: CGRect(x: 68, y: 68, width: 120, height: 120))
    }
    return [pack("first-light", "First Light", "Bells and plucks for a quiet morning", ["#FFB36B", "#7FD6FF"], [("Glass Bell", "Keys", 440), ("Thin Pluck", "Plucks", 880)]),
            pack("low-tide", "Low Tide", "Round basses", ["#3FA7A0", "#F2E8D5"], [("Deep Sine", "Bass", 110)]),
            zipped([("glowpack.json", say(["id": "covers", "kind": "covers", "covers": ["first-light": ["cover": "first-light.jpg"]]])), ("first-light.jpg", picture)], folder.appendingPathComponent("Covers.zip"))].compactMap { $0 }
  }

  /// Half a second of a sine that dies away, as a WAV file (the key it is at: A4 is 440).
  private static func tone(_ pitch: Double) -> Data {
    var d = Data()
    for i in 0..<22_050 {
      let v = Int16(9000 * exp(-Double(i) / 6000) * sin(Double(i) * 2 * .pi * pitch / 44_100))
      d.append(contentsOf: bytes(UInt32(UInt16(bitPattern: v)), 2))
    }
    return joined([Data("RIFF".utf8), bytes(UInt32(36 + d.count), 4), Data("WAVEfmt ".utf8), bytes(16, 4), bytes(1, 2), bytes(1, 2), bytes(44_100, 4), bytes(88_200, 4), bytes(2, 2), bytes(16, 2),
                   Data("data".utf8), bytes(UInt32(d.count), 4), d])
  }

  private static func joined(_ parts: [Data]) -> Data {
    var all = Data()
    for p in parts { all.append(p) }
    return all
  }
  private static func bytes(_ v: UInt32, _ n: Int) -> Data { Data((0..<n).map { UInt8(truncatingIfNeeded: v >> (8 * UInt32($0))) }) }

  /// A zip of files as they are, nothing pressed together.
  private static func zipped(_ files: [(String, Data)], _ to: URL) -> URL? {
    var out = Data(), list = Data()
    for (name, data) in files {
      var crc: UInt32 = 0xFFFF_FFFF
      for b in data {
        crc ^= UInt32(b)
        for _ in 0..<8 { crc = crc & 1 == 1 ? crc >> 1 ^ 0xEDB8_8320 : crc >> 1 }
      }
      let size = UInt32(data.count), n = Data(name.utf8)
      let about = joined([bytes(20, 2), bytes(0, 6), bytes(0x21, 2), bytes(~crc, 4), bytes(size, 4), bytes(size, 4), bytes(UInt32(n.count), 2), bytes(0, 2)])
      list.append(joined([bytes(0x0201_4B50, 4), bytes(20, 2), about, bytes(0, 10), bytes(UInt32(out.count), 4), n]))
      out.append(joined([bytes(0x0403_4B50, 4), about, n, data]))
    }
    let end = joined([bytes(0x0605_4B50, 4), bytes(0, 4), bytes(UInt32(files.count), 2), bytes(UInt32(files.count), 2), bytes(UInt32(list.count), 4), bytes(UInt32(out.count), 4), bytes(0, 2)])
    return (try? joined([out, list, end]).write(to: to)) == nil ? nil : to
  }
}
#endif
