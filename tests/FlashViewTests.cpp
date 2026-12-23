#include "FlashViewStyle.h"
#include "ImageViewer.h"
#include "MainWindow.h"
#include "MediaUtils.h"
#include "ThemeManager.h"
#include "SettingsDialog.h"
#include "ThumbnailBar.h"
#include "VideoPlayer.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QListView>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMovie>
#include <QPainter>
#include <QProcess>
#include <QSaveFile>
#include <QScrollBar>
#include <QSettings>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QWheelEvent>

#ifdef FLASHVIEW_HAVE_PREVIEWER
#include "PreviewWindow.h"
#include "PreviewerService.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QScreen>
#include <QUrl>

// Captures the D-Bus signal the preview sends back to the file manager.
class SelectionEventRecorder : public QObject
{
    Q_OBJECT

public:
    QVector<uint> directions;

public slots:
    void record(uint direction) { directions.append(direction); }
};
#endif

class FlashViewTests : public QObject
{
    Q_OBJECT

public:
    static void initMain();

private slots:
    void initTestCase();
    void recognizesFormatsAndUsesNaturalOrder();
    void imageViewerClearsStaleContentOnDecodeFailure();
    void animatedGifAdvancesFrames();
    void fitToWindowNeverUpscalesSmallImages();
    void interpolationModesRemainResponsive();
    void wheelZoomSettingWorksInsideTheViewer();
    void thumbnailsLoadProgressively();
    void mainWindowTracksFolderChanges();
    void explicitlyOpenedHiddenFileIsTheDeleteTarget();
    void deleteConfirmationPreservesAReplacementFile();
    void reloadsChangedPixelsWithPreservedSizeAndTime();
    void browsingOrderFollowsTheChosenSortKey();
    void deleteKeyRemovesTheFileAndShowsTheNextOne();
    void toolbarActionsHaveClearVisualSemantics();
    void fullscreenKeepsShortcutsWorking();
    void defaultShortcutsMatchTheDocumentation();
    void clickingDoesNotStealNavigationKeys();
    void opensImagesAboveQtsDefaultAllocationLimit();
    void settingsRejectShortcutsOwnedByFixedActions();
    void settingsThemeChangeUsesItsOwnBackground();
    void ambiguousVideoSuffixesAreCheckedByContent();
    void folderRefreshKeepsExistingThumbnails();
    void closingAfterVideoPlaybackIsClean();
    void imagesRenderAtDeviceResolution_data();
    void imagesRenderAtDeviceResolution();
    void svgZoomRendersAtDeviceResolution();
    void fittingUsesTheWholeViewWithoutScrollBars();
#ifdef FLASHVIEW_HAVE_PREVIEWER
    void previewShowsFittingImagesUnscaled();
    void previewOpensOnTheScreenWithThePointer();
    void previewWindowKeepsUserPositionAcrossFiles();
    void previewServiceFollowsWindowManagerClose();
    void previewServiceAnswersTheFileManager();
    void previewServiceDegradesInsteadOfFailing();
#endif
    void generateDocumentationScreenshots();

private:
    QTemporaryDir m_settingsDirectory;
};

void FlashViewTests::initMain()
{
    // QTest calls this before QApplication, including when a single test is
    // run directly. On Linux, Qt uses a volume-level trash for files outside
    // the home filesystem, even when XDG_DATA_HOME is on that volume.
    static QTemporaryDir data(QDir::homePath() + QStringLiteral("/.flashview-test-data-XXXXXX"));
    if (!data.isValid() || !qputenv("XDG_DATA_HOME", QFile::encodeName(data.path())))
        qFatal("Could not create a private data directory for the tests");
}

void FlashViewTests::initTestCase()
{
    QVERIFY(m_settingsDirectory.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(
        QSettings::IniFormat, QSettings::UserScope, m_settingsDirectory.path());
    QCoreApplication::setOrganizationName(QStringLiteral("FlashViewTests"));
    QCoreApplication::setApplicationName(QStringLiteral("FlashViewTests"));
    qApp->setStyle(new FlashViewStyle);
}

void FlashViewTests::recognizesFormatsAndUsesNaturalOrder()
{
    QVERIFY(MediaUtils::isImageFile(QStringLiteral("holiday.JpG")));
    QVERIFY(MediaUtils::isVideoFile(QStringLiteral("clip.WEBM")));
    QVERIFY(!MediaUtils::isSupportedFile(QStringLiteral("notes.txt")));
    QVERIFY(MediaUtils::imageExtensions().contains(QStringLiteral("png")));

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString disguisedPath = directory.filePath(QStringLiteral("image.data"));
    QImage disguised(3, 2, QImage::Format_RGB32);
    disguised.fill(Qt::cyan);
    QVERIFY(disguised.save(disguisedPath, "PNG"));
    QVERIFY(MediaUtils::isImageFile(disguisedPath));

    QStringList names = {
        QStringLiteral("image10.png"),
        QStringLiteral("image2.png"),
        QStringLiteral("image1.png")
    };
    MediaUtils::naturalSort(names);
    QCOMPARE(names, QStringList({
        QStringLiteral("image1.png"),
        QStringLiteral("image2.png"),
        QStringLiteral("image10.png")
    }));
}

void FlashViewTests::imageViewerClearsStaleContentOnDecodeFailure()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    const QString validPath = directory.filePath(QStringLiteral("valid.png"));
    QImage image(64, 48, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(74, 128, 224));
    QVERIFY(image.save(validPath));

    const QString brokenPath = directory.filePath(QStringLiteral("broken.png"));
    QFile brokenFile(brokenPath);
    QVERIFY(brokenFile.open(QIODevice::WriteOnly));
    QCOMPARE(brokenFile.write("not an image"), qint64(12));
    brokenFile.close();

    ImageViewer viewer;
    QVERIFY(viewer.loadImage(validPath));
    QVERIFY(viewer.hasImage());
    QCOMPARE(viewer.imageSize(), QSize(64, 48));

    QVERIFY(!viewer.loadImage(brokenPath));
    QVERIFY(!viewer.hasImage());
    QVERIFY(viewer.currentFile().isEmpty());
    QCOMPARE(viewer.imageSize(), QSize());
}

void FlashViewTests::animatedGifAdvancesFrames()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    // A looped 1x1 GIF with two independently timed frames.
    const QByteArray gif = QByteArray::fromHex(
        "47494638396101000100800000000000ffffff"
        "21ff0b4e45545343415045322e300301000000"
        "21f90400050000002c0000000001000100000202440100"
        "21f90400050000002c00000000010001000002024c0100"
        "3b");
    QFile file(directory.filePath(QStringLiteral("animated.gif")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(gif), gif.size());
    file.close();

    ImageViewer viewer;
    QVERIFY(viewer.loadImage(file.fileName()));
    auto *movie = viewer.findChild<QMovie *>();
    QVERIFY(movie);
    QVERIFY(movie->isValid());
    QCOMPARE(movie->state(), QMovie::Paused);
    viewer.show();
    QTRY_VERIFY_WITH_TIMEOUT(movie->currentFrameNumber() >= 1, 1000);
    QVERIFY(viewer.hasImage());
    QCOMPARE(viewer.imageSize(), QSize(1, 1));

    viewer.hide();
    QCOMPARE(movie->state(), QMovie::Paused);
    const int hiddenFrame = movie->currentFrameNumber();
    QTest::qWait(125);
    QCOMPARE(movie->currentFrameNumber(), hiddenFrame);
    viewer.show();
    QCOMPARE(movie->state(), QMovie::Running);
    QTRY_VERIFY_WITH_TIMEOUT(movie->currentFrameNumber() != hiddenFrame, 1000);
}

