@_exported import UIKit
@MainActor public protocol View { associatedtype Body: View; var body: Body { get } }
extension Never: View { public var body: Never { fatalError() } }
public struct Text: View { public init(_ s: String) {}; public var body: Never { fatalError() } }
public struct SafeAreaRegions { public static let keyboard = SafeAreaRegions(), all = SafeAreaRegions() }
extension View { public func ignoresSafeArea(_ r: SafeAreaRegions = .all) -> some View { self }; public func id<H: Hashable>(_ h: H) -> some View { self } }
public struct UIViewRepresentableContext<R> {}
@MainActor public protocol UIViewRepresentable: View { associatedtype UIViewType; associatedtype Coordinator = Void; func makeUIView(context: Context) -> UIViewType; func updateUIView(_ v: UIViewType, context: Context); static func dismantleUIView(_ v: UIViewType, coordinator: Coordinator); typealias Context = UIViewRepresentableContext<Self> }
extension UIViewRepresentable { public var body: Never { fatalError() } }
public enum ColorScheme { case dark }
extension View { public func preferredColorScheme(_ c: ColorScheme?) -> some View { self } }
public class UIHostingController<V: View>: UIViewController { public init(rootView: V) { super.init() } }
