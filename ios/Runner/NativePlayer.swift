import AVKit
import Flutter
import Photos
import UIKit

private final class VideoLayerView: UIView {
    override class var layerClass: AnyClass { AVPlayerLayer.self }
    var video: AVPlayerLayer { layer as! AVPlayerLayer }
}

private final class VideoView: NSObject, FlutterPlatformView {
    let surface = VideoLayerView()
    func view() -> UIView { surface }
}

private final class Playback: NSObject {
    let player: AVPlayer
    var picture: AVPictureInPictureController?
    var speed: Float = 1
    var ended = false
    var item: AVPlayerItem { player.currentItem! }

    init(_ url: URL, sharp: Bool) {
        player = AVPlayer(url: url)
        super.init()
        player.allowsExternalPlayback = true
        if sharp { item.preferredForwardBufferDuration = 40 }
        NotificationCenter.default.addObserver(self, selector: #selector(finished),
                                                name: .AVPlayerItemDidPlayToEndTime, object: item)
    }

    @objc private func finished() { ended = true }
    func play() {
        if ended { ended = false; player.seek(to: .zero) }
        player.rate = speed
    }
    func state() -> [String: Any] {
        let size = item.presentationSize
        let duration = item.duration.seconds
        let pos = player.currentTime().seconds
        let range = item.loadedTimeRanges.first { CMTimeRangeContainsTime($0.timeRangeValue, time: player.currentTime()) }
        let ahead = range.map { CMTimeRangeGetEnd($0.timeRangeValue).seconds - pos } ?? 0
        return ["bufferedMs": ahead.isFinite ? Int(max(0, ahead) * 1000) : 0,
                "position": pos.isFinite ? Int(max(0, pos) * 1000) : 0,
                "duration": duration.isFinite ? Int(max(0, duration) * 1000) : 0,
                "width": size.width, "height": size.height, "ready": item.status == .readyToPlay,
                "error": item.error?.localizedDescription ?? "", "ended": ended,
                "playing": player.rate != 0, "buffering": player.timeControlStatus == .waitingToPlayAtSpecifiedRate,
                "pip": picture?.isPictureInPictureActive ?? false]
    }
    func tracks() -> [[String: Any]] {
        var rows = [[String: Any]]()
        for (kind, type) in [("audio", AVMediaCharacteristic.audible), ("text", .legible)] {
            guard let group = item.asset.mediaSelectionGroup(forMediaCharacteristic: type) else { continue }
            let chosen = item.currentMediaSelection.selectedMediaOption(in: group)
            for (idx, option) in group.options.enumerated() {
                rows.append(["kind": kind, "track": idx, "label": option.displayName, "selected": chosen == option])
            }
        }
        return rows
    }
    func capture(_ reply: @escaping FlutterResult) {
        let generator = AVAssetImageGenerator(asset: item.asset)
        generator.appliesPreferredTrackTransform = true
        let time = player.currentTime()
        DispatchQueue.global(qos: .userInitiated).async {
            guard let frame = try? generator.copyCGImage(at: time, actualTime: nil) else {
                DispatchQueue.main.async { reply(FlutterError(code: "frame", message: "此片源暂不支持截图", details: nil)) }
                return
            }
            PHPhotoLibrary.shared().performChanges({
                PHAssetChangeRequest.creationRequestForAsset(from: UIImage(cgImage: frame))
            }) { ok, _ in
                DispatchQueue.main.async {
                    if ok { reply(nil) }
                    else { reply(FlutterError(code: "photos", message: "请允许保存到相册", details: nil)) }
                }
            }
        }
    }
}

final class NativePlayerFactory: NSObject, FlutterPlatformViewFactory {
    private var sessions = [Int: Playback]()
    private let channel: FlutterMethodChannel
    init(registrar: FlutterPluginRegistrar) {
        channel = FlutterMethodChannel(name: "com.ffvideo.fftv/player", binaryMessenger: registrar.messenger())
        super.init()
        channel.setMethodCallHandler { [weak self] call, reply in self?.handle(call, reply) }
    }
    func createArgsCodec() -> FlutterMessageCodec & NSObjectProtocol { FlutterStandardMessageCodec.sharedInstance() }
    func create(withFrame frame: CGRect, viewIdentifier viewId: Int64, arguments args: Any?) -> FlutterPlatformView {
        let view = VideoView()
        view.surface.frame = frame
        if let id = (args as? [String: Any])?["id"] as? Int, let session = sessions[id] {
            view.surface.video.player = session.player
            view.surface.video.videoGravity = .resizeAspectFill
            if AVPictureInPictureController.isPictureInPictureSupported() {
                session.picture = AVPictureInPictureController(playerLayer: view.surface.video)
            }
        }
        return view
    }
    private func handle(_ call: FlutterMethodCall, _ reply: @escaping FlutterResult) {
        guard let args = call.arguments as? [String: Any], let id = args["id"] as? Int else {
            reply(FlutterMethodNotImplemented); return
        }
        if call.method == "create", let text = args["url"] as? String, let url = URL(string: text) {
            let audio = AVAudioSession.sharedInstance()
            try? audio.setCategory(.playback, mode: .moviePlayback)
            try? audio.setActive(true)
            sessions[id] = Playback(url, sharp: args["sharp"] as? Bool == true)
            reply(nil); return
        }
        guard let s = sessions[id] else { reply(nil); return }
        switch call.method {
        case "dispose":
            s.picture?.stopPictureInPicture()
            s.player.pause()
            sessions.removeValue(forKey: id)
        case "state": reply(s.state()); return
        case "seek":
            s.ended = false
            s.player.seek(to: CMTime(value: (args["position"] as? NSNumber)?.int64Value ?? 0, timescale: 1000))
        case "speed":
            s.speed = (args["speed"] as? NSNumber)?.floatValue ?? 1
            if s.player.rate > 0 { s.player.rate = s.speed }
        case "pause": s.player.pause()
        case "play": s.play()
        case "capture": s.capture(reply); return
        case "pip":
            guard let pip = s.picture, pip.isPictureInPicturePossible else {
                reply(FlutterError(code: "pip", message: "请在视频开始播放后再打开画中画", details: nil)); return
            }
            pip.startPictureInPicture()
        case "tracks": reply(s.tracks()); return
        case "select":
            let kind: AVMediaCharacteristic = args["kind"] as? String == "text" ? .legible : .audible
            if let group = s.item.asset.mediaSelectionGroup(forMediaCharacteristic: kind), let i = args["track"] as? Int {
                s.item.select(group.options.indices.contains(i) ? group.options[i] : nil, in: group)
            }
        default: reply(FlutterMethodNotImplemented); return
        }
        reply(nil)
    }
}
