#include "librarymodel.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QSaveFile>
#include <QSet>
#include <cmath>
#include <initializer_list>

namespace {
const qint64 MaxFileSize = 4 * 1024 * 1024;
const int IdLimit = 1000000000;

bool fail(QString *error, const QString &message)
{
    if (error) *error = message;
    return false;
}
bool textValid(const QString &text, int maximum)
{
    return !text.isEmpty() && text.size() <= maximum && text == text.trimmed()
        && !text.contains('\n') && !text.contains('\r') && !text.contains(QChar(0));
}
bool dateValid(const QDate &date)
{
    return date.isValid() && date.year() >= 2000 && date.year() <= 2100;
}
bool keysMatch(const QJsonObject &object, std::initializer_list<const char *> keys)
{
    if (object.size() != int(keys.size())) return false;
    for (const char *key : keys) if (!object.contains(QLatin1String(key))) return false;
    return true;
}
bool integer(const QJsonValue &value, int *result)
{
    if (!value.isDouble()) return false;
    const double number = value.toDouble();
    if (!std::isfinite(number) || std::floor(number) != number
        || number < 0 || number > IdLimit) return false;
    *result = int(number);
    return true;
}
bool stringValue(const QJsonValue &value, QString *result)
{
    if (!value.isString()) return false;
    *result = value.toString();
    return true;
}
bool dateValue(const QJsonValue &value, QDate *result, bool optional = false)
{
    if (!value.isString()) return false;
    const QString text = value.toString();
    if (optional && text.isEmpty()) { *result = QDate(); return true; }
    *result = QDate::fromString(text, Qt::ISODate);
    return dateValid(*result) && result->toString(Qt::ISODate) == text;
}
}

LibraryModel::LibraryModel(const QString &filePath) : m_filePath(filePath) {}

LibraryModel::State LibraryModel::demonstration()
{
    State state;
    state.books = {
        {1, QStringLiteral("КН-001"), QStringLiteral("Мастер и Маргарита"),
            QStringLiteral("Михаил Булгаков"), 2},
        {2, QStringLiteral("КН-002"), QStringLiteral("Капитанская дочка"),
            QStringLiteral("Александр Пушкин"), 3},
        {3, QStringLiteral("КН-003"), QStringLiteral("Рассказы"), QStringLiteral("Антон Чехов"), 2},
        {4, QStringLiteral("КН-004"), QStringLiteral("Алгоритмы и структуры данных"),
            QStringLiteral("Никлаус Вирт"), 1}
    };
    state.readers = {{5, QStringLiteral("Ч-001"), QStringLiteral("Анна Белова")},
                     {6, QStringLiteral("Ч-002"), QStringLiteral("Игорь Соколов")},
                     {7, QStringLiteral("Ч-003"), QStringLiteral("Мария Орлова")}};
    const QDate today = QDate::currentDate();
    state.loans = {{8, 1, 5, today.addDays(-21), today.addDays(-7), QDate()},
                   {9, 2, 6, today.addDays(-35), today.addDays(-21), today.addDays(-24)}};
    state.nextId = 10;
    return state;
}

