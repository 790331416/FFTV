#include "VideoPlayerPage.h"
#include "../core/DownloadQueue.h"
#include "../player/MpvWidget.h"

#include <QFileDialog>
#include <QInputDialog>
#include <QMenu>
#include <QSettings>

namespace {
QVariant mediaTracks(mpv_handle* mpv)
{
    QVariantList tracks;
    mpv_node result{};
    if (mpv_get_property(mpv, "track-list", MPV_FORMAT_NODE, &result) < 0) return tracks;
    if (result.format == MPV_FORMAT_NODE_ARRAY) {
        for (int i = 0; i < result.u.list->num; ++i) {
            const auto& item = result.u.list->values[i];
            if (item.format != MPV_FORMAT_NODE_MAP) continue;
            QVariantMap track;
            for (int j = 0; j < item.u.list->num; ++j) {
                const auto& value = item.u.list->values[j];
                const auto key = QString::fromUtf8(item.u.list->keys[j]);
                if (value.format == MPV_FORMAT_STRING) track[key] = QString::fromUtf8(value.u.string);
                if (value.format == MPV_FORMAT_INT64) track[key] = static_cast<qlonglong>(value.u.int64);
                if (value.format == MPV_FORMAT_FLAG) track[key] = bool(value.u.flag);
            }
            tracks.append(track);
        }
    }
    mpv_free_node_contents(&result);
    return tracks;
}
}

