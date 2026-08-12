// main.cpp
#include <QApplication>
#include <QMainWindow>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QFileDialog>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QStatusBar>
#include <QByteArray>
#include <QPixmap>
#include <QDesktopServices>
#include <QUrl>
#include <QStyleFactory>
#include <QDebug>
#include <algorithm>
#include <QtConcurrent>
#include <QFutureWatcher>
#include <QMenu>
#include <QAction>

extern "C" {
#include "video_grid.h"
}

// 在后台线程中生成PNG（避免阻塞UI）
static QByteArray generatePngInBackground(const QString &filePath) {
    unsigned char *data = nullptr;
    size_t size = 0;
    int ret = video_grid_generate_png(filePath.toUtf8().constData(),
                                       3, 3, &data, &size);
    if (ret != 0 || !data || size == 0) {
        return QByteArray();
    }
    QByteArray output(reinterpret_cast<const char *>(data), (int)size);
    free(data);
    return output;
}

// 用于排序的比较函数（按文件大小从大到小排序）
bool fileInfoLessThan(const QFileInfo &info1, const QFileInfo &info2) {
    return info1.size() > info2.size();
}

enum SizeFormat {
    SizeAuto = 0,   // 自动选择 B/KB/MB
    SizeByte = 1,   // 始终显示字节
    SizeKB   = 2,   // 始终显示 KB
    SizeMB   = 3    // 始终显示 MB
};

class Mp4SnapTool : public QMainWindow {
    Q_OBJECT

public:
    Mp4SnapTool(QWidget *parent = nullptr) : QMainWindow(parent) {
        initUI();
    }

private slots:
    void browseDirectory() {
        QString directory = QFileDialog::getExistingDirectory(
            this,
            "选择目录",
            pathInput->text().isEmpty() ? QDir::homePath() : pathInput->text()
        );

        if (!directory.isEmpty()) {
            pathInput->setText(directory);
            scanDirectory();
        }
    }

    void scanDirectory() {
        QString directory = pathInput->text().trimmed();

        if (directory.isEmpty()) {
            QMessageBox::warning(this, "警告", "请输入目录路径");
            return;
        }

        QDir dir(directory);
        if (!dir.exists()) {
            QMessageBox::warning(this, "警告", QString("目录不存在: %1").arg(directory));
            return;
        }

        try {
            fileList->setRowCount(0);
            
            QStringList filters;
            filters << "*.mp4" << "*.MP4";
            dir.setNameFilters(filters);
            dir.setFilter(QDir::Files | QDir::NoDotAndDotDot);
            
            QFileInfoList files = dir.entryInfoList();
            
            // 使用std::sort进行排序
            std::sort(files.begin(), files.end(), fileInfoLessThan);

            fileList->setRowCount(files.count());
            for (int i = 0; i < files.count(); ++i) {
                const QFileInfo &fileInfo = files.at(i);

                QTableWidgetItem *nameItem = new QTableWidgetItem(fileInfo.fileName());
                nameItem->setData(Qt::UserRole, fileInfo.absoluteFilePath());
                fileList->setItem(i, 0, nameItem);

                QTableWidgetItem *sizeItem = new QTableWidgetItem();
                sizeItem->setData(Qt::UserRole, fileInfo.size()); // 原始字节数
                sizeItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
                fileList->setItem(i, 1, sizeItem);
            }

            refreshSizeColumn();

            fileCountLabel->setText(QString("文件数量: %1").arg(files.count()));
            statusBar()->showMessage(QString("扫描完成: %1 个文件").arg(files.count()));

        } catch (...) {
            QMessageBox::critical(this, "错误", "扫描目录时发生错误");
        }
    }

    void onFileClicked(int row, int) {
        if (row < 0) return;
        QTableWidgetItem *nameItem = fileList->item(row, 0);
        if (!nameItem) return;
        QString filePath = nameItem->data(Qt::UserRole).toString();
        QString fileName = nameItem->text();
        QString fileInfo = getFileInfo(filePath);
        statusBar()->showMessage(QString("选中: %1 - %2").arg(fileName).arg(fileInfo));
    }

