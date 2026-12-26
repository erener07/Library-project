#include "db.h"

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <windows.h>
#include <mysql.h>

static bool isBlank(const std::string& s) {
    for (size_t i = 0; i < s.size(); i++) {
        if (!std::isspace(static_cast<unsigned char>(s[i]))) return false;
    }
    return true;
}

static std::string colStr(const char* buf, unsigned long len, size_t maxBuf, bool isNull) {
    if (isNull) return "";
    size_t n = len < (maxBuf - 1) ? len : (maxBuf - 1);
    return std::string(buf, n);
}

static void bindInt(MYSQL_BIND& b, int* val, bool* isNull = NULL) {
    b.buffer_type = MYSQL_TYPE_LONG;
    b.buffer = val;
    b.is_null = isNull;
}

static void bindStrIn(MYSQL_BIND& b, const std::string& s, unsigned long* len) {
    *len = (unsigned long)s.size();
    b.buffer_type = MYSQL_TYPE_STRING;
    b.buffer = (char*)s.c_str();
    b.buffer_length = *len;
    b.length = len;
}

static void bindOptStrIn(MYSQL_BIND& b, const std::string& s, unsigned long* len, bool* isNull) {
    *isNull = isBlank(s);
    *len = (unsigned long)s.size();
    b.buffer_type = *isNull ? MYSQL_TYPE_NULL : MYSQL_TYPE_STRING;
    b.buffer = *isNull ? NULL : (char*)s.c_str();
    b.buffer_length = *len;
    b.length = len;
    b.is_null = isNull;
}

static void bindStrOut(MYSQL_BIND& b, char* buf, size_t size, unsigned long* len, bool* isNull) {
    b.buffer_type = MYSQL_TYPE_STRING;
    b.buffer = buf;
    b.buffer_length = (unsigned long)(size - 1);
    b.length = len;
    b.is_null = isNull;
}

static bool execWrite(MYSQL* conn, const char* sql, MYSQL_BIND* params, bool checkRows, std::string& err) {
    if (!conn) { err = "Not connected."; return false; }
    MYSQL_STMT* stmt = mysql_stmt_init(conn);
    if (!stmt) { err = mysql_error(conn); return false; }

    if (mysql_stmt_prepare(stmt, sql, (unsigned long)std::strlen(sql)) != 0 ||
        mysql_stmt_bind_param(stmt, params) != 0 ||
        mysql_stmt_execute(stmt) != 0) {
        err = mysql_stmt_error(stmt);
        mysql_stmt_close(stmt);
        return false;
    }

    if (checkRows && mysql_stmt_affected_rows(stmt) == 0) {
        err = "Record not found.";
        mysql_stmt_close(stmt);
        return false;
    }

    mysql_stmt_close(stmt);
    return true;
}

static MYSQL_RES* runQuery(MYSQL* conn, const char* sql, std::string& err) {
    if (!conn) { err = "Not connected."; return NULL; }
    if (mysql_query(conn, sql) != 0) {
        err = mysql_error(conn);
        return NULL;
    }
    MYSQL_RES* res = mysql_store_result(conn);
    if (!res) err = mysql_error(conn);
    return res;
}

MYSQL* connectDB(const char* host, const char* user, const char* pass,
                 const char* dbName, unsigned int port, std::string& err) {
    MYSQL* conn = mysql_init(NULL);
    if (!conn) {
        err = "mysql_init() failed.";
        return NULL;
    }
    if (!mysql_real_connect(conn, host, user, pass, dbName, port, NULL, CLIENT_FOUND_ROWS)) {
        err = mysql_error(conn);
        mysql_close(conn);
        return NULL;
    }
    mysql_set_character_set(conn, "utf8mb4");
    return conn;
}

void closeDB(MYSQL* conn) {
    if (conn) mysql_close(conn);
}

bool getAuthors(MYSQL* conn, std::vector<Author>& out, std::string& err) {
    out.clear();
    MYSQL_RES* res = runQuery(conn, "SELECT author_id, full_name FROM Authors ORDER BY author_id", err);
    if (!res) return false;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != NULL) {
        Author a;
        a.id = row[0] ? std::atoi(row[0]) : 0;
        a.name = row[1] ? row[1] : "";
        out.push_back(a);
    }
    mysql_free_result(res);
    return true;
}

