// What the app knows and does. All monitor access goes through the fo48u_engine helper, one job at a time.
import AppKit
import Observation

@MainActor @Observable final class Model {
    enum Link { case absent, connecting, silent, ready }
    enum Installed: String { case old, new, part, other }
    enum Job { case prepare, copy, install, restore, recover }
    enum Notice { case none, good(String), note(String), bad(String) }
    enum Fix: String, CaseIterable, Identifiable { // each one is a single 64 KB bank, so each works alone
        case screen = "32", dimming = "33"
        var id: String { rawValue }
        var title: String { self == .screen ? "No forced panel cleans, and No Signal stays on" : "No auto-dimming" }
        var detail: String {
            self == .screen ? "The monitor stops queuing panel cleans and stops going to sleep when an input has no picture. The screen then stays lit, also when your computer sleeps, until you switch it off."
                : "Clears the three switches believed to dim a still picture. Not yet confirmed by eye on a real monitor."
        }
    }

    private(set) var link = Link.absent
    private(set) var ready = false          // a checked firmware image for this monitor is saved
    private(set) var installed: [Fix: Installed] = [:]
    private(set) var job: Job?
    private(set) var step = ""
    private(set) var log = ""
    private(set) var progress: Double?
    private(set) var notice = Notice.none
    private(set) var canResumeCopy = false
    var wanted: Set<Fix> = [.screen, .dimming]
    var accepted = false

    private let engine: URL, folder: URL, store: UserDefaults, edits: [Firmware.Edit]
    private let pause: Double               // scales every wait; tests use 0
    private var process: Process?
    private var cancelled = false
    private var baseURL: URL { folder.appending(path: "original.bin") }
    private var patchedURL: URL { folder.appending(path: "patched.bin") }
    private var copyURL: URL { folder.appending(path: "copy") }

    init(engine: URL, patches: String, folder: URL, store: UserDefaults, pause: Double = 1) throws {
        self.engine = engine; self.folder = folder; self.store = store; self.pause = pause
        edits = try Firmware.edits(patches)
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        ready = (try? Firmware.patched(Data(contentsOf: baseURL), edits)) == (try? Data(contentsOf: patchedURL)) && FileManager.default.fileExists(atPath: baseURL.path)
    }

    /// The write that may be half done, as "command bank". On disk, so a crash or a power cut can't lose it.
    private(set) var unfinished: String? { get { access(keyPath: \.unfinished); return store.string(forKey: "unfinished") }
        set { withMutation(keyPath: \.unfinished) { store.set(newValue, forKey: "unfinished") } } }
    var idle: Bool { job == nil }
    var canStart: Bool { idle && link == .ready && unfinished == nil }
    var toInstall: [Fix] { Fix.allCases.filter { wanted.contains($0) && (installed[$0] == .old || installed[$0] == .part) } }
    var toRestore: [Fix] { Fix.allCases.filter { installed[$0] == .new } }

    // MARK: Connection

    /// Looks for the USB device without sending it anything; asks it one question when it first appears.
    func watch() async {
        while !Task.isCancelled {
            if idle {
                if await run(["list"], quiet: true).code != 0 { if idle { link = .absent } }
                else if link == .absent, idle { await connect() }
            }
            try? await Task.sleep(for: .seconds(3))
        }
    }
    func connect() async {
        link = .connecting
        link = await answers(within: 15) ? .ready : .silent
    }
    private func answers(within seconds: Double) async -> Bool {
        var left = seconds
        repeat {
            if await run(["info"], quiet: true).code == 0 { return true }
            await wait(3); left -= 3
        } while left > 0
        return false
    }
    private func wait(_ seconds: Double) async { try? await Task.sleep(for: .seconds(seconds * pause)) }

    // MARK: Getting the firmware

    func use(file: URL) async {
        guard canStart else { return }
        begin(.prepare, "Checking the file")
        await finish {
            let source = try await Task.detached { try Firmware.open(file) }.value
            switch source {
            case .full(let d): try self.save(Firmware.original(d, self.edits))
            case .stock(let stock):
                self.step = "Reading this monitor's own section (the screen goes dark for about a minute)"
                try self.freshCopyFolder()
                let r = await self.run(["dump", self.copyURL.path, "1F"])
                guard r.code == 0 else { throw AppError("The monitor couldn't be read. Nothing was changed. Try again.") }
                try self.save(Firmware.base(stock: stock, unit: Data(contentsOf: self.copyURL.appending(path: "bank_1F.bin"))))
            }
            try await self.compare()
        }
    }

