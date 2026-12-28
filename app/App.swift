// The window. Build: app/build.sh   Self-test on a pretend monitor: app/build.sh test FIRMWARE.zip
import AppKit
import SwiftUI
import UniformTypeIdentifiers

let project = URL(string: "https://github.com/my-hash/aorus-fo48u-firmware-re")!
let vendorPage = URL(string: "https://www.aorus.com/monitors/aorus-fo48u/support")!

struct Card<Content: View>: View {
    let number: Int, title: String, done: Bool
    @ViewBuilder let content: Content
    var body: some View {
        HStack(alignment: .top, spacing: 12) {
            Image(systemName: done ? "checkmark.circle.fill" : "\(number).circle").font(.title2).foregroundStyle(done ? .green : .secondary)
                .accessibilityLabel(done ? "Step \(number), done" : "Step \(number)")
            VStack(alignment: .leading, spacing: 8) { Text(title).font(.headline); content }.frame(maxWidth: .infinity, alignment: .leading)
        }
        .padding(16).background(.quaternary.opacity(0.4), in: .rect(cornerRadius: 12))
    }
}

struct MainView: View {
    @Bindable var model: Model
    @State private var choosing = false
    @State private var dropping = false
    @State private var confirming: Model.Job?
    @State private var showLog = false

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 12) {
                VStack(alignment: .leading, spacing: 4) {
                    Text("AORUS FO48U").font(.title.bold())
                    Text("Turns off forced panel cleans, No Signal sleep and auto-dimming. Unofficial, and not from Gigabyte.").foregroundStyle(.secondary)
                }
                if let job = model.job { running(job) } else if model.unfinished != nil { recovery } else { result }
                Card(number: 1, title: "Connect the monitor by USB-C", done: model.link == .ready) { connection }
                Card(number: 2, title: "Get the original firmware", done: model.ready && !model.installed.isEmpty) { firmware }
                Card(number: 3, title: "Choose and install", done: model.toRestore.count == 2) { fixes }
                DisclosureGroup("Details", isExpanded: $showLog) {
                    ScrollView {
                        Text(model.log.isEmpty ? "Messages from the monitor appear here." : model.log).font(.caption.monospaced()).textSelection(.enabled)
                            .foregroundStyle(.secondary).frame(maxWidth: .infinity, alignment: .leading)
                    }.defaultScrollAnchor(.bottom).frame(height: 140)
                }
            }.padding(20)
        }
        .frame(minWidth: 560, minHeight: 600)
        .dropDestination(for: URL.self) { urls, _ in
            guard model.canStart, let u = urls.first else { return false }
            Task { await model.use(file: u) }; return true
        } isTargeted: { dropping = $0 }
        .overlay { if dropping { RoundedRectangle(cornerRadius: 12).strokeBorder(.tint, lineWidth: 3).padding(4) } }
        .fileImporter(isPresented: $choosing, allowedContentTypes: [.data]) { r in if case .success(let u) = r { Task { await model.use(file: u) } } }
        .confirmationDialog(confirming == .restore ? "Put the original firmware back?" : "Install now?",
                            isPresented: Binding(get: { confirming != nil }, set: { if !$0 { confirming = nil } }), presenting: confirming) { job in
            Button(job == .restore ? "Restore Original" : "Install") { Task { job == .restore ? await model.restore() : await model.install() } }
        } message: { job in
            Text(job == .restore ? "This erases and rewrites up to two sections, about 90 seconds each. This method has not been tried on a real monitor's firmware yet. Losing power during it could leave the monitor unable to start."
                : "Keep the monitor plugged in and switched on, and don't touch the cable. The screen goes dark and the monitor restarts after each part. It takes about two minutes.")
        }
    }

    // MARK: Status

    private func running(_ job: Model.Job) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            if let p = model.progress { ProgressView(value: p) { Text(model.step).font(.headline) } }
            else { HStack { ProgressView().controlSize(.small); Text(model.step).font(.headline) } }
            HStack {
                Text(job == .copy ? "About 40 minutes. The screen goes dark and comes back many times. That's expected." : "Don't unplug the monitor or switch it off.").font(.callout)
                Spacer()
                if job == .copy { Button("Stop") { model.cancelCopy() } }
            }
        }.padding(16).background(.tint.opacity(0.12), in: .rect(cornerRadius: 12))
    }
    private var recovery: some View {
        VStack(alignment: .leading, spacing: 8) {
            Label("The write didn't finish", systemImage: "exclamationmark.triangle.fill").font(.headline).foregroundStyle(.red)
            Text("Do not unplug the monitor or switch it off. Check that the USB-C cable is in, then press Recover. You can press it as often as needed.")
            HStack { Button("Recover") { Task { await model.recover() } }.buttonStyle(.borderedProminent); if case .bad(let t) = model.notice { Text(t).font(.callout) } }
        }.padding(16).frame(maxWidth: .infinity, alignment: .leading).background(.red.opacity(0.12), in: .rect(cornerRadius: 12))
    }
    @ViewBuilder private var result: some View {
        switch model.notice {
        case .none: EmptyView()
        case .good(let t): banner(t, "checkmark.circle.fill", .green)
        case .note(let t): banner(t, "info.circle.fill", .blue)
        case .bad(let t): banner(t, "hand.raised.fill", .orange)
        }
    }
    private func banner(_ t: String, _ icon: String, _ c: Color) -> some View {
        Label { Text(t) } icon: { Image(systemName: icon).foregroundStyle(c) }
            .padding(16).frame(maxWidth: .infinity, alignment: .leading).background(c.opacity(0.12), in: .rect(cornerRadius: 12))
    }

    // MARK: Steps

    @ViewBuilder private var connection: some View {
        switch model.link {
        case .absent: Text("Not found. Use a USB-C cable straight from the Mac to the monitor's USB-C port, with the monitor switched on. This app works only over USB, so HDMI or DisplayPort alone isn't enough.")
        case .connecting: Text("Found a monitor. Asking what it is…")
        case .silent:
            Text("Something is connected, but it isn't answering as an FO48U with F06 firmware. Set the monitor's input to TYPE-C, or switch it off and on, then try again.")
            Button("Try Again") { Task { await model.connect() } }.disabled(!model.idle)
        case .ready: Text("FO48U with F06 firmware found.")
        }
    }
    @ViewBuilder private var firmware: some View {
        if model.ready {
            Text(model.installed.isEmpty ? "Saved from last time. Check it against the monitor before installing." : "The original is saved on this Mac.")
            HStack {
                Button("Check Again") { Task { await model.check() } }.disabled(!model.canStart)
                Button("Save a Copy…") { save() }
                Button("Choose Another File…") { choosing = true }.disabled(!model.canStart)
            }
            Text("The saved copy belongs to this monitor and may contain its private keys. Don't share it.").font(.callout).foregroundStyle(.secondary)
        } else {
            Text("**Fastest:** download F06 from Gigabyte, then drop the .zip here. **Or** copy it from the monitor, which takes about 40 minutes.")
            HStack {
                Button("Choose Download…") { choosing = true }.buttonStyle(.borderedProminent).disabled(!model.canStart)
                Button(model.canResumeCopy ? "Continue Copy" : "Copy From Monitor") { Task { await model.copyFromMonitor(resume: model.canResumeCopy) } }.disabled(!model.canStart)
                Link("Gigabyte's download page", destination: vendorPage)
            }
        }
    }
    @ViewBuilder private var fixes: some View {
        ForEach(Model.Fix.allCases) { fix in
            Toggle(isOn: Binding(get: { model.wanted.contains(fix) || model.installed[fix] == .new }, set: { if $0 { model.wanted.insert(fix) } else { model.wanted.remove(fix) } })) {
                VStack(alignment: .leading, spacing: 2) {
                    HStack { Text(fix.title); if model.installed[fix] == .new { Text("Installed").font(.caption.bold()).foregroundStyle(.green) } }
                    Text(fix.detail).font(.callout).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
                }
            }.disabled(!model.idle || model.installed[fix] == .new)
        }
        Divider()
        Toggle("I understand this can permanently damage my monitor, voids its warranty, and raises the risk of burn-in.", isOn: $model.accepted).disabled(!model.idle)
        HStack {
            Button("Install…") { confirming = .install }.buttonStyle(.borderedProminent).disabled(!model.canStart || !model.accepted || model.toInstall.isEmpty)
            Button("Restore Original…") { confirming = .restore }.disabled(!model.canStart || !model.accepted || model.toRestore.isEmpty)
        }
    }
    private func save() {
        let p = NSSavePanel(); p.nameFieldStringValue = "FO48U original firmware.bin"
        if p.runModal() == .OK, let u = p.url { model.saveBackup(to: u) }
    }
}

