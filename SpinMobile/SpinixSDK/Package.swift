// swift-tools-version: 5.9

import PackageDescription

// Swift standard library only (no Foundation or Apple frameworks; trigonometry from the
// platform C library), so it builds for iOS, macOS, Linux and Android.
let package = Package(
    name: "SpinixSDK",
    products: [
        .library(name: "SpinixSDK", targets: ["SpinixSDK"]),
    ],
    targets: [
        .target(name: "SpinixSDK"),
        .testTarget(name: "SpinixSDKTests", dependencies: ["SpinixSDK"]),
    ]
)
