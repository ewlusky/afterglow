// What apple/Atelier/WiringPage.swift needs of SwiftUI beyond parked/synth-helpers/stub/SwiftUI.swift: signatures
// only, written down from Apple's documentation, with nothing behind them. check.sh puts the two together.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
public protocol ObservableObject: AnyObject {}
@propertyWrapper public struct EnvironmentObject<T: ObservableObject> { public init() {}; public var wrappedValue: T { fatalError() } }
public struct EmptyView: View { nonisolated public init() {}; public var body: Never { fatalError() } }
public struct TupleView<T>: View { nonisolated public init(_ t: T) {}; public var body: Never { fatalError() } }
@resultBuilder public enum ViewBuilder {
  public static func buildBlock() -> EmptyView { EmptyView() }
  public static func buildBlock<C: View>(_ c: C) -> C { c }
  public static func buildBlock<A: View, B: View>(_ a: A, _ b: B) -> TupleView<(A, B)> { TupleView((a, b)) }
  public static func buildBlock<A: View, B: View, C: View>(_ a: A, _ b: B, _ c: C) -> TupleView<(A, B, C)> { TupleView((a, b, c)) }
}
public struct Alignment { public static let center = Alignment(), bottomTrailing = Alignment() }
public struct ZStack<Content: View>: View { public init(alignment: Alignment = .center, @ViewBuilder content: () -> Content) {}; public var body: Never { fatalError() } }
public protocol TimelineSchedule {}
public struct AnimationTimelineSchedule: TimelineSchedule { public init(minimumInterval: Double? = nil, paused: Bool = false) {} }
extension TimelineSchedule where Self == AnimationTimelineSchedule {
  public static var animation: AnimationTimelineSchedule { AnimationTimelineSchedule() }
  public static func animation(minimumInterval: Double? = nil, paused: Bool = false) -> AnimationTimelineSchedule { AnimationTimelineSchedule() }
}
public struct TimelineViewDefaultContext { public let date: Date }
public struct TimelineView<Schedule: TimelineSchedule, Content: View>: View {
  public typealias Context = TimelineViewDefaultContext
  public init(_ schedule: Schedule, @ViewBuilder content: @escaping (TimelineViewDefaultContext) -> Content) {}
  public var body: Never { fatalError() }
}
public struct Color: View { nonisolated public init(red: Double, green: Double, blue: Double) {}; nonisolated public func opacity(_ o: Double) -> Color { self }; public var body: Never { fatalError() } }
public struct Font { public init() {}
  public struct Weight { public static let medium = Weight(), semibold = Weight(), bold = Weight() }
  public static func system(size: CGFloat, weight: Weight? = nil) -> Font { Font() }
  public struct TextStyle { public static let body = TextStyle() }
  public static func custom(_ name: String, size: CGFloat, relativeTo: TextStyle) -> Font { Font() }
}
extension Text { nonisolated public func font(_ f: Font?) -> Text { self }; nonisolated public func foregroundColor(_ c: Color?) -> Text { self } }
public struct FillStyle { public init(eoFill: Bool = false, antialiased: Bool = true) {} }
public struct StrokeStyle { public init(lineWidth: CGFloat = 1, lineCap: CGLineCap = .butt, lineJoin: CGLineJoin = .miter, miterLimit: CGFloat = 10, dash: [CGFloat] = [CGFloat](), dashPhase: CGFloat = 0) {} }
public enum RoundedCornerStyle { case circular, continuous }
public struct Path {
  public init() {}
  public init(_ rect: CGRect) {}
  public init(roundedRect rect: CGRect, cornerRadius: CGFloat, style: RoundedCornerStyle = .circular) {}
  public init(ellipseIn rect: CGRect) {}
  public mutating func move(to p: CGPoint) {}
  public mutating func addLine(to p: CGPoint) {}
  public mutating func closeSubpath() {}
  public func trimmedPath(from: CGFloat, to: CGFloat) -> Path { self }
}
public struct GraphicsContext {
  public var opacity: Double = 1
  public struct Shading { public static func color(_ c: Color) -> Shading { Shading() } }
  public struct ResolvedText { public func measure(in size: CGSize) -> CGSize { .zero } }
  public struct ClipOptions: OptionSet { public let rawValue: UInt32; public init(rawValue: UInt32) { self.rawValue = rawValue } }
  public func fill(_ path: Path, with shading: Shading, style: FillStyle = FillStyle()) {}
  public func stroke(_ path: Path, with shading: Shading, style: StrokeStyle) {}
  public func stroke(_ path: Path, with shading: Shading, lineWidth: CGFloat = 1) {}
  public mutating func clip(to path: Path, style: FillStyle = FillStyle(), options: ClipOptions = ClipOptions()) {}
  public mutating func translateBy(x: CGFloat, y: CGFloat) {}
  public func resolve(_ text: Text) -> ResolvedText { ResolvedText() }
  public func draw(_ text: ResolvedText, in rect: CGRect) {}
  public func draw(_ text: ResolvedText, at point: CGPoint, anchor: UnitPoint = .center) {}
}
public struct UnitPoint { public static let center = UnitPoint() }
public struct Canvas<Symbols: View>: View { public var body: Never { fatalError() } }
extension Canvas where Symbols == EmptyView {
  public init(opaque: Bool = false, rendersAsynchronously: Bool = false, renderer: @escaping (inout GraphicsContext, CGSize) -> Void) {}
}
public struct Button<Label: View>: View { public init(action: @escaping () -> Void, @ViewBuilder label: () -> Label) {}; public var body: Never { fatalError() } }
public struct ButtonStyleConfiguration { public struct Label: View { public var body: Never { fatalError() } }; public let label: Label; public let isPressed: Bool }
@MainActor public protocol ButtonStyle { associatedtype Body: View; @ViewBuilder func makeBody(configuration: Configuration) -> Body; typealias Configuration = ButtonStyleConfiguration }
extension View {
  public func accessibilityHidden(_ hidden: Bool) -> some View { self }
  public func buttonStyle<S: ButtonStyle>(_ style: S) -> some View { self }
  public func padding(_ length: CGFloat) -> some View { self }
  public func clipped(antialiased: Bool = false) -> some View { self }
  public func onDisappear(perform action: (() -> Void)? = nil) -> some View { self }
}

extension UIViewRepresentable { public static func dismantleUIView(_ v: UIViewType, coordinator: Coordinator) {} }
public enum CGLineCap { case butt, round, square }
public enum CGLineJoin { case miter, round, bevel }
