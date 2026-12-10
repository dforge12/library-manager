#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QHeaderView>
#include <QSignalBlocker>
#include <QTableWidget>

namespace {
int selectedId(QTableWidget *table)
{
    // В строке хранится идентификатор записи, а не её номер в списке.
    const auto *item = table->item(table->currentRow(), 0);
    return item && item->isSelected() ? item->data(Qt::UserRole).toInt() : 0;
}

void putRow(QTableWidget *table, int id, const QStringList &values)
{
    const int row = table->rowCount();
    table->insertRow(row);
    for (int column = 0; column < values.size(); ++column) {
        auto *item = new QTableWidgetItem(values[column]);
        item->setData(Qt::UserRole, id);
        item->setToolTip(values[column]);
        table->setItem(row, column, item);
    }
}

bool matches(const QString &text, const QString &query)
{
    return text.contains(query.trimmed(), Qt::CaseInsensitive);
}
}

MainWindow::MainWindow(const QString &dataPath, QWidget *parent)
    : QMainWindow(parent), ui(new Ui::MainWindow), model(dataPath)
{
    ui->setupUi(this);
    for (auto *table : {ui->booksTable, ui->readersTable, ui->loansTable}) {
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        table->setAlternatingRowColors(true);
        table->verticalHeader()->setVisible(false);
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        table->horizontalHeader()->setStretchLastSection(false);
    }
    ui->booksTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    ui->booksTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    ui->readersTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    ui->loansTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    ui->loansTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    ui->issueDateEdit->setDate(QDate::currentDate());
    ui->dueDateEdit->setDate(QDate::currentDate().addDays(14));
    ui->statusFilter->addItems({"Все выдачи", "Выдано", "Просрочено", "Возвращено"});

    connect(ui->bookSearchEdit, &QLineEdit::textChanged, this, [this] {
        resetBook();
        ui->bookSearchEdit->setFocus();
        refreshBooks();
    });
    connect(ui->readerSearchEdit, &QLineEdit::textChanged, this, [this] {
        resetReader();
        ui->readerSearchEdit->setFocus();
        refreshReaders();
    });
    connect(ui->loanSearchEdit, &QLineEdit::textChanged, this, &MainWindow::refreshLoans);
    connect(ui->statusFilter, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::refreshLoans);
    connect(ui->booksTable, &QTableWidget::itemSelectionChanged, this, &MainWindow::selectBook);
    connect(ui->readersTable, &QTableWidget::itemSelectionChanged, this, &MainWindow::selectReader);
    connect(ui->newBookButton, &QPushButton::clicked, this, &MainWindow::resetBook);
    connect(ui->saveBookButton, &QPushButton::clicked, this, &MainWindow::saveBook);
    connect(ui->deleteBookButton, &QPushButton::clicked, this, &MainWindow::removeBook);
    connect(ui->newReaderButton, &QPushButton::clicked, this, &MainWindow::resetReader);
    connect(ui->saveReaderButton, &QPushButton::clicked, this, &MainWindow::saveReader);
    connect(ui->deleteReaderButton, &QPushButton::clicked, this, &MainWindow::removeReader);
    connect(ui->issueButton, &QPushButton::clicked, this, &MainWindow::issueBook);
    connect(ui->returnButton, &QPushButton::clicked, this, &MainWindow::returnBook);
    connect(ui->tabs, &QTabWidget::currentChanged, this, [this] {
        showMessage("Выберите запись в таблице или заполните новую карточку.");
    });
    QString error;
    const bool loaded = model.load(&error);
    refreshAll();
    resetBook();
    resetReader();
    ui->dataPathLabel->setText("Файл данных: " + dataPath);
    ui->dataPathLabel->setToolTip(dataPath);
    ui->tabs->setEnabled(loaded && model.isReady());
    showMessage(loaded ? "Данные загружены. Изменения сохраняются автоматически." : error, !loaded);
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::showMessage(const QString &text, bool error)
{
    ui->messageLabel->setText(text);
    ui->messageLabel->setStyleSheet(error ? "color: #a32121;" : "color: #31563c;");
}

void MainWindow::refreshAll()
{
    refreshBooks();
    refreshReaders();
    refreshLoans();
    const int previousBook = ui->loanBookCombo->currentData().toInt();
    const int previousReader = ui->loanReaderCombo->currentData().toInt();
    ui->loanBookCombo->clear();
    for (const Book &book : model.books()) {
        ui->loanBookCombo->addItem(book.inventory + " — " + book.title +
            QString(" (свободно: %1)").arg(model.availableCopies(book.id)), book.id);
    }
    ui->loanReaderCombo->clear();
    for (const Reader &reader : model.readers())
        ui->loanReaderCombo->addItem(reader.ticket + " — " + reader.fullName, reader.id);
    int index = ui->loanBookCombo->findData(previousBook);
    if (index >= 0) ui->loanBookCombo->setCurrentIndex(index);
    index = ui->loanReaderCombo->findData(previousReader);
    if (index >= 0) ui->loanReaderCombo->setCurrentIndex(index);
    int copies = 0;
    for (const Book &book : model.books()) copies += book.copies;
    ui->summaryLabel->setText(QString("Названий: %1    Экземпляров: %2    Читателей: %3    На руках: %4    Просрочено: %5")
        .arg(model.books().size()).arg(copies).arg(model.readers().size())
        .arg(model.activeLoanCount()).arg(model.overdueLoanCount()));
}

void MainWindow::refreshBooks()
{
    const QSignalBlocker blocker(ui->booksTable);
    ui->booksTable->setRowCount(0);
    for (const Book &book : model.books()) {
        if (matches(book.inventory + " " + book.title + " " + book.author, ui->bookSearchEdit->text()))
            putRow(ui->booksTable, book.id, {book.inventory, book.title, book.author,
                QString::number(book.copies), QString::number(model.availableCopies(book.id))});
    }
}

void MainWindow::refreshReaders()
{
    const QSignalBlocker blocker(ui->readersTable);
    ui->readersTable->setRowCount(0);
    for (const Reader &reader : model.readers()) {
        if (!matches(reader.ticket + " " + reader.fullName, ui->readerSearchEdit->text())) continue;
        int count = 0;
        for (const Loan &loan : model.loans())
            if (loan.readerId == reader.id && !loan.returnDate.isValid()) ++count;
        putRow(ui->readersTable, reader.id, {reader.ticket, reader.fullName, QString::number(count)});
    }
}

void MainWindow::refreshLoans()
{
    ui->loansTable->setRowCount(0);
    for (const Loan &loan : model.loans()) {
        const Book book = model.book(loan.bookId);
        const Reader reader = model.reader(loan.readerId);
        const QString status = LibraryModel::loanStatusText(loan);
        if (ui->statusFilter->currentIndex() > 0 && ui->statusFilter->currentText() != status) continue;
        if (!matches(book.title + " " + book.inventory + " " + reader.fullName + " " + reader.ticket,
                     ui->loanSearchEdit->text())) continue;
        putRow(ui->loansTable, loan.id, {book.title, reader.fullName, loan.issueDate.toString("dd.MM.yyyy"),
            loan.dueDate.toString("dd.MM.yyyy"), loan.returnDate.isValid() ?
            loan.returnDate.toString("dd.MM.yyyy") : QString("—"), status});
    }
}

void MainWindow::resetBook()
{
    currentBookId = 0;
    ui->booksTable->clearSelection();
    ui->inventoryEdit->clear();
    ui->bookTitleEdit->clear();
    ui->authorEdit->clear();
    ui->copiesSpin->setValue(1);
    ui->confirmBookDelete->setChecked(false);
    ui->bookForm->setTitle("Новая книга");
    ui->inventoryEdit->setFocus();
}

void MainWindow::resetReader()
{
    currentReaderId = 0;
    ui->readersTable->clearSelection();
    ui->ticketEdit->clear();
    ui->fullNameEdit->clear();
    ui->confirmReaderDelete->setChecked(false);
    ui->readerForm->setTitle("Новый читатель");
    ui->ticketEdit->setFocus();
}

void MainWindow::selectBook()
{
    const int id = selectedId(ui->booksTable);
    if (!id) return;
    const Book book = model.book(id);
    currentBookId = id;
    ui->confirmBookDelete->setChecked(false);
    ui->inventoryEdit->setText(book.inventory);
    ui->bookTitleEdit->setText(book.title);
    ui->authorEdit->setText(book.author);
    ui->copiesSpin->setValue(book.copies);
    ui->bookForm->setTitle("Редактирование книги");
}

void MainWindow::selectReader()
{
    const int id = selectedId(ui->readersTable);
    if (!id) return;
    const Reader reader = model.reader(id);
    currentReaderId = id;
    ui->confirmReaderDelete->setChecked(false);
    ui->ticketEdit->setText(reader.ticket);
    ui->fullNameEdit->setText(reader.fullName);
    ui->readerForm->setTitle("Редактирование читателя");
}

void MainWindow::saveBook()
{
    QString error;
    const bool ok = currentBookId ? model.updateBook(currentBookId, ui->inventoryEdit->text(),
        ui->bookTitleEdit->text(), ui->authorEdit->text(), ui->copiesSpin->value(), &error) :
        model.addBook(ui->inventoryEdit->text(), ui->bookTitleEdit->text(), ui->authorEdit->text(),
                      ui->copiesSpin->value(), &error);
    if (!ok) { showMessage(error, true); return; }
    ui->bookSearchEdit->clear();
    refreshAll();
    resetBook();
    showMessage("Книга сохранена.");
}

void MainWindow::saveReader()
{
    QString error;
    const bool ok = currentReaderId ? model.updateReader(currentReaderId, ui->ticketEdit->text(),
        ui->fullNameEdit->text(), &error) : model.addReader(ui->ticketEdit->text(), ui->fullNameEdit->text(), &error);
    if (!ok) { showMessage(error, true); return; }
    ui->readerSearchEdit->clear();
    refreshAll();
    resetReader();
    showMessage("Читатель сохранён.");
}

void MainWindow::removeBook()
{
    if (!currentBookId) { showMessage("Сначала выберите книгу в таблице.", true); return; }
    if (!ui->confirmBookDelete->isChecked()) {
        showMessage("Для удаления отметьте подтверждение под карточкой книги.", true);
        return;
    }
    QString error;
    if (!model.removeBook(currentBookId, &error)) { showMessage(error, true); return; }
    refreshAll();
    resetBook();
    showMessage("Книга удалена.");
}

void MainWindow::removeReader()
{
    if (!currentReaderId) { showMessage("Сначала выберите читателя в таблице.", true); return; }
    if (!ui->confirmReaderDelete->isChecked()) {
        showMessage("Для удаления отметьте подтверждение под карточкой читателя.", true);
        return;
    }
    QString error;
    if (!model.removeReader(currentReaderId, &error)) { showMessage(error, true); return; }
    refreshAll();
    resetReader();
    showMessage("Читатель удалён.");
}

void MainWindow::issueBook()
{
    QString error;
    if (!model.issueBook(ui->loanBookCombo->currentData().toInt(), ui->loanReaderCombo->currentData().toInt(),
                         ui->issueDateEdit->date(), ui->dueDateEdit->date(), &error)) {
        showMessage(error, true);
        return;
    }
    refreshAll();
    showMessage("Выдача записана. Количество свободных экземпляров обновлено.");
}

void MainWindow::returnBook()
{
    const int id = selectedId(ui->loansTable);
    if (!id) { showMessage("Сначала выберите выдачу в таблице.", true); return; }
    QString error;
    if (!model.returnLoan(id, QDate::currentDate(), &error)) { showMessage(error, true); return; }
    refreshAll();
    showMessage("Возврат записан. Экземпляр снова доступен для выдачи.");
}
