#!/usr/bin/swift

import AppKit
import Foundation

guard CommandLine.arguments.count == 2 else {
    fputs("Usage: generate-app-icon.swift output.png\n", stderr)
    exit(2)
}

let size = 1024
guard let bitmap = NSBitmapImageRep(
    bitmapDataPlanes: nil,
    pixelsWide: size,
    pixelsHigh: size,
    bitsPerSample: 8,
    samplesPerPixel: 4,
    hasAlpha: true,
    isPlanar: false,
    colorSpaceName: .deviceRGB,
    bytesPerRow: 0,
    bitsPerPixel: 0
) else {
    fputs("Could not allocate the icon bitmap.\n", stderr)
    exit(1)
}

NSGraphicsContext.saveGraphicsState()
NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: bitmap)
defer { NSGraphicsContext.restoreGraphicsState() }

let canvas = NSRect(x: 0, y: 0, width: size, height: size)
NSColor.clear.setFill()
canvas.fill()

let backgroundRect = canvas.insetBy(dx: 72, dy: 72)
let background = NSBezierPath(roundedRect: backgroundRect, xRadius: 205, yRadius: 205)
let gradient = NSGradient(colors: [
    NSColor(calibratedRed: 0.08, green: 0.55, blue: 0.98, alpha: 1),
    NSColor(calibratedRed: 0.27, green: 0.15, blue: 0.72, alpha: 1)
])!
gradient.draw(in: background, angle: -45)

NSColor.white.withAlphaComponent(0.18).setStroke()
background.lineWidth = 12
background.stroke()

let tileSize: CGFloat = 238
let gap: CGFloat = 54
let originX = (CGFloat(size) - (tileSize * 2 + gap)) / 2
let originY = originX
let tileColors = [
    NSColor(calibratedRed: 0.20, green: 0.86, blue: 0.96, alpha: 1),
    NSColor(calibratedRed: 0.99, green: 0.44, blue: 0.48, alpha: 1),
    NSColor(calibratedRed: 0.98, green: 0.73, blue: 0.25, alpha: 1),
    NSColor(calibratedRed: 0.49, green: 0.93, blue: 0.62, alpha: 1)
]

for row in 0..<2 {
    for column in 0..<2 {
        let index = row * 2 + column
        let rect = NSRect(
            x: originX + CGFloat(column) * (tileSize + gap),
            y: originY + CGFloat(1 - row) * (tileSize + gap),
            width: tileSize,
            height: tileSize
        )
        let shadow = NSShadow()
        shadow.shadowColor = NSColor.black.withAlphaComponent(0.28)
        shadow.shadowBlurRadius = 28
        shadow.shadowOffset = NSSize(width: 0, height: -12)
        shadow.set()
        tileColors[index].setFill()
        NSBezierPath(roundedRect: rect, xRadius: 50, yRadius: 50).fill()
    }
}

guard let png = bitmap.representation(using: .png, properties: [:]) else {
    fputs("Could not encode the app icon.\n", stderr)
    exit(1)
}

do {
    try png.write(to: URL(fileURLWithPath: CommandLine.arguments[1]))
} catch {
    fputs("Could not write the app icon: \(error)\n", stderr)
    exit(1)
}
