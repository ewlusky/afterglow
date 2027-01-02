@_exported import Foundation
@_exported import QuartzCore
open class NSObj: NSObject {}
public struct UIEdgeInsets { public var top: CGFloat = 0, left: CGFloat = 0, bottom: CGFloat = 0, right: CGFloat = 0; public static let zero = UIEdgeInsets() }
public class UIColor: NSObject { public init(red: CGFloat, green: CGFloat, blue: CGFloat, alpha: CGFloat) {}; public static let clear = UIColor(red: 0, green: 0, blue: 0, alpha: 0) }
public class UIFont: NSObject { public var fontName = ""
  public struct Weight { public static let medium = Weight(), semibold = Weight(), bold = Weight() }
  public init?(name: String, size: CGFloat) {}
  init(_ x: Int) {}
  public class func systemFont(ofSize: CGFloat, weight: Weight) -> UIFont { UIFont(0) }
}
@MainActor public class UILayoutGuide: NSObject { public var layoutFrame = CGRect.zero }
public class UIWindowScene: UIScene {}
@MainActor open class UIScene: NSObject {}
open class UIViewController: UIResponder { public override init() {} ; open var view: UIView!; open var presentedViewController: UIViewController? { nil }; open func present(_ v: UIViewController, animated: Bool, completion: (() -> Void)? = nil) {}; open func dismiss(animated: Bool, completion: (() -> Void)? = nil) {} }
public enum UIUserInterfaceStyle { case dark }
public class UIWindow: UIView { public init(windowScene: UIWindowScene) { super.init(frame: .zero) }; public required init?(coder: NSCoder) { fatalError() }; public var rootViewController: UIViewController?; public var overrideUserInterfaceStyle = UIUserInterfaceStyle.dark }
public class UIGraphicsImageRendererFormat: NSObject { public var scale: CGFloat = 1; public override init() {} }
public class UIGraphicsImageRenderer: NSObject { public init(bounds: CGRect, format: UIGraphicsImageRendererFormat) {}; public func image(_ a: (Int) -> Void) -> UIImage { UIImage(systemName: "", withConfiguration: nil)! } }
extension NSString { public struct Key: Hashable { public static let font = Key() }; public func size(withAttributes: [Key: Any]?) -> CGSize { .zero } }

public class UIEvent: NSObject {}
public class UIPressesEvent: UIEvent {}
@MainActor open class UIPress: NSObject { open var key: UIKey? { nil } }
@MainActor open class UIKey: NSObject { open var keyCode: UIKeyboardHIDUsage { .keyboardA }; open var modifierFlags: UIKeyModifierFlags { [] } }
public enum UIKeyboardHIDUsage: Int { case keyboardA = 4, keyboardD = 7, keyboardQ = 0x14, keyboardLeftGUI = 0xE3, keyboardRightGUI = 0xE7 }
public struct UITraitActiveAppearance {}
public enum UIUserInterfaceActiveAppearance: Int { case unspecified = -1, inactive, active }
public struct UIKeyModifierFlags: OptionSet { public let rawValue: Int; public init(rawValue: Int) { self.rawValue = rawValue }
  public static let command = UIKeyModifierFlags(rawValue: 1), control = UIKeyModifierFlags(rawValue: 2), alternate = UIKeyModifierFlags(rawValue: 4) }
@MainActor public class UITouch: NSObject { public var timestamp: TimeInterval = 0; public func location(in v: UIView?) -> CGPoint { .zero } }
public struct UIAccessibilityTraits: OptionSet { public let rawValue: UInt64; public init(rawValue: UInt64) { self.rawValue = rawValue }
  public static let none = UIAccessibilityTraits([]), button = UIAccessibilityTraits(rawValue: 1), adjustable = UIAccessibilityTraits(rawValue: 2), staticText = UIAccessibilityTraits(rawValue: 4), selected = UIAccessibilityTraits(rawValue: 8), allowsDirectInteraction = UIAccessibilityTraits(rawValue: 16) }