    /// Reads all 4 MB in runs of about a minute, with a rest between them, because long sessions made the monitor restart.
    func copyFromMonitor(resume: Bool = false) async {
        guard canStart else { return }
        begin(.copy, "Copying the firmware from the monitor"); progress = 0; cancelled = false; canResumeCopy = false
        await finish {
            if !resume { try self.freshCopyFolder() }
            var failures = 0, code: Int32 = 3
            while code != 0 {
                code = await self.run(["dump", self.copyURL.path]).code
                let have = (0 ..< 64).filter { FileManager.default.fileExists(atPath: self.copyURL.appending(path: String(format: "bank_%02X.bin", $0)).path) }.count
                self.progress = Double(have) / 64; self.canResumeCopy = have > 0 && have < 64
                if self.cancelled { throw CancellationError() }
                if code == 0 { break }
                failures = code == 3 ? 0 : failures + 1
                self.step = "\(have) of 64 sections copied. Letting the monitor rest"
                await self.wait(30)
                if self.cancelled { throw CancellationError() }
                let back = await self.answers(within: 60)
                if failures == 3 || !back { throw AppError("The copy stopped at \(have) of 64 sections. Nothing was changed. You can continue from there.") }
                self.step = "\(have) of 64 sections copied"
            }
            var full = Data(); for b in 0 ..< 64 { full.append(try Data(contentsOf: self.copyURL.appending(path: String(format: "bank_%02X.bin", b)))) }
            self.canResumeCopy = false
            try self.save(Firmware.original(full, self.edits))
            self.progress = nil; self.step = "Comparing the copy with the monitor"
            await self.wait(15)
            try await self.compare()
        }
    }
    func cancelCopy() { guard job == .copy else { return }; cancelled = true; step = "Stopping"; process?.terminate() }

    /// Compares every known section of the monitor with the saved image, and finds which fixes are in.
    func check() async {
        guard canStart, ready else { return }
        begin(.prepare, "Comparing with the monitor (the screen goes dark for a moment)")
        await finish { try await self.compare() }
    }
    private func compare() async throws {
        guard await answers(within: 60) else { throw AppError("The monitor hasn't come back yet. Nothing was changed. Wait a minute, then try again.") }
        step = "Comparing with the monitor (the screen goes dark for a moment)"; installed = [:]
        let r = await run(["status", baseURL.path, patchedURL.path])
        guard r.code == 0 else { throw AppError("The monitor couldn't be compared. Nothing was changed. Try again.") }
        guard !r.lines.contains(where: { $0.hasPrefix("DIFFERS") }) else {
            forget(); throw AppError("This firmware doesn't match the connected monitor, so the app won't touch it. If you swapped monitors, choose the file again.")
        }
        for l in r.lines where l.hasPrefix("STATE ") { let f = l.split(separator: " "); if f.count == 3, let x = Fix(rawValue: String(f[1])) { installed[x] = Installed(rawValue: String(f[2])) } }
        guard installed.count == 2, !installed.values.contains(.other) else { installed = [:]; throw AppError("Part of this monitor's firmware is neither the original nor this app's version, so the app won't touch it.") }
        _ = await answers(within: 60)
        notice = toRestore.count == 2 ? .good("Both fixes are installed on this monitor.") : .good("Firmware checked: genuine F06, and it matches this monitor.")
    }
    private func save(_ base: Data) throws {
        let p = try Firmware.patched(base, edits)
        try base.write(to: baseURL, options: .atomic); try p.write(to: patchedURL, options: .atomic); ready = true; installed = [:]
    }
    private func forget() { ready = false; installed = [:]; for u in [baseURL, patchedURL] { try? FileManager.default.removeItem(at: u) } }
    private func freshCopyFolder() throws {
        try? FileManager.default.removeItem(at: copyURL); try FileManager.default.createDirectory(at: copyURL, withIntermediateDirectories: true)
    }
    func saveBackup(to url: URL) { do { try Data(contentsOf: baseURL).write(to: url, options: .atomic) } catch { notice = .bad(error.localizedDescription) } }

