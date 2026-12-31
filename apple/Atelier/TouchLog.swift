// A trial (not for main): what reaches the app of a finger, and how long the main thread stands.
import UIKit

enum TouchLog {
  static let on = ProcessInfo.processInfo.arguments.contains("-touchLog")
  static let calm = ProcessInfo.processInfo.arguments.contains("-calm")
  static let oldTile = ProcessInfo.processInfo.arguments.contains("-oldTile")
  static var watching: [Any] = []
  /// What differs between two values, by the names of their parts.
  static func differ(_ a: Any, _ b: Any, _ name: String = "") -> [String] {
    let x = Mirror(reflecting: a), y = Mirror(reflecting: b)
    if x.children.isEmpty || x.children.count != y.children.count { return String(describing: a) == String(describing: b) ? [] : ["\(name): \(a) to \(b)"] }
    return zip(x.children, y.children).flatMap { differ($0.value, $1.value, name + "." + ($0.label ?? "_")) }
  }
  private static var file: FileHandle?
  private static var last = 0.0
  private static var link: CADisplayLink?
  private static let ticker = Ticker()
  static func say(_ s: String) {
    guard on else { return }
    file?.write(Data(String(format: "%.3f %@\n", CACurrentMediaTime(), s).utf8))
  }
  static func start() {
    guard on, file == nil else { return }
    let path = "/tmp/taps/touches.txt"
    if !FileManager.default.fileExists(atPath: path) { FileManager.default.createFile(atPath: path, contents: nil) }
    file = FileHandle(forWritingAtPath: path)
    file?.seekToEndOfFile()
    say("== launched \(ProcessInfo.processInfo.arguments.dropFirst().joined(separator: " "))")
    if let a = class_getInstanceMethod(UIApplication.self, #selector(UIApplication.sendEvent(_:))),
       let b = class_getInstanceMethod(UIApplication.self, #selector(UIApplication.logged(_:))) { method_exchangeImplementations(a, b) }
    let l = CADisplayLink(target: ticker, selector: #selector(Ticker.tick))
    l.add(to: .main, forMode: .common)
    link = l
  }
  final class Ticker: NSObject {
    @objc func tick() {
      let now = CACurrentMediaTime()
      if TouchLog.last > 0, now - TouchLog.last > 0.06 { TouchLog.say(String(format: "stood %.0f ms", (now - TouchLog.last) * 1000)) }
      TouchLog.last = now
    }
  }
}

extension UIApplication {
  @objc func logged(_ e: UIEvent) {
    if e.type == .touches {
      for t in e.allTouches ?? [] where t.phase != .stationary {
        let p = t.location(in: nil)
        let who = (t.gestureRecognizers ?? []).map { "\(type(of: $0)):\($0.state.rawValue)" }.joined(separator: ",")
        TouchLog.say("touch \(t.phase.rawValue) at \(Int(p.x)),\(Int(p.y)) late \(Int((CACurrentMediaTime() - t.timestamp) * 1000)) ms view \(t.view.map { String(describing: type(of: $0)) } ?? "none") [\(who.prefix(500))]")
      }
    }
    logged(e)
  }
}