bool LibraryModel::validate(const State &state, QString *error)
{
    if (state.books.size() > 1000 || state.readers.size() > 1000 || state.loans.size() > 10000)
        return fail(error, QStringLiteral("Превышено допустимое количество записей."));
    QSet<int> ids;
    int maximumId = 0;
    const auto acceptId = [&](int id) {
        if (id <= 0 || id >= IdLimit || ids.contains(id)) return false;
        ids.insert(id); maximumId = qMax(maximumId, id); return true;
    };
    QMap<int, int> copies;
    QSet<QString> inventories, tickets;
    QSet<int> readers;
    for (const Book &book : state.books) {
        if (!acceptId(book.id) || !textValid(book.inventory, 30) || !textValid(book.title, 150)
            || !textValid(book.author, 100) || book.copies < 1 || book.copies > 1000)
            return fail(error, QStringLiteral("Проверьте поля книги и количество экземпляров (1–1000)."));
        const QString key = book.inventory.toCaseFolded();
        if (inventories.contains(key))
            return fail(error, QStringLiteral("Инвентарный номер уже используется."));
        inventories.insert(key); copies.insert(book.id, book.copies);
    }
    for (const Reader &reader : state.readers) {
        if (!acceptId(reader.id) || !textValid(reader.ticket, 30) || !textValid(reader.fullName, 100))
            return fail(error, QStringLiteral("Укажите корректные номер билета и ФИО читателя."));
        const QString key = reader.ticket.toCaseFolded();
        if (tickets.contains(key)) return fail(error, QStringLiteral("Номер билета уже используется."));
        tickets.insert(key); readers.insert(reader.id);
    }
    QMap<int, int> issued;
    QSet<QString> activePairs;
    const QDate today = QDate::currentDate();
    for (const Loan &loan : state.loans) {
        if (!acceptId(loan.id) || !copies.contains(loan.bookId) || !readers.contains(loan.readerId))
            return fail(error, QStringLiteral("Выдача ссылается на отсутствующую книгу или читателя."));
        if (!dateValid(loan.issueDate) || !dateValid(loan.dueDate)
            || loan.issueDate > today || loan.dueDate < loan.issueDate)
            return fail(error, QStringLiteral("Выдача не может быть в будущем; срок — раньше выдачи."));
        if (loan.returnDate.isValid()) {
            if (!dateValid(loan.returnDate) || loan.returnDate < loan.issueDate || loan.returnDate > today)
                return fail(error, QStringLiteral("Дата возврата должна быть между выдачей и сегодня."));
        } else {
            const QString pair = QString::number(loan.bookId) + '/' + QString::number(loan.readerId);
            if (activePairs.contains(pair))
                return fail(error, QStringLiteral("Эта книга уже выдана выбранному читателю."));
            activePairs.insert(pair);
            if (++issued[loan.bookId] > copies.value(loan.bookId))
                return fail(error, QStringLiteral("Количество экземпляров меньше числа активных выдач."));
        }
    }
    if (state.nextId <= maximumId || state.nextId < 1 || state.nextId > IdLimit)
        return fail(error, QStringLiteral("Некорректный счётчик идентификаторов."));
    return true;
}

bool LibraryModel::read(const QString &path, State &state, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return fail(error, QStringLiteral("Не удалось прочитать данные: ") + file.errorString());
    if (file.size() > MaxFileSize) return fail(error, QStringLiteral("Файл данных превышает 4 МиБ."));
    const QByteArray bytes = file.readAll();
    if (file.error() != QFileDevice::NoError)
        return fail(error, QStringLiteral("Ошибка чтения файла: ") + file.errorString());
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(bytes, &parseError);
    const auto invalid = [error]() { return fail(error, QStringLiteral("Некорректная структура JSON.")); };
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) return invalid();
    const QJsonObject root = document.object();
    int version = 0;
    if (!keysMatch(root, {"version", "nextId", "books", "readers", "loans"})
        || !integer(root["version"], &version) || version != 1
        || !integer(root["nextId"], &state.nextId) || !root["books"].isArray()
        || !root["readers"].isArray() || !root["loans"].isArray()) return invalid();
    for (const QJsonValue &value : root["books"].toArray()) {
        if (!value.isObject()) return invalid();
        const QJsonObject object = value.toObject(); Book book;
        if (!keysMatch(object, {"id", "inventory", "title", "author", "copies"})
            || !integer(object["id"], &book.id) || !integer(object["copies"], &book.copies)
            || !stringValue(object["inventory"], &book.inventory)
            || !stringValue(object["title"], &book.title)
            || !stringValue(object["author"], &book.author)) return invalid();
        state.books.append(book);
    }
    for (const QJsonValue &value : root["readers"].toArray()) {
        if (!value.isObject()) return invalid();
        const QJsonObject object = value.toObject(); Reader reader;
        if (!keysMatch(object, {"id", "ticket", "fullName"})
            || !integer(object["id"], &reader.id) || !stringValue(object["ticket"], &reader.ticket)
            || !stringValue(object["fullName"], &reader.fullName)) return invalid();
        state.readers.append(reader);
    }
    for (const QJsonValue &value : root["loans"].toArray()) {
        if (!value.isObject()) return invalid();
        const QJsonObject object = value.toObject(); Loan loan;
        if (!keysMatch(object, {"id", "bookId", "readerId", "issueDate", "dueDate", "returnDate"})
            || !integer(object["id"], &loan.id) || !integer(object["bookId"], &loan.bookId)
            || !integer(object["readerId"], &loan.readerId)
            || !dateValue(object["issueDate"], &loan.issueDate)
            || !dateValue(object["dueDate"], &loan.dueDate)
            || !dateValue(object["returnDate"], &loan.returnDate, true)) return invalid();
        state.loans.append(loan);
    }
    return validate(state, error);
}

