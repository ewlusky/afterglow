import Foundation
@testable import SynthKit
func save(_ name: String, _ p: FacePerson) { p.look(); p.wait(4); try! p.svg().write(toFile: "/tmp/wt/build/face/svg/w_" + name + ".svg", atomically: true, encoding: .utf8) }
for (w, h, app) in [(500.0, 310.0, true), (400, 300, false), (320, 240, false), (700, 608, true), (1240, 828, true), (1024, 736, true)] {
  let p = FacePerson(FaceScreen(w: w, h: h), sound: 0, finds: app)
  save("\(Int(w))", p)
  p.scene.choose(FaceMover.all[1])
  save("\(Int(w))_press", p)
}
