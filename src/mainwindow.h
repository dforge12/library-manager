#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include "librarymodel.h"

namespace Ui { class MainWindow; }

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(const QString &dataPath, QWidget *parent = nullptr);
    ~MainWindow();

private:
    void refreshAll();
    void refreshBooks();
    void refreshReaders();
    void refreshLoans();
    void resetBook();
    void resetReader();
    void selectBook();
    void selectReader();
    void saveBook();
    void saveReader();
    void removeBook();
    void removeReader();
    void issueBook();
    void returnBook();
    void showMessage(const QString &text, bool error = false);

    Ui::MainWindow *ui;
    LibraryModel model;
    int currentBookId = 0;
    int currentReaderId = 0;
};

#endif
