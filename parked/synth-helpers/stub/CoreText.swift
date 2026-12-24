import Foundation
public typealias CFURL = URL
public enum CTFontManagerScope { case process }
@discardableResult public func CTFontManagerRegisterFontsForURL(_ u: CFURL, _ s: CTFontManagerScope, _ e: UnsafeMutablePointer<Int>?) -> Bool { true }