void FlashViewTests::fitToWindowNeverUpscalesSmallImages()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    const QString smallPath = directory.filePath(QStringLiteral("small.png"));
    QImage small(80, 60, QImage::Format_RGB32);
    small.fill(Qt::cyan);
    QVERIFY(small.save(smallPath));

    const QString largePath = directory.filePath(QStringLiteral("large.png"));
    QImage large(1600, 1200, QImage::Format_RGB32);
    large.fill(Qt::blue);
    QVERIFY(large.save(largePath));

    ImageViewer viewer;
    viewer.resize(400, 300);
    viewer.show();

    QVERIFY(viewer.loadImage(smallPath));
    QTRY_COMPARE_WITH_TIMEOUT(viewer.currentScale(), 1.0, 500);

    viewer.zoomIn();
    QTRY_VERIFY_WITH_TIMEOUT(viewer.currentScale() > 1.0, 500);

    QVERIFY(viewer.loadImage(largePath));
    QTRY_VERIFY_WITH_TIMEOUT(viewer.currentScale() < 1.0, 500);
}

void FlashViewTests::interpolationModesRemainResponsive()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString imagePath = directory.filePath(QStringLiteral("sample.png"));
    QImage image(96, 64, QImage::Format_RGB32);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            image.setPixelColor(x, y, QColor(x * 2, y * 3, (x + y) * 2));
    }
    QVERIFY(image.save(imagePath));

    ImageViewer viewer;
    viewer.resize(480, 320);
    viewer.show();
    QVERIFY(viewer.loadImage(imagePath));
    QTRY_COMPARE_WITH_TIMEOUT(viewer.currentScale(), 1.0, 500);

    viewer.setInterpolationMode(ImageViewer::InterpolationMode::Nearest);
    QVERIFY(!(viewer.renderHints() & QPainter::SmoothPixmapTransform));
    viewer.setInterpolationMode(ImageViewer::InterpolationMode::Smooth);
    QVERIFY(viewer.renderHints() & QPainter::SmoothPixmapTransform);

    viewer.zoomIn();
    QTRY_VERIFY_WITH_TIMEOUT(viewer.currentScale() > 1.0, 500);
    QTRY_VERIFY_WITH_TIMEOUT(([&viewer, &image] {
        const QList<QGraphicsItem *> items = viewer.scene()->items();
        if (items.isEmpty())
            return false;
        auto *pixmapItem = qgraphicsitem_cast<QGraphicsPixmapItem *>(items.first());
        return pixmapItem && pixmapItem->pixmap().width() > image.width();
    }()), 1500);
    QCOMPARE(viewer.imageSize(), image.size());

    const QString pixelArtPath = directory.filePath(QStringLiteral("pixel-art.png"));
    QImage pixelArt(32, 32, QImage::Format_RGB32);
    pixelArt.fill(Qt::magenta);
    QVERIFY(pixelArt.save(pixelArtPath));
    viewer.setInterpolationMode(ImageViewer::InterpolationMode::Auto);
    QVERIFY(viewer.loadImage(pixelArtPath));
    viewer.zoomIn();
    QTRY_VERIFY_WITH_TIMEOUT(viewer.currentScale() > 1.0, 500);
    QVERIFY(!(viewer.renderHints() & QPainter::SmoothPixmapTransform));
}

void FlashViewTests::wheelZoomSettingWorksInsideTheViewer()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    const QString imagePath = directory.filePath(QStringLiteral("zoom.png"));
    QImage image(400, 300, QImage::Format_RGB32);
    image.fill(Qt::white);
    QVERIFY(image.save(imagePath));

    ImageViewer viewer;
    viewer.resize(300, 220);
    viewer.show();
    QVERIFY(viewer.loadImage(imagePath));
    QTest::qWait(30);
    const double before = viewer.currentScale();

    viewer.setWheelZoomEnabled(true);
    QWheelEvent wheel(
        QPointF(120, 100), QPointF(120, 100),
        QPoint(), QPoint(0, 120),
        Qt::NoButton, Qt::NoModifier,
        Qt::NoScrollPhase, false);
    QApplication::sendEvent(viewer.viewport(), &wheel);

    QVERIFY(viewer.currentScale() > before);
    QVERIFY(wheel.isAccepted());
}

void FlashViewTests::thumbnailsLoadProgressively()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    QStringList names;
    for (int i = 0; i < 3; ++i) {
        const QString name = QStringLiteral("thumb%1.png").arg(i);
        QImage image(320 + i * 10, 180 + i * 10, QImage::Format_RGB32);
        image.fill(QColor::fromHsv(i * 80, 180, 220));
        QVERIFY(image.save(directory.filePath(name)));
        names.append(name);
    }

    ThumbnailBar bar;
    bar.setDirectory(directory.path(), names);
    auto *view = bar.findChild<QListView *>();
    QVERIFY(view);
    auto *model = qobject_cast<QStandardItemModel *>(view->model());
    QVERIFY(model);
    QCOMPARE(model->rowCount(), names.size());

    for (int row = 0; row < names.size(); ++row) {
        QTRY_VERIFY_WITH_TIMEOUT(
            !model->item(row)->data(Qt::DecorationRole).value<QIcon>().isNull(),
            3000);
    }
}

void FlashViewTests::mainWindowTracksFolderChanges()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    QImage image(80, 60, QImage::Format_RGB32);
    image.fill(QColor(74, 128, 224));
    const QString image2 = directory.filePath(QStringLiteral("image2.png"));
    const QString image10 = directory.filePath(QStringLiteral("image10.png"));
    QVERIFY(image.save(image10));
    QVERIFY(image.save(image2));

    MainWindow window;
    window.openDirectory(directory.path());
    auto *viewer = window.findChild<ImageViewer *>();
    auto *thumbnailBar = window.findChild<ThumbnailBar *>();
    QVERIFY(viewer);
    QVERIFY(thumbnailBar);
    QVERIFY(viewer->currentFile().endsWith(QStringLiteral("image2.png")));

    QVERIFY(QFile::remove(image2));
    QTRY_VERIFY_WITH_TIMEOUT(
        viewer->currentFile().endsWith(QStringLiteral("image10.png")), 3000);

    QVERIFY(QFile::remove(image10));
    QTRY_VERIFY_WITH_TIMEOUT(!viewer->hasImage(), 3000);
    QCOMPARE(thumbnailBar->currentIndex(), -1);
}

