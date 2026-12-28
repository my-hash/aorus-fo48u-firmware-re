// Everything about firmware files: unpacking Gigabyte's download, checking it, and applying the edits.
import CryptoKit
import Foundation

struct AppError: LocalizedError { let errorDescription: String?; init(_ s: String) { errorDescription = s } }

enum Firmware {
    static let bank = 0x10000, image = 31 * bank, flash = 64 * bank, start = 0x20 * bank
    static let unitBank = 0x1F // belongs to one monitor, never written, used to recognise it
    static let stockSHA = "3ac6f4c0fdd70b506f8bcd3497cb8f9d115d425af4cf999a5997b802802bf1fc"
    static let patchedSHA = "b72e8a92bb1024d5e21fd92f54daa2ddd276aea5ba501fa43e6ef89cf5751a14"

    struct Edit: Sendable { let at: Int; let old, new: Data }
    static func edits(_ text: String) throws -> [Edit] { // written by tools/build_patch.py --list
        try text.split(separator: "\n").map { line in
            let f = line.split(separator: " ")
            guard f.count == 3, let at = Int(f[0], radix: 16), let old = hex(f[1]), let new = hex(f[2]), old.count == new.count else { throw AppError("The app's patch list is damaged.") }
            return Edit(at: at, old: old, new: new)
        }
    }
    private static func hex(_ s: Substring) -> Data? {
        let c = Array(s.utf8); var d = Data()
        for i in stride(from: 0, to: c.count - 1, by: 2) { guard let b = UInt8(String(decoding: c[i...i + 1], as: UTF8.self), radix: 16) else { return nil }; d.append(b) }
        return d.count * 2 == c.count ? d : nil
    }
    static func sha(_ d: Data) -> String { SHA256.hash(data: d).map { String(format: "%02x", $0) }.joined() }
    static func part(_ d: Data, _ at: Int, _ n: Int) -> Data { Data(d[d.startIndex + at ..< d.startIndex + at + n]) }

    /// Swaps every edit in one direction. Edits that are already that way stay as they are.
    static func swap(_ full: Data, _ edits: [Edit], undo: Bool) -> Data {
        var out = full
        for e in edits { let (from, to) = undo ? (e.new, e.old) : (e.old, e.new); if part(out, e.at, e.old.count) == from { out.replaceSubrange(e.at ..< e.at + to.count, with: to) } }
        return out
    }
    /// The patched 4 MB image. Refuses unless the result is exactly the firmware that was tested.
    static func patched(_ base: Data, _ edits: [Edit]) throws -> Data {
        guard base.count == flash, sha(part(base, start, image)) == stockSHA else { throw AppError("This isn't the original F06 firmware, so nothing can be patched.") }
        let out = swap(base, edits, undo: false)
        guard sha(part(out, start, image)) == patchedSHA else { throw AppError("The patched firmware didn't come out as expected, so it won't be used.") }
        return out
    }
    /// A full copy from a monitor, with any of our edits taken back out.
    static func original(_ full: Data, _ edits: [Edit]) throws -> Data {
        guard full.count == flash else { throw AppError("A full copy must be 4 MB.") }
        let out = swap(full, edits, undo: true)
        guard sha(part(out, start, image)) == stockSHA else { throw AppError("This monitor's firmware isn't the F06 version this app knows, so it can't be patched.") }
        return out
    }
    /// The 4 MB image the engine needs when only Gigabyte's file and this monitor's own section are known.
    static func base(stock: Data, unit: Data) throws -> Data {
        guard stock.count == image, unit.count == bank else { throw AppError("The monitor's own section wasn't read completely.") }
        var d = Data(repeating: 0xFF, count: flash)
        d.replaceSubrange(unitBank * bank ..< start, with: unit); d.replaceSubrange(start ..< start + image, with: stock)
        return d
    }

    enum Source: Sendable { case stock(Data), full(Data) }
    /// Accepts Gigabyte's .zip, the .exe inside it, F06.bin, or a full copy saved by this app.
    static func open(_ url: URL) throws -> Source {
        let size = try url.resourceValues(forKeys: [.fileSizeKey]).fileSize ?? 0
        guard size > 0, size <= 64 << 20 else { throw AppError("That file isn't the FO48U firmware download.") }
        let d = try Data(contentsOf: url)
        if d.count == flash { return .full(d) }
        return .stock(try stock(d, depth: 0))
    }
    private static func stock(_ d: Data, depth: Int) throws -> Data {
        if d.count == image {
            guard sha(d) == stockSHA else { throw AppError("This is a different firmware version. Only F06 works with this app.") }
            return d
        }
        if d.starts(with: Data("PK".utf8)), depth == 0 { return try stock(extract(d, "*.exe"), depth: 1) }
        // The .exe is a small program with a 7-Zip archive attached. The archive's first bytes also appear inside the program, so try each place.
        let magic = Data([0x37, 0x7A, 0xBC, 0xAF, 0x27, 0x1C]); var from = d.startIndex, tries = 0
        while tries < 16, let r = d.range(of: magic, in: from ..< d.endIndex) {
            if let f = try? extract(Data(d[r.lowerBound...]), "*F06.bin"), f.count == image { return try stock(f, depth: 2) }
            from = r.upperBound; tries += 1
        }
        throw AppError("No F06 firmware was found in that file. Use the FO48U F06 download from Gigabyte.")
    }
    /// macOS's own tar reads zip and 7-Zip. One file comes out through a pipe, so nothing from the archive lands on disk.
    private static func extract(_ d: Data, _ name: String) throws -> Data {
        let tmp = FileManager.default.temporaryDirectory.appending(path: "fo48u-\(UUID().uuidString)")
        try d.write(to: tmp); defer { try? FileManager.default.removeItem(at: tmp) }
        let p = Process(), out = Pipe()
        p.executableURL = URL(filePath: "/usr/bin/tar"); p.arguments = ["-xOf", tmp.path, name]
        p.standardOutput = out; p.standardError = FileHandle.nullDevice
        try p.run()
        var got = Data()
        while let chunk = try out.fileHandleForReading.read(upToCount: 1 << 20), !chunk.isEmpty { got.append(chunk); if got.count > 64 << 20 { p.terminate(); break } }
        p.waitUntilExit()
        guard p.terminationStatus == 0, !got.isEmpty else { throw AppError("That file couldn't be unpacked.") }
        return got
    }
}