    void onFileDoubleClicked(int row, int) {
        if (row < 0) return;
        previewFile(row);
    }

    void onContextMenuRequested(const QPoint &pos) {
        QTableWidgetItem *item = fileList->itemAt(pos);
        if (!item) return;

        int row = item->row();
        fileList->selectRow(row);

        QMenu menu(this);
        QAction *previewAction = menu.addAction("预览");
        QAction *deleteAction = menu.addAction("删除");

        QAction *selected = menu.exec(fileList->viewport()->mapToGlobal(pos));
        if (selected == previewAction) {
            previewFile(row);
        } else if (selected == deleteAction) {
            deleteFile(row);
        }
    }

    void onHeaderClicked(int logicalIndex) {
        if (logicalIndex != 1) return; // 仅"大小"列头可切换
        sizeFormat = static_cast<SizeFormat>((sizeFormat + 1) % 4);
        refreshSizeColumn();
        updateSizeFormatLabel();
    }

private:
    QLineEdit *pathInput;
    QPushButton *browseButton;
    QPushButton *scanButton;
    QLabel *fileCountLabel;
    QLabel *sizeFormatLabel;
    QTableWidget *fileList;
    SizeFormat sizeFormat = SizeAuto;

    // 加载蒙板相关
    QWidget *loadingOverlay;
    QMovie *loadingMovie;

    void initUI() {
        setWindowTitle("MP4文件预览工具");
        setGeometry(100, 100, 800, 600);

        QWidget *centralWidget = new QWidget(this);
        setCentralWidget(centralWidget);

        QVBoxLayout *mainLayout = new QVBoxLayout(centralWidget);

        // 路径选择布局
        QHBoxLayout *pathLayout = new QHBoxLayout();

        QLabel *pathLabel = new QLabel("目录路径:");
        pathInput = new QLineEdit();
        pathInput->setPlaceholderText("请输入目录路径或点击浏览按钮选择...");

        browseButton = new QPushButton("浏览...");
        scanButton = new QPushButton("扫描");

        connect(browseButton, &QPushButton::clicked, this, &Mp4SnapTool::browseDirectory);
        connect(scanButton, &QPushButton::clicked, this, &Mp4SnapTool::scanDirectory);

        pathLayout->addWidget(pathLabel);
        pathLayout->addWidget(pathInput, 1);
        pathLayout->addWidget(browseButton);
        pathLayout->addWidget(scanButton);

        // 文件列表布局
        QVBoxLayout *fileListLayout = new QVBoxLayout();

        QHBoxLayout *infoLayout = new QHBoxLayout();
        fileCountLabel = new QLabel("文件数量: 0");
        sizeFormatLabel = new QLabel();
        sizeFormatLabel->setAlignment(Qt::AlignRight);
        infoLayout->addWidget(fileCountLabel);
        infoLayout->addStretch();
        infoLayout->addWidget(sizeFormatLabel);
        updateSizeFormatLabel();

        fileList = new QTableWidget();
        fileList->setColumnCount(2);
        fileList->setHorizontalHeaderLabels(QStringList() << "文件名" << "大小");
        fileList->setSelectionBehavior(QAbstractItemView::SelectRows);
        fileList->setEditTriggers(QAbstractItemView::NoEditTriggers);
        fileList->verticalHeader()->setVisible(false);
        fileList->horizontalHeader()->setStretchLastSection(false);
        fileList->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        fileList->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        fileList->setColumnWidth(1, 100);
        connect(fileList, &QTableWidget::cellClicked, this, &Mp4SnapTool::onFileClicked);
        connect(fileList, &QTableWidget::cellDoubleClicked, this, &Mp4SnapTool::onFileDoubleClicked);
        connect(fileList->horizontalHeader(), &QHeaderView::sectionClicked, this, &Mp4SnapTool::onHeaderClicked);
        fileList->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(fileList, &QTableWidget::customContextMenuRequested, this, &Mp4SnapTool::onContextMenuRequested);

        fileListLayout->addLayout(infoLayout);
        fileListLayout->addWidget(fileList);

        mainLayout->addLayout(pathLayout);
        mainLayout->addLayout(fileListLayout);

        // 创建加载蒙板（覆盖整个中央部件）
        loadingOverlay = new QWidget(centralWidget);
        loadingOverlay->setObjectName("loadingOverlay");
        loadingOverlay->setStyleSheet(
            "QWidget#loadingOverlay {"
            "    background-color: rgba(0, 0, 0, 150);"
            "}"
        );

        QVBoxLayout *overlayLayout = new QVBoxLayout(loadingOverlay);
        overlayLayout->setAlignment(Qt::AlignCenter);

        // 使用旋转文字动画的Label（不依赖外部gif）
        QLabel *loadingLabel = new QLabel(loadingOverlay);
        loadingLabel->setText("正在生成预览图，请稍候...");
        loadingLabel->setStyleSheet(
            "QLabel {"
            "    color: white;"
            "    font-size: 16px;"
            "    font-weight: bold;"
            "    background-color: rgba(40, 40, 40, 220);"
            "    padding: 30px 50px;"
            "    border-radius: 10px;"
            "}"
        );
        loadingLabel->setAlignment(Qt::AlignCenter);
        loadingLabel->setMinimumWidth(300);
        overlayLayout->addWidget(loadingLabel);

        loadingOverlay->hide();

        statusBar()->showMessage("准备就绪");
    }