    // MARK: Writing

    func install() async {
        guard canStart, ready, accepted, !toInstall.isEmpty else { return }
        await write(.install, "write", toInstall, done: "Fixes installed and checked. The monitor has restarted.")
    }
    func restore() async {
        guard canStart, ready, accepted, !toRestore.isEmpty else { return }
        await write(.restore, "restore", toRestore, done: "Original firmware restored and checked. The monitor has restarted.")
    }
    private func write(_ kind: Job, _ command: String, _ fixes: [Fix], done: String) async {
        begin(kind, "")
        await finish {
            for (i, fix) in fixes.enumerated() {
                self.step = "\(kind == .install ? "Installing" : "Restoring") part \(i + 1) of \(fixes.count)"; self.progress = kind == .restore ? 0 : nil
                self.unfinished = "\(command) \(fix.rawValue)" // first, so nothing can lose it
                let code = await self.run([command, self.baseURL.path, fix.rawValue, self.patchedURL.path]).code
                if code != 0, code != 1 { throw AppError("") } // the red Recover panel says what to do
                self.unfinished = nil
                if code == 1 { self.installed = [:]; throw AppError("Stopped safely. The monitor still has working firmware. Press Check Again, then try once more.") }
                self.installed[fix] = kind == .install ? .new : .old
                self.step = "Waiting for the monitor to restart"; self.progress = nil
                guard await self.answers(within: 90) else {
                    self.link = .silent
                    throw AppError("Part \(i + 1) was written and every change was checked, but the monitor isn't answering yet. Wait two minutes. If it's still quiet, switch it off and on with its own button.")
                }
            }
            self.notice = .good(done)
        }
    }
    /// Finishes a half-done write. Only full success clears the flag.
    func recover() async {
        guard idle, let f = unfinished?.split(separator: " "), f.count == 2, let fix = Fix(rawValue: String(f[1])) else { return }
        begin(.recover, "Finishing the interrupted write")
        await finish {
            guard self.ready else { throw AppError("The saved firmware is missing, so the write can't be finished here. Keep the monitor on and ask for help on the project page.") }
            guard await self.run([f[0] == "write" ? "recover" : "rerestore", self.baseURL.path, fix.rawValue, self.patchedURL.path]).code == 0 else { throw AppError("") }
            self.unfinished = nil; self.installed[fix] = f[0] == "write" ? .new : .old
            self.step = "Waiting for the monitor to restart"
            self.link = await self.answers(within: 90) ? .ready : .silent
            self.notice = .good("The interrupted write is finished and checked.")
        }
    }

    // MARK: Plumbing

    private func begin(_ j: Job, _ s: String) { job = j; step = s; progress = nil; notice = .none; log = "" }
    private func finish(_ work: () async throws -> Void) async {
        do { try await work() }
        catch is CancellationError { notice = .note("Copy stopped. Nothing was changed. You can continue later.") }
        catch { notice = error.localizedDescription.isEmpty ? .none : .bad(error.localizedDescription) }
        job = nil; step = ""; progress = nil; process = nil
    }
    private func run(_ args: [String], quiet: Bool = false) async -> (code: Int32, lines: [String]) {
        let p = Process(), pipe = Pipe(); var lines: [String] = []
        p.executableURL = engine; p.arguments = args; p.standardOutput = pipe; p.standardError = pipe; p.standardInput = FileHandle.nullDevice
        do { try p.run() } catch { log += "The helper did not start: \(error.localizedDescription)\n"; return (1, []) }
        if !quiet { process = p }
        do {
            for try await line in pipe.fileHandleForReading.bytes.lines {
                lines.append(line); if quiet { continue }
                if line.hasPrefix("PROGRESS "), let n = Double(line.dropFirst(9)) { progress = n / 100 } else { log += line + "\n" }
                if job == .copy, line.hasPrefix("bank "), line.contains(" ok") { progress = min(1, (progress ?? 0) + 1.0 / 64) }
            }
        } catch { log += "Lost the helper's messages: \(error.localizedDescription)\n" }
        return (await Task.detached { p.waitUntilExit(); return p.terminationReason == .exit ? p.terminationStatus : 4 }.value, lines)
    }
}
