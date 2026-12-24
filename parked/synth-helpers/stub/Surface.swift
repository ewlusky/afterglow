import MetalKit
class LightSurface: MTKView {
  var list: LightList
  init(room: Int, rate: Int, ground: RGB?) { list = LightList(room: room); super.init(frame: .zero) }
  required init(coder: NSCoder) { fatalError() }
  func compose(now: CFTimeInterval, dt: Double) -> Bool { true }
  func wake() {}
}