void FlashViewTests::explicitlyOpenedHiddenFileIsTheDeleteTarget()
{
    QTemporaryDir directory(QDir(qEnvironmentVariable("XDG_DATA_HOME")).filePath("media-XXXXXX"));
    QVERIFY(directory.isValid());
    QDir root(directory.path());
    QVERIFY(root.mkdir("other"));
    QImage image(16, 16, QImage::Format_RGB32);
    image.fill(Qt::cyan);
    const QString previous = root.filePath("previous.png");
    const QString selected = root.filePath("other/.selected.png");
    const QString neighbor = root.filePath("other/neighbor.png");
    const QString unrelated = root.filePath("other/.unrelated.png");
    for (const QString &path : {previous, selected, neighbor, unrelated})
        QVERIFY(image.save(path));

    MainWindow window;
    window.openFile(previous);
    window.openFile(selected);
    auto *viewer = window.findChild<ImageViewer *>();
    auto *thumbnails = window.findChild<QListView *>();
    QVERIFY(viewer && thumbnails);
    QCOMPARE(viewer->currentFile(), selected);
    QCOMPARE(thumbnails->model()->rowCount(), 2);
    QCOMPARE(thumbnails->currentIndex().data().toString(), QStringLiteral(".selected.png"));

    window.openFile(root.filePath("missing.png"));
    QCOMPARE(viewer->currentFile(), selected);
    QVERIFY(QMetaObject::invokeMethod(&window, "onDeleteFile"));
    QVERIFY(!QFile::exists(selected));
    QVERIFY(QFile::exists(previous) && QFile::exists(neighbor) && QFile::exists(unrelated));
    QCOMPARE(viewer->currentFile(), neighbor);
    window.openDirectory(root.filePath("other"));
    QCOMPARE(thumbnails->model()->rowCount(), 1);
}

void FlashViewTests::deleteConfirmationPreservesAReplacementFile()
{
    QTemporaryDir directory(QDir(qEnvironmentVariable("XDG_DATA_HOME")).filePath("media-XXXXXX"));
    QVERIFY(directory.isValid());
    const QString path = directory.filePath("photo.bmp");
    QImage image(16, 16, QImage::Format_RGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(path));

    QSettings().setValue("confirmDelete", true);
    MainWindow window;
    QSettings().remove("confirmDelete");
    window.openFile(path);
    bool replaced = false;
    QTimer::singleShot(0, &window, [&] {
        auto *confirmation = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!confirmation)
            return;
        QSaveFile replacement(path);
        image.fill(Qt::blue);
        replaced = replacement.open(QIODevice::WriteOnly)
            && image.save(&replacement, "BMP") && replacement.commit();
        confirmation->button(QMessageBox::Yes)->click();
    });
    QVERIFY(QMetaObject::invokeMethod(&window, "onDeleteFile"));
    QVERIFY(replaced);
    QVERIFY(QFile::exists(path));
    QCOMPARE(QImage(path).pixelColor(0, 0), QColor(Qt::blue));
}

void FlashViewTests::reloadsChangedPixelsWithPreservedSizeAndTime()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath("sync.bmp");
    const QDateTime stamp(QDate(2024, 5, 1), QTime(12, 0), Qt::UTC);
    auto overwrite = [&](Qt::GlobalColor color) {
        QFile file(path);
        QImage image(48, 36, QImage::Format_RGB32);
        image.fill(color);
        return file.open(QIODevice::WriteOnly | QIODevice::Truncate)
            && image.save(&file, "BMP") && file.flush()
            && file.setFileTime(stamp, QFileDevice::FileModificationTime);
    };
    QVERIFY(overwrite(Qt::red));
    const qint64 originalSize = QFileInfo(path).size();
    MainWindow window;
    window.openFile(path);
    auto *viewer = window.findChild<ImageViewer *>();
    QVERIFY(viewer && viewer->hasImage());
    auto displayedPixel = [&] {
        const auto items = viewer->scene()->items();
        auto *pixmap = items.isEmpty() ? nullptr : qgraphicsitem_cast<QGraphicsPixmapItem *>(items.first());
        return pixmap ? pixmap->pixmap().toImage().pixelColor(0, 0) : QColor();
    };
    QCOMPARE(displayedPixel(), QColor(Qt::red));
    QVERIFY(overwrite(Qt::blue));
    QCOMPARE(QFileInfo(path).size(), originalSize);
    QCOMPARE(QFileInfo(path).lastModified(), stamp);
    QTRY_COMPARE_WITH_TIMEOUT(displayedPixel(), QColor(Qt::blue), 3000);

    // After switching away, the previous file has no file watcher. Opening
    // it again must also invalidate a cached image with a preserved mtime.
    const QString neighbor = directory.filePath("neighbor.bmp");
    QVERIFY(QFile::copy(path, neighbor));
    window.openFile(neighbor);
    QCOMPARE(viewer->currentFile(), neighbor);
    QVERIFY(overwrite(Qt::green));
    window.openFile(path);
    QCOMPARE(displayedPixel(), QColor(Qt::green));
}

void FlashViewTests::browsingOrderFollowsTheChosenSortKey()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    // "newest" is deliberately the last name alphabetically and the smallest
    // file, so every sort key produces a distinguishable order.
    const QDateTime base(QDate(2024, 5, 1), QTime(12, 0));
    const QVector<QPair<QString, int>> files = {
        {QStringLiteral("alpha.png"), 400},
        {QStringLiteral("bravo.png"), 200},
        {QStringLiteral("newest.png"), 60}
    };
    for (int i = 0; i < files.size(); ++i) {
        QImage image(files.at(i).second, files.at(i).second, QImage::Format_RGB32);
        image.fill(QColor::fromHsv(i * 90, 200, 210));
        const QString path = directory.filePath(files.at(i).first);
        QVERIFY(image.save(path));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(base.addDays(i * 3),
                                 QFileDevice::FileModificationTime));
    }

    const QDir dir(directory.path());
    const QStringList names = {QStringLiteral("bravo.png"),
                               QStringLiteral("newest.png"),
                               QStringLiteral("alpha.png")};

    QStringList sorted = names;
    MediaUtils::sortFiles(dir, sorted, MediaUtils::SortKey::Name, false);
    QCOMPARE(sorted, QStringList({QStringLiteral("alpha.png"),
                                  QStringLiteral("bravo.png"),
                                  QStringLiteral("newest.png")}));

    sorted = names;
    MediaUtils::sortFiles(dir, sorted, MediaUtils::SortKey::Name, true);
    QCOMPARE(sorted, QStringList({QStringLiteral("newest.png"),
                                  QStringLiteral("bravo.png"),
                                  QStringLiteral("alpha.png")}));

    sorted = names;
    MediaUtils::sortFiles(dir, sorted, MediaUtils::SortKey::ModifiedTime, true);
    QCOMPARE(sorted, QStringList({QStringLiteral("newest.png"),
                                  QStringLiteral("bravo.png"),
                                  QStringLiteral("alpha.png")}));

    sorted = names;
    MediaUtils::sortFiles(dir, sorted, MediaUtils::SortKey::Size, false);
    QCOMPARE(sorted.first(), QStringLiteral("newest.png"));

    // The pinned order is what the window browses with, so the file opened
    // first and the wheel neighbours match the order shown in the thumbnails.
    QSettings settings;
    settings.setValue("sortKey", int(MediaUtils::SortKey::ModifiedTime));
    settings.setValue("sortDescending", true);
    settings.sync();

    MainWindow window;
    window.openDirectory(directory.path());
    auto *viewer = window.findChild<ImageViewer *>();
    QVERIFY(viewer);
    QVERIFY(viewer->currentFile().endsWith(QStringLiteral("newest.png")));

    settings.remove("sortKey");
    settings.remove("sortDescending");
    settings.sync();
}