bool getCategories(MYSQL* conn, std::vector<Category>& out, std::string& err) {
    out.clear();
    MYSQL_RES* res = runQuery(conn, "SELECT category_id, category_name FROM Categories ORDER BY category_id", err);
    if (!res) return false;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != NULL) {
        Category c;
        c.id = row[0] ? std::atoi(row[0]) : 0;
        c.name = row[1] ? row[1] : "";
        out.push_back(c);
    }
    mysql_free_result(res);
    return true;
}

static bool fetchBooksStmt(MYSQL_STMT* stmt, std::vector<Book>& out, std::string& err) {
    int id = 0, authorId = 0, catId = 0, stock = 0;
    char title[256] = {}, authorName[256] = {}, catName[128] = {};
    unsigned long titleLen = 0, authorLen = 0, catLen = 0;
    bool isNull[7] = {};

    MYSQL_BIND r[7];
    std::memset(r, 0, sizeof(r));
    bindInt(r[0], &id, &isNull[0]);
    bindStrOut(r[1], title, sizeof(title), &titleLen, &isNull[1]);
    bindInt(r[2], &authorId, &isNull[2]);
    bindStrOut(r[3], authorName, sizeof(authorName), &authorLen, &isNull[3]);
    bindInt(r[4], &catId, &isNull[4]);
    bindStrOut(r[5], catName, sizeof(catName), &catLen, &isNull[5]);
    bindInt(r[6], &stock, &isNull[6]);

    if (mysql_stmt_bind_result(stmt, r) != 0) {
        err = mysql_stmt_error(stmt);
        return false;
    }

    while (true) {
        int st = mysql_stmt_fetch(stmt);
        if (st == MYSQL_NO_DATA) break;
        if (st != 0 && st != MYSQL_DATA_TRUNCATED) {
            err = mysql_stmt_error(stmt);
            out.clear();
            return false;
        }
        Book b;
        b.id = isNull[0] ? 0 : id;
        b.title = colStr(title, titleLen, sizeof(title), isNull[1]);
        b.authorId = isNull[2] ? 0 : authorId;
        b.authorName = colStr(authorName, authorLen, sizeof(authorName), isNull[3]);
        b.categoryId = isNull[4] ? 0 : catId;
        b.categoryName = colStr(catName, catLen, sizeof(catName), isNull[5]);
        b.stock = isNull[6] ? 0 : stock;
        out.push_back(b);
    }
    return true;
}

bool getBooks(MYSQL* conn, std::vector<Book>& out, std::string& err) {
    out.clear();
    const char* q =
        "SELECT b.book_id, b.title, b.author_id, a.full_name, b.category_id, c.category_name, b.stock "
        "FROM Books b JOIN Authors a ON b.author_id = a.author_id "
        "JOIN Categories c ON b.category_id = c.category_id ORDER BY b.book_id";

    MYSQL_RES* res = runQuery(conn, q, err);
    if (!res) return false;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != NULL) {
        Book b;
        b.id = row[0] ? std::atoi(row[0]) : 0;
        b.title = row[1] ? row[1] : "";
        b.authorId = row[2] ? std::atoi(row[2]) : 0;
        b.authorName = row[3] ? row[3] : "";
        b.categoryId = row[4] ? std::atoi(row[4]) : 0;
        b.categoryName = row[5] ? row[5] : "";
        b.stock = row[6] ? std::atoi(row[6]) : 0;
        out.push_back(b);
    }
    mysql_free_result(res);
    return true;
}

bool searchBooks(MYSQL* conn, const std::string& keyword, std::vector<Book>& out, std::string& err) {
    out.clear();
    if (!conn) { err = "Not connected."; return false; }

    MYSQL_STMT* stmt = mysql_stmt_init(conn);
    if (!stmt) { err = mysql_error(conn); return false; }

    const char* q =
        "SELECT b.book_id, b.title, b.author_id, a.full_name, b.category_id, c.category_name, b.stock "
        "FROM Books b JOIN Authors a ON b.author_id = a.author_id "
        "JOIN Categories c ON b.category_id = c.category_id WHERE b.title LIKE ? ORDER BY b.book_id";

    std::string pattern = "%" + keyword + "%";
    unsigned long len = 0;
    MYSQL_BIND p[1];
    std::memset(p, 0, sizeof(p));
    bindStrIn(p[0], pattern, &len);

    if (mysql_stmt_prepare(stmt, q, (unsigned long)std::strlen(q)) != 0 ||
        mysql_stmt_bind_param(stmt, p) != 0 ||
        mysql_stmt_execute(stmt) != 0) {
        err = mysql_stmt_error(stmt);
        mysql_stmt_close(stmt);
        return false;
    }

    bool ok = fetchBooksStmt(stmt, out, err);
    mysql_stmt_close(stmt);
    return ok;
}