void VideoPlayerPage::onSettingsButtonClicked()
{
    QMenu menu(this);
    menu.setStyleSheet(
        "QMenu { background: #132840; color: #f5f5f5; border: 1px solid #454545; padding: 4px; }"
        "QMenu::item { padding: 7px 24px; }"
        "QMenu::item:selected { background: #0865ed; color: white; }"
        "QMenu::item:disabled { color: #9a9a9a; }"
        "QMenu::separator { height: 1px; background: #454545; margin: 4px 8px; }");
    QSettings prefs;
    const auto group = showSettingsGroup();
    auto* speed = menu.addMenu(tr("倍速"));
    for (double value : {0.5, 0.75, 1.0, 1.25, 1.5, 2.0, 3.0}) {
        auto* action = speed->addAction(QString("%1×").arg(value));
        action->setCheckable(true);
        action->setChecked(qFuzzyCompare(value, m_playbackSpeed));
        connect(action, &QAction::triggered, this, [this, value, group] {
            QSettings().setValue(group + "speed", value);
            if (m_mpvWidget) applyPlaybackPreferences();
        });
    }
    auto* aspect = menu.addMenu(tr("画面比例"));
    const QList<QPair<QString, QByteArray>> ratios = {{tr("原始比例"), "-1"}, {tr("宽屏 16∶9"), "16:9"},
                                                     {tr("传统 4∶3"), "4:3"}};
    for (const auto& [label, value] : ratios) {
        auto* action = aspect->addAction(label);
        action->setCheckable(true);
        action->setChecked(prefs.value(group + "aspect", prefs.value("Playback/aspect", "-1")).toByteArray() == value);
        connect(action, &QAction::triggered, this, [this, value, group] {
            QSettings().setValue(group + "aspect", value);
            if (m_mpvWidget) applyPlaybackPreferences();
        });
    }
    auto* sleep = menu.addMenu(tr("定时暂停"));
    sleep->addAction(tr("关闭"), m_sleepTimer, &QTimer::stop);
    for (int minutes : {15, 30, 60}) {
        sleep->addAction(tr("%1 分钟").arg(minutes), this, [this, minutes] {
            m_sleepTimer->start(minutes * 60 * 1000);
        });
    }
    auto* skip = menu.addMenu(tr("片头跳过 / 片尾提前连播"));
    for (bool intro : {true, false}) {
        const QString label = intro ? tr("片头") : tr("片尾");
        skip->addAction(tr("%1 · %2 秒").arg(label).arg(intro ? m_introSeconds : m_outroSeconds), this, [this, intro, label, group] {
            bool ok = false;
            const int seconds = QInputDialog::getInt(this, label, tr("秒数（0 为关闭）"),
                intro ? m_introSeconds : m_outroSeconds, 0, 300, 1, &ok);
            if (!ok) return;
            QSettings().setValue(group + (intro ? "intro" : "outro"), seconds);
            if (m_mpvWidget) applyPlaybackPreferences();
        });
    }
    auto* mpv = m_mpvWidget ? m_mpvWidget->getMpvHandle() : nullptr;
    if (m_mediaLoaded && mpv) {
        const auto tracks = mediaTracks(mpv).toList();
        auto* sharpen = menu.addAction(tr("轻度锐化"));
        sharpen->setCheckable(true);
        sharpen->setChecked(prefs.value("Playback/sharpen", true).toBool());
        connect(sharpen, &QAction::triggered, this, [this](bool enabled) {
            QSettings().setValue("Playback/sharpen", enabled);
            applyPlaybackPreferences();
        });
        int64_t width = 0, height = 0;
        if (mpv_get_property(mpv, "width", MPV_FORMAT_INT64, &width) >= 0 &&
            mpv_get_property(mpv, "height", MPV_FORMAT_INT64, &height) >= 0 && width > 0 && height > 0)
            menu.addAction(tr("片源分辨率  %1 × %2").arg(width).arg(height))->setEnabled(false);
        auto* audio = menu.addMenu(tr("音轨"));
        auto* captions = menu.addMenu(tr("字幕"));
        captions->addAction(tr("关闭字幕"), this, [mpv] { mpv_set_property_string(mpv, "sid", "no"); });
        captions->addAction(tr("加载本地字幕…"), this, [this, mpv] {
            const QString file = QFileDialog::getOpenFileName(this, tr("选择字幕"), {},
                tr("字幕 (*.srt *.ass *.ssa *.vtt *.sub)"));
            if (file.isEmpty()) return;
            const QByteArray path = file.toUtf8();
            const char* command[] = {"sub-add", path.constData(), "select", nullptr};
            if (mpv_command(mpv, command) < 0) ui->playStatus->setText(tr("字幕加载失败"));
        });
        for (const auto& item : tracks) {
            const auto track = item.toMap();
            const auto type = track.value("type").toString();
            if (type != "audio" && type != "sub") continue;
            const auto id = track.value("id").toByteArray();
            auto label = track.value("title").toString().trimmed();
            if (label.isEmpty()) label = track.value("lang").toString();
            auto* action = (type == "audio" ? audio : captions)->addAction(
                label.isEmpty() ? tr("轨道 %1").arg(QString::fromLatin1(id)) : label);
            action->setCheckable(true);
            action->setChecked(track.value("selected").toBool());
            connect(action, &QAction::triggered, this, [mpv, id, type] {
                mpv_set_property_string(mpv, type == "audio" ? "aid" : "sid", id.constData());
            });
        }
    }
    menu.addSeparator();
    const auto key = currentEpisodeKey();
    if (!m_downloads->localFile(key).isEmpty()) {
        menu.addAction(tr("播放已缓存的本集"), this, [this] { playEpisode(m_currentEpisodeIndex); });
    } else {
        auto* download = menu.addAction(tr("缓存本集"), this, [this] {
            m_downloads->enqueue(m_currentVideo, m_currentSourceIndex, {m_currentEpisodeIndex},
                                 false, m_currentEpisodeIndex, m_totalSeconds);
        });
        download->setEnabled(!key.isEmpty() && !m_onlineMediaUrl.isEmpty());
    }
    menu.addAction(tr("缓存选集与下载管理"), this, &VideoPlayerPage::showDownloadSelection);
    menu.addAction(tr("重新加载本集"), this, [this] {
        m_resumePositionSec = m_currentSeconds;
        playEpisode(m_currentEpisodeIndex);
    });
    const QPoint anchor = ui->settingsButton->mapToGlobal(QPoint(ui->settingsButton->width(), 0));
    const QSize menuSize = menu.sizeHint();
    menu.exec(anchor - QPoint(menuSize.width(), menuSize.height()));
}