void FlashViewTests::deleteKeyRemovesTheFileAndShowsTheNextOne()
{
    const QDir data(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
    QCOMPARE(data.absolutePath(), QFile::decodeName(qgetenv("XDG_DATA_HOME")));
    QTemporaryDir directory(data.filePath(QStringLiteral("media-XXXXXX")));
    QVERIFY(directory.isValid());

    // Seed a real name collision and preserve both the old data and its
    // restore metadata. The private data directory cleans up all trash items.
    const QByteArray original("previously trashed file");
    QFile previous(directory.filePath(QStringLiteral("one.png")));
    QVERIFY(previous.open(QIODevice::WriteOnly));
    QCOMPARE(previous.write(original), original.size());
    previous.close();
    if (!previous.moveToTrash())
        QSKIP("This filesystem offers no trash folder");
    const QFileInfo trashed(previous.fileName());
    QCOMPARE(trashed.absolutePath(), data.filePath(QStringLiteral("Trash/files")));
    QFile restoreInfo(data.filePath(QStringLiteral("Trash/info/%1.trashinfo").arg(trashed.fileName())));
    QVERIFY(restoreInfo.open(QIODevice::ReadOnly));
    const QByteArray originalInfo = restoreInfo.readAll();
    QVERIFY(!originalInfo.isEmpty());
    restoreInfo.close();

    QImage image(48, 36, QImage::Format_RGB32);
    image.fill(QColor(74, 128, 224));
    const QStringList names = {QStringLiteral("one.png"),
                               QStringLiteral("two.png")};
    for (const QString &name : names)
        QVERIFY(image.save(directory.filePath(name)));

    QSettings settings;
    settings.setValue("confirmDelete", false);
    settings.sync();

    MainWindow window;
    window.openDirectory(directory.path());
    auto *viewer = window.findChild<ImageViewer *>();
    auto *thumbnailBar = window.findChild<ThumbnailBar *>();
    QVERIFY(viewer);
    QVERIFY(thumbnailBar);
    QVERIFY(viewer->currentFile().endsWith(QStringLiteral("one.png")));

    QAction *deleteAction = nullptr;
    for (QAction *action : window.findChildren<QAction *>()) {
        if (action->shortcut() == QKeySequence(QKeySequence::Delete))
            deleteAction = action;
    }
    QVERIFY(deleteAction);
    QVERIFY(deleteAction->isEnabled());

    deleteAction->trigger();
    QVERIFY(!QFile::exists(directory.filePath(QStringLiteral("one.png"))));
    QTRY_VERIFY_WITH_TIMEOUT(
        viewer->currentFile().endsWith(QStringLiteral("two.png")), 3000);

    deleteAction->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(!viewer->hasImage(), 3000);
    QCOMPARE(thumbnailBar->currentIndex(), -1);
    QVERIFY(!deleteAction->isEnabled());

    QVERIFY(previous.open(QIODevice::ReadOnly));
    QCOMPARE(previous.readAll(), original);
    QVERIFY(restoreInfo.open(QIODevice::ReadOnly));
    QCOMPARE(restoreInfo.readAll(), originalInfo);
    settings.remove("confirmDelete");
    settings.sync();
}

void FlashViewTests::toolbarActionsHaveClearVisualSemantics()
{
    MainWindow window;
    window.show();
    QTest::qWait(30);

    auto *toolbar = window.findChild<QToolBar *>(QStringLiteral("MainToolBar"));
    QVERIFY(toolbar);
    const int toolbarHeight = toolbar->height();
    QVERIFY2(toolbarHeight <= 46,
             qPrintable(QStringLiteral("The toolbar height is %1 px").arg(toolbarHeight)));
    for (QToolButton *button : toolbar->findChildren<QToolButton *>()) {
        if (!button->isVisible())
            continue;
        const int topGap = button->geometry().top();
        const int bottomGap = toolbar->height() - button->geometry().bottom() - 1;
        QVERIFY2(qAbs(topGap - bottomGap) <= 1,
                 qPrintable(QStringLiteral("Toolbar gaps are %1 px / %2 px")
                                .arg(topGap).arg(bottomGap)));
    }

    auto actionWithShortcut = [&window](const QKeySequence &shortcut) {
        for (QAction *action : window.findChildren<QAction *>()) {
            if (action->shortcut() == shortcut)
                return action;
        }
        return static_cast<QAction *>(nullptr);
    };

    QAction *openFile = actionWithShortcut(QKeySequence::Open);
    QAction *openFolder = actionWithShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+O")));
    QAction *fitWindow = actionWithShortcut(QKeySequence(Qt::Key_F));
    QAction *fullscreen = actionWithShortcut(QKeySequence(Qt::Key_F11));
    QAction *thumbnails = actionWithShortcut(QKeySequence(Qt::Key_T));
    QVERIFY(openFile);
    QVERIFY(openFolder);
    QVERIFY(fitWindow);
    QVERIFY(fullscreen);
    QVERIFY(thumbnails);

    QVERIFY(!openFile->icon().isNull());
    QVERIFY(!openFolder->icon().isNull());
    QVERIFY(openFile->icon().cacheKey() != openFolder->icon().cacheKey());
    QVERIFY(fitWindow->icon().cacheKey() != fullscreen->icon().cacheKey());
    QVERIFY(!thumbnails->isCheckable());
}

static bool saveSolidImages(const QTemporaryDir &directory, int count)
{
    QImage image(160, 120, QImage::Format_RGB32);
    image.fill(Qt::darkCyan);
    for (int i = 1; i <= count; ++i) {
        if (!image.save(directory.filePath(QStringLiteral("image%1.png").arg(i))))
            return false;
    }
    return true;
}

void FlashViewTests::fullscreenKeepsShortcutsWorking()
{
    QTemporaryDir directory;
    QVERIFY(saveSolidImages(directory, 3));
    MainWindow window;
    window.openFile(directory.filePath(QStringLiteral("image1.png")));
    window.show();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    auto *thumbnails = window.findChild<ThumbnailBar *>();
    QVERIFY(thumbnails->isVisible());

    QTest::keyClick(&window, Qt::Key_F11);
    QTRY_VERIFY(window.isFullScreen());
    QTest::keyClick(&window, Qt::Key_Right);
    QVERIFY(window.windowTitle().endsWith(QStringLiteral("image2.png")));
    QTest::keyClick(&window, Qt::Key_Left);
    QVERIFY(window.windowTitle().endsWith(QStringLiteral("image1.png")));

    // Peeking at the bar in fullscreen must not change the saved preference.
    QVERIFY(!thumbnails->isVisible());
    QTest::keyClick(&window, Qt::Key_T);
    QVERIFY(thumbnails->isVisible());
    QTest::keyClick(&window, Qt::Key_T);
    QVERIFY(!thumbnails->isVisible());

    QTest::keyClick(&window, Qt::Key_F11);
    QTRY_VERIFY(!window.isFullScreen());
    QVERIFY(thumbnails->isVisible());
}

void FlashViewTests::defaultShortcutsMatchTheDocumentation()
{
    auto shortcuts = [] {
        MainWindow window;
        QStringList result;
        for (QAction *action : window.findChildren<QAction *>())
            result.append(action->shortcut().toString(QKeySequence::PortableText));
        return result;
    };
    QSettings().remove(QStringLiteral("keyZoomIn"));
    QSettings().remove(QStringLiteral("keyZoomOut"));
    QStringList keys = shortcuts();
    QVERIFY(keys.contains(QStringLiteral("Ctrl++")));
    QVERIFY(keys.contains(QStringLiteral("Ctrl+-")));
    QVERIFY(keys.contains(QStringLiteral("Ctrl+,")));

    // Earlier releases saved the enum value itself as if it were a key.
    QSettings().setValue(QStringLiteral("keyZoomIn"),
                         QKeySequence(static_cast<int>(QKeySequence::ZoomIn)));
    keys = shortcuts();
    QSettings().remove(QStringLiteral("keyZoomIn"));
    QVERIFY(keys.contains(QStringLiteral("Ctrl++")));
}

void FlashViewTests::clickingDoesNotStealNavigationKeys()
{
    QTemporaryDir directory;
    QVERIFY(saveSolidImages(directory, 4));
    MainWindow window;
    window.openFile(directory.filePath(QStringLiteral("image1.png")));
    window.show();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    auto press = [&window](Qt::Key key) {
        QWidget *target = QApplication::focusWidget();
        QTest::keyClick(target ? target : &window, key);
    };

    QTest::mouseClick(window.findChild<ImageViewer *>()->viewport(), Qt::LeftButton);
    press(Qt::Key_PageDown);
    QVERIFY(window.windowTitle().endsWith(QStringLiteral("image2.png")));

    auto *view = window.findChild<QListView *>(QStringLiteral("ThumbnailListView"));
    QTest::mouseClick(view->viewport(), Qt::LeftButton, {},
                      view->visualRect(view->model()->index(2, 0)).center());
    QVERIFY(window.windowTitle().endsWith(QStringLiteral("image3.png")));
    press(Qt::Key_End);
    QVERIFY(window.windowTitle().endsWith(QStringLiteral("image4.png")));
    QCOMPARE(view->currentIndex().row(), 3);
}

void FlashViewTests::opensImagesAboveQtsDefaultAllocationLimit()
{
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("48mp.jpg"));
    {
        QImage image(8000, 6000, QImage::Format_RGB32);
        image.fill(Qt::darkGreen);
        QVERIFY(image.save(path));
    }
    ImageViewer viewer;
    QVERIFY(viewer.loadImage(path));
    QCOMPARE(viewer.imageSize(), QSize(8000, 6000));
}