public enum UIAccessibilityScrollDirection: Int { case right = 1, left, up, down, next, previous }
@MainActor open class UIResponder: NSObject {
  open var next: UIResponder? { nil }
  open var isFirstResponder: Bool { false }
  open var canBecomeFirstResponder: Bool { false }
  open var inputView: UIView? { nil }
  open var textInputContextIdentifier: String? { nil }
  @discardableResult open func becomeFirstResponder() -> Bool { true }
  @discardableResult open func resignFirstResponder() -> Bool { true }
  open func pressesBegan(_ presses: Set<UIPress>, with event: UIPressesEvent?) {}
  open func pressesEnded(_ presses: Set<UIPress>, with event: UIPressesEvent?) {}
  open func pressesCancelled(_ presses: Set<UIPress>, with event: UIPressesEvent?) {}
  open func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {}
  open func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {}
  open func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {}
  open func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {}
  open var isAccessibilityElement: Bool { get { false } set {} }
  open var accessibilityElements: [Any]? { get { nil } set {} }
  open func accessibilityScroll(_ d: UIAccessibilityScrollDirection) -> Bool { false }
  open func accessibilityPerformEscape() -> Bool { false }
  open var accessibilityLabel: String? { get { nil } set {} }
  open var accessibilityHint: String? { get { nil } set {} }
  open var accessibilityValue: String? { get { nil } set {} }
  open var accessibilityTraits: UIAccessibilityTraits { get { .none } set {} }
  open func accessibilityActivate() -> Bool { false }
  open func accessibilityIncrement() {}
  open func accessibilityDecrement() {}
}
public class UITraitCollection: NSObject { public var activeAppearance: UIUserInterfaceActiveAppearance { .active } }
public protocol UITraitish: UIView {}
extension UIView: UITraitish {}
extension UITraitish { @discardableResult public func registerForTraitChanges(_ t: [Any.Type], handler: @escaping (Self, UITraitCollection) -> Void) -> Int { 0 } }
open class UIView: UIResponder {
  public var traitCollection: UITraitCollection { UITraitCollection() }
  public init(frame: CGRect) {}
  public required init?(coder: NSCoder) {}
  public override convenience init() { self.init(frame: .zero) }
  open var frame = CGRect.zero; open var bounds = CGRect.zero
  open var backgroundColor: UIColor?; open var isMultipleTouchEnabled = false; open var isUserInteractionEnabled = true
  open var isExclusiveTouch = false; open func willMove(toWindow window: UIWindow?) {}
  open var layoutMargins = UIEdgeInsets(); open var safeAreaInsets: UIEdgeInsets { UIEdgeInsets() }
  open var isHidden = false; open var alpha: CGFloat = 1; open var clipsToBounds = false; open var isOpaque = false
  open var window: UIWindow? { nil }
  open var layer: CALayer { CALayer() }
  open func addSubview(_ v: UIView) {}
  open func removeFromSuperview() {}
  open func layoutSubviews() {}
  open func layoutIfNeeded() {}
  open func setNeedsLayout() {}
  open func safeAreaInsetsDidChange() {}
  open func didMoveToWindow() {}
  open var tintColor: UIColor! = nil; open var subviews: [UIView] { [] }; open func drawHierarchy(in: CGRect, afterScreenUpdates: Bool) -> Bool { true }
  public enum ContentMode { case center }
  open var contentMode = ContentMode.center
  public struct LayoutRegion { public enum AdaptivityAxis { case vertical, horizontal }; public static func margins(cornerAdaptation: AdaptivityAxis? = nil) -> LayoutRegion { LayoutRegion() } }
  public func layoutGuide(for r: LayoutRegion) -> UILayoutGuide { UILayoutGuide() }
}
public enum NSTextAlignment { case left, center, right }
open class UILabel: UIView { public var font: UIFont!; public var textColor: UIColor!; public var textAlignment = NSTextAlignment.left; public var numberOfLines = 1; public var adjustsFontSizeToFitWidth = false; public var minimumScaleFactor: CGFloat = 0; public var text: String? }
public class UIImage: NSObject { public enum SymbolWeight { case semibold }; public class Configuration: NSObject {}
  public class SymbolConfiguration: Configuration { public init(pointSize: CGFloat, weight: SymbolWeight) {} }
  public init?(systemName: String, withConfiguration: Configuration? = nil) {}; public func jpegData(compressionQuality: CGFloat) -> Data? { nil }; public enum RenderingMode { case alwaysTemplate }; public func withRenderingMode(_ m: RenderingMode) -> UIImage { self }; public var size = CGSize.zero }