bool filterBooksByCategory(MYSQL* conn, int categoryId, std::vector<Book>& out, std::string& err) {
    out.clear();
    if (!conn) { err = "Not connected."; return false; }

    MYSQL_STMT* stmt = mysql_stmt_init(conn);
    if (!stmt) { err = mysql_error(conn); return false; }

    const char* q =
        "SELECT b.book_id, b.title, b.author_id, a.full_name, b.category_id, c.category_name, b.stock "
        "FROM Books b JOIN Authors a ON b.author_id = a.author_id "
        "JOIN Categories c ON b.category_id = c.category_id WHERE b.category_id = ? ORDER BY b.book_id";

    MYSQL_BIND p[1];
    std::memset(p, 0, sizeof(p));
    bindInt(p[0], &categoryId);

    if (mysql_stmt_prepare(stmt, q, (unsigned long)std::strlen(q)) != 0 ||
        mysql_stmt_bind_param(stmt, p) != 0 ||
        mysql_stmt_execute(stmt) != 0) {
        err = mysql_stmt_error(stmt);
        mysql_stmt_close(stmt);
        return false;
    }

    bool ok = fetchBooksStmt(stmt, out, err);
    mysql_stmt_close(stmt);
    return ok;
}

bool addBook(MYSQL* conn, const std::string& title, int authorId, int categoryId, int stock, std::string& err) {
    if (isBlank(title)) { err = "Book title cannot be empty."; return false; }
    unsigned long len = 0;
    MYSQL_BIND p[4];
    std::memset(p, 0, sizeof(p));
    bindStrIn(p[0], title, &len);
    bindInt(p[1], &authorId);
    bindInt(p[2], &categoryId);
    bindInt(p[3], &stock);
    return execWrite(conn, "INSERT INTO Books (title, author_id, category_id, stock) VALUES (?, ?, ?, ?)", p, false, err);
}

bool updateBook(MYSQL* conn, int id, const std::string& title, int authorId, int categoryId, int stock, std::string& err) {
    if (isBlank(title)) { err = "Book title cannot be empty."; return false; }
    unsigned long len = 0;
    MYSQL_BIND p[5];
    std::memset(p, 0, sizeof(p));
    bindStrIn(p[0], title, &len);
    bindInt(p[1], &authorId);
    bindInt(p[2], &categoryId);
    bindInt(p[3], &stock);
    bindInt(p[4], &id);
    return execWrite(conn, "UPDATE Books SET title = ?, author_id = ?, category_id = ?, stock = ? WHERE book_id = ?", p, true, err);
}

bool deleteBook(MYSQL* conn, int id, std::string& err) {
    MYSQL_BIND p[1];
    std::memset(p, 0, sizeof(p));
    bindInt(p[0], &id);
    return execWrite(conn, "DELETE FROM Books WHERE book_id = ?", p, true, err);
}

bool getMembers(MYSQL* conn, std::vector<Member>& out, std::string& err) {
    out.clear();
    MYSQL_RES* res = runQuery(conn, "SELECT member_id, full_name, email FROM Members ORDER BY member_id", err);
    if (!res) return false;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != NULL) {
        Member m;
        m.id = row[0] ? std::atoi(row[0]) : 0;
        m.name = row[1] ? row[1] : "";
        m.email = row[2] ? row[2] : "";
        out.push_back(m);
    }
    mysql_free_result(res);
    return true;
}