    void showLoading() {
        loadingOverlay->setGeometry(centralWidget()->rect());
        loadingOverlay->raise();
        loadingOverlay->show();
        centralWidget()->update();
    }

    void hideLoading() {
        loadingOverlay->hide();
    }

    void previewFile(int row) {
        if (row < 0) return;
        QTableWidgetItem *nameItem = fileList->item(row, 0);
        if (!nameItem) return;
        QString filePath = nameItem->data(Qt::UserRole).toString();
        QString fileName = nameItem->text();

        showLoading();
        statusBar()->showMessage(QString("正在生成预览: %1 ...").arg(fileName));

        QFutureWatcher<QByteArray> *watcher = new QFutureWatcher<QByteArray>(this);
        QFuture<QByteArray> future = QtConcurrent::run(generatePngInBackground, filePath);
        watcher->setFuture(future);

        connect(watcher, &QFutureWatcher<QByteArray>::finished, this, [this, watcher, filePath, fileName]() {
            QByteArray pngData = watcher->result();
            watcher->deleteLater();

            hideLoading();

            showImageFromBinary(filePath, pngData, fileName);
            scanDirectory();
        });
    }

    void deleteFile(int row) {
        if (row < 0) return;
        QTableWidgetItem *nameItem = fileList->item(row, 0);
        if (!nameItem) return;
        QString filePath = nameItem->data(Qt::UserRole).toString();
        QString fileName = nameItem->text();

        QMessageBox::StandardButton reply = QMessageBox::question(
            this, "确认删除",
            QString("确定要删除文件:\n%1\n\n该操作将移动到回收站。").arg(fileName),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No
        );

        if (reply == QMessageBox::Yes) {
            deleteFileToTrash(filePath);
            scanDirectory();
        }
    }

    void updateSizeFormatLabel() {
        QString text;
        switch (sizeFormat) {
            case SizeAuto: text = "大小格式: 自动 (点击表头切换)"; break;
            case SizeByte: text = "大小格式: Byte"; break;
            case SizeKB:   text = "大小格式: KB"; break;
            case SizeMB:   text = "大小格式: MB"; break;
        }
        sizeFormatLabel->setText(text);
    }