@MainActor final class AppDelegate: NSObject, NSApplicationDelegate {
    static var model: Model?
    func applicationShouldTerminateAfterLastWindowClosed(_ app: NSApplication) -> Bool { true }
    func applicationShouldTerminate(_ app: NSApplication) -> NSApplication.TerminateReply {
        guard let m = Self.model, !m.idle else { return .terminateNow }
        let a = NSAlert(); a.messageText = "The app is still working with the monitor"
        a.informativeText = m.job == .copy ? "Press Stop first, then quit." : "Wait for it to finish before quitting."
        a.runModal(); return .terminateCancel
    }
}

@main struct FO48UApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var delegate
    @State private var model: Model

    init() {
        let engine = Bundle.main.bundleURL.appending(path: "Contents/MacOS/fo48u_engine")
        let patches = (try? String(contentsOf: Bundle.main.url(forResource: "f06_patches", withExtension: "txt")!, encoding: .utf8)) ?? ""
        #if SELFTEST
        let folder = FileManager.default.temporaryDirectory.appending(path: "fo48u-test-window")
        NSApplication.shared.setActivationPolicy(.accessory)
        Task { exit(await selfTest(engine: engine, patches: patches) ? 0 : 1) }
        #else
        let folder = URL.applicationSupportDirectory.appending(path: "FO48U Fixer")
        #endif
        let m = try! Model(engine: engine, patches: patches, folder: folder, store: .standard) // only fails if the app itself is damaged
        AppDelegate.model = m; _model = State(initialValue: m)
    }
    var body: some Scene {
        Window("FO48U Fixer", id: "main") {
            #if SELFTEST
            Text("Self-test running")
            #else
            MainView(model: model).task { await model.watch() }
            #endif
        }
        .windowResizability(.contentMinSize).defaultSize(width: 620, height: 820)
        .commands { CommandGroup(replacing: .help) { Link("FO48U Fixer Guide", destination: project) } }
    }
}
