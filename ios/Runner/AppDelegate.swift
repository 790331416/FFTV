import AVKit
import Flutter
import UIKit

@main
@objc class AppDelegate: FlutterAppDelegate {
  override func application(
    _ application: UIApplication,
    didFinishLaunchingWithOptions launchOptions: [UIApplication.LaunchOptionsKey: Any]?
  ) -> Bool {
    GeneratedPluginRegistrant.register(with: self)
    let mediaRegistrar: FlutterPluginRegistrar? = registrar(forPlugin: "FFTVAirPlay")
    mediaRegistrar?.register(AirPlayFactory(), withId: "fftv/airplay")
    if let registrar = mediaRegistrar {
      registrar.register(NativePlayerFactory(registrar: registrar), withId: "fftv/video")
      let subtitles = FlutterMethodChannel(name: "com.ffvideo.fftv/subtitles", binaryMessenger: registrar.messenger())
      let updates = FlutterMethodChannel(name: "com.ffvideo.fftv/updates", binaryMessenger: registrar.messenger())
      updates.setMethodCallHandler { call, result in
        switch call.method {
        case "info":
          result(["version": Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "",
                  "package": "ios"])
        case "open":
          guard let link = call.arguments as? String, let url = URL(string: link) else { result(false); return }
          UIApplication.shared.open(url, options: [:]) { opened in result(opened) }
        default: result(FlutterMethodNotImplemented)
        }
      }
      let picker = SubtitlePicker()
      subtitles.setMethodCallHandler { [weak self] call, result in
        guard call.method == "pick" else { result(FlutterMethodNotImplemented); return }
        picker.open(from: self?.window?.rootViewController, reply: result)
      }
      let downloads = FlutterMethodChannel(name: "com.ffvideo.fftv/background", binaryMessenger: registrar.messenger())
      downloads.setMethodCallHandler { call, result in Transfers.shared.handle(call, result) }
    }
    return super.application(application, didFinishLaunchingWithOptions: launchOptions)
  }
  override func application(_ application: UIApplication, handleEventsForBackgroundURLSession identifier: String,
                            completionHandler: @escaping () -> Void) {
    Transfers.shared.resume(identifier, completion: completionHandler)
  }
}

private final class AirPlayFactory: NSObject, FlutterPlatformViewFactory {
  func create(withFrame frame: CGRect, viewIdentifier viewId: Int64,
              arguments args: Any?) -> FlutterPlatformView {
    AirPlayButton(frame: frame)
  }
}

private final class AirPlayButton: NSObject, FlutterPlatformView {
  private let picker: AVRoutePickerView

  init(frame: CGRect) {
    picker = AVRoutePickerView(frame: frame)
    super.init()
    picker.tintColor = .white
    picker.activeTintColor = .cyan
    if #available(iOS 13.0, *) { picker.prioritizesVideoDevices = true }
  }

  func view() -> UIView { picker }
}


private final class SubtitlePicker: NSObject, UIDocumentPickerDelegate {
  private var pending: FlutterResult?

  func open(from controller: UIViewController?, reply: @escaping FlutterResult) {
    guard let controller = controller, pending == nil, controller.presentedViewController == nil else {
      reply(FlutterError(code: "picker", message: "暂时无法打开文件选择器", details: nil))
      return
    }
    pending = reply
    let dialog = UIDocumentPickerViewController(documentTypes: ["public.data"], in: .import)
    dialog.delegate = self
    controller.present(dialog, animated: true)
  }

  func documentPickerWasCancelled(_ controller: UIDocumentPickerViewController) {
    pending?(nil)
    pending = nil
  }

  func documentPicker(_ controller: UIDocumentPickerViewController, didPickDocumentsAt urls: [URL]) {
    defer { pending = nil }
    guard let url = urls.first,
          let size = try? url.resourceValues(forKeys: [.fileSizeKey]).fileSize,
          size <= 4 * 1024 * 1024, let bytes = try? Data(contentsOf: url) else {
      pending?(FlutterError(code: "file", message: "请选择可读取且不超过 4 MB 的字幕文件", details: nil))
      return
    }
    pending?(FlutterStandardTypedData(bytes: bytes))
  }
}
