// FO48U Flasher: a window over the engine in tools/fo48u_write.c, which does all checking and writing.
// This build runs only the simulated engine. Build: app/build.sh   Self-test: app/build.sh test
import AppKit
import CryptoKit
import SwiftUI

struct Fix { static let banks = ["32", "33"]
    static let backupSHA = "4ce2149c86412a93234e40c600030d7ade99e5dd51d7c825ae95431fe84ac0cd"
    static let patchSHA = "73e675a8bea0f30ae25daa932c6cfb16d0457b8766d459ba27d49e3c5c092a19" }

@MainActor @Observable final class Flasher {
    enum Job: String { case check = "Check", install = "Install fixes", restore = "Restore original" }
    enum Outcome { case idle, good(String), stopped(String), broken }

    let backup: URL, patch: URL, engine: URL, simFlash: URL
    private(set) var filesOK = false
    private(set) var running: Job?
    private(set) var progress = 0.0
    private(set) var step = ""
    private(set) var log = ""
    private(set) var outcome = Outcome.idle
    var simulateLostLink = false
    private let store: UserDefaults

    init(firmware: URL, engine: URL, support: URL, store: UserDefaults) {
        backup = firmware.appending(path: "FO48U_full_backup_2026-12-28.bin")
        patch = firmware.appending(path: "patched/F06_nodim_noclean_v3.bin")
        self.engine = engine; self.store = store
        simFlash = support.appending(path: "simulated-flash.bin")
        try? FileManager.default.createDirectory(at: support, withIntermediateDirectories: true)
        filesOK = Self.sha(backup) == Fix.backupSHA && Self.sha(patch) == Fix.patchSHA
        if unfinished != nil { outcome = .broken }
    }

    /// The job a failed write belongs to. Kept on disk, so reopening the app still offers Recover.
    var unfinished: Job? { store.string(forKey: "unfinished").flatMap(Job.init) }
    var canStart: Bool { filesOK && running == nil }

    static func sha(_ url: URL) -> String? {
        (try? Data(contentsOf: url)).map { SHA256.hash(data: $0).map { String(format: "%02x", $0) }.joined() }
    }

    func start(_ job: Job, recovering: Bool = false) async {
        guard canStart, recovering || unfinished == nil else { return }
        running = job; progress = 0; log = ""; outcome = .idle
        defer { running = nil; step = "" }
        // Restoring overwrites a bank that no longer matches the backup, which the engine only does in recover mode.
        let mode = job == .check ? "check" : job == .restore || recovering ? "recover" : "write"
        if job != .check { store.set(job.rawValue, forKey: "unfinished") } // set first: a crash here must not lose it
        for (i, bank) in Fix.banks.enumerated() {
            step = "\(job == .check ? "Checking" : "Writing") part \(i + 1) of \(Fix.banks.count)"
            let code = await run([mode, backup.path, bank, (job == .restore ? backup : patch).path], part: i)
            if code == 0 { continue }
            if code == 1 && !recovering && job != .restore {
                store.removeObject(forKey: "unfinished")
                outcome = .stopped(i == 0 || job == .check ? "Stopped safely. Nothing was changed." : "Stopped safely after part 1. Each part works on its own.")
            } else { outcome = .broken }
            return
        }
        store.removeObject(forKey: "unfinished"); progress = 1
        outcome = .good(job == .check ? "Everything checks out. Nothing was changed." : job == .install ? "Fixes installed. Every byte was read back." : "Original firmware restored. Every byte was read back.")
    }

    func recover() async { if let job = unfinished { await start(job, recovering: true) } }

    func resetSimulation() {
        guard running == nil else { return }
        try? FileManager.default.removeItem(at: simFlash)
        store.removeObject(forKey: "unfinished"); outcome = .idle; log = ""; progress = 0
    }

