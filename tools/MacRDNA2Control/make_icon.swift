// SPDX-License-Identifier: MIT
// Generates a clean macOS squircle AppIcon.iconset PNG set for MAC-RDNA2.app.
import AppKit
import Foundation

guard CommandLine.arguments.count >= 2 else {
    fputs("usage: make_icon <output.iconset>\n", stderr)
    exit(2)
}

let outDir = URL(fileURLWithPath: CommandLine.arguments[1])
try FileManager.default.createDirectory(at: outDir, withIntermediateDirectories: true)

func renderIcon(px: Int) -> Data? {
    let size = CGFloat(px)
    guard let rep = NSBitmapImageRep(
        bitmapDataPlanes: nil,
        pixelsWide: px,
        pixelsHigh: px,
        bitsPerSample: 8,
        samplesPerPixel: 4,
        hasAlpha: true,
        isPlanar: false,
        colorSpaceName: .deviceRGB,
        bytesPerRow: 0,
        bitsPerPixel: 0
    ) else { return nil }

    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)

    let rect = NSRect(x: 0, y: 0, width: size, height: size)
    let inset = size * 0.08
    let card = rect.insetBy(dx: inset, dy: inset)
    let radius = card.width * 0.225

    // Background squircle with dark metallic gradient
    let bgPath = NSBezierPath(roundedRect: card, xRadius: radius, yRadius: radius)
    let bgGrad = NSGradient(colors: [
        NSColor(calibratedRed: 0.16, green: 0.17, blue: 0.21, alpha: 1.0),
        NSColor(calibratedRed: 0.08, green: 0.09, blue: 0.12, alpha: 1.0)
    ])!
    bgGrad.draw(in: bgPath, angle: -90)

    // Subtle crimson-orange diagonal accent glow
    NSGraphicsContext.current?.saveGraphicsState()
    bgPath.addClip()
    let glowRect = NSRect(x: card.minX - card.width * 0.1,
                          y: card.midY - card.height * 0.1,
                          width: card.width * 1.2,
                          height: card.height * 0.8)
    let glow = NSGradient(colors: [
        NSColor(calibratedRed: 0.93, green: 0.22, blue: 0.16, alpha: 0.92),
        NSColor(calibratedRed: 0.96, green: 0.45, blue: 0.12, alpha: 0.0)
    ])!
    glow.draw(in: glowRect, relativeCenterPosition: NSPoint(x: 0, y: 0.45))
    NSGraphicsContext.current?.restoreGraphicsState()

    // Crisp rim highlight
    NSColor(white: 1.0, alpha: 0.18).setStroke()
    bgPath.lineWidth = max(1.0, size * 0.015)
    bgPath.stroke()

    // Chip die emblem
    let chipW = card.width * 0.50
    let chipRect = NSRect(x: card.midX - chipW / 2,
                          y: card.midY - chipW * 0.15,
                          width: chipW,
                          height: chipW * 0.62)
    let chipPath = NSBezierPath(roundedRect: chipRect, xRadius: chipW * 0.14, yRadius: chipW * 0.14)
    let chipGrad = NSGradient(colors: [
        NSColor(calibratedRed: 0.95, green: 0.24, blue: 0.18, alpha: 1.0),
        NSColor(calibratedRed: 0.78, green: 0.11, blue: 0.13, alpha: 1.0)
    ])!
    chipGrad.draw(in: chipPath, angle: -60)

    // Pins top & bottom
    let pinCount = 5
    let pinW = max(1.0, size * 0.028)
    let pinH = max(1.5, size * 0.055)
    NSColor(white: 0.90, alpha: 0.85).setFill()
    for i in 0..<pinCount {
        let t = CGFloat(i + 1) / CGFloat(pinCount + 1)
        let x = chipRect.minX + chipRect.width * t - pinW / 2
        NSRect(x: x, y: chipRect.maxY + size * 0.012, width: pinW, height: pinH).fill()
        NSRect(x: x, y: chipRect.minY - pinH - size * 0.012, width: pinW, height: pinH).fill()
    }

    // "RDNA2" label
    if px >= 32 {
        let font = NSFont.systemFont(ofSize: size * 0.155, weight: .heavy)
        let attrs: [NSAttributedString.Key: Any] = [
            .font: font,
            .foregroundColor: NSColor.white
        ]
        let str = NSString(string: "RDNA2")
        let sz = str.size(withAttributes: attrs)
        str.draw(at: NSPoint(x: card.midX - sz.width / 2, y: card.minY + card.height * 0.11),
                 withAttributes: attrs)
    }

    NSGraphicsContext.restoreGraphicsState()
    return rep.representation(using: .png, properties: [:])
}

let specs: [(String, Int)] = [
    ("icon_16x16.png", 16),
    ("icon_16x16@2x.png", 32),
    ("icon_32x32.png", 32),
    ("icon_32x32@2x.png", 64),
    ("icon_128x128.png", 128),
    ("icon_128x128@2x.png", 256),
    ("icon_256x256.png", 256),
    ("icon_256x256@2x.png", 512),
    ("icon_512x512.png", 512),
    ("icon_512x512@2x.png", 1024)
]

for (name, px) in specs {
    if let data = renderIcon(px: px) {
        try data.write(to: outDir.appendingPathComponent(name))
    }
}
