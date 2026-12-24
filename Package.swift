// swift-tools-version: 6.0
import PackageDescription

// Only lists the modules in swift/. SwiftPM finds a package by git only at the root of a repository.
// An app builds only the products that it names. A module declares its own dependencies.
let package = Package(
    name: "personal-ai-shared",
    platforms: [.macOS(.v14), .iOS(.v17)],
    products: [
        .library(name: "UpdateCheck", targets: ["UpdateCheck"]),
    ],
    targets: [
        .target(name: "UpdateCheck", path: "swift/update-check/Sources"),
        .testTarget(name: "UpdateCheckTests", dependencies: ["UpdateCheck"], path: "swift/update-check/Tests"),
    ]
)