bool searchMembers(MYSQL* conn, const std::string& keyword, std::vector<Member>& out, std::string& err) {
    out.clear();
    if (!conn) { err = "Not connected."; return false; }

    MYSQL_STMT* stmt = mysql_stmt_init(conn);
    if (!stmt) { err = mysql_error(conn); return false; }

    const char* q = "SELECT member_id, full_name, email FROM Members WHERE full_name LIKE ? OR email LIKE ? ORDER BY member_id";
    std::string pattern = "%" + keyword + "%";
    unsigned long len1 = 0, len2 = 0;
    MYSQL_BIND p[2];
    std::memset(p, 0, sizeof(p));
    bindStrIn(p[0], pattern, &len1);
    bindStrIn(p[1], pattern, &len2);

    if (mysql_stmt_prepare(stmt, q, (unsigned long)std::strlen(q)) != 0 ||
        mysql_stmt_bind_param(stmt, p) != 0 ||
        mysql_stmt_execute(stmt) != 0) {
        err = mysql_stmt_error(stmt);
        mysql_stmt_close(stmt);
        return false;
    }

    int id = 0;
    char name[256] = {}, email[256] = {};
    unsigned long nameLen = 0, emailLen = 0;
    bool isNull[3] = {};
    MYSQL_BIND r[3];
    std::memset(r, 0, sizeof(r));
    bindInt(r[0], &id, &isNull[0]);
    bindStrOut(r[1], name, sizeof(name), &nameLen, &isNull[1]);
    bindStrOut(r[2], email, sizeof(email), &emailLen, &isNull[2]);

    if (mysql_stmt_bind_result(stmt, r) != 0) {
        err = mysql_stmt_error(stmt);
        mysql_stmt_close(stmt);
        return false;
    }

    while (true) {
        int st = mysql_stmt_fetch(stmt);
        if (st == MYSQL_NO_DATA) break;
        if (st != 0 && st != MYSQL_DATA_TRUNCATED) {
            err = mysql_stmt_error(stmt);
            out.clear();
            mysql_stmt_close(stmt);
            return false;
        }
        Member m;
        m.id = isNull[0] ? 0 : id;
        m.name = colStr(name, nameLen, sizeof(name), isNull[1]);
        m.email = colStr(email, emailLen, sizeof(email), isNull[2]);
        out.push_back(m);
    }

    mysql_stmt_close(stmt);
    return true;
}

bool addMember(MYSQL* conn, const std::string& name, const std::string& email, std::string& err) {
    if (isBlank(name) || isBlank(email)) { err = "Name and email cannot be empty."; return false; }
    unsigned long len1 = 0, len2 = 0;
    MYSQL_BIND p[2];
    std::memset(p, 0, sizeof(p));
    bindStrIn(p[0], name, &len1);
    bindStrIn(p[1], email, &len2);
    return execWrite(conn, "INSERT INTO Members (full_name, email) VALUES (?, ?)", p, false, err);
}

bool updateMember(MYSQL* conn, int id, const std::string& name, const std::string& email, std::string& err) {
    if (isBlank(name) || isBlank(email)) { err = "Name and email cannot be empty."; return false; }
    unsigned long len1 = 0, len2 = 0;
    MYSQL_BIND p[3];
    std::memset(p, 0, sizeof(p));
    bindStrIn(p[0], name, &len1);
    bindStrIn(p[1], email, &len2);
    bindInt(p[2], &id);
    return execWrite(conn, "UPDATE Members SET full_name = ?, email = ? WHERE member_id = ?", p, true, err);
}

bool deleteMember(MYSQL* conn, int id, std::string& err) {
    MYSQL_BIND p[1];
    std::memset(p, 0, sizeof(p));
    bindInt(p[0], &id);
    return execWrite(conn, "DELETE FROM Members WHERE member_id = ?", p, true, err);
}

