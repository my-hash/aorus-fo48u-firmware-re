// Draws the app icon. Run: swift tools/make_icon.swift app/AppIcon.iconset
import AppKit
let dir = CommandLine.arguments[1]; try! FileManager.default.createDirectory(atPath: dir, withIntermediateDirectories: true)
for (pt, scale) in [16, 32, 128, 256, 512].flatMap({ [($0, 1), ($0, 2)] }) {
    let px = pt * scale, s = CGFloat(px)
    let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: px, pixelsHigh: px, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
    let box = NSRect(x: s * 0.1, y: s * 0.1, width: s * 0.8, height: s * 0.8)
    NSGradient(starting: NSColor(red: 0.16, green: 0.2, blue: 0.32, alpha: 1), ending: NSColor(red: 0.05, green: 0.06, blue: 0.12, alpha: 1))!.draw(in: NSBezierPath(roundedRect: box, xRadius: s * 0.18, yRadius: s * 0.18), angle: -90)
    NSColor.white.setFill()
    NSBezierPath(roundedRect: NSRect(x: s * 0.2, y: s * 0.38, width: s * 0.6, height: s * 0.36), xRadius: s * 0.03, yRadius: s * 0.03).fill()
    NSBezierPath(rect: NSRect(x: s * 0.47, y: s * 0.29, width: s * 0.06, height: s * 0.1)).fill()
    NSBezierPath(roundedRect: NSRect(x: s * 0.36, y: s * 0.26, width: s * 0.28, height: s * 0.04), xRadius: s * 0.02, yRadius: s * 0.02).fill()
    NSGradient(starting: .systemOrange, ending: .systemYellow)!.draw(in: NSBezierPath(roundedRect: NSRect(x: s * 0.225, y: s * 0.405, width: s * 0.55, height: s * 0.31), xRadius: s * 0.015, yRadius: s * 0.015), angle: 45)
    let sun = NSBezierPath(ovalIn: NSRect(x: s * 0.43, y: s * 0.49, width: s * 0.14, height: s * 0.14)); NSColor.white.setFill(); sun.fill()
    NSGraphicsContext.restoreGraphicsState()
    try! rep.representation(using: .png, properties: [:])!.write(to: URL(filePath: "\(dir)/icon_\(pt)x\(pt)\(scale == 2 ? "@2x" : "").png"))
}