    QString formatSize(qint64 size) {
        switch (sizeFormat) {
            case SizeByte:
                return QString("%1 B").arg(size);
            case SizeKB:
                return QString("%1 KB").arg(size / 1024.0, 0, 'f', 2);
            case SizeMB:
                return QString("%1 MB").arg(size / (1024.0 * 1024.0), 0, 'f', 2);
            case SizeAuto:
            default:
                if (size < 1024) {
                    return QString("%1 B").arg(size);
                } else if (size < 1024 * 1024) {
                    return QString("%1 KB").arg(size / 1024.0, 0, 'f', 2);
                } else {
                    return QString("%1 MB").arg(size / (1024.0 * 1024.0), 0, 'f', 2);
                }
        }
    }

    void refreshSizeColumn() {
        for (int i = 0; i < fileList->rowCount(); ++i) {
            QTableWidgetItem *sizeItem = fileList->item(i, 1);
            if (!sizeItem) continue;
            qint64 size = sizeItem->data(Qt::UserRole).toLongLong();
            sizeItem->setText(formatSize(size));
        }
    }

    void deleteFileToTrash(const QString &filePath) {
        QFile file(filePath);
        if (file.exists()) {
            // 更安全的删除方式：使用系统回收站功能
            #ifdef Q_OS_WIN
                // Windows系统使用移动文件到回收站的方式
                QString trashPath = QDir::homePath() + "/.local/share/Trash/files/" + QFileInfo(filePath).fileName();
                if (QFile::copy(filePath, trashPath)) {
                    file.remove();
                    qDebug() << "文件已移动到回收站:" << filePath;
                } else {
                    qDebug() << "删除失败:" << filePath;
                }
            #elif defined(Q_OS_LINUX)
                if (!file.moveToTrash()) {
                    qDebug() << "移动失败:" << filePath << "-" << file.errorString();
                } else {
                    qDebug() << "移动成功:" << filePath;
                }
            #else
                // 其他系统：提示用户手动删除
                QMessageBox::warning(this, "删除文件", 
                    QString("出于安全考虑，请手动删除文件:\n%1").arg(filePath));
            #endif
        } else {
            qDebug() << "文件不存在:" << filePath;
        }
    }

    void showImageFromBinary(const QString &filePath, const QByteArray &binaryData, const QString &title) {
        if (binaryData.isEmpty()) {
            QMessageBox::warning(this, "错误", "无法生成预览图像");
            return;
        }

        QPixmap pixmap;
        if (!pixmap.loadFromData(binaryData)) {
            QMessageBox errorMsg;
            errorMsg.setIcon(QMessageBox::Critical);
            errorMsg.setWindowTitle("错误");
            errorMsg.setText("无法加载图像数据");
            errorMsg.setInformativeText("请检查数据是否为有效的PNG格式");
            errorMsg.exec();
            return;
        }

        QMessageBox msgBox;
        msgBox.setWindowTitle(title);

        QPixmap scaledPixmap = pixmap.scaled(800, 800, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        msgBox.setIconPixmap(scaledPixmap);

        msgBox.addButton(QMessageBox::No);
        QPushButton *delBtn = msgBox.addButton("删除", QMessageBox::ActionRole);
        
        // 设置删除按钮样式
        delBtn->setStyleSheet(
            "QPushButton {"
            "    min-width: 60px;"
            "    min-height: 25px;"
            "    color: red;"
            "    font-weight: bold;"
            "    background-color: white;"
            "    border: 1px solid #ccc;"
            "    border-radius: 3px;"
            "}"
            "QPushButton:hover {"
            "    background-color: #ffe6e6;"
            "    border-color: #ff9999;"
            "}"
            "QPushButton:pressed {"
            "    background-color: #ffcccc;"
            "}"
        );

        msgBox.exec();

        if (msgBox.clickedButton() == delBtn) {
            qDebug() << "删除文件:" << filePath;
            deleteFileToTrash(filePath);
        }
    }

    QString getFileInfo(const QString &filePath) {
        QFileInfo fileInfo(filePath);
        if (fileInfo.exists()) {
            return QString("大小: %1").arg(formatSize(fileInfo.size()));
        }
        return "大小: 未知";
    }
};

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    
    app.setStyle(QStyleFactory::create("Fusion"));
    
    Mp4SnapTool window;
    window.show();
    
    return app.exec();
}

#include "main.moc"
