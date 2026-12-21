cmake_minimum_required(VERSION 3.16)
project(FFVideo VERSION 1.1.1 LANGUAGES CXX)

# 设置 C++ 标准
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 查找 Qt6 组件
find_package(Qt6 REQUIRED COMPONENTS Core Widgets Network)

# 自动处理 Qt 的 moc、uic、rcc
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOUIC_SEARCH_PATHS ${CMAKE_CURRENT_SOURCE_DIR}/ui)
set(CMAKE_AUTORCC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

# 包含目录
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/src
                    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
                    ${CMAKE_CURRENT_SOURCE_DIR}/src/data
                    ${CMAKE_CURRENT_SOURCE_DIR}/src/network)

# mpv 库路径
find_path(MPV_INCLUDE_DIR mpv/client.h HINTS "${MPV_ROOT}/include" REQUIRED)
find_library(MPV_LIBRARY NAMES mpv libmpv.dll.a HINTS "${MPV_ROOT}" "${MPV_ROOT}/lib" REQUIRED)

# 源文件
set(SOURCES
    src/main.cpp
    src/ui/MainWindow.cpp
    src/ui/MainWindowDiscovery.cpp
    src/ui/MainWindowControls.cpp
    src/ui/MainWindowHistory.cpp
    src/ui/MainWindowDownloads.cpp
    src/ui/DownloadsDialog.cpp
    src/ui/HistorySidebar.cpp
    src/ui/SettingsSidebar.cpp
    src/ui/ReleaseUpdates.cpp
    src/ui/SearchResultsPage.cpp
    src/ui/VideoDetailDialog.cpp
    src/ui/VideoPlayerPage.cpp
    src/ui/VideoPlayerPageWindow.cpp
    src/ui/VideoPlayerPageOverlay.cpp
    src/ui/VideoPlayerPageEpisodes.cpp
    src/ui/VideoPlayerPageTools.cpp
    src/ui/VideoPlayerPageRecovery.cpp
    src/ui/VideoPlayerPageDownloads.cpp
    src/ui/VideoPlayerPageMenu.cpp
    src/data/HistoryItem.cpp
    src/data/HistoryManager.cpp
    src/core/VideoManager.cpp
    src/core/ConfigManager.cpp
    src/core/DoubanManager.cpp
    src/core/SearchHistoryManager.cpp
    src/core/ApiClient.cpp
    src/core/EpisodeDownloadStore.cpp
    src/core/DownloadQueue.cpp
    src/core/DownloadQueueState.cpp
    src/player/MpvWidget.cpp
    src/player/PlaybackUrlResolver.cpp
)

# 头文件
set(HEADERS
    src/ui/MainWindow.h
    src/ui/DownloadsDialog.h
    src/ui/HistorySidebar.h
    src/ui/SettingsSidebar.h
    src/ui/SearchResultsPage.h
    src/ui/VideoDetailDialog.h
    src/ui/VideoPlayerPage.h
    src/data/HistoryItem.h
    src/data/HistoryManager.h
    src/data/VideoItem.h
    src/models/DoubanItem.h
    src/core/VideoManager.h
    src/core/ConfigManager.h
    src/core/DoubanManager.h
    src/core/SearchHistoryManager.h
    src/core/ApiClient.h
    src/core/EpisodeDownloadStore.h
    src/core/DownloadQueue.h
    src/player/MpvWidget.h
    src/player/PlaybackUrlResolver.h
)

# UI 文件
set(UI_FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/MainWindow.ui
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/SettingsSidebar.ui
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/HistorySidebar.ui
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/SearchResultsPage.ui
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/VideoDetailDialog.ui
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/VideoPlayerPage.ui
)

# Qt 资源文件
set(RESOURCES ${CMAKE_CURRENT_SOURCE_DIR}/resources.qrc)

# Windows 应用图标资源
if(WIN32)
    set(WIN_RC ${CMAKE_CURRENT_SOURCE_DIR}/app.rc)
endif()

# 创建可执行文件
add_executable(FFVideo WIN32 MACOSX_BUNDLE ${SOURCES} ${HEADERS} ${UI_FILES} ${RESOURCES} ${WIN_RC})
target_include_directories(FFVideo PRIVATE ${MPV_INCLUDE_DIR})
target_compile_definitions(FFVideo PRIVATE FFTV_VERSION="${PROJECT_VERSION}")

# 链接 Qt 库和 mpv
target_link_libraries(FFVideo 
    Qt6::Core 
    Qt6::Widgets 
    Qt6::Network
    ${MPV_LIBRARY}
)
if(WIN32)
    target_link_libraries(FFVideo iphlpapi ws2_32)
elseif(APPLE)
    set_target_properties(FFVideo PROPERTIES MACOSX_BUNDLE_GUI_IDENTIFIER com.ffvideo.desktop
        MACOSX_BUNDLE_BUNDLE_NAME FFTV MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})
endif()

# 设置输出目录
set_target_properties(FFVideo PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
)
