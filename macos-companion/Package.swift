// swift-tools-version: 6.1

import PackageDescription

let package = Package(
    name: "StreamDeckCompanion",
    platforms: [
        .macOS(.v13)
    ],
    products: [
        .executable(
            name: "stream-deck-companion",
            targets: ["StreamDeckCompanion"]
        )
    ],
    targets: [
        .executableTarget(
            name: "StreamDeckCompanion"
        ),
        .testTarget(
            name: "StreamDeckCompanionTests",
            dependencies: ["StreamDeckCompanion"]
        )
    ]
)
