# FFTV Mobile 1.0.0

Flutter 手机和平板客户端，共用 Dart 业务代码。Android 包名和 iOS Bundle ID 均为 `com.ffvideo.fftv`。旧 Android 应用为 `com.ffvideo.app`，两个应用的数据库、历史和缓存互相独立。要保留旧缓存，请保留原应用及其数据。

## 构建

本次使用 Flutter 3.24.5、Dart 3.5.4、JDK 17、Android SDK 35。项目使用 Gradle Wrapper 和锁定的 Dart 依赖。在 mobile 目录执行

```sh
flutter pub get
flutter analyze
flutter test
flutter build apk --release --no-shrink --target-platform=android-arm,android-arm64,android-x64
```

本地 Android 试用包使用调试证书签名。上架前需配置发布签名。原生 Android 版保持原构建方式。

在装有 Flutter、Xcode、CocoaPods 的 Mac 上执行

```sh
flutter pub get
cd ios
pod install
cd ..
flutter build ios --no-codesign
open ios/Runner.xcworkspace
```

在 Xcode 中为 Runner 选择可用的开发团队并确认 Bundle ID，再在 iPhone 和 iPad 上运行。分发前先配置签名和证书，再执行 `flutter build ipa --release`。Windows 上仅检查了项目配置和插件注册，未编译、签名或运行 iOS 应用。

## 功能与边界

- 发现、选源、搜索、详情、历史和收藏使用同一套代码。影片按来源和站内 ID 识别，缓存进一步区分线路和剧集。
- 播放页上方显示片名和集数。点中间播放或暂停，双击左右区域快退或快进 10 秒。每 40 集一组，横向选择分组。可设置倍速、跳片头片尾、连播、定时暂停和画面铺满。横屏平板支持视频和选集并排。
- 下载管理默认仅 Wi-Fi，可单集暂停、全部暂停、失败重试、滑动多选删除。自动缓存默认关闭，开启后最多排入后续 100 集，优先下一集再优先窗口末集，当前集过半后窗口向前移动。已经下载的集不会因窗口移动而被删除。
- 优先打开本机缓存，同步刷新来源详情。支持常规文件和点播 HLS，清单不变时复用已完成分段。直播、独立音轨、按字节范围取片以及 SAMPLE-AES 暂不支持离线。文件型下载中断后会重新下载该文件。
- Android 提供前台下载通知和按剧集跳转。传输仍运行在 Flutter 进程中，应用被强制关闭后需重开恢复队列。iOS 尚无原生后台下载调度。安卓投屏使用 DLNA 直链，电视需能访问该链接。iOS 使用系统 AirPlay 选择器。
- 当前版尚未迁移旧版的广告分片识别、字幕轨道选择、截图、系统画中画和旧缓存导入。第三方来源、硬件解码、投屏、通知跳转和网络切换需按设备实测。

## 检查

`test/mobile_test.dart` 覆盖来源隔离、自动缓存、Wi-Fi 策略、历史恢复、五种屏幕尺寸的导航和选集、下载多选。运行 `test/offline_test.dart` 时可额外设置环境变量 `FFTV_HLS_FIXTURE` 和 `FFTV_FFPROBE`。样片目录包含 high.m3u8、0.ts、1.ts，FFprobe 路径指向本地可执行文件。测试会模拟第二段失败、续传，停掉源站后用本地地址读取，不会访问已安装应用的缓存。

## 真机验收

1. 打开首页，搜索一部长剧。核对片名与集数，滑动分组切集、手动暂停和续播，再切换横竖屏。
2. 在 Wi-Fi 下下载两集，检查 Android 通知的片名、集数和进度。点通知进入对应下载分组。切换移动网络后，确认默认策略下下载停住。
3. 关网重开，分别从历史、下载分组进入同一集。验证本地播放、拖动进度、下一集及返回路径。
4. 在同一局域网验证投屏。仅从下载管理中删除本次创建的测试条目。