bool getLoans(MYSQL* conn, bool activeOnly, std::vector<Loan>& out, std::string& err) {
    out.clear();
    const char* q = activeOnly
        ? "SELECT l.loan_id, l.book_id, b.title, l.member_id, m.full_name, "
          "DATE_FORMAT(l.loan_date, '%Y-%m-%d'), DATE_FORMAT(l.return_date, '%Y-%m-%d') "
          "FROM Loans l JOIN Books b ON l.book_id = b.book_id JOIN Members m ON l.member_id = m.member_id "
          "WHERE l.return_date IS NULL ORDER BY l.loan_id"
        : "SELECT l.loan_id, l.book_id, b.title, l.member_id, m.full_name, "
          "DATE_FORMAT(l.loan_date, '%Y-%m-%d'), DATE_FORMAT(l.return_date, '%Y-%m-%d') "
          "FROM Loans l JOIN Books b ON l.book_id = b.book_id JOIN Members m ON l.member_id = m.member_id "
          "ORDER BY l.loan_id";

    MYSQL_RES* res = runQuery(conn, q, err);
    if (!res) return false;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != NULL) {
        Loan l;
        l.id = row[0] ? std::atoi(row[0]) : 0;
        l.bookId = row[1] ? std::atoi(row[1]) : 0;
        l.bookTitle = row[2] ? row[2] : "";
        l.memberId = row[3] ? std::atoi(row[3]) : 0;
        l.memberName = row[4] ? row[4] : "";
        l.loanDate = row[5] ? row[5] : "";
        l.returnDate = row[6] ? row[6] : "";
        out.push_back(l);
    }
    mysql_free_result(res);
    return true;
}

bool getLoansByMember(MYSQL* conn, int memberId, std::vector<Loan>& out, std::string& err) {
    out.clear();
    if (!conn) { err = "Not connected."; return false; }

    MYSQL_STMT* stmt = mysql_stmt_init(conn);
    if (!stmt) { err = mysql_error(conn); return false; }

    const char* q =
        "SELECT l.loan_id, l.book_id, b.title, l.member_id, m.full_name, "
        "DATE_FORMAT(l.loan_date, '%Y-%m-%d'), DATE_FORMAT(l.return_date, '%Y-%m-%d') "
        "FROM Loans l JOIN Books b ON l.book_id = b.book_id JOIN Members m ON l.member_id = m.member_id "
        "WHERE l.member_id = ? ORDER BY l.loan_date DESC, l.loan_id DESC";

    MYSQL_BIND p[1];
    std::memset(p, 0, sizeof(p));
    bindInt(p[0], &memberId);

    if (mysql_stmt_prepare(stmt, q, (unsigned long)std::strlen(q)) != 0 ||
        mysql_stmt_bind_param(stmt, p) != 0 ||
        mysql_stmt_execute(stmt) != 0) {
        err = mysql_stmt_error(stmt);
        mysql_stmt_close(stmt);
        return false;
    }

    int id = 0, bookId = 0, mId = 0;
    char title[256] = {}, memberName[256] = {}, loanDate[32] = {}, retDate[32] = {};
    unsigned long titleLen = 0, memberLen = 0, loanLen = 0, retLen = 0;
    bool isNull[7] = {};

    MYSQL_BIND r[7];
    std::memset(r, 0, sizeof(r));
    bindInt(r[0], &id, &isNull[0]);
    bindInt(r[1], &bookId, &isNull[1]);
    bindStrOut(r[2], title, sizeof(title), &titleLen, &isNull[2]);
    bindInt(r[3], &mId, &isNull[3]);
    bindStrOut(r[4], memberName, sizeof(memberName), &memberLen, &isNull[4]);
    bindStrOut(r[5], loanDate, sizeof(loanDate), &loanLen, &isNull[5]);
    bindStrOut(r[6], retDate, sizeof(retDate), &retLen, &isNull[6]);

    if (mysql_stmt_bind_result(stmt, r) != 0) {
        err = mysql_stmt_error(stmt);
        mysql_stmt_close(stmt);
        return false;
    }

    while (true) {
        int st = mysql_stmt_fetch(stmt);
        if (st == MYSQL_NO_DATA) break;
        if (st != 0 && st != MYSQL_DATA_TRUNCATED) {
            err = mysql_stmt_error(stmt);
            out.clear();
            mysql_stmt_close(stmt);
            return false;
        }
        Loan l;
        l.id = isNull[0] ? 0 : id;
        l.bookId = isNull[1] ? 0 : bookId;
        l.bookTitle = colStr(title, titleLen, sizeof(title), isNull[2]);
        l.memberId = isNull[3] ? 0 : mId;
        l.memberName = colStr(memberName, memberLen, sizeof(memberName), isNull[4]);
        l.loanDate = colStr(loanDate, loanLen, sizeof(loanDate), isNull[5]);
        l.returnDate = colStr(retDate, retLen, sizeof(retDate), isNull[6]);
        out.push_back(l);
    }

    mysql_stmt_close(stmt);
    return true;
}