void FlashViewTests::settingsRejectShortcutsOwnedByFixedActions()
{
    SettingsDialog dialog;
    dialog.setReservedShortcuts({{QStringLiteral("Thumbnail Bar"), QKeySequence(Qt::Key_T)}});
    dialog.setKeyNext(QKeySequence(Qt::Key_T));
    bool warned = false;
    QTimer::singleShot(0, &dialog, [&warned] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            warned = true;
            box->accept();
        }
    });
    dialog.accept();
    QVERIFY(warned);
    QVERIFY(dialog.result() != QDialog::Accepted);

    dialog.setKeyNext(QKeySequence(Qt::Key_N));
    dialog.accept();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
}

void FlashViewTests::settingsThemeChangeUsesItsOwnBackground()
{
    SettingsDialog dialog;
    dialog.setThemeIndex(0);
    dialog.setBackgroundColor(QColor(1, 2, 3));
    QCOMPARE(dialog.backgroundColor(), QColor(1, 2, 3));
    dialog.setThemeIndex(1);
    QCOMPARE(dialog.backgroundColor(), QColor(250, 250, 252));
}

void FlashViewTests::ambiguousVideoSuffixesAreCheckedByContent()
{
    QTemporaryDir directory;
    auto write = [&directory](const QString &name, const QByteArray &data) {
        QFile file(directory.filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
    };
    QVERIFY(write(QStringLiteral("main.ts"), "export const answer: number = 42;\n"));
    // Transport streams carry a sync byte every 188 bytes.
    QByteArray packet(188, '\0');
    packet[0] = 0x47;
    QVERIFY(write(QStringLiteral("clip.ts"), packet.repeated(8)));

    QVERIFY(!MediaUtils::isSupportedFile(directory.filePath(QStringLiteral("main.ts"))));
    QVERIFY(MediaUtils::isVideoFile(directory.filePath(QStringLiteral("clip.ts"))));
}

void FlashViewTests::folderRefreshKeepsExistingThumbnails()
{
    QTemporaryDir directory;
    QVERIFY(saveSolidImages(directory, 3));
    QStringList names = {QStringLiteral("image1.png"), QStringLiteral("image2.png"),
                         QStringLiteral("image3.png")};
    ThumbnailBar bar;
    bar.setDirectory(directory.path(), names);
    auto *model = qobject_cast<QStandardItemModel *>(bar.findChild<QListView *>()->model());
    auto ready = [model](int row) {
        return !model->item(row)->data(Qt::DecorationRole).value<QIcon>().isNull();
    };
    QTRY_VERIFY(ready(0) && ready(1) && ready(2));

    // image3 is replaced and image1 disappears: only image3 needs decoding.
    QImage replacement(90, 90, QImage::Format_RGB32);
    replacement.fill(Qt::red);
    QVERIFY(replacement.save(directory.filePath(names.at(2))));
    names.removeFirst();
    bar.setDirectory(directory.path(), names);
    QVERIFY(ready(0));
    QVERIFY(!ready(1));
    QTRY_VERIFY(ready(1));
}

// Fine lines and slanted edges reveal both a second interpolation (blur) and
// skipped source pixels (aliasing).
static QImage detailedImage(const QSize &size)
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setPen(QPen(Qt::black, qMax(1, size.width() / 900)));
    for (int x = -size.height(); x < size.width(); x += qMax(5, size.width() / 90))
        painter.drawLine(x, 0, x + size.height() / 3, size.height());
    for (int y = 0; y < size.height(); y += qMax(7, size.height() / 60))
        painter.drawLine(0, y, size.width(), y);
    return image;
}

// Whether the centre of the viewport shows exactly the expected device pixels.
// Only the whole-pixel position is free; blur or aliasing cannot match.
static bool showsPixels(const ImageViewer &viewer, const QImage &expected)
{
    const QImage shown = viewer.viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32);
    const QImage wanted = expected.convertToFormat(QImage::Format_RGB32);
    const QSize area(qMin(240, wanted.width() - 8), qMin(160, wanted.height() - 8));
    const QPoint from((wanted.width() - area.width()) / 2, (wanted.height() - area.height()) / 2);
    const QPoint base((shown.width() - wanted.width()) / 2, (shown.height() - wanted.height()) / 2);
    auto matches = [&](const QPoint &offset) {
        for (int y = 0; y < area.height(); ++y) {
            for (int x = 0; x < area.width(); ++x) {
                const QPoint source = from + QPoint(x, y);
                const QPoint target = source + base + offset;
                if (!shown.rect().contains(target))
                    return false;
                if (qAbs(qGray(shown.pixel(target)) - qGray(wanted.pixel(source))) > 2)
                    return false;
            }
        }
        return true;
    };
    for (int dy = -3; dy <= 3; ++dy) {
        for (int dx = -3; dx <= 3; ++dx) {
            if (matches(QPoint(dx, dy)))
                return true;
        }
    }
    return false;
}

void FlashViewTests::imagesRenderAtDeviceResolution_data()
{
    QTest::addColumn<QSize>("imageSize");
    QTest::addColumn<QSize>("viewSize");
    QTest::addColumn<bool>("rotated");
    QTest::newRow("12 MP") << QSize(4000, 3000) << QSize(900, 600) << false;
    QTest::newRow("12 MP, odd view") << QSize(4000, 3000) << QSize(901, 577) << false;
    QTest::newRow("portrait") << QSize(3000, 4000) << QSize(901, 601) << false;
    QTest::newRow("rotated") << QSize(4000, 3000) << QSize(901, 577) << true;
    QTest::newRow("nearly actual size") << QSize(960, 500) << QSize(901, 577) << false;
    QTest::newRow("small, not scaled") << QSize(301, 201) << QSize(900, 600) << false;
    QTest::newRow("48 MP") << QSize(8000, 6000) << QSize(900, 600) << false;
}

