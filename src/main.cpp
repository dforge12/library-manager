#include "mainwindow.h"
#include <QApplication>
#include <QDir>
#include <QFont>
#include <QLocale>
#include <QLockFile>
#include <QMessageBox>
#include <QPalette>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleFactory>

int main(int argc, char *argv[])
{
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication app(argc, argv);
    QApplication::setOrganizationName("CourseProjects");
    QApplication::setApplicationName("LibraryManager");
    QLocale::setDefault(QLocale(QLocale::Russian, QLocale::Russia));
    app.setStyle(QStyleFactory::create("Fusion"));
    QPalette palette = app.style()->standardPalette();
    palette.setColor(QPalette::Window, QColor("#f5f5f2"));
    palette.setColor(QPalette::Highlight, QColor("#416851"));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    app.setPalette(palette);
    app.setFont(QFont("Segoe UI", 10));

    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!QDir().mkpath(folder)) {
        QMessageBox::critical(nullptr, "Ошибка", "Не удалось создать папку данных: " + folder);
        return 1;
    }
    QLockFile lock(QDir(folder).filePath("library.lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) {
        QMessageBox::warning(nullptr, "Библиотека",
            "Не удалось открыть базу для работы. Возможно, программа уже запущена.");
        return 1;
    }
    MainWindow window(QDir(folder).filePath("library.json"));
    window.show();
    return app.exec();
}