    private func run(_ args: [String], part: Int) async -> Int32 {
        let p = Process(), pipe = Pipe()
        p.executableURL = engine; p.arguments = args; p.standardOutput = pipe; p.standardError = pipe
        p.environment = ["FO48U_SIM_FLASH": simFlash.path, "FO48U_SIM_FAULT": simulateLostLink ? "dead" : ""]
        do { try p.run() } catch { log += "The engine did not start: \(error.localizedDescription)\n"; return 1 }
        do {
            for try await line in pipe.fileHandleForReading.bytes.lines {
                if line.hasPrefix("PROGRESS "), let n = Double(line.dropFirst(9)) { progress = (Double(part) + n / 100) / Double(Fix.banks.count) }
                else { log += line + "\n" }
            }
        } catch { log += "Lost the engine's messages: \(error.localizedDescription)\n" }
        return await Task.detached { p.waitUntilExit(); return p.terminationReason == .exit ? p.terminationStatus : 4 }.value
    }
}

struct FlasherView: View {
    @Bindable var model: Flasher
    @State private var asking: Flasher.Job?

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            HStack {
                VStack(alignment: .leading, spacing: 4) {
                    Text("AORUS FO48U").font(.title2.bold())
                    Text("Turns off auto-dimming and forced panel cleans").foregroundStyle(.secondary)
                }
                Spacer()
                Label("Simulation", systemImage: "testtube.2").font(.callout.bold())
                    .padding(.horizontal, 12).padding(.vertical, 4).background(.orange.opacity(0.2), in: .capsule)
            }
            Text("This version can't touch a real monitor. Everything runs on a pretend one.").font(.callout)
            Label(model.filesOK ? "Backup and fix files are genuine" : "Backup or fix file is missing or altered",
                  systemImage: model.filesOK ? "checkmark.circle.fill" : "xmark.octagon.fill")
                .foregroundStyle(model.filesOK ? .green : .red)
            status.frame(maxWidth: .infinity, minHeight: 56, alignment: .leading)
                .padding(12).background(.quaternary.opacity(0.5), in: .rect(cornerRadius: 8))
            HStack {
                Button("Check") { Task { await model.start(.check) } }
                Button("Install Fixes…") { asking = .install }.buttonStyle(.borderedProminent)
                Button("Restore Original…") { asking = .restore }
                Spacer()
            }.disabled(!model.canStart || model.unfinished != nil)
            ScrollView {
                Text(model.log.isEmpty ? "Details appear here." : model.log).font(.caption.monospaced())
                    .foregroundStyle(.secondary).textSelection(.enabled).frame(maxWidth: .infinity, alignment: .leading)
            }.defaultScrollAnchor(.bottom).frame(minHeight: 120)
            HStack {
                Toggle("Pretend the cable fails part-way", isOn: $model.simulateLostLink)
                Spacer()
                Button("Reset Simulation") { model.resetSimulation() }
            }.font(.callout).disabled(model.running != nil)
        }
        .padding(20).frame(minWidth: 520, minHeight: 480)
        .confirmationDialog(asking == .restore ? "Put the original firmware back?" : "Install both fixes?",
                            isPresented: Binding(get: { asking != nil }, set: { if !$0 { asking = nil } }), presenting: asking) { job in
            Button(job == .restore ? "Restore Original" : "Install Fixes") { Task { await model.start(job) } }
        } message: { _ in Text("Simulation only. Your monitor is not involved.") }
    }

    @ViewBuilder private var status: some View {
        if model.running != nil {
            VStack(alignment: .leading, spacing: 8) {
                ProgressView(value: model.progress) { Text(model.step).font(.headline) }
                Text("Don't unplug or switch off the monitor.").font(.callout)
            }
        } else {
            switch model.outcome {
            case .idle: Text("Ready. Start with Check: it changes nothing.")
            case .good(let text): Label(text, systemImage: "checkmark.circle.fill").foregroundStyle(.green)
            case .stopped(let text): Label(text, systemImage: "hand.raised.fill").foregroundStyle(.orange)
            case .broken:
                HStack {
                    VStack(alignment: .leading, spacing: 4) {
                        Label("The write didn't finish", systemImage: "exclamationmark.triangle.fill").font(.headline).foregroundStyle(.red)
                        Text("Leave the monitor plugged in and switched on, then press Recover.").font(.callout)
                    }
                    Spacer()
                    Button("Recover") { Task { await model.recover() } }.buttonStyle(.borderedProminent).disabled(!model.canStart)
                }
            }
        }
    }
}