void FlashViewTests::imagesRenderAtDeviceResolution()
{
    QFETCH(QSize, imageSize);
    QFETCH(QSize, viewSize);
    QFETCH(bool, rotated);
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("detail.bmp"));
    const QImage source = detailedImage(imageSize);
    QVERIFY(source.save(path));

    ImageViewer viewer;
    viewer.setInterpolationMode(ImageViewer::InterpolationMode::Smooth);
    viewer.resize(viewSize);
    viewer.show();
    QVERIFY(viewer.loadImage(path));
    if (rotated)
        viewer.rotateRight();
    QTest::qWait(250); // the fade and the first fit have finished

    const double scale = viewer.currentScale() * viewer.viewport()->devicePixelRatioF();
    QImage expected = source.scaled(qRound(imageSize.width() * scale),
                                    qRound(imageSize.height() * scale),
                                    Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (rotated)
        expected = expected.transformed(QTransform().rotate(90));
    QTRY_VERIFY_WITH_TIMEOUT(showsPixels(viewer, expected), 6000);
    QCOMPARE(viewer.imageSize(), imageSize);
}

void FlashViewTests::svgZoomRendersAtDeviceResolution()
{
    if (!QImageReader::supportedImageFormats().contains("svg"))
        QSKIP("The Qt SVG image plugin is not installed");
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("drawing.svg"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("<svg xmlns='http://www.w3.org/2000/svg' width='200' height='140'>"
               "<rect width='200' height='140' fill='white'/>"
               "<g stroke='black' fill='none'><circle cx='100' cy='70' r='30'/>"
               "<path d='M0 0L200 140M0 140L200 0M90 0V140'/></g></svg>");
    file.close();

    // The default mode must not mistake a simple drawing for pixel art.
    ImageViewer viewer;
    viewer.resize(900, 600);
    viewer.show();
    QVERIFY(viewer.loadImage(path));
    QTest::qWait(250);
    for (int step = 0; step < 6; ++step) {
        viewer.zoomIn();
        QTest::qWait(200);
    }
    QVERIFY(viewer.currentScale() > 3.5);

    const double scale = viewer.currentScale() * viewer.viewport()->devicePixelRatioF();
    QImageReader reader(path);
    reader.setScaledSize(QSize(qRound(200 * scale), qRound(140 * scale)));
    const QImage expected = reader.read(); // QTRY evaluates its argument repeatedly
    QVERIFY(!expected.isNull());
    QTRY_VERIFY_WITH_TIMEOUT(showsPixels(viewer, expected), 6000);
    QCOMPARE(viewer.imageSize(), QSize(200, 140));
}

void FlashViewTests::fittingUsesTheWholeViewWithoutScrollBars()
{
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("fit.bmp"));
    ImageViewer viewer;
    viewer.show();
    for (const QSize &imageSize : {QSize(500, 340), QSize(1501, 1003), QSize(333, 2000)}) {
        QVERIFY(detailedImage(imageSize).save(path));
        for (const QSize &viewSize : {QSize(500, 340), QSize(499, 341), QSize(701, 467)}) {
            viewer.resize(viewSize);
            QVERIFY(viewer.loadImage(path));
            QTest::qWait(20);
            const double expected = qMin(1.0, qMin(double(viewSize.width()) / imageSize.width(),
                                                   double(viewSize.height()) / imageSize.height()));
            QVERIFY2(qAbs(viewer.currentScale() - expected) < 1e-4,
                     qPrintable(QStringLiteral("%1 instead of %2")
                                    .arg(viewer.currentScale()).arg(expected)));
            QCOMPARE(viewer.horizontalScrollBar()->maximum(), viewer.horizontalScrollBar()->minimum());
            QCOMPARE(viewer.verticalScrollBar()->maximum(), viewer.verticalScrollBar()->minimum());
            QCOMPARE(viewer.viewport()->size(), viewSize);
        }
    }
}

void FlashViewTests::closingAfterVideoPlaybackIsClean()
{
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty())
        QSKIP("ffmpeg is needed to generate a sample video");
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("clip.mp4"));
    QCOMPARE(QProcess::execute(ffmpeg, {QStringLiteral("-loglevel"), QStringLiteral("error"),
        QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
        QStringLiteral("testsrc=s=320x240:d=4"), QStringLiteral("-pix_fmt"),
        QStringLiteral("yuv420p"), path}), 0);

    // Tearing down the video surface before its player corrupts the heap.
    for (int i = 0; i < 3; ++i) {
        VideoPlayer player;
        player.resize(640, 480);
        player.show();
        player.loadVideo(path);
        auto *media = player.findChild<QMediaPlayer *>();
        QVERIFY(media);
        QTest::qWait(400);
        if (media->error() != QMediaPlayer::NoError || media->position() == 0)
            QSKIP("Video playback is not available in this environment");
    }
}

#ifdef FLASHVIEW_HAVE_PREVIEWER
void FlashViewTests::previewShowsFittingImagesUnscaled()
{
    // The preview is as large as the image, so the smallest margin would
    // shrink it by about one percent and blur all text.
    QTemporaryDir directory;
    PreviewWindow preview;
    auto *viewer = preview.findChild<ImageViewer *>();
    QVERIFY(viewer);
    for (const QSize &size : {QSize(500, 340), QSize(601, 401), QSize(300, 200)}) {
        const QString path = directory.filePath(QStringLiteral("%1.png").arg(size.width()));
        const QImage image = detailedImage(size);
        QVERIFY(image.save(path));
        QVERIFY(preview.showFile(path));
        QTest::qWait(250);
        QCOMPARE(viewer->currentScale(), 1.0);
        if (qFuzzyCompare(viewer->devicePixelRatioF(), 1.0))
            QTRY_VERIFY(showsPixels(*viewer, image));
    }
}

void FlashViewTests::previewOpensOnTheScreenWithThePointer()
{
    const QList<QScreen *> screens = QGuiApplication::screens();
    if (screens.size() < 2)
        QSKIP("Two screens are needed; see the flashview_dual_screen test");

    QTemporaryDir directory;
    QVERIFY(saveSolidImages(directory, 2));
    const QString first = directory.filePath(QStringLiteral("image1.png"));
    const QString second = directory.filePath(QStringLiteral("image2.png"));

    PreviewWindow window;
    for (QScreen *screen : screens) {
        const QRect area = screen->availableGeometry();
        QCursor::setPos(area.topLeft() + QPoint(100, 100));
        QVERIFY(window.showFile(first));
        QApplication::processEvents();
        QCOMPARE(window.pos(),
                 area.center() - QPoint(window.width() / 2, window.height() / 2));

        // While it stays open the preview must not follow a passing pointer.
        QScreen *other = screen == screens.at(0) ? screens.at(1) : screens.at(0);
        QCursor::setPos(other->availableGeometry().center());
        QVERIFY(window.showFile(second));
        QApplication::processEvents();
        QVERIFY(area.contains(window.geometry()));
        window.hide();
    }

    // Dragging it to the other screen makes that screen the current one.
    const QRect target = screens.at(1)->availableGeometry();
    QCursor::setPos(screens.at(0)->availableGeometry().center());
    QVERIFY(window.showFile(first));
    // A drag happens long after the window appeared. Without this, the queued
    // geometry of the initial placement can undo the move on newer Qt versions.
    QApplication::processEvents();
    const QPoint dropped = target.topLeft() + QPoint(40, 50);
    window.move(dropped);
    QApplication::processEvents();
    QCOMPARE(window.pos(), dropped);
    QVERIFY(window.showFile(second));
    QApplication::processEvents();
    QCOMPARE(window.pos(), dropped);
}