bool LibraryModel::write(const QString &path, const State &state, QString *error)
{
    QJsonArray books, readers, loans;
    for (const Book &book : state.books)
        books.append(QJsonObject{{"id", book.id}, {"inventory", book.inventory}, {"title", book.title},
                                 {"author", book.author}, {"copies", book.copies}});
    for (const Reader &reader : state.readers)
        readers.append(QJsonObject{{"id", reader.id}, {"ticket", reader.ticket},
                                   {"fullName", reader.fullName}});
    for (const Loan &loan : state.loans)
        loans.append(QJsonObject{{"id", loan.id}, {"bookId", loan.bookId}, {"readerId", loan.readerId},
            {"issueDate", loan.issueDate.toString(Qt::ISODate)},
            {"dueDate", loan.dueDate.toString(Qt::ISODate)},
            {"returnDate", loan.returnDate.isValid() ? loan.returnDate.toString(Qt::ISODate) : QString()}});
    const QJsonObject root{{"version", 1}, {"nextId", state.nextId},
                           {"books", books}, {"readers", readers}, {"loans", loans}};
    const QByteArray bytes = QJsonDocument(root).toJson();
    if (bytes.size() > MaxFileSize)
        return fail(error, QStringLiteral("Изменение не сохранено: размер данных превышает 4 МиБ."));
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return fail(error, QStringLiteral("Не удалось сохранить данные: ") + file.errorString());
    if (file.write(bytes) != bytes.size()) {
        file.cancelWriting();
        return fail(error, QStringLiteral("Не удалось полностью записать данные."));
    }
    if (!file.commit()) return fail(error, QStringLiteral("Не удалось заменить файл данных."));
    return true;
}

bool LibraryModel::load(QString *error)
{
    if (error) error->clear();
    if (m_filePath.trimmed().isEmpty()) return fail(error, QStringLiteral("Не указан путь к данным."));
    State loaded;
    if (QFile::exists(m_filePath)) {
        if (!read(m_filePath, loaded, error)) return false;
    } else {
        loaded = demonstration();
        if (!validate(loaded, error) || !write(m_filePath, loaded, error)) return false;
    }
    m_state = loaded; m_ready = true;
    return true;
}
bool LibraryModel::canModify(QString *error) const
{
    if (error) error->clear();
    return m_ready || fail(error, QStringLiteral("Сначала необходимо загрузить данные."));
}
bool LibraryModel::accept(const State &state, QString *error)
{
    // Состояние окна меняется только после успешной проверки и замены файла.
    if (!validate(state, error) || !write(m_filePath, state, error)) return false;
    m_state = state;
    return true;
}

Book LibraryModel::book(int id) const
{
    for (const Book &book : m_state.books) if (book.id == id) return book;
    return Book();
}
Reader LibraryModel::reader(int id) const
{
    for (const Reader &reader : m_state.readers) if (reader.id == id) return reader;
    return Reader();
}
Loan LibraryModel::loan(int id) const
{
    for (const Loan &loan : m_state.loans) if (loan.id == id) return loan;
    return Loan();
}
int LibraryModel::activeLoanCount(int bookId) const
{
    int count = 0;
    for (const Loan &loan : m_state.loans)
        if (!loan.returnDate.isValid() && (!bookId || loan.bookId == bookId)) ++count;
    return count;
}
int LibraryModel::availableCopies(int bookId) const
{
    const Book item = book(bookId);
    return item.id ? item.copies - activeLoanCount(bookId) : 0;
}
LoanStatus LibraryModel::loanStatus(const Loan &loan, const QDate &today)
{
    if (loan.returnDate.isValid()) return LoanStatus::Returned;
    // В день срока книга ещё не считается просроченной.
    return today.isValid() && loan.dueDate.isValid() && loan.dueDate < today
        ? LoanStatus::Overdue : LoanStatus::Active;
}
QString LibraryModel::loanStatusText(const Loan &loan, const QDate &today)
{
    switch (loanStatus(loan, today)) {
    case LoanStatus::Active: return QStringLiteral("Выдано");
    case LoanStatus::Overdue: return QStringLiteral("Просрочено");
    case LoanStatus::Returned: return QStringLiteral("Возвращено");
    }
    return QString();
}
int LibraryModel::overdueLoanCount(const QDate &today) const
{
    int count = 0;
    for (const Loan &loan : m_state.loans) if (loanStatus(loan, today) == LoanStatus::Overdue) ++count;
    return count;
}

