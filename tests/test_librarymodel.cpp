#include "librarymodel.h"
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <memory>

namespace {
QByteArray contents(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
bool put(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
void field(QJsonObject &root, const char *arrayName, int index,
           const QString &name, const QJsonValue &value)
{
    QJsonArray array = root[arrayName].toArray();
    QJsonObject record = array[index].toObject();
    record[name] = value; array[index] = record; root[arrayName] = array;
}
}

class TestLibraryModel : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void demoAndLookups();
    void initialLoadErrors();
    void mutatorsRequireLoad();
    void bookCrud();
    void invalidBook_data();
    void invalidBook();
    void readerCrud();
    void invalidReader_data();
    void invalidReader();
    void issueAndReturnCycle();
    void issueErrors_data();
    void issueErrors();
    void returnErrors_data();
    void returnErrors();
    void copiesAndHistory();
    void statuses_data();
    void statuses();
    void persistence();
    void corrupt_data();
    void corrupt();
    void writeFailure();
    void fileSizeLimits();
    void recordLimits_data();
    void recordLimits();
    void exhaustedIds();
private:
    std::unique_ptr<QTemporaryDir> dir;
    std::unique_ptr<LibraryModel> model;
    QString path, error;
};

void TestLibraryModel::init()
{
    dir.reset(new QTemporaryDir);
    QVERIFY(dir->isValid());
    path = dir->filePath("library.json");
    model.reset(new LibraryModel(path));
    QVERIFY2(model->load(&error), qPrintable(error));
}
void TestLibraryModel::demoAndLookups()
{
    QVERIFY(model->isReady());
    QCOMPARE(model->filePath(), path);
    QCOMPARE(model->books().size(), 4);
    QCOMPARE(model->readers().size(), 3);
    QCOMPARE(model->loans().size(), 2);
    QCOMPARE(model->book(1).copies, 2);
    QCOMPARE(model->reader(5).ticket, QString::fromUtf8("Ч-001"));
    QCOMPARE(model->loan(8).bookId, 1);
    QCOMPARE(model->book(-1).id, 0);
    QCOMPARE(model->reader(-1).id, 0);
    QCOMPARE(model->loan(-1).id, 0);
    QCOMPARE(model->availableCopies(1), 1);
    QCOMPARE(model->availableCopies(2), 3);
    QCOMPARE(model->availableCopies(-1), 0);
    QCOMPARE(model->activeLoanCount(), 1);
    QCOMPARE(model->activeLoanCount(3), 0);
    QCOMPARE(model->overdueLoanCount(), 1);
    QCOMPARE(model->overdueLoanCount(QDate()), 0);
    error = "old error";
    QVERIFY(model->load(&error));
    QVERIFY(error.isEmpty());
    QCOMPARE(model->loans().size(), 2);
}
void TestLibraryModel::initialLoadErrors()
{
    LibraryModel empty(QStringLiteral(" "));
    QVERIFY(!empty.load(&error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!empty.isReady());
    LibraryModel missing(dir->filePath("absent/library.json"));
    QVERIFY(!missing.load());
    QVERIFY(!missing.isReady());
    LibraryModel directory(dir->path());
    QVERIFY(!directory.load());
    const QString badPath = dir->filePath("bad.json");
    const QByteArray bad("{broken");
    QVERIFY(put(badPath, bad));
    LibraryModel badModel(badPath);
    QVERIFY(!badModel.load(&error));
    QVERIFY(!badModel.isReady());
    QVERIFY(!badModel.addReader("X", "Test"));
    QCOMPARE(contents(badPath), bad);
}
void TestLibraryModel::mutatorsRequireLoad()
{
    LibraryModel unloaded(dir->filePath("unloaded.json"));
    const QDate today = QDate::currentDate();
    QVERIFY(!unloaded.addBook("X", "Title", "Author", 1, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!unloaded.updateBook(1, "X", "Title", "Author", 1));
    QVERIFY(!unloaded.removeBook(1));
    QVERIFY(!unloaded.addReader("Y", "Reader"));
    QVERIFY(!unloaded.updateReader(5, "Y", "Reader"));
    QVERIFY(!unloaded.removeReader(5));
    QVERIFY(!unloaded.issueBook(1, 5, today, today));
    QVERIFY(!unloaded.returnLoan(8, today));
    QVERIFY(!QFile::exists(unloaded.filePath()));
}
void TestLibraryModel::bookCrud()
{
    QVERIFY(model->addBook("  NEW  ", "  Title  ", "  Author  ", 3, &error));
    const int id = model->books().last().id;
    QCOMPARE(model->book(id).inventory, QString("NEW"));
    QCOMPARE(model->book(id).title, QString("Title"));
    QCOMPARE(model->book(id).author, QString("Author"));
    QVERIFY(model->updateBook(id, "NEW-2", "Changed", "Another", 1));
    QCOMPARE(model->book(id).copies, 1);
    const QByteArray saved = contents(path);
    QVERIFY(!model->updateBook(id, model->book(1).inventory, "Changed", "Another", 1));
    QCOMPARE(model->book(id).inventory, QString("NEW-2"));
    QCOMPARE(contents(path), saved);
    QVERIFY(!model->updateBook(-1, "X", "X", "X", 1));
    QVERIFY(!model->removeBook(-1));
    QVERIFY(model->removeBook(id));
    QCOMPARE(model->book(id).id, 0);
    QCOMPARE(model->books().size(), 4);
}
void TestLibraryModel::invalidBook_data()
{
    QTest::addColumn<QString>("inventory");
    QTest::addColumn<QString>("title");
    QTest::addColumn<QString>("author");
    QTest::addColumn<int>("copies");
    QTest::newRow("blank-number") << " " << "Title" << "Author" << 1;
    QTest::newRow("long-number") << QString(31, 'x') << "Title" << "Author" << 1;
    QTest::newRow("duplicate-number") << QString::fromUtf8("кн-001") << "T" << "A" << 1;
    QTest::newRow("blank-title") << "X" << " " << "Author" << 1;
    QTest::newRow("long-title") << "X" << QString(151, 'x') << "Author" << 1;
    QTest::newRow("blank-author") << "X" << "Title" << " " << 1;
    QTest::newRow("long-author") << "X" << "Title" << QString(101, 'x') << 1;
    QTest::newRow("newline") << "X" << "A\nB" << "Author" << 1;
    QTest::newRow("carriage-return") << "X" << "A\rB" << "Author" << 1;
    QTest::newRow("nul") << "X" << QString("A") + QChar(0) + "B" << "Author" << 1;
    QTest::newRow("zero-copies") << "X" << "Title" << "Author" << 0;
    QTest::newRow("negative-copies") << "X" << "Title" << "Author" << -1;
    QTest::newRow("too-many-copies") << "X" << "Title" << "Author" << 1001;
}
void TestLibraryModel::invalidBook()
{
    QFETCH(QString, inventory); QFETCH(QString, title); QFETCH(QString, author); QFETCH(int, copies);
    const QByteArray saved = contents(path);
    QVERIFY(!model->addBook(inventory, title, author, copies, &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(model->books().size(), 4);
    QCOMPARE(contents(path), saved);
}
void TestLibraryModel::readerCrud()
{
    QVERIFY(model->addReader("  NEW  ", "  Test Reader  "));
    const int id = model->readers().last().id;
    QCOMPARE(model->reader(id).ticket, QString("NEW"));
    QCOMPARE(model->reader(id).fullName, QString("Test Reader"));
    QVERIFY(model->updateReader(id, "NEW-2", "Changed"));
    QCOMPARE(model->reader(id).fullName, QString("Changed"));
    const QByteArray saved = contents(path);
    QVERIFY(!model->updateReader(id, model->reader(5).ticket, "Changed"));
    QCOMPARE(model->reader(id).ticket, QString("NEW-2"));
    QCOMPARE(contents(path), saved);
    QVERIFY(!model->updateReader(-1, "X", "X"));
    QVERIFY(!model->removeReader(-1));
    QVERIFY(model->removeReader(id));
    QCOMPARE(model->reader(id).id, 0);
    QCOMPARE(model->readers().size(), 3);
}
void TestLibraryModel::invalidReader_data()
{
    QTest::addColumn<QString>("ticket"); QTest::addColumn<QString>("name");
    QTest::newRow("blank-ticket") << " " << "Reader";
    QTest::newRow("long-ticket") << QString(31, 'x') << "Reader";
    QTest::newRow("duplicate-ticket") << QString::fromUtf8("ч-001") << "Reader";
    QTest::newRow("blank-name") << "X" << " ";
    QTest::newRow("long-name") << "X" << QString(101, 'x');
    QTest::newRow("newline") << "X" << "A\nB";
}
void TestLibraryModel::invalidReader()
{
    QFETCH(QString, ticket); QFETCH(QString, name);
    const QByteArray saved = contents(path);
    QVERIFY(!model->addReader(ticket, name, &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(model->readers().size(), 3);
    QCOMPARE(contents(path), saved);
}
void TestLibraryModel::issueAndReturnCycle()
{
    const QDate today = QDate::currentDate();
    QVERIFY(model->issueBook(3, 7, today, today));
    const int id = model->loans().last().id;
    QCOMPARE(model->availableCopies(3), 1);
    QCOMPARE(model->activeLoanCount(3), 1);
    const QByteArray active = contents(path);
    // Проверяем дубликат, пока второй экземпляр ещё свободен.
    QVERIFY(!model->issueBook(3, 7, today, today.addDays(7)));
    QCOMPARE(contents(path), active);
    QVERIFY(model->returnLoan(id, today));
    QCOMPARE(model->loan(id).returnDate, today);
    QCOMPARE(model->availableCopies(3), 2);
    QCOMPARE(model->loans().size(), 3);
    const QByteArray returned = contents(path);
    QVERIFY(!model->returnLoan(id, today));
    QCOMPARE(contents(path), returned);
    QVERIFY(model->issueBook(3, 7, today, today.addDays(14)));
    QVERIFY(model->loans().last().id > id);
    QCOMPARE(model->loans().size(), 4);
    QVERIFY(model->issueBook(4, 5, today, today.addDays(14)));
    QCOMPARE(model->availableCopies(4), 0);
    QVERIFY(!model->issueBook(4, 7, today, today.addDays(14), &error));
    QVERIFY(error.contains(QString::fromUtf8("Нет свободных")));
}
void TestLibraryModel::issueErrors_data()
{
    QTest::addColumn<int>("bookId"); QTest::addColumn<int>("readerId");
    QTest::addColumn<QDate>("issue"); QTest::addColumn<QDate>("due");
    const QDate today = QDate::currentDate();
    QTest::newRow("missing-book") << 99 << 7 << today << today;
    QTest::newRow("missing-reader") << 3 << 99 << today << today;
    QTest::newRow("invalid-issue") << 3 << 7 << QDate() << today;
    QTest::newRow("invalid-due") << 3 << 7 << today << QDate();
    QTest::newRow("future-issue") << 3 << 7 << today.addDays(1) << today.addDays(2);
    QTest::newRow("due-before-issue") << 3 << 7 << today << today.addDays(-1);
    QTest::newRow("issue-too-old") << 3 << 7 << QDate(1999, 12, 31) << today;
    QTest::newRow("due-too-late") << 3 << 7 << today << QDate(2101, 1, 1);
}
void TestLibraryModel::issueErrors()
{
    QFETCH(int, bookId); QFETCH(int, readerId); QFETCH(QDate, issue); QFETCH(QDate, due);
    const QByteArray saved = contents(path);
    QVERIFY(!model->issueBook(bookId, readerId, issue, due, &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(model->loans().size(), 2);
    QCOMPARE(contents(path), saved);
}
void TestLibraryModel::returnErrors_data()
{
    QTest::addColumn<int>("id"); QTest::addColumn<QDate>("date");
    const QDate today = QDate::currentDate();
    QTest::newRow("missing") << 99 << today;
    QTest::newRow("already-returned") << 9 << today;
    QTest::newRow("invalid") << 8 << QDate();
    QTest::newRow("future") << 8 << today.addDays(1);
    QTest::newRow("before-issue") << 8 << today.addDays(-22);
}
void TestLibraryModel::returnErrors()
{
    QFETCH(int, id); QFETCH(QDate, date);
    const QByteArray saved = contents(path);
    QVERIFY(!model->returnLoan(id, date, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!model->loan(8).returnDate.isValid());
    QCOMPARE(contents(path), saved);
}
void TestLibraryModel::copiesAndHistory()
{
    const QDate today = QDate::currentDate();
    QVERIFY(model->issueBook(1, 7, today, today.addDays(3)));
    const Book book = model->book(1);
    const QByteArray saved = contents(path);
    QVERIFY(!model->updateBook(1, book.inventory, book.title, book.author, 1));
    QCOMPARE(model->book(1).copies, 2);
    QCOMPARE(contents(path), saved);
    QVERIFY(!model->removeBook(1));
    QVERIFY(!model->removeBook(2));
    QVERIFY(!model->removeReader(5));
    QVERIFY(!model->removeReader(6));
    QVERIFY(model->updateBook(1, book.inventory, "New title", book.author, 2));
    QVERIFY(model->updateReader(5, model->reader(5).ticket, "New reader name"));
    QCOMPARE(model->loans().size(), 3);
    QCOMPARE(model->loan(8).bookId, 1);
    QVERIFY(model->removeBook(4));
}
void TestLibraryModel::statuses_data()
{
    QTest::addColumn<QDate>("due"); QTest::addColumn<QDate>("returned");
    QTest::addColumn<QDate>("today"); QTest::addColumn<int>("expected");
    QTest::addColumn<QString>("label");
    const QDate day(2026, 12, 7);
    QTest::newRow("yesterday") << day.addDays(-1) << QDate() << day << 1
                               << QString::fromUtf8("Просрочено");
    QTest::newRow("today") << day << QDate() << day << 0 << QString::fromUtf8("Выдано");
    QTest::newRow("tomorrow") << day.addDays(1) << QDate() << day << 0
                              << QString::fromUtf8("Выдано");
    QTest::newRow("returned") << day.addDays(-1) << day << day << 2
                              << QString::fromUtf8("Возвращено");
    QTest::newRow("invalid-today") << day << QDate() << QDate() << 0
                                   << QString::fromUtf8("Выдано");
    QTest::newRow("invalid-due") << QDate() << QDate() << day << 0 << QString::fromUtf8("Выдано");
}
void TestLibraryModel::statuses()
{
    QFETCH(QDate, due); QFETCH(QDate, returned); QFETCH(QDate, today);
    QFETCH(int, expected); QFETCH(QString, label);
    const Loan loan{1, 2, 3, today.addDays(-14), due, returned};
    QCOMPARE(int(LibraryModel::loanStatus(loan, today)), expected);
    QCOMPARE(LibraryModel::loanStatusText(loan, today), label);
}
void TestLibraryModel::persistence()
{
    QVERIFY(model->addBook("SAVE", QString::fromUtf8("Книга"), QString::fromUtf8("Автор"), 4));
    const int bookId = model->books().last().id;
    QVERIFY(model->addReader("SAVE", QString::fromUtf8("Новый читатель")));
    const int readerId = model->readers().last().id;
    const QDate today = QDate::currentDate();
    QVERIFY(model->issueBook(bookId, readerId, today.addDays(-1), today.addDays(3)));
    const int loanId = model->loans().last().id;
    LibraryModel reopened(path);
    QVERIFY(reopened.load());
    QCOMPARE(reopened.book(bookId).title, QString::fromUtf8("Книга"));
    QCOMPARE(reopened.reader(readerId).fullName, QString::fromUtf8("Новый читатель"));
    QCOMPARE(reopened.loan(loanId).dueDate, today.addDays(3));
    QCOMPARE(reopened.availableCopies(bookId), 3);
    QVERIFY(reopened.returnLoan(loanId, today));
    QVERIFY(reopened.addReader("NEXT", "Next"));
    QVERIFY(reopened.readers().last().id > loanId);
    const QJsonObject root = QJsonDocument::fromJson(contents(path)).object();
    QCOMPARE(root["version"].toInt(), 1);
    QVERIFY(model->load());
    QCOMPARE(model->loan(loanId).returnDate, today);
}

void TestLibraryModel::corrupt_data()
{
    QTest::addColumn<QString>("kind");
    const QStringList kinds = {"parse", "array-root", "version", "extra-root", "missing-root",
        "not-array", "not-book", "extra-book", "fraction-id", "bool-id", "negative-id",
        "zero-id", "large-id", "duplicate-id", "bad-book-string", "blank-title", "spaces",
        "copies-zero", "duplicate-inventory", "not-reader", "missing-reader-field",
        "bad-reader-string", "duplicate-ticket", "blank-reader", "not-loan", "extra-loan",
        "missing-book", "missing-reader", "invalid-date", "noncanonical-date", "numeric-date",
        "future-issue", "early-due", "early-return", "future-return", "numeric-return",
        "duplicate-active", "excess-active", "next-id", "zero-counter", "fraction-counter"};
    for (const QString &kind : kinds) QTest::newRow(qPrintable(kind)) << kind;
}
void TestLibraryModel::corrupt()
{
    QFETCH(QString, kind);
    QJsonObject root = QJsonDocument::fromJson(contents(path)).object();
    if (kind == "version") root["version"] = 2;
    if (kind == "extra-root") root["unknown"] = 0;
    if (kind == "missing-root") root.remove("nextId");
    if (kind == "not-array") root["books"] = 1;
    if (kind == "not-book") root["books"] = QJsonArray{1};
    if (kind == "extra-book") field(root, "books", 0, "unknown", 0);
    if (kind == "fraction-id") field(root, "books", 0, "id", 1.5);
    if (kind == "bool-id") field(root, "books", 0, "id", true);
    if (kind == "negative-id") field(root, "books", 0, "id", -1);
    if (kind == "zero-id") field(root, "books", 0, "id", 0);
    if (kind == "large-id") field(root, "books", 0, "id", 1000000001);
    if (kind == "duplicate-id") field(root, "readers", 0, "id", 1);
    if (kind == "bad-book-string") field(root, "books", 0, "author", true);
    if (kind == "blank-title") field(root, "books", 0, "title", "");
    if (kind == "spaces") field(root, "books", 0, "inventory", " SPACE ");
    if (kind == "copies-zero") field(root, "books", 0, "copies", 0);
    if (kind == "duplicate-inventory")
        field(root, "books", 1, "inventory", QString::fromUtf8("кн-001"));
    if (kind == "not-reader") root["readers"] = QJsonArray{false};
    if (kind == "missing-reader-field") field(root, "readers", 0, "ticket", QJsonValue());
    if (kind == "bad-reader-string") field(root, "readers", 0, "fullName", false);
    if (kind == "duplicate-ticket") field(root, "readers", 1, "ticket", QString::fromUtf8("ч-001"));
    if (kind == "blank-reader") field(root, "readers", 0, "fullName", "");
    if (kind == "not-loan") root["loans"] = QJsonArray{"text"};
    if (kind == "extra-loan") field(root, "loans", 0, "unknown", 0);
    if (kind == "missing-book") field(root, "loans", 0, "bookId", 99);
    if (kind == "missing-reader") field(root, "loans", 0, "readerId", 99);
    if (kind == "invalid-date") field(root, "loans", 0, "issueDate", "2026-02-30");
    if (kind == "noncanonical-date") field(root, "loans", 0, "issueDate", "2026-2-01");
    if (kind == "numeric-date") field(root, "loans", 0, "dueDate", 123);
    const QDate today = QDate::currentDate();
    if (kind == "future-issue")
        field(root, "loans", 0, "issueDate", today.addDays(1).toString(Qt::ISODate));
    if (kind == "early-due")
        field(root, "loans", 0, "dueDate", today.addDays(-22).toString(Qt::ISODate));
    if (kind == "early-return")
        field(root, "loans", 0, "returnDate", today.addDays(-22).toString(Qt::ISODate));
    if (kind == "future-return")
        field(root, "loans", 0, "returnDate", today.addDays(1).toString(Qt::ISODate));
    if (kind == "numeric-return") field(root, "loans", 0, "returnDate", 123);
    if (kind == "duplicate-active" || kind == "excess-active") {
        QJsonArray loans = root["loans"].toArray();
        QJsonObject loan = loans[0].toObject(); loan["id"] = 10;
        if (kind == "excess-active") {
            loan["readerId"] = 7; field(root, "books", 0, "copies", 1);
        }
        loans.append(loan); root["loans"] = loans; root["nextId"] = 11;
    }
    if (kind == "next-id") root["nextId"] = 9;
    if (kind == "zero-counter") root["nextId"] = 0;
    if (kind == "fraction-counter") root["nextId"] = 10.1;
    QByteArray bytes = QJsonDocument(root).toJson();
    if (kind == "parse") bytes = "{invalid";
    if (kind == "array-root") bytes = "[]";
    QVERIFY(put(path, bytes));
    QVERIFY(!model->load(&error));
    QVERIFY(!error.isEmpty());
    QVERIFY(model->isReady());
    QCOMPARE(model->books().size(), 4);
    QCOMPARE(model->readers().size(), 3);
    QCOMPARE(model->loans().size(), 2);
    QCOMPARE(model->book(1).copies, 2);
    QCOMPARE(contents(path), bytes);
    LibraryModel fresh(path);
    QVERIFY(!fresh.load());
    QVERIFY(!fresh.isReady());
    QVERIFY(fresh.books().isEmpty());
}
void TestLibraryModel::writeFailure()
{
    const QByteArray original = contents(path);
    const QString backup = dir->filePath("backup.json");
    QVERIFY(QFile::rename(path, backup));
    // Каталог на месте файла создаёт воспроизводимую ошибку записи.
    QVERIFY(QDir().mkdir(path));
    QVERIFY(!model->addReader("FAIL", "Must not appear", &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(model->readers().size(), 3);
    QVERIFY(!model->returnLoan(8, QDate::currentDate()));
    QVERIFY(!model->loan(8).returnDate.isValid());
    QCOMPARE(contents(backup), original);
    QVERIFY(QDir().rmdir(path));
    QVERIFY(QFile::rename(backup, path));
    QVERIFY(model->addReader("OK", "Saved"));
    QCOMPARE(model->readers().last().id, 10);
}
void TestLibraryModel::fileSizeLimits()
{
    const int limit = 4 * 1024 * 1024;
    QVERIFY(put(path, QByteArray(limit + 1, ' ')));
    QVERIFY(!model->load());
    QCOMPARE(model->books().size(), 4);
    QJsonArray books, readers, loans;
    // Экранирование увеличивает размер JSON, хотя длины полей допустимы.
    const QString wide(150, QChar(1));
    for (int i = 1; i <= 1000; ++i) {
        const QString number = QString::number(i) + QString(25, QChar(0x4e00));
        books.append(QJsonObject{{"id", i}, {"inventory", number}, {"title", wide},
                                  {"author", wide.left(100)}, {"copies", 1}});
        readers.append(QJsonObject{{"id", 1000 + i}, {"ticket", number},
                                    {"fullName", wide.left(100)}});
    }
    for (int i = 1; i <= 10000; ++i)
        loans.append(QJsonObject{{"id", 2000 + i}, {"bookId", 1}, {"readerId", 1001},
            {"issueDate", "2020-01-01"}, {"dueDate", "2020-01-15"}, {"returnDate", "2020-01-10"}});
    QJsonObject root{{"version", 1}, {"nextId", 12001},
                      {"books", books}, {"readers", readers}, {"loans", loans}};
    const QByteArray compact = QJsonDocument(root).toJson(QJsonDocument::Compact);
    const int expandedSize = QJsonDocument(root).toJson().size();
    const QByteArray sizes = QByteArray::number(compact.size()) + "/" + QByteArray::number(expandedSize);
    QVERIFY2(compact.size() < limit && expandedSize > limit, sizes.constData());
    QVERIFY(put(path, compact));
    QVERIFY2(model->load(&error), qPrintable(error));
    const Reader reader = model->reader(1001);
    QVERIFY(!model->updateReader(reader.id, reader.ticket, "Changed", &error));
    QVERIFY(error.contains(QString::fromUtf8("4 МиБ")));
    QCOMPARE(model->reader(1001).fullName, reader.fullName);
    QCOMPARE(contents(path), compact);
}
void TestLibraryModel::recordLimits_data()
{
    QTest::addColumn<QString>("entity");
    QTest::newRow("books") << "books";
    QTest::newRow("readers") << "readers";
    QTest::newRow("loans") << "loans";
}
void TestLibraryModel::recordLimits()
{
    QFETCH(QString, entity);
    QJsonObject root = QJsonDocument::fromJson(contents(path)).object();
    QJsonArray array = root[entity].toArray();
    const int limit = entity == "loans" ? 10000 : 1000;
    while (array.size() <= limit) array.append(array.first());
    root[entity] = array;
    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Compact);
    QVERIFY(put(path, bytes));
    QVERIFY(!model->load(&error));
    QVERIFY(error.contains(QString::fromUtf8("количество записей")));
    QCOMPARE(model->books().size(), 4);
    QCOMPARE(contents(path), bytes);
}
void TestLibraryModel::exhaustedIds()
{
    QJsonObject root = QJsonDocument::fromJson(contents(path)).object();
    root["nextId"] = 1000000000;
    QVERIFY(put(path, QJsonDocument(root).toJson()));
    QVERIFY(model->load());
    const QDate today = QDate::currentDate();
    QVERIFY(!model->addBook("X", "Title", "Author", 1));
    QVERIFY(!model->addReader("X", "Reader"));
    QVERIFY(!model->issueBook(3, 7, today, today));
    const Book book = model->book(3);
    QVERIFY(model->updateBook(3, book.inventory, "Changed", book.author, book.copies));
    QVERIFY(model->returnLoan(8, today));
    QVERIFY(model->removeReader(7));
    root = QJsonDocument::fromJson(contents(path)).object();
    QCOMPARE(root["nextId"].toInt(), 1000000000);
}

QTEST_APPLESS_MAIN(TestLibraryModel)
#include "test_librarymodel.moc"