void FlashViewTests::previewWindowKeepsUserPositionAcrossFiles()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    QImage image(320, 240, QImage::Format_RGB32);
    image.fill(QColor(74, 128, 224));
    const QString firstPath = directory.filePath(QStringLiteral("first.png"));
    const QString secondPath = directory.filePath(QStringLiteral("second.png"));
    QVERIFY(image.save(firstPath));
    QVERIFY(image.save(secondPath));

    PreviewWindow window;
    QVERIFY(window.showFile(firstPath));
    window.show();
    QApplication::processEvents();

    window.move(QPoint(123, 157));
    QApplication::processEvents();
    const QPoint userPosition = window.pos();

    QVERIFY(window.showFile(secondPath));
    QApplication::processEvents();
    QCOMPARE(window.pos(), userPosition);

    const QRect screen = window.screen()->availableGeometry();
    const QPoint atEdge(screen.right() - window.width() + 1,
                        screen.bottom() - window.height() + 1);
    window.move(atEdge);
    QApplication::processEvents();
    QImage wide(1600, 1000, QImage::Format_RGB32);
    wide.fill(Qt::darkBlue);
    const QString widePath = directory.filePath(QStringLiteral("wide.png"));
    QVERIFY(wide.save(widePath));
    QVERIFY(window.showFile(widePath));
    QVERIFY(screen.contains(window.geometry()));
    QCOMPARE(window.geometry().bottomRight(), screen.bottomRight());

    QVERIFY(window.showFile(firstPath));
    QCOMPARE(window.pos(), atEdge);
    window.hide();
    QVERIFY(window.showFile(firstPath));
    QCOMPARE(window.pos(), screen.center() - QPoint(window.width() / 2, window.height() / 2));
}

void FlashViewTests::previewServiceFollowsWindowManagerClose()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QImage image(32, 32, QImage::Format_RGB32);
    image.fill(Qt::blue);
    const QString path = directory.filePath(QStringLiteral("preview.png"));
    QVERIFY(image.save(path));

    PreviewerService service;
    auto *idleTimer = service.findChild<QTimer *>(QString(), Qt::FindDirectChildrenOnly);
    QVERIFY(idleTimer);
    service.showFile(path, QString(), true);
    PreviewWindow *window = service.previewWindow();
    QVERIFY(window);
    QVERIFY(service.isVisible());
    QVERIFY(!idleTimer->isActive());
    QVERIFY(window->close());
    QVERIFY(!window->isVisible());
    QVERIFY(!service.isVisible());
    QVERIFY(idleTimer->isActive());

    service.setIdleTimeoutMinutes(0);
    service.showFile(path, QString(), true);
    QVERIFY(window->isVisible());
    QVERIFY(service.isVisible());
    service.closePreview();
    QVERIFY(!idleTimer->isActive());
}

void FlashViewTests::previewServiceAnswersTheFileManager()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        QSKIP("No session bus available for the preview service");

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString imagePath = directory.filePath(QStringLiteral("preview.png"));
    QImage image(320, 240, QImage::Format_RGB32);
    image.fill(QColor(74, 128, 224));
    QVERIFY(image.save(imagePath));

    // A private name keeps the test from taking over the desktop's previewer.
    const QString serviceName =
        QStringLiteral("org.gnome.NautilusPreviewer.FlashViewTest");
    PreviewerService service;
    service.setIdleTimeoutMinutes(0);
    QString message;
    QCOMPARE(service.registerOnBus(&message, serviceName),
             PreviewerService::Registration::Registered);

    QDBusInterface previewer(serviceName, PreviewerService::objectPath(),
                             PreviewerService::interfaceName(), bus);
    QVERIFY(previewer.isValid());

    SelectionEventRecorder recorder;
    QVERIFY(bus.connect(serviceName, PreviewerService::objectPath(),
                        PreviewerService::interfaceName(),
                        QStringLiteral("SelectionEvent"),
                        &recorder, SLOT(record(uint))));

    const QString uri = QUrl::fromLocalFile(imagePath).toString();
    QDBusReply<void> shown = previewer.call(QStringLiteral("ShowFile"), uri,
                                            QString(), false);
    QVERIFY2(shown.isValid(), qPrintable(shown.error().message()));

    PreviewWindow *window = service.previewWindow();
    QVERIFY(window);
    QTRY_VERIFY(window->isVisible());
    QCOMPARE(window->currentFile(), imagePath);
    QVERIFY(window->showsMedia());
    QCOMPARE(previewer.property("Visible").toBool(), true);

    QVERIFY(window->close());
    QCOMPARE(previewer.property("Visible").toBool(), false);
    QDBusReply<void> reopened = previewer.call(QStringLiteral("ShowFile"), uri,
                                              QString(), true);
    QVERIFY2(reopened.isValid(), qPrintable(reopened.error().message()));
    QVERIFY(window->isVisible());
    QCOMPARE(previewer.property("Visible").toBool(), true);

    // Arrow keys hand the browsing order back to the file manager instead of
    // paging locally, so the preview follows the order it displays.
    QTest::keyClick(window, Qt::Key_Right);
    QTRY_COMPARE(recorder.directions.size(), 1);
    QCOMPARE(recorder.directions.constFirst(), uint(PreviewWindow::Right));
    QTest::keyClick(window, Qt::Key_Up);
    QTRY_COMPARE(recorder.directions.size(), 2);
    QCOMPARE(recorder.directions.at(1), uint(PreviewWindow::Up));

    // The preview key pressed again on the same file dismisses the preview.
    QDBusReply<void> toggled = previewer.call(QStringLiteral("ShowFile"), uri,
                                              QString(), true);
    QVERIFY(toggled.isValid());
    QTRY_VERIFY(!window->isVisible());
    QCOMPARE(previewer.property("Visible").toBool(), false);

    // Escape closes it as well, and the legacy interface still works.
    QDBusInterface legacy(serviceName, PreviewerService::objectPath(),
                          QStringLiteral("org.gnome.NautilusPreviewer"), bus);
    QDBusReply<void> legacyShown =
        legacy.call(QStringLiteral("ShowFile"), uri, 0, false);
    QVERIFY2(legacyShown.isValid(), qPrintable(legacyShown.error().message()));
    QTRY_VERIFY(window->isVisible());
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!window->isVisible());
}