open class UIImageView: UIView { public var image: UIImage? }
@MainActor public protocol UITextFieldDelegate: AnyObject { func textFieldShouldReturn(_ f: UITextField) -> Bool; func textFieldDidEndEditing(_ f: UITextField) }
public enum UIKeyboardType { case numbersAndPunctuation, `default` }
public enum UITextAutocapitalizationType { case none, words }
@MainActor public class UIAction { public init(handler: @escaping (UIAction) -> Void) {} }
public struct UIControlEvent { public static let editingChanged = UIControlEvent() }
public enum UIReturnKeyType { case done }
public enum UITextAutocorrectionType { case no }
public enum UITextSpellCheckingType { case no }
open class UITextField: UIView { public var autocapitalizationType = UITextAutocapitalizationType.none; public func addAction(_ a: UIAction, for e: UIControlEvent) {}; public func sendActions(for e: UIControlEvent) {}; public var font: UIFont?; public var textColor: UIColor?; public var text: String?; public var keyboardType = UIKeyboardType.numbersAndPunctuation; public var returnKeyType = UIReturnKeyType.done; public var autocorrectionType = UITextAutocorrectionType.no; public var spellCheckingType = UITextSpellCheckingType.no; public weak var delegate: UITextFieldDelegate?; public func selectAll(_ s: Any?) {} }
open class UIAccessibilityElement: UIResponder { public init(accessibilityContainer: Any) {}; public var accessibilityFrameInContainerSpace = CGRect.zero }
@MainActor public enum UIAccessibility {
  public static var isReduceMotionEnabled: Bool { false }; public static var isVoiceOverRunning: Bool { false }
  public static let reduceMotionStatusDidChangeNotification = Notification.Name("a")
  public enum Notification_ { case layoutChanged, announcement, pageScrolled }
  public static func post(notification: Notification_, argument: Any?) {}
}
@MainActor public class UIApplication: NSObject { public static let shared = UIApplication(); public var connectedScenes: Set<UIScene> = [];  public static let didEnterBackgroundNotification = Notification.Name("b"), willEnterForegroundNotification = Notification.Name("c"), willResignActiveNotification = Notification.Name("d") }
extension Notification.Name { public static let NSExtensionHostDidEnterBackground = Notification.Name("d"), NSExtensionHostWillEnterForeground = Notification.Name("e") }

import UniformTypeIdentifiers
@MainActor public protocol UIDocumentPickerDelegate: NSObjectProtocol { func documentPicker(_ controller: UIDocumentPickerViewController, didPickDocumentsAt urls: [URL]) }
public class UIDocumentPickerViewController: UIViewController { public init(forOpeningContentTypes: [UTType], asCopy: Bool) { super.init() }; public weak var delegate: UIDocumentPickerDelegate? }
@MainActor public protocol UIInteraction: NSObjectProtocol {}
public class UIDragItem: NSObject { public let itemProvider = NSItemProvider() }
@MainActor public protocol UIDropSession: NSObjectProtocol { var items: [UIDragItem] { get }; func location(in v: UIView) -> CGPoint }
public enum UIDropOperation: UInt { case cancel, forbidden, copy, move }
@MainActor public class UIDropProposal: NSObject { public init(operation: UIDropOperation) {} }
@MainActor public class UIDropInteraction: NSObject, UIInteraction { public init(delegate: UIDropInteractionDelegate) {} }
@MainActor public protocol UIDropInteractionDelegate: NSObjectProtocol {
  func dropInteraction(_ interaction: UIDropInteraction, canHandle session: UIDropSession) -> Bool
  func dropInteraction(_ interaction: UIDropInteraction, sessionDidUpdate session: UIDropSession) -> UIDropProposal
  func dropInteraction(_ interaction: UIDropInteraction, sessionDidExit session: UIDropSession)
  func dropInteraction(_ interaction: UIDropInteraction, sessionDidEnd session: UIDropSession)
  func dropInteraction(_ interaction: UIDropInteraction, performDrop session: UIDropSession)
}
extension UIView { public func addInteraction(_ i: UIInteraction) {} }
public class NSItemProvider: NSObject { public var registeredTypeIdentifiers: [String] { [] }; public var suggestedName: String?
  @discardableResult public func loadFileRepresentation(forTypeIdentifier: String, completionHandler: @escaping @Sendable (URL?, Error?) -> Void) -> Progress { Progress(totalUnitCount: 1) } }

public final class NSMapTable<KeyType: AnyObject, ObjectType: AnyObject>: NSObject {
  public class func weakToStrongObjects() -> NSMapTable<KeyType, ObjectType> { NSMapTable() }
  public func object(forKey: KeyType?) -> ObjectType? { nil }
  public func setObject(_ o: ObjectType?, forKey: KeyType?) {}
}
