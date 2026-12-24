import Foundation
public struct UTType: Hashable { public static let audio = UTType(), data = UTType(); init() {}; public init?(_ id: String) {}; public init?(filenameExtension: String) {}; public func conforms(to: UTType) -> Bool { false }; public var isDeclared: Bool { true } }
