# FFTV 1.1.1 · 正式版

## 直接下载

| 设备 | 安装包 | 安装说明 |
| --- | --- | --- |
| Android 手机、平板 | [下载 APK](https://github.com/790331416/FFTV/releases/download/v1.1.1/FFTV-1.1.1-Android.apk) | Android 10 及以上，支持与原版并存 |
| Android TV、安卓盒子 | [下载电视版 APK](https://github.com/790331416/FFTV/releases/download/v1.1.1/FFTV-1.1.1-Android-TV.apk) | Android 10 及以上，支持电视桌面和遥控器 |
| Windows 电脑 | [下载 EXE](https://github.com/790331416/FFTV/releases/download/v1.1.1/FFTV-1.1.1-Windows-x64.exe) | Windows x64，包含播放器和下载依赖 |
| Mac | [下载 DMG](https://github.com/790331416/FFTV/releases/download/v1.1.1/FFTV-1.1.1-macOS-arm64.dmg) | Apple Silicon，未公证 |
| iPhone、iPad | [下载未签名 IPA](https://github.com/790331416/FFTV/releases/download/v1.1.1/FFTV-1.1.1-iOS-unsigned.ipa) | ARM64，需签名后才能安装 |

[查看版本详情](https://github.com/790331416/FFTV/releases/tag/v1.1.1) · [下载 SHA-256 校验文件](https://github.com/790331416/FFTV/releases/download/v1.1.1/SHA256SUMS.txt)

**已安装 Android 预览版的用户**请下载[预览版专用升级包](https://github.com/790331416/FFTV/releases/download/v1.1.1/FFTV-1.1.1-Android-Preview.apk)，适用于 `com.ffvideo.fftv.preview`。请保留旧应用，避免卸载时丢失缓存。

安卓手机和 TV 的正式版从 1.1.1 开始使用独立包名和固定发布证书。可以和 1.1.0 试用版并存，缓存和观看记录不会自动跨应用迁移。Windows 安装程序未做代码签名。

## 检查更新

1.1.1 起，各端默认每天启动时检查一次 GitHub 正式版。可以在「设置」中关闭自动检查或点击「检查更新」。确认下载后请按系统提示安装。iPhone 和 iPad 仍需自行签名。

## 功能

Android 手机、平板与 Android TV 共用 Flutter 业务代码和 Media3 播放器。iPhone 与 iPad 共用一个 Flutter 应用，使用 AVPlayer。Windows 和 macOS 沿用 Qt 6 与 libmpv，源码位于发行仓库的 desktop 目录。

- 按来源和影片 ID 识别节目。历史、收藏、继续观看、按线路选集、每 40 集水平分组，平板横屏左右分栏。
- 移动版点画面中央播放或暂停，双击两侧快退或快进 10 秒。播放设置提供字幕和音轨选择、截图、系统画中画、倍速、定时暂停、片头片尾和广告过滤。字幕、音轨、截图及投屏受节目和设备支持情况影响。
- 安卓支持多集并行下载和分片重试。在线播放根据缓冲量调节下载并发，在支持的 Wi-Fi 点播源上预读分片。
- 安卓在线播放时，轻点画面，使用右上角的投屏按钮选择同一局域网中的 DLNA 设备。播放缓存也能投屏，电视将使用同一集的在线流。iOS 使用 AirPlay。
- 安卓优先使用 Wi-Fi 高清轨道，解码失败时可回退，提供兼容解码开关。电视支持有线网络。电视遥控器可使用确认、方向、返回、播放暂停和上下集媒体键。
- 默认仅 Wi-Fi 下载。Android 通知可打开对应剧集，iOS 使用系统后台会话。已完成的缓存优先播放并并行更新选集。自动下载最多排入后续 100 集，下一集优先，然后是窗口末集。播放到一半时窗口向前移动。
- 桌面端单击画面暂停，双击或按 F 切换全屏，Esc 还原。小窗支持自由拖动、缩放和置顶，开启图钉左侧的眼睛后移出暂停隐藏，移回恢复。
- 只使用你有权访问和缓存的内容。外部来源可用性会变化。

## 构建

请从上方的正式发布链接安装。自行构建和 Actions 里的安卓测试产物使用调试证书，无法覆盖已安装的正式包。

采用 Flutter 3.24.5、Dart 3.5.4、JDK 17、Android SDK 35。根目录执行以下检查。

```sh
flutter pub get --enforce-lockfile
flutter analyze --no-pub lib test
flutter test --no-pub
flutter test --no-pub --dart-define=TV=true
flutter build apk --release --no-shrink --no-pub --flavor mobile
flutter build apk --release --no-shrink --no-pub --flavor tv --dart-define=TV=true
```

iOS 在 macOS 上使用 Xcode 16、CocoaPods 和 Flutter，执行 `flutter build ios --no-codesign --release --no-pub`。签名分发需在 Runner 工程配置团队、证书和描述文件。

桌面端使用 CMake、Qt 6、libmpv 和 FFmpeg。Windows 云构建通过 MSYS2 UCRT64 和 Inno Setup 6 生成安装程序。Mac 通过 Homebrew、macdeployqt 和 hdiutil 生成映像。完整命令见 .github/workflows/ios.yml 与 desktop/packaging。

## 验证范围

自动化检查包含缓存窗口、Wi-Fi 限制、来源隔离、历史恢复、旧缓存索引、长剧集横向分组、下载多选、广告清单、HLS 续传和遥控按键。旧版文件读取需要原签名和原包名。正常手机包和电视包均不读取其他应用的私有文件。

- HLS 过滤基于标志、分段路径和时长精度。保留直播、加密和字节范围清单。未复刻原生安卓版的全部编码指纹探针。iOS 原生后台下载交给系统处理原始清单。
- 安卓下载随应用进程运行，强制关闭应用后需重新打开恢复队列。iOS 后台会话由系统调度。直播、独立音轨与部分受保护内容的离线能力有限。
- Windows 和 Mac 是独立的 Qt 客户端。移动端和桌面端交互、播放引擎和数据格式有差异。
- 构建成功不代表在每种设备上完成实测。签名后请核对横竖屏、实际解码、字幕、投屏、画中画、截图、断网续播、后台任务与通知跳转。
