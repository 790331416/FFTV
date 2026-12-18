import AVFoundation
import Flutter
import UIKit

final class Transfers: NSObject, AVAssetDownloadDelegate, URLSessionDownloadDelegate {
    static let shared = Transfers()
    private var completions = [String: () -> Void]()
    private var responses = [String: FlutterResult]()
    private var progress = [String: Double]()
    private var errors = [String: String]()
    private var sessions = [String: URLSession]()
    private let store = UserDefaults.standard

    private func session(_ key: String) -> URLSession {
        if let session = sessions[key] { return session }
        let config = URLSessionConfiguration.background(withIdentifier: key)
        config.allowsCellularAccess = key.hasSuffix(".any")
        config.sessionSendsLaunchEvents = true
        let session: URLSession
        if key.contains(".hls.") {
            session = AVAssetDownloadURLSession(configuration: config, assetDownloadDelegate: self, delegateQueue: .main)
        } else {
            session = URLSession(configuration: config, delegate: self, delegateQueue: .main)
        }
        sessions[key] = session
        return session
    }

    func resume(_ key: String, completion: @escaping () -> Void) {
        completions[key] = completion
        _ = session(key)
    }

    private func file(_ id: String) -> URL? {
        guard let path = store.string(forKey: "file." + id) else { return nil }
        let url = URL(fileURLWithPath: NSHomeDirectory()).appendingPathComponent(path)
        return FileManager.default.fileExists(atPath: url.path) ? url : nil
    }
    private func record(_ id: String, _ url: URL) {
        let home = NSHomeDirectory() + "/"
        let path = url.path
        guard path.hasPrefix(home) else { errors[id] = "系统缓存路径不可用"; return }
        store.set(String(path.dropFirst(home.count)), forKey: "file." + id)
    }

    func handle(_ call: FlutterMethodCall, _ result: @escaping FlutterResult) {
        guard let args = call.arguments as? [String: Any], let id = args["id"] as? String else {
            result(FlutterMethodNotImplemented); return
        }
        switch call.method {
        case "file": result(file(id)?.absoluteString)
        case "progress": result(progress[id] ?? 0)
        case "cancel", "delete":
            if let key = store.string(forKey: "task." + id) {
                session(key).getAllTasks { tasks in
                    tasks.filter { $0.taskDescription == id }.forEach { $0.cancel() }
                }
            }
            if call.method == "delete" {
                if let url = file(id) { try? FileManager.default.removeItem(at: url) }
                store.removeObject(forKey: "file." + id)
            }
            result(nil)
        case "save":
            if file(id) != nil { result(true); return }
            guard let address = args["url"] as? String, let url = URL(string: address) else {
                result(FlutterError(code: "url", message: "无效的下载链接", details: nil)); return
            }
            let hls = url.pathExtension.lowercased() == "m3u8"
            let wifi = args["wifi"] as? Bool ?? true
            let key = "com.ffvideo.fftv." + (hls ? "hls" : "file") + (wifi ? ".wifi" : ".any")
            let network = session(key)
            responses[id] = result
            store.set(key, forKey: "task." + id)
            network.getAllTasks { tasks in
                DispatchQueue.main.async {
                    guard self.responses[id] != nil else { return }
                    if let existing = tasks.first(where: { $0.taskDescription == id }) {
                        existing.resume(); return
                    }
                    let task: URLSessionTask?
                    if let downloader = network as? AVAssetDownloadURLSession {
                        task = downloader.makeAssetDownloadTask(asset: AVURLAsset(url: url),
                            assetTitle: args["title"] as? String ?? "FFTV", assetArtworkData: nil, options: nil)
                    } else { task = network.downloadTask(with: url) }
                    guard let transfer = task else {
                        self.finish(id, "系统不支持缓存此片源"); return
                    }
                    transfer.taskDescription = id
                    transfer.resume()
                }
            }
        default: result(FlutterMethodNotImplemented)
        }
    }

    func urlSession(_ session: URLSession, assetDownloadTask: AVAssetDownloadTask,
                    didFinishDownloadingTo location: URL) {
        if let id = assetDownloadTask.taskDescription { record(id, location) }
    }
    func urlSession(_ session: URLSession, assetDownloadTask: AVAssetDownloadTask,
                    didLoad timeRange: CMTimeRange, totalTimeRangesLoaded loaded: [NSValue],
                    timeRangeExpectedToLoad expected: CMTimeRange) {
        guard let id = assetDownloadTask.taskDescription, expected.duration.seconds > 0 else { return }
        progress[id] = min(1, loaded.reduce(0.0) { $0 + $1.timeRangeValue.duration.seconds } / expected.duration.seconds)
    }
    func urlSession(_ session: URLSession, downloadTask: URLSessionDownloadTask,
                    didWriteData bytes: Int64, totalBytesWritten total: Int64, totalBytesExpectedToWrite expected: Int64) {
        if let id = downloadTask.taskDescription, expected > 0 { progress[id] = Double(total) / Double(expected) }
    }
    func urlSession(_ session: URLSession, downloadTask: URLSessionDownloadTask, didFinishDownloadingTo location: URL) {
        guard let id = downloadTask.taskDescription else { return }
        if let http = downloadTask.response as? HTTPURLResponse, !(200...299).contains(http.statusCode) {
            errors[id] = "HTTP \(http.statusCode)"; return
        }
        do {
            let root = try FileManager.default.url(for: .applicationSupportDirectory, in: .userDomainMask, appropriateFor: nil, create: true)
            let dest = root.appendingPathComponent(id + ".mp4")
            try FileManager.default.moveItem(at: location, to: dest)
            record(id, dest)
        } catch { errors[id] = error.localizedDescription }
    }
    func urlSession(_ session: URLSession, task: URLSessionTask, didCompleteWithError error: Error?) {
        guard let id = task.taskDescription else { return }
        finish(id, errors.removeValue(forKey: id) ?? error?.localizedDescription)
    }
    private func finish(_ id: String, _ error: String?) {
        store.removeObject(forKey: "task." + id)
        progress.removeValue(forKey: id)
        let result = responses.removeValue(forKey: id)
        if error == nil, file(id) != nil { result?(true) }
        else { result?(FlutterError(code: "transfer", message: error ?? "缓存文件不存在", details: nil)) }
    }
    func urlSessionDidFinishEvents(forBackgroundURLSession session: URLSession) {
        guard let key = session.configuration.identifier else { return }
        completions.removeValue(forKey: key)?()
    }
}
