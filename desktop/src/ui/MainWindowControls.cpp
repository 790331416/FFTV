#include "MainWindow.h"
#include <QHBoxLayout>

void MainWindow::setupWindowControls()
{
    QString btnStyle =
        "QPushButton { background: transparent; color: #a5bad1; font-size: 16px; "
        "border: none; width: 36px; height: 28px; }"
        "QPushButton:hover { background: rgba(255,255,255,0.1); color: white; }";
    QString closeBtnStyle =
        "QPushButton { background: transparent; color: #a5bad1; font-size: 16px; "
        "border: none; width: 36px; height: 28px; }"
        "QPushButton:hover { background: #e81123; color: white; }";

    m_btnMinimize = new QPushButton("—", this);
    m_btnMinimize->setStyleSheet(btnStyle);
    m_btnMinimize->setFixedSize(36, 28);
    m_btnMinimize->setCursor(Qt::ArrowCursor);
    connect(m_btnMinimize, &QPushButton::clicked, this, &QMainWindow::showMinimized);

    m_btnMaximize = new QPushButton("☐", this);
    m_btnMaximize->setStyleSheet(btnStyle);
    m_btnMaximize->setFixedSize(36, 28);
    m_btnMaximize->setCursor(Qt::ArrowCursor);
    connect(m_btnMaximize, &QPushButton::clicked, this, [this]() {
        if (isMaximized()) {
            showNormal();
            m_btnMaximize->setText("☐");
        } else {
            showMaximized();
            m_btnMaximize->setText("❐");
        }
    });

    m_btnClose = new QPushButton("✕", this);
    m_btnClose->setStyleSheet(closeBtnStyle);
    m_btnClose->setFixedSize(36, 28);
    m_btnClose->setCursor(Qt::ArrowCursor);
    connect(m_btnClose, &QPushButton::clicked, this, &QMainWindow::close);

    // 左上角应用图标+名称组合
    m_appIconLabel = new QLabel(this);  // 用作容器的占位，实际内容由子控件显示
    m_appIconLabel->setFixedSize(95, 28);
    m_appIconLabel->setStyleSheet("QLabel { background: transparent; border: none; }");

    auto* iconLayout = new QHBoxLayout(m_appIconLabel);
    iconLayout->setContentsMargins(2, 0, 2, 0);
    iconLayout->setSpacing(4);

    auto* iconImg = new QLabel(m_appIconLabel);
    QPixmap iconPix(":/favicon_64.ico");
    iconImg->setPixmap(iconPix.scaled(20, 20, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    iconImg->setFixedSize(20, 20);
    iconImg->setStyleSheet("QLabel { background: transparent; border: none; }");

    auto* iconText = new QLabel("FFTV", m_appIconLabel);
    iconText->setStyleSheet("QLabel { background: transparent; border: none; color: #60ccff; font-size: 14px; font-weight: bold; }");
    iconText->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);

    iconLayout->addWidget(iconImg);
    iconLayout->addWidget(iconText);
    iconLayout->setAlignment(Qt::AlignVCenter);
    m_btnClose->setAccessibleName(tr("关闭"));
    m_btnMinimize->setAccessibleName(tr("最小化"));
    m_btnMaximize->setAccessibleName(tr("最大化或还原"));
#ifdef Q_OS_MACOS
    auto trafficLight = [](QPushButton* button, const char* color) {
        button->setFixedSize(14,14);
        button->setToolTip(button->accessibleName());
        button->setStyleSheet(QString("QPushButton {border:none; background:%1; color:transparent;"
            "border-radius:7px; font-size:9px;} QPushButton:hover{color:#253247;}").arg(color));
    };
    trafficLight(m_btnClose,"#ff6059");
    trafficLight(m_btnMinimize,"#ffbd44");
    trafficLight(m_btnMaximize,"#28c840");
#endif
}

void MainWindow::positionWindowControls(int w)
{
#ifdef Q_OS_MACOS
    m_btnClose->move(12,11);
    m_btnMinimize->move(34,11);
    m_btnMaximize->move(56,11);
    m_appIconLabel->move(81,3);
    m_appIconLabel->setFixedWidth(w>=370?95:0);
#else
    m_btnClose->move(w - 36, 0);
    m_btnMaximize->move(w - 72, 0);
    m_btnMinimize->move(w - 108, 0);
    m_appIconLabel->move(10, 3);
    m_appIconLabel->setFixedWidth(w >= 295 ? 95 : w >= 224 ? 24 : 0);
#endif
}