@MainActor final class AppDelegate: NSObject, NSApplicationDelegate {
    static var model: Flasher!
    func applicationShouldTerminateAfterLastWindowClosed(_ app: NSApplication) -> Bool { true }
    func applicationShouldTerminate(_ app: NSApplication) -> NSApplication.TerminateReply {
        guard Self.model.running != nil else { return .terminateNow }
        let a = NSAlert(); a.messageText = "A write is still running"; a.informativeText = "Wait for it to finish before quitting."
        a.runModal(); return .terminateCancel
    }
}

/// Drives the real model and engine through every path and saves a picture of each state.
@MainActor func selfTest(_ dir: URL, firmware: URL, engine: URL) async -> Bool {
    let name = "fo48u-selftest", store = UserDefaults(suiteName: name)!
    store.removePersistentDomain(forName: name)
    func make() -> Flasher { Flasher(firmware: firmware, engine: engine, support: dir, store: store) }
    let m = make(); m.resetSimulation()
    let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 560, height: 520), styleMask: [.titled], backing: .buffered, defer: false)
    let host = NSHostingView(rootView: FlasherView(model: m)); window.contentView = host
    func shot(_ n: String) async {
        try? await Task.sleep(for: .milliseconds(300)); host.layoutSubtreeIfNeeded()
        guard let rep = host.bitmapImageRepForCachingDisplay(in: host.bounds) else { return }
        host.cacheDisplay(in: host.bounds, to: rep)
        try? rep.representation(using: .png, properties: [:])?.write(to: dir.appending(path: n + ".png"))
    }
    var ok = true
    func expect(_ c: Bool, _ what: String) { print(c ? "ok   " : "FAIL ", what); ok = ok && c }
    func flash() -> Data { (try? Data(contentsOf: m.simFlash)) ?? Data() }
    let original = try! Data(contentsOf: m.backup), patched = try! Data(contentsOf: m.patch)
    var fixed = original; for b in [0x32, 0x33] { fixed.replaceSubrange(b * 65536 ..< (b + 1) * 65536, with: patched[(b - 0x20) * 65536 ..< (b - 0x1F) * 65536]) }
    expect(m.filesOK, "files verified"); await shot("1-ready")
    await m.start(.check); expect(flash() == original, "check changes nothing")
    async let install: Void = m.start(.install)
    try? await Task.sleep(for: .seconds(2)); expect(m.running == .install, "running state shown"); await shot("2-running")
    await install; expect(flash() == fixed && m.unfinished == nil, "install writes exactly the two banks"); await shot("3-installed")
    await m.start(.restore); expect(flash() == original, "restore puts every byte back")
    m.simulateLostLink = true; await m.start(.install)
    expect(m.unfinished == .install && flash() != original, "lost cable leaves an unfinished write"); await shot("4-broken")
    await m.start(.install); await m.start(.check); expect(m.unfinished == .install, "only Recover is allowed after a failed write")
    let reopened = make(); expect(reopened.unfinished == .install, "reopening the app still offers Recover")
    await reopened.recover(); expect(flash() == fixed && reopened.unfinished == nil, "recover finishes the job")
    store.removePersistentDomain(forName: name)
    return ok
}

@main struct FO48UFlasherApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var delegate
    @State private var model: Flasher

    init() {
        let info = Bundle.main.infoDictionary ?? [:]
        let firmware = URL(filePath: info["FO48UFirmware"] as? String ?? "/nonexistent")
        let engine = Bundle.main.bundleURL.appending(path: "Contents/MacOS/fo48u_engine_sim")
        let args = CommandLine.arguments
        if args.count == 3, args[1] == "--selftest" {
            NSApplication.shared.setActivationPolicy(.accessory)
            Task { exit(await selfTest(URL(filePath: args[2]), firmware: firmware, engine: engine) ? 0 : 1) }
        }
        let m = Flasher(firmware: firmware, engine: engine, support: URL.applicationSupportDirectory.appending(path: "FO48UFlasher"), store: .standard)
        AppDelegate.model = m; _model = State(initialValue: m)
    }
    var body: some Scene { Window("FO48U Flasher", id: "main") { FlasherView(model: model) }.windowResizability(.contentMinSize) }
}
