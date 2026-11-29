// LinuxRunner JIT helper (app extension, own process).
//
// Enables JIT for LinuxRunner from inside the installation, without the
// StikDebug app: StikJIT (MPL-2.0, deps/StikJIT) talks to iOS through
// LocalDevVPN with the device's pairing file, mounts the Developer Disk Image
// and attaches the debugger to LinuxRunner. It must run in a separate process:
// while the debugger has LinuxRunner stopped (attach, and the universal.js
// breakpoints on TXM devices) LinuxRunner's own threads cannot answer it.
//
// LinuxRunner then verifies JIT itself (test code in its JIT region) before
// it reports JIT as active.
//
// Request (NSExtensionItem.userInfo): lr-jit-op = prepare | enable | reset,
// lr-jit-pid (enable), lr-jit-pairing (pairing file data), lr-jit-port (the
// remote pairing port LinuxRunner found over Bonjour; StikJIT's 49152 if absent).
// Response: lr-jit-ok (Bool), lr-jit-message (String), lr-jit-txm (Bool, optional).
import Foundation
import StikJIT

private enum JITHelperWork {
    static let queue = DispatchQueue(label: "dev.linuxrunner.jit-helper")

    static func response(_ ok: Bool, _ message: String) -> [String: Any] {
        var reply: [String: Any] = ["lr-jit-ok": ok, "lr-jit-message": message]
        if let txm = StikJIT.isTXMPresent { reply["lr-jit-txm"] = txm }
        return reply
    }

    /// iOS reports an already installed Developer Disk Image cryptex as an
    /// error on a second mount; that state is ready, so retry once.
    static func retryingMountedImage<T>(_ pairing: URL, _ configuration: StikJIT.Configuration, _ operation: () throws -> T) throws -> T {
        do { return try operation() } catch {
            let text = error.localizedDescription.lowercased()
            guard text.contains("cryptex already exists"), (try? StikJIT.isDDIMounted(pairingFile: pairing, configuration: configuration)) == true else { throw error }
            return try operation()
        }
    }

    static func handle(_ info: [AnyHashable: Any]) -> [String: Any] {
        let files = FileManager.default
        let root = files.urls(for: .libraryDirectory, in: .userDomainMask)[0].appendingPathComponent("StikJIT", isDirectory: true)
        let paths = DDIPaths.default(in: root)
        let operation = info["lr-jit-op"] as? String ?? ""
        var configuration = StikJIT.Configuration.default
        if let port = (info["lr-jit-port"] as? NSNumber)?.uint16Value, port != 0 { configuration.rsdPort = port }
        do {
            try files.createDirectory(at: root, withIntermediateDirectories: true)
            if operation == "reset" {
                try StikJIT.resetCachedDDI(at: paths)
                return response(true, "Developer Disk Image cache cleared.")
            }
            guard let pairing = info["lr-jit-pairing"] as? Data, !pairing.isEmpty else { return response(false, "No pairing file was provided.") }
            // The pairing file exists on disk only for this request.
            let pairingURL = root.appendingPathComponent("pairing-\(UUID().uuidString).plist")
            try pairing.write(to: pairingURL, options: [.atomic, .completeFileProtection])
            defer { try? files.removeItem(at: pairingURL) }
            switch operation {
            case "prepare":
                let state = try retryingMountedImage(pairingURL, configuration) { StikJIT.prepareDevice(pairingFile: pairingURL, paths: paths, configuration: configuration) { stage in NSLog("[LRJIT] prepare %@", String(describing: stage)) } }
                switch state {
                case .ready: return response(true, "iOS is reachable through LocalDevVPN and the Developer Disk Image is mounted.")
                case .unreachable(let reason): return response(false, reason)
                case .preparationFailed(let reason): return response(false, reason)
                @unknown default: return response(false, "StikJIT returned an unknown state.")
                }
            case "enable":
                guard let pid = (info["lr-jit-pid"] as? NSNumber)?.int32Value, pid > 0 else { return response(false, "No LinuxRunner process was given.") }
                // StikJIT chooses the method for this device: attach and detach
                // (classic), or universal.js on TXM devices, which stays
                // attached and answers LinuxRunner's region requests.
                try retryingMountedImage(pairingURL, configuration) {
                    try StikJIT.enableJIT(targetPID: pid, pairingFile: pairingURL, ddiPaths: paths, configuration: configuration,
                                          preparationProgress: { stage in NSLog("[LRJIT] prepare %@", String(describing: stage)) },
                                          progress: { NSLog("[LRJIT] %@", $0) })
                }
                return response(true, "The debugger attached to LinuxRunner and detached cleanly.")
            default:
                return response(false, "Unknown request.")
            }
        } catch {
            return response(false, error.localizedDescription)
        }
    }
}

@objc(LinuxRunnerJITHelperHandler)
final class LinuxRunnerJITHelperHandler: NSObject, NSExtensionRequestHandling {
    func beginRequest(with context: NSExtensionContext) {
        let info = (context.inputItems.first as? NSExtensionItem)?.userInfo ?? [:]
        JITHelperWork.queue.async {
            let item = NSExtensionItem()
            item.userInfo = JITHelperWork.handle(info)
            context.completeRequest(returningItems: [item], completionHandler: nil)
        }
    }
}