bool addLoan(MYSQL* conn, int bookId, int memberId, const std::string& loanDate,
             const std::string& returnDate, std::string& err) {
    if (isBlank(loanDate)) { err = "Loan date cannot be empty."; return false; }
    unsigned long loanLen = 0, retLen = 0;
    bool retNull = false;
    MYSQL_BIND p[4];
    std::memset(p, 0, sizeof(p));
    bindInt(p[0], &bookId);
    bindInt(p[1], &memberId);
    bindStrIn(p[2], loanDate, &loanLen);
    bindOptStrIn(p[3], returnDate, &retLen, &retNull);
    return execWrite(conn, "INSERT INTO Loans (book_id, member_id, loan_date, return_date) VALUES (?, ?, ?, ?)", p, false, err);
}

bool updateLoan(MYSQL* conn, int id, int bookId, int memberId, const std::string& loanDate,
                const std::string& returnDate, std::string& err) {
    if (isBlank(loanDate)) { err = "Loan date cannot be empty."; return false; }
    unsigned long loanLen = 0, retLen = 0;
    bool retNull = false;
    MYSQL_BIND p[5];
    std::memset(p, 0, sizeof(p));
    bindInt(p[0], &bookId);
    bindInt(p[1], &memberId);
    bindStrIn(p[2], loanDate, &loanLen);
    bindOptStrIn(p[3], returnDate, &retLen, &retNull);
    bindInt(p[4], &id);
    return execWrite(conn, "UPDATE Loans SET book_id = ?, member_id = ?, loan_date = ?, return_date = ? WHERE loan_id = ?", p, true, err);
}

bool deleteLoan(MYSQL* conn, int id, std::string& err) {
    MYSQL_BIND p[1];
    std::memset(p, 0, sizeof(p));
    bindInt(p[0], &id);
    return execWrite(conn, "DELETE FROM Loans WHERE loan_id = ?", p, true, err);
}

bool getCategoryReport(MYSQL* conn, std::vector<CategoryReport>& out, std::string& err) {
    out.clear();
    const char* q =
        "SELECT c.category_id, c.category_name, COUNT(b.book_id), COALESCE(SUM(b.stock), 0) "
        "FROM Categories c LEFT JOIN Books b ON c.category_id = b.category_id "
        "GROUP BY c.category_id, c.category_name ORDER BY c.category_name";

    MYSQL_RES* res = runQuery(conn, q, err);
    if (!res) return false;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != NULL) {
        CategoryReport r;
        r.categoryId = row[0] ? std::atoi(row[0]) : 0;
        r.categoryName = row[1] ? row[1] : "";
        r.bookCount = row[2] ? std::atoi(row[2]) : 0;
        r.totalStock = row[3] ? std::atoi(row[3]) : 0;
        out.push_back(r);
    }
    mysql_free_result(res);
    return true;
}

bool getLoanReport(MYSQL* conn, std::vector<MemberLoanReport>& out, std::string& err) {
    out.clear();
    const char* q =
        "SELECT m.member_id, m.full_name, m.email, COUNT(l.loan_id), "
        "COALESCE(SUM(CASE WHEN l.loan_id IS NOT NULL AND l.return_date IS NULL THEN 1 ELSE 0 END), 0) "
        "FROM Members m LEFT JOIN Loans l ON m.member_id = l.member_id "
        "GROUP BY m.member_id, m.full_name, m.email ORDER BY COUNT(l.loan_id) DESC, m.full_name ASC";

    MYSQL_RES* res = runQuery(conn, q, err);
    if (!res) return false;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != NULL) {
        MemberLoanReport r;
        r.memberId = row[0] ? std::atoi(row[0]) : 0;
        r.memberName = row[1] ? row[1] : "";
        r.email = row[2] ? row[2] : "";
        r.totalLoans = row[3] ? std::atoi(row[3]) : 0;
        r.activeLoans = row[4] ? std::atoi(row[4]) : 0;
        out.push_back(r);
    }
    mysql_free_result(res);
    return true;
}
