#ifndef DB_H
#define DB_H

#include <string>
#include <vector>

struct MYSQL;

struct Author {
    int id = 0;
    std::string name;
};

struct Category {
    int id = 0;
    std::string name;
};

struct Book {
    int id = 0;
    std::string title;
    int authorId = 0;
    std::string authorName;
    int categoryId = 0;
    std::string categoryName;
    int stock = 0;
};

struct Member {
    int id = 0;
    std::string name;
    std::string email;
};

struct Loan {
    int id = 0;
    int bookId = 0;
    std::string bookTitle;
    int memberId = 0;
    std::string memberName;
    std::string loanDate;
    std::string returnDate;
};

struct CategoryReport {
    int categoryId = 0;
    std::string categoryName;
    int bookCount = 0;
    int totalStock = 0;
};

struct MemberLoanReport {
    int memberId = 0;
    std::string memberName;
    std::string email;
    int totalLoans = 0;
    int activeLoans = 0;
};

MYSQL* connectDB(const char* host, const char* user, const char* pass,
                 const char* dbName, unsigned int port, std::string& err);
void closeDB(MYSQL* conn);

bool getAuthors(MYSQL* conn, std::vector<Author>& out, std::string& err);
bool getCategories(MYSQL* conn, std::vector<Category>& out, std::string& err);

bool getBooks(MYSQL* conn, std::vector<Book>& out, std::string& err);
bool searchBooks(MYSQL* conn, const std::string& keyword, std::vector<Book>& out, std::string& err);
bool filterBooksByCategory(MYSQL* conn, int categoryId, std::vector<Book>& out, std::string& err);
bool addBook(MYSQL* conn, const std::string& title, int authorId, int categoryId, int stock, std::string& err);
bool updateBook(MYSQL* conn, int id, const std::string& title, int authorId, int categoryId, int stock, std::string& err);
bool deleteBook(MYSQL* conn, int id, std::string& err);

bool getMembers(MYSQL* conn, std::vector<Member>& out, std::string& err);
bool searchMembers(MYSQL* conn, const std::string& keyword, std::vector<Member>& out, std::string& err);
bool addMember(MYSQL* conn, const std::string& name, const std::string& email, std::string& err);
bool updateMember(MYSQL* conn, int id, const std::string& name, const std::string& email, std::string& err);
bool deleteMember(MYSQL* conn, int id, std::string& err);

bool getLoans(MYSQL* conn, bool activeOnly, std::vector<Loan>& out, std::string& err);
bool getLoansByMember(MYSQL* conn, int memberId, std::vector<Loan>& out, std::string& err);
bool addLoan(MYSQL* conn, int bookId, int memberId, const std::string& loanDate,
             const std::string& returnDate, std::string& err);
bool updateLoan(MYSQL* conn, int id, int bookId, int memberId, const std::string& loanDate,
                const std::string& returnDate, std::string& err);
bool deleteLoan(MYSQL* conn, int id, std::string& err);

bool getCategoryReport(MYSQL* conn, std::vector<CategoryReport>& out, std::string& err);
bool getLoanReport(MYSQL* conn, std::vector<MemberLoanReport>& out, std::string& err);

#endif
