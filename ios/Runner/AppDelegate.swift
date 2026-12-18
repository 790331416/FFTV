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