bool LibraryModel::addBook(const QString &inventory, const QString &title, const QString &author,
                          int copies, QString *error)
{
    if (!canModify(error)) return false;
    if (m_state.nextId >= IdLimit) return fail(error, QStringLiteral("Закончились идентификаторы."));
    State next = m_state;
    next.books.append({next.nextId++, inventory.trimmed(), title.trimmed(), author.trimmed(), copies});
    return accept(next, error);
}
bool LibraryModel::updateBook(int id, const QString &inventory, const QString &title,
                             const QString &author, int copies, QString *error)
{
    if (!canModify(error)) return false;
    State next = m_state;
    for (Book &book : next.books) if (book.id == id) {
        book = {id, inventory.trimmed(), title.trimmed(), author.trimmed(), copies};
        return accept(next, error);
    }
    return fail(error, QStringLiteral("Книга не найдена."));
}
bool LibraryModel::removeBook(int id, QString *error)
{
    if (!canModify(error)) return false;
    for (const Loan &loan : m_state.loans) if (loan.bookId == id)
        return fail(error, QStringLiteral("Книга связана с историей выдач и не может быть удалена."));
    State next = m_state;
    for (int i = 0; i < next.books.size(); ++i) if (next.books[i].id == id) {
        next.books.removeAt(i); return accept(next, error);
    }
    return fail(error, QStringLiteral("Книга не найдена."));
}
bool LibraryModel::addReader(const QString &ticket, const QString &fullName, QString *error)
{
    if (!canModify(error)) return false;
    if (m_state.nextId >= IdLimit) return fail(error, QStringLiteral("Закончились идентификаторы."));
    State next = m_state;
    next.readers.append({next.nextId++, ticket.trimmed(), fullName.trimmed()});
    return accept(next, error);
}
bool LibraryModel::updateReader(int id, const QString &ticket, const QString &fullName, QString *error)
{
    if (!canModify(error)) return false;
    State next = m_state;
    for (Reader &reader : next.readers) if (reader.id == id) {
        reader = {id, ticket.trimmed(), fullName.trimmed()}; return accept(next, error);
    }
    return fail(error, QStringLiteral("Читатель не найден."));
}
bool LibraryModel::removeReader(int id, QString *error)
{
    if (!canModify(error)) return false;
    for (const Loan &loan : m_state.loans) if (loan.readerId == id)
        return fail(error, QStringLiteral("Читатель связан с историей выдач и не может быть удалён."));
    State next = m_state;
    for (int i = 0; i < next.readers.size(); ++i) if (next.readers[i].id == id) {
        next.readers.removeAt(i); return accept(next, error);
    }
    return fail(error, QStringLiteral("Читатель не найден."));
}
bool LibraryModel::issueBook(int bookId, int readerId, const QDate &issueDate, const QDate &dueDate,
                            QString *error)
{
    if (!canModify(error)) return false;
    if (m_state.nextId >= IdLimit) return fail(error, QStringLiteral("Закончились идентификаторы."));
    if (!book(bookId).id || !reader(readerId).id)
        return fail(error, QStringLiteral("Выберите существующие книгу и читателя."));
    if (availableCopies(bookId) < 1) return fail(error, QStringLiteral("Нет свободных экземпляров."));
    State next = m_state;
    next.loans.append({next.nextId++, bookId, readerId, issueDate, dueDate, QDate()});
    return accept(next, error);
}
bool LibraryModel::returnLoan(int loanId, const QDate &returnDate, QString *error)
{
    if (!canModify(error)) return false;
    State next = m_state;
    for (Loan &loan : next.loans) if (loan.id == loanId) {
        if (loan.returnDate.isValid()) return fail(error, QStringLiteral("Эта выдача уже закрыта."));
        if (!dateValid(returnDate) || returnDate < loan.issueDate || returnDate > QDate::currentDate())
            return fail(error, QStringLiteral("Дата возврата должна быть между выдачей и сегодня."));
        loan.returnDate = returnDate;
        return accept(next, error);
    }
    return fail(error, QStringLiteral("Выдача не найдена."));
}