void FlashViewTests::previewServiceDegradesInsteadOfFailing()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        QSKIP("No session bus available for the preview service");

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString textPath = directory.filePath(QStringLiteral("notes.txt"));
    QFile notes(textPath);
    QVERIFY(notes.open(QIODevice::WriteOnly));
    notes.write("not a medium");
    notes.close();

    {
        PreviewerService service;
        service.setIdleTimeoutMinutes(0);
        QCOMPARE(service.registerOnBus(
                     nullptr, QStringLiteral("org.gnome.NautilusPreviewer.FlashViewFallback")),
                 PreviewerService::Registration::Registered);

        // A file the viewer cannot decode, a location it cannot reach and a
        // file that disappeared must all end in an explanation, never in a
        // crash or an empty frame.
        service.showFile(QUrl::fromLocalFile(textPath).toString(), QString(), false);
        PreviewWindow *window = service.previewWindow();
        QVERIFY(window);
        QVERIFY(!window->showsMedia());
        QVERIFY(service.isVisible());

        service.showFile(QStringLiteral("sftp://example.invalid/photo.png"), QString(), false);
        QVERIFY(!window->showsMedia());

        service.showFile(
            QUrl::fromLocalFile(directory.filePath(QStringLiteral("gone.png"))).toString(),
            QString(), false);
        QVERIFY(!window->showsMedia());

        // An unusable window handle must not stop the preview from appearing.
        const QString imagePath = directory.filePath(QStringLiteral("ok.png"));
        QImage image(64, 64, QImage::Format_RGB32);
        image.fill(Qt::darkCyan);
        QVERIFY(image.save(imagePath));
        service.showFile(QUrl::fromLocalFile(imagePath).toString(),
                         QStringLiteral("wayland:nonsense"), false);
        QVERIFY(window->showsMedia());

        service.closePreview();
        QVERIFY(!service.isVisible());
    }

    // A name another previewer already owns is left alone, and the caller is
    // told why instead of ending up half-registered.
    const QString takenName = QStringLiteral("org.gnome.NautilusPreviewer.FlashViewTaken");
    const QString rivalConnection = QStringLiteral("flashview-rival-previewer");
    // A separate connection stands in for the other previewer: claiming the
    // name twice on one connection would simply succeed.
    QDBusConnection rival =
        QDBusConnection::connectToBus(QDBusConnection::SessionBus, rivalConnection);
    QVERIFY(rival.isConnected());
    QVERIFY(rival.registerService(takenName));

    PreviewerService blocked;
    blocked.setIdleTimeoutMinutes(0);
    QString message;
    QCOMPARE(blocked.registerOnBus(&message, takenName),
             PreviewerService::Registration::NameTaken);
    QVERIFY(!message.isEmpty());

    rival.unregisterService(takenName);
    QDBusConnection::disconnectFromBus(rivalConnection);
}
#endif

void FlashViewTests::generateDocumentationScreenshots()
{
    const QString outputDirectory =
        qEnvironmentVariable("FLASHVIEW_SCREENSHOT_DIR");
    if (outputDirectory.isEmpty())
        QSKIP("Set FLASHVIEW_SCREENSHOT_DIR");

    QVERIFY(QDir().mkpath(outputDirectory));

    // Generate a deterministic PNG solely as content for the real UI capture.
    // This avoids relying on optional image plugins in headless CI.
    const QString mediaPath =
        m_settingsDirectory.filePath(QStringLiteral("mountain-sunset.png"));
    QImage sample(1600, 1000, QImage::Format_RGB32);
    QPainter samplePainter(&sample);
    QLinearGradient sky(0, 0, 0, sample.height());
    sky.setColorAt(0.0, QColor(35, 48, 92));
    sky.setColorAt(0.55, QColor(113, 105, 166));
    sky.setColorAt(1.0, QColor(238, 165, 127));
    samplePainter.fillRect(sample.rect(), sky);
    samplePainter.setPen(Qt::NoPen);
    samplePainter.setBrush(QColor(255, 219, 145, 220));
    samplePainter.drawEllipse(QPointF(1260, 245), 105, 105);
    samplePainter.setBrush(QColor(68, 67, 108));
    samplePainter.drawPolygon(QPolygonF({
        QPointF(0, 760), QPointF(250, 480), QPointF(465, 680),
        QPointF(720, 370), QPointF(1040, 700), QPointF(1280, 455),
        QPointF(1600, 735), QPointF(1600, 1000), QPointF(0, 1000)
    }));
    samplePainter.setBrush(QColor(35, 43, 73));
    samplePainter.drawPolygon(QPolygonF({
        QPointF(0, 835), QPointF(320, 650), QPointF(580, 790),
        QPointF(900, 560), QPointF(1210, 810), QPointF(1450, 655),
        QPointF(1600, 760), QPointF(1600, 1000), QPointF(0, 1000)
    }));
    samplePainter.setBrush(QColor(20, 29, 50));
    samplePainter.drawRect(0, 865, 1600, 135);
    samplePainter.end();
    QVERIFY(sample.save(mediaPath, "PNG"));

    const QFont previousFont = qApp->font();
    qApp->setFont(QFont(QStringLiteral("Noto Sans CJK SC"), 10));

    auto captureWindow = [&](int language, ThemeManager::Theme theme,
                             const QString &stem) {
        // QSettings is already isolated in a temporary directory by initTestCase.
        QSettings settings;
        settings.clear();
        settings.setValue("language", language);
        settings.setValue("thumbnailsVisible", true);
        ThemeManager::instance().setTheme(theme);
        ThemeManager::instance().setBackgroundColor(theme == ThemeManager::Dark
            ? QColor(24, 24, 32) : QColor(250, 250, 252));
        MainWindow window;
        window.resize(1200, 800);
        window.openFile(mediaPath);
        window.show();
        QTest::qWait(300);
        QApplication::processEvents();

        // Assert actual visible text: a missing translation must fail the
        // capture instead of silently producing English screenshots for zh.
        QCOMPARE(window.menuBar()->actions().first()->text(),
                 language == 0 ? QStringLiteral("文件(&F)")
                               : QStringLiteral("&File"));
        auto *thumbnailView = window.findChild<ThumbnailBar *>()->findChild<QListView *>();
        QVERIFY(thumbnailView);
        QTRY_VERIFY_WITH_TIMEOUT(!thumbnailView->model()->index(0, 0)
            .data(Qt::DecorationRole).value<QIcon>().isNull(), 3000);
        // Transient machine-specific codec messages should not cover the
        // file information in documentation captures.
        window.statusBar()->clearMessage();
        window.menuBar()->setActiveAction(nullptr);
        QVERIFY(window.grab().save(QDir(outputDirectory).filePath(stem + ".png"), "PNG"));

        {
            QAction *viewAction = window.menuBar()->actions().at(1);
            QMenu *viewMenu = viewAction->menu();
            viewMenu->popup(window.mapToGlobal(
                QPoint(window.menuBar()->actionGeometry(viewAction).left(),
                       window.menuBar()->height())));
            QTest::qWait(80);
            QPixmap screenshot = window.grab();
            const QPixmap menu = viewMenu->grab();
            viewMenu->hide();

            QPainter painter(&screenshot);
            painter.drawPixmap(
                window.menuBar()->actionGeometry(viewAction).left(),
                window.menuBar()->height(), menu);
            painter.end();
            QVERIFY(screenshot.save(
                QDir(outputDirectory).filePath(stem + "-menu.png"), "PNG"));
        }
    };

    captureWindow(0, ThemeManager::Dark, QStringLiteral("flashview-zh-dark"));
    captureWindow(0, ThemeManager::Light, QStringLiteral("flashview-zh-light"));
    captureWindow(1, ThemeManager::Dark, QStringLiteral("flashview-en-dark"));
    captureWindow(1, ThemeManager::Light, QStringLiteral("flashview-en-light"));
    qApp->setFont(previousFont);
}

QTEST_MAIN(FlashViewTests)
#include "FlashViewTests.moc"
