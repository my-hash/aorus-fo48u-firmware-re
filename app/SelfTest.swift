// Drives the real model and views against the simulated monitor, through every path. Only in test builds.
#if SELFTEST
import AppKit
import SwiftUI

/// Arguments: FIRMWARE.zip UNIT.bin PICTURES. UNIT.bin is any 64 KB; it stands in for a monitor's own section.
@MainActor func selfTest(engine: URL, patches: String) async -> Bool {
    let a = CommandLine.arguments, fm = FileManager.default; guard a.count >= 4 else { print("usage: FIRMWARE.zip UNIT.bin PICTURES"); return false }
    let zip = URL(filePath: a[1]), unit = try! Data(contentsOf: URL(filePath: a[2])), out = URL(filePath: a[3])
    let name = "fo48u-selftest", store = UserDefaults(suiteName: name)!, root = out.appending(path: "work"), flash = root.appending(path: "flash.bin")
    try? fm.removeItem(at: root); try! fm.createDirectory(at: root, withIntermediateDirectories: true)
    store.removePersistentDomain(forName: name); setenv("FO48U_SIM_FLASH", flash.path, 1); setenv("FO48U_SIM_US", "0", 1)
    var ok = true
    func expect(_ c: Bool, _ what: String) { print(c ? "ok   " : "FAIL ", what); ok = ok && c }
    func fault(_ s: String) { setenv("FO48U_SIM_FAULT", s, 1) }
    func monitor() -> Data { try! Data(contentsOf: flash) }
    func good(_ m: Model) -> Bool { if case .good = m.notice { true } else { false } }
    func bad(_ m: Model) -> Bool { if case .bad = m.notice { true } else { false } }

    let edits = try! Firmware.edits(patches)
    guard case .stock(let stock) = try? Firmware.open(zip) else { print("FAIL  Gigabyte's download did not open"); return false }
    var original = try! Firmware.base(stock: stock, unit: unit); original.replaceSubrange(0 ..< 4, with: Data([2, 0x4D, 0x2E, 2])) // something in the lower half
    let patched = Firmware.swap(original, edits, undo: false)
    expect(Firmware.sha(stock) == Firmware.stockSHA, "the download unpacks to the exact F06 firmware")
    for (n, d) in [("empty", Data()), ("junk", Data(repeating: 7, count: 5000)), ("wrong version", Data(repeating: 7, count: Firmware.image)), ("cut short", try! Data(contentsOf: zip).prefix(900_000))] {
        let u = root.appending(path: "x"); try! Data(d).write(to: u); expect((try? Firmware.open(u)) == nil, "refuses a file that is \(n)")
    }
    func make(_ n: String) -> Model { try! Model(engine: engine, patches: patches, folder: root.appending(path: n), store: store, pause: 0) }
    func fresh(_ n: String, _ start: Data) async -> Model { store.removePersistentDomain(forName: name); fault(""); try! start.write(to: flash); let m = make(n); await m.connect(); return m }

    var m = await fresh("a", original)
    let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 620, height: 820), styleMask: [.titled], backing: .buffered, defer: false)
    func shot(_ n: String, dark: Bool = false) async {
        let host = NSHostingView(rootView: MainView(model: m).background(Color(nsColor: .windowBackgroundColor))); window.appearance = NSAppearance(named: dark ? .darkAqua : .aqua); window.contentView = host
        try? await Task.sleep(for: .milliseconds(400)); host.layoutSubtreeIfNeeded()
        guard let rep = host.bitmapImageRepForCachingDisplay(in: host.bounds) else { return }
        host.cacheDisplay(in: host.bounds, to: rep); try? rep.representation(using: .png, properties: [:])?.write(to: out.appending(path: n + ".png"))
    }
    expect(m.link == .ready, "monitor recognised"); await shot("1-start")

    await m.use(file: zip)
    expect(good(m) && m.ready && m.installed == [.screen: .old, .dimming: .old] && monitor() == original, "download route: checked, nothing changed")
    await m.install(); expect(monitor() == original, "nothing installs before the warning is accepted")
    m.accepted = true; await shot("2-ready"); await shot("2-ready-dark", dark: true)
    await m.install(); expect(good(m) && monitor() == patched && m.unfinished == nil, "install writes exactly the two banks"); await shot("3-installed")
    await m.check(); expect(good(m) && m.toRestore.count == 2, "check sees both fixes")
    await m.restore(); expect(good(m) && monitor() == original, "restore puts every byte back")
    m.wanted = [.dimming]; await m.install(); expect(m.installed == [.screen: .old, .dimming: .new], "one fix can be installed alone")
    let again = make("a"); await again.connect(); expect(again.ready, "the saved original survives a restart")
    await again.check(); expect(again.installed == [.screen: .old, .dimming: .new], "and still matches the monitor")

    m = await fresh("b", patched)
    setenv("FO48U_SIM_US", "150", 1)
    let copying = m, copy = Task { await copying.copyFromMonitor() }
    try? await Task.sleep(for: .seconds(1)); expect(m.job == .copy, "copy is running"); await shot("4-copying"); setenv("FO48U_SIM_US", "0", 1)
    await copy.value; expect(good(m) && m.toRestore.count == 2 && monitor() == patched, "copy route: recognises an already patched monitor")
    m.accepted = true; await m.restore(); expect(monitor() == original, "the original is rebuilt from a patched monitor")

    m = await fresh("c", original); fault("dead:1500")
    await m.copyFromMonitor(); expect(bad(m) && m.canResumeCopy && !m.ready && monitor() == original, "a lost cable stops the copy and offers to continue"); await shot("5-copy-stopped")
    fault(""); await m.connect(); await m.copyFromMonitor(resume: true); expect(good(m) && m.ready, "the copy continues and finishes")
    let stopping = m, stopped = Task { await stopping.copyFromMonitor() }; try? await Task.sleep(for: .milliseconds(300)); m.cancelCopy(); await stopped.value
    expect(m.idle && monitor() == original, "Stop ends the copy")

    m = await fresh("d", original); await m.use(file: zip); m.accepted = true
    var seen = Set<String>()
    for n in stride(from: 150, through: 1100, by: 50) { for kind in ["dead", "torn"] {
        try! original.write(to: flash); fault("")
        await m.check(); fault("\(kind):\(n)"); await m.install()
        if m.unfinished != nil {
            seen.insert("unfinished"); if !seen.contains("shot") { seen.insert("shot"); await shot("6-unfinished") }
            await m.install(); await m.restore(); await m.check(); if m.unfinished == nil { expect(false, "only Recover is allowed after a half write") }
            await m.recover(); if m.unfinished == nil, monitor() != patched { let b = monitor(); if Firmware.part(b, 0x320000, 65536) != Firmware.part(patched, 0x320000, 65536) { expect(false, "a dead link never clears the warning (\(kind):\(n))") } }
            fault(""); let r = make("d"); await r.recover(); if r.unfinished != nil { expect(false, "recover after reopening (\(kind):\(n))") }
            m = make("d"); m.accepted = true; await m.connect()
        } else if bad(m) { seen.insert("stopped"); fault(""); await m.connect() }
        fault(""); await m.check(); await m.install()
        if monitor() != patched { expect(false, "finishes after \(kind):\(n)") }
    } }
    expect(seen.isSuperset(of: ["unfinished", "stopped"]), "lost cable at 40 points: always finished afterwards")

    m = await fresh("e", original); await m.use(file: zip); m.accepted = true
    var other = original; other[0x1F0000] ^= 1; try! other.write(to: flash)
    await m.check(); expect(bad(m) && !m.ready && monitor() == other, "refuses a different monitor")
    var odd = original; odd[0x321234] ^= 0xFF; m = await fresh("f", odd); await m.use(file: zip); m.accepted = true; await m.install()
    expect(bad(m) && monitor() == odd, "refuses firmware somebody else changed")
    store.removePersistentDomain(forName: name); try? fm.removeItem(at: root)
    return ok
}
#endif
