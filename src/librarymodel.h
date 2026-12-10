#ifndef LIBRARYMODEL_H
#define LIBRARYMODEL_H

#include <QDate>
#include <QList>
#include <QString>

struct Book
{
    int id = 0;
    QString inventory;
    QString title;
    QString author;
    int copies = 1;
};

struct Reader
{
    int id = 0;
    QString ticket;
    QString fullName;
};

struct Loan
{
    int id = 0;
    int bookId = 0;
    int readerId = 0;
    QDate issueDate;
    QDate dueDate;
    QDate returnDate;
};

enum class LoanStatus { Active, Overdue, Returned };

class LibraryModel
{
public:
    explicit LibraryModel(const QString &filePath);
    bool load(QString *error = nullptr);
    bool isReady() const { return m_ready; }
    QString filePath() const { return m_filePath; }
    QList<Book> books() const { return m_state.books; }
    QList<Reader> readers() const { return m_state.readers; }
    QList<Loan> loans() const { return m_state.loans; }
    Book book(int id) const;
    Reader reader(int id) const;
    Loan loan(int id) const;
    int availableCopies(int bookId) const;
    int activeLoanCount(int bookId = 0) const;
    int overdueLoanCount(const QDate &today = QDate::currentDate()) const;
    static LoanStatus loanStatus(const Loan &loan, const QDate &today = QDate::currentDate());
    static QString loanStatusText(const Loan &loan, const QDate &today = QDate::currentDate());

    bool addBook(const QString &inventory, const QString &title, const QString &author,
                 int copies, QString *error = nullptr);
    bool updateBook(int id, const QString &inventory, const QString &title,
                    const QString &author, int copies, QString *error = nullptr);
    bool removeBook(int id, QString *error = nullptr);
    bool addReader(const QString &ticket, const QString &fullName, QString *error = nullptr);
    bool updateReader(int id, const QString &ticket, const QString &fullName,
                      QString *error = nullptr);
    bool removeReader(int id, QString *error = nullptr);
    bool issueBook(int bookId, int readerId, const QDate &issueDate, const QDate &dueDate,
                   QString *error = nullptr);
    bool returnLoan(int loanId, const QDate &returnDate, QString *error = nullptr);

private:
    struct State
    {
        int nextId = 1;
        QList<Book> books;
        QList<Reader> readers;
        QList<Loan> loans;
    };
    static State demonstration();
    static bool validate(const State &state, QString *error);
    static bool read(const QString &path, State &state, QString *error);
    static bool write(const QString &path, const State &state, QString *error);
    bool accept(const State &state, QString *error);
    bool canModify(QString *error) const;
    QString m_filePath;
    State m_state;
    bool m_ready = false;
};

#endif
