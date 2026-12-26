#include <windows.h>
#include <commctrl.h>
#include <cstdlib>
#include <string>
#include <vector>

#include "db.h"

enum {
    ID_TAB = 100,
    ID_BOOK_SEARCH_EDIT = 200, ID_BOOK_SEARCH_BTN, ID_BOOK_FILTER_CB, ID_BOOK_FILTER_BTN, ID_BOOK_RESET_BTN,
    ID_BOOK_LIST, ID_BOOK_TITLE, ID_BOOK_AUTHOR, ID_BOOK_CAT, ID_BOOK_STOCK,
    ID_BOOK_ADD, ID_BOOK_UPD, ID_BOOK_DEL, ID_BOOK_CLR,
    ID_MEM_SEARCH_EDIT = 300, ID_MEM_SEARCH_BTN, ID_MEM_RESET_BTN,
    ID_MEM_LIST, ID_MEM_NAME, ID_MEM_EMAIL,
    ID_MEM_ADD, ID_MEM_UPD, ID_MEM_DEL, ID_MEM_CLR,
    ID_LOAN_ACTIVE = 400, ID_LOAN_FILTER_CB, ID_LOAN_FILTER_BTN, ID_LOAN_REFRESH_BTN,
    ID_LOAN_LIST, ID_LOAN_BOOK, ID_LOAN_MEM, ID_LOAN_DATE, ID_LOAN_RET,
    ID_LOAN_ADD, ID_LOAN_UPD, ID_LOAN_DEL, ID_LOAN_CLR,
    ID_REP_REFRESH = 500, ID_REP_CAT_LIST, ID_REP_LOAN_LIST
};

static MYSQL* gConn = NULL;
static HFONT gFont = NULL;
static HWND gWnd = NULL, gTab = NULL;
static std::vector<HWND> gTabCtrls[4];

static HWND hBookSearch, hBookFilter, hBookList, hBookTitle, hBookAuthor, hBookCat, hBookStock;
static HWND hMemSearch, hMemList, hMemName, hMemEmail;
static HWND hLoanActive, hLoanFilter, hLoanList, hLoanBook, hLoanMem, hLoanDate, hLoanRet;
static HWND hRepCatList, hRepLoanList;

static std::vector<Book> gBooks;
static std::vector<Member> gMembers;
static std::vector<Loan> gLoans;
static int gSelBook = -1, gSelMem = -1, gSelLoan = -1;

static void msgErr(const std::string& s) {
    MessageBoxA(gWnd, s.c_str(), "Error", MB_OK | MB_ICONERROR);
}

static bool confirmDel(const char* text) {
    return MessageBoxA(gWnd, text, "Confirm", MB_YESNO | MB_ICONQUESTION) == IDYES;
}

static std::string getText(HWND h) {
    int n = GetWindowTextLengthA(h);
    if (n <= 0) return "";
    std::string s(n, '\0');
    GetWindowTextA(h, &s[0], n + 1);
    return s;
}

static bool parseInt(const std::string& s, int& out) {
    if (s.empty()) return false;
    char* end = NULL;
    long v = std::strtol(s.c_str(), &end, 10);
    if (end == s.c_str() || *end != '\0') return false;
    out = (int)v;
    return true;
}

static void addCombo(HWND cb, const std::string& label, int id) {
    int idx = (int)SendMessageA(cb, CB_ADDSTRING, 0, (LPARAM)label.c_str());
    SendMessageA(cb, CB_SETITEMDATA, idx, id);
}

static int getComboId(HWND cb) {
    int idx = (int)SendMessageA(cb, CB_GETCURSEL, 0, 0);
    return idx == CB_ERR ? -1 : (int)SendMessageA(cb, CB_GETITEMDATA, idx, 0);
}

static void setComboId(HWND cb, int target) {
    int n = (int)SendMessageA(cb, CB_GETCOUNT, 0, 0);
    for (int i = 0; i < n; i++) {
        if ((int)SendMessageA(cb, CB_GETITEMDATA, i, 0) == target) {
            SendMessageA(cb, CB_SETCURSEL, i, 0);
            return;
        }
    }
    SendMessageA(cb, CB_SETCURSEL, -1, 0);
}

static HWND makeCtrl(int tab, const char* cls, const char* txt, DWORD style, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowA(cls, txt, WS_CHILD | WS_CLIPSIBLINGS | style, x, y, w, h, gWnd, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageA(c, WM_SETFONT, (WPARAM)gFont, TRUE);
    gTabCtrls[tab].push_back(c);
    return c;
}

static HWND makeList(int tab, int x, int y, int w, int h, int id, const char** cols, const int* widths, int count) {
    HWND lv = makeCtrl(tab, WC_LISTVIEWA, "", WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS, x, y, w, h, id);
    SendMessageA(lv, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
    for (int i = 0; i < count; i++) {
        LVCOLUMNA c;
        ZeroMemory(&c, sizeof(c));
        c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        c.pszText = (LPSTR)cols[i];
        c.cx = widths[i];
        c.iSubItem = i;
        SendMessageA(lv, LVM_INSERTCOLUMNA, i, (LPARAM)&c);
    }
    return lv;
}

static void addRow(HWND lv, int row, const std::vector<std::string>& vals) {
    LVITEMA it;
    ZeroMemory(&it, sizeof(it));
    it.mask = LVIF_TEXT;
    it.iItem = row;
    it.pszText = (LPSTR)vals[0].c_str();
    SendMessageA(lv, LVM_INSERTITEMA, 0, (LPARAM)&it);
    for (size_t i = 1; i < vals.size(); i++) {
        LVITEMA sub;
        ZeroMemory(&sub, sizeof(sub));
        sub.iSubItem = (int)i;
        sub.pszText = (LPSTR)vals[i].c_str();
        SendMessageA(lv, LVM_SETITEMTEXTA, row, (LPARAM)&sub);
    }
}

static void switchTab(int active) {
    for (int t = 0; t < 4; t++) {
        int cmd = (t == active) ? SW_SHOW : SW_HIDE;
        for (size_t i = 0; i < gTabCtrls[t].size(); i++) ShowWindow(gTabCtrls[t][i], cmd);
    }
}

static void fillBooks(const std::vector<Book>& rows) {
    gBooks = rows;
    gSelBook = -1;
    SendMessageA(hBookList, LVM_DELETEALLITEMS, 0, 0);
    for (size_t i = 0; i < gBooks.size(); i++) {
        addRow(hBookList, (int)i, {
            std::to_string(gBooks[i].id), gBooks[i].title,
            gBooks[i].authorName, gBooks[i].categoryName, std::to_string(gBooks[i].stock)
        });
    }
}

static void fillMembers(const std::vector<Member>& rows) {
    gMembers = rows;
    gSelMem = -1;
    SendMessageA(hMemList, LVM_DELETEALLITEMS, 0, 0);
    for (size_t i = 0; i < gMembers.size(); i++) {
        addRow(hMemList, (int)i, {std::to_string(gMembers[i].id), gMembers[i].name, gMembers[i].email});
    }
}

static void fillLoans(const std::vector<Loan>& rows) {
    gLoans = rows;
    gSelLoan = -1;
    SendMessageA(hLoanList, LVM_DELETEALLITEMS, 0, 0);
    for (size_t i = 0; i < gLoans.size(); i++) {
        addRow(hLoanList, (int)i, {
            std::to_string(gLoans[i].id), gLoans[i].bookTitle, gLoans[i].memberName,
            gLoans[i].loanDate, gLoans[i].returnDate.empty() ? "-" : gLoans[i].returnDate
        });
    }
}

static void refreshCombos() {
    std::string err;
    std::vector<Author> authors;
    std::vector<Category> cats;
    std::vector<Book> books;
    std::vector<Member> members;

    if (getAuthors(gConn, authors, err)) {
        SendMessageA(hBookAuthor, CB_RESETCONTENT, 0, 0);
        for (size_t i = 0; i < authors.size(); i++) {
            addCombo(hBookAuthor, std::to_string(authors[i].id) + " - " + authors[i].name, authors[i].id);
        }
    }
    if (getCategories(gConn, cats, err)) {
        SendMessageA(hBookCat, CB_RESETCONTENT, 0, 0);
        SendMessageA(hBookFilter, CB_RESETCONTENT, 0, 0);
        addCombo(hBookFilter, "All Categories", 0);
        SendMessageA(hBookFilter, CB_SETCURSEL, 0, 0);
        for (size_t i = 0; i < cats.size(); i++) {
            std::string lbl = std::to_string(cats[i].id) + " - " + cats[i].name;
            addCombo(hBookCat, lbl, cats[i].id);
            addCombo(hBookFilter, lbl, cats[i].id);
        }
    }
    if (getBooks(gConn, books, err)) {
        SendMessageA(hLoanBook, CB_RESETCONTENT, 0, 0);
        for (size_t i = 0; i < books.size(); i++) {
            addCombo(hLoanBook, std::to_string(books[i].id) + " - " + books[i].title, books[i].id);
        }
    }
    if (getMembers(gConn, members, err)) {
        SendMessageA(hLoanMem, CB_RESETCONTENT, 0, 0);
        SendMessageA(hLoanFilter, CB_RESETCONTENT, 0, 0);
        addCombo(hLoanFilter, "All Members", 0);
        SendMessageA(hLoanFilter, CB_SETCURSEL, 0, 0);
        for (size_t i = 0; i < members.size(); i++) {
            std::string lbl = std::to_string(members[i].id) + " - " + members[i].name;
            addCombo(hLoanMem, lbl, members[i].id);
            addCombo(hLoanFilter, lbl, members[i].id);
        }
    }
}

static void refreshBooks() {
    std::string err;
    std::vector<Book> rows;
    if (!getBooks(gConn, rows, err)) msgErr("Database error: " + err);
    else fillBooks(rows);
}

static void refreshMembers() {
    std::string err;
    std::vector<Member> rows;
    if (!getMembers(gConn, rows, err)) msgErr("Database error: " + err);
    else fillMembers(rows);
}

static void refreshLoans() {
    std::string err;
    std::vector<Loan> rows;
    bool activeOnly = (SendMessageA(hLoanActive, BM_GETCHECK, 0, 0) == BST_CHECKED);
    if (!getLoans(gConn, activeOnly, rows, err)) msgErr("Database error: " + err);
    else fillLoans(rows);
}

static void refreshReports() {
    std::string err;
    std::vector<CategoryReport> cr;
    std::vector<MemberLoanReport> lr;

    if (!getCategoryReport(gConn, cr, err)) { msgErr("Database error: " + err); return; }
    SendMessageA(hRepCatList, LVM_DELETEALLITEMS, 0, 0);
    for (size_t i = 0; i < cr.size(); i++) {
        addRow(hRepCatList, (int)i, {
            std::to_string(cr[i].categoryId), cr[i].categoryName,
            std::to_string(cr[i].bookCount), std::to_string(cr[i].totalStock)
        });
    }

    if (!getLoanReport(gConn, lr, err)) { msgErr("Database error: " + err); return; }
    SendMessageA(hRepLoanList, LVM_DELETEALLITEMS, 0, 0);
    for (size_t i = 0; i < lr.size(); i++) {
        addRow(hRepLoanList, (int)i, {
            std::to_string(lr[i].memberId), lr[i].memberName, lr[i].email,
            std::to_string(lr[i].totalLoans), std::to_string(lr[i].activeLoans)
        });
    }
}

static void clearBookForm() {
    gSelBook = -1;
    SetWindowTextA(hBookTitle, "");
    SetWindowTextA(hBookStock, "1");
    SendMessageA(hBookAuthor, CB_SETCURSEL, -1, 0);
    SendMessageA(hBookCat, CB_SETCURSEL, -1, 0);
}

static void clearMemForm() {
    gSelMem = -1;
    SetWindowTextA(hMemName, "");
    SetWindowTextA(hMemEmail, "");
}

static void clearLoanForm() {
    gSelLoan = -1;
    SendMessageA(hLoanBook, CB_SETCURSEL, -1, 0);
    SendMessageA(hLoanMem, CB_SETCURSEL, -1, 0);
    SetWindowTextA(hLoanDate, "2026-12-25");
    SetWindowTextA(hLoanRet, "");
}

static void buildUI(HWND hwnd) {
    gWnd = hwnd;
    gFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

    gTab = CreateWindowA(WC_TABCONTROLA, "", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                         10, 10, 865, 520, hwnd, (HMENU)ID_TAB, NULL, NULL);
    SendMessageA(gTab, WM_SETFONT, (WPARAM)gFont, TRUE);

    const char* tabs[4] = {"Books", "Members", "Loans", "Reports"};
    for (int i = 0; i < 4; i++) {
        TCITEMA ti;
        ZeroMemory(&ti, sizeof(ti));
        ti.mask = TCIF_TEXT;
        ti.pszText = (LPSTR)tabs[i];
        SendMessageA(gTab, TCM_INSERTITEMA, i, (LPARAM)&ti);
    }

    const char* bookCols[5] = {"ID", "Title", "Author", "Category", "Stock"};
    const int bookW[5] = {55, 280, 210, 180, 80};
    makeCtrl(0, "STATIC", "Title:", 0, 25, 48, 45, 20, 0);
    hBookSearch = makeCtrl(0, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL, 75, 45, 190, 23, ID_BOOK_SEARCH_EDIT);
    makeCtrl(0, "BUTTON", "Search", 0, 275, 44, 75, 25, ID_BOOK_SEARCH_BTN);
    makeCtrl(0, "STATIC", "Category:", 0, 370, 48, 60, 20, 0);
    hBookFilter = makeCtrl(0, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL, 435, 45, 180, 200, ID_BOOK_FILTER_CB);
    makeCtrl(0, "BUTTON", "Filter", 0, 625, 44, 70, 25, ID_BOOK_FILTER_BTN);
    makeCtrl(0, "BUTTON", "Reset", 0, 705, 44, 70, 25, ID_BOOK_RESET_BTN);
    hBookList = makeList(0, 25, 80, 835, 280, ID_BOOK_LIST, bookCols, bookW, 5);
    makeCtrl(0, "STATIC", "Title:", 0, 25, 380, 65, 20, 0);
    hBookTitle = makeCtrl(0, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL, 95, 377, 250, 23, ID_BOOK_TITLE);
    makeCtrl(0, "STATIC", "Author:", 0, 365, 380, 60, 20, 0);
    hBookAuthor = makeCtrl(0, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL, 430, 377, 210, 200, ID_BOOK_AUTHOR);
    makeCtrl(0, "STATIC", "Category:", 0, 25, 415, 65, 20, 0);
    hBookCat = makeCtrl(0, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL, 95, 412, 250, 200, ID_BOOK_CAT);
    makeCtrl(0, "STATIC", "Stock:", 0, 365, 415, 60, 20, 0);
    hBookStock = makeCtrl(0, "EDIT", "1", WS_BORDER | ES_AUTOHSCROLL, 430, 412, 90, 23, ID_BOOK_STOCK);
    makeCtrl(0, "BUTTON", "Add", 0, 25, 458, 90, 28, ID_BOOK_ADD);
    makeCtrl(0, "BUTTON", "Update", 0, 125, 458, 90, 28, ID_BOOK_UPD);
    makeCtrl(0, "BUTTON", "Delete", 0, 225, 458, 90, 28, ID_BOOK_DEL);
    makeCtrl(0, "BUTTON", "Clear", 0, 325, 458, 80, 28, ID_BOOK_CLR);

    const char* memCols[3] = {"ID", "Full Name", "Email"};
    const int memW[3] = {65, 330, 410};
    makeCtrl(1, "STATIC", "Search:", 0, 25, 48, 55, 20, 0);
    hMemSearch = makeCtrl(1, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL, 85, 45, 230, 23, ID_MEM_SEARCH_EDIT);
    makeCtrl(1, "BUTTON", "Search", 0, 325, 44, 80, 25, ID_MEM_SEARCH_BTN);
    makeCtrl(1, "BUTTON", "Reset", 0, 415, 44, 80, 25, ID_MEM_RESET_BTN);
    hMemList = makeList(1, 25, 80, 835, 290, ID_MEM_LIST, memCols, memW, 3);
    makeCtrl(1, "STATIC", "Full Name:", 0, 25, 392, 70, 20, 0);
    hMemName = makeCtrl(1, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL, 100, 389, 250, 23, ID_MEM_NAME);
    makeCtrl(1, "STATIC", "Email:", 0, 370, 392, 50, 20, 0);
    hMemEmail = makeCtrl(1, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL, 425, 389, 280, 23, ID_MEM_EMAIL);
    makeCtrl(1, "BUTTON", "Add", 0, 25, 438, 90, 28, ID_MEM_ADD);
    makeCtrl(1, "BUTTON", "Update", 0, 125, 438, 90, 28, ID_MEM_UPD);
    makeCtrl(1, "BUTTON", "Delete", 0, 225, 438, 90, 28, ID_MEM_DEL);
    makeCtrl(1, "BUTTON", "Clear", 0, 325, 438, 80, 28, ID_MEM_CLR);

    const char* loanCols[5] = {"ID", "Book", "Member", "Loan Date", "Return Date"};
    const int loanW[5] = {55, 260, 215, 135, 135};
    hLoanActive = makeCtrl(2, "BUTTON", "Active Only", BS_AUTOCHECKBOX, 25, 46, 100, 22, ID_LOAN_ACTIVE);
    makeCtrl(2, "STATIC", "Member:", 0, 145, 48, 55, 20, 0);
    hLoanFilter = makeCtrl(2, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL, 205, 45, 210, 200, ID_LOAN_FILTER_CB);
    makeCtrl(2, "BUTTON", "Filter", 0, 425, 44, 75, 25, ID_LOAN_FILTER_BTN);
    makeCtrl(2, "BUTTON", "Refresh", 0, 510, 44, 80, 25, ID_LOAN_REFRESH_BTN);
    hLoanList = makeList(2, 25, 80, 835, 275, ID_LOAN_LIST, loanCols, loanW, 5);
    makeCtrl(2, "STATIC", "Book:", 0, 25, 375, 65, 20, 0);
    hLoanBook = makeCtrl(2, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL, 95, 372, 250, 200, ID_LOAN_BOOK);
    makeCtrl(2, "STATIC", "Member:", 0, 365, 375, 65, 20, 0);
    hLoanMem = makeCtrl(2, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL, 435, 372, 250, 200, ID_LOAN_MEM);
    makeCtrl(2, "STATIC", "Loan Date:", 0, 25, 412, 65, 20, 0);
    hLoanDate = makeCtrl(2, "EDIT", "2026-12-25", WS_BORDER | ES_AUTOHSCROLL, 95, 409, 130, 23, ID_LOAN_DATE);
    makeCtrl(2, "STATIC", "Return Date:", 0, 245, 412, 80, 20, 0);
    hLoanRet = makeCtrl(2, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL, 330, 409, 130, 23, ID_LOAN_RET);
    makeCtrl(2, "STATIC", "(YYYY-MM-DD, optional)", 0, 470, 412, 160, 20, 0);
    makeCtrl(2, "BUTTON", "Add", 0, 25, 455, 90, 28, ID_LOAN_ADD);
    makeCtrl(2, "BUTTON", "Update", 0, 125, 455, 90, 28, ID_LOAN_UPD);
    makeCtrl(2, "BUTTON", "Delete", 0, 225, 455, 90, 28, ID_LOAN_DEL);
    makeCtrl(2, "BUTTON", "Clear", 0, 325, 455, 80, 28, ID_LOAN_CLR);

    const char* catRepCols[4] = {"Category ID", "Category", "Book Count", "Total Stock"};
    const int catRepW[4] = {90, 330, 180, 180};
    const char* loanRepCols[5] = {"Member ID", "Member", "Email", "Total Loans", "Active Loans"};
    const int loanRepW[5] = {80, 220, 250, 125, 125};
    makeCtrl(3, "BUTTON", "Refresh Reports", 0, 25, 44, 120, 25, ID_REP_REFRESH);
    makeCtrl(3, "STATIC", "Books by Category (COUNT / SUM):", 0, 25, 78, 300, 20, 0);
    hRepCatList = makeList(3, 25, 100, 835, 175, ID_REP_CAT_LIST, catRepCols, catRepW, 4);
    makeCtrl(3, "STATIC", "Loans by Member (COUNT):", 0, 25, 288, 300, 20, 0);
    hRepLoanList = makeList(3, 25, 310, 835, 200, ID_REP_LOAN_LIST, loanRepCols, loanRepW, 5);

    SetWindowPos(gTab, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    switchTab(0);
}

static void onCommand(int id) {
    std::string err;

    if (id == ID_BOOK_SEARCH_BTN) {
        std::vector<Book> rows;
        if (!searchBooks(gConn, getText(hBookSearch), rows, err)) msgErr("Database error: " + err);
        else fillBooks(rows);
    } else if (id == ID_BOOK_FILTER_BTN) {
        int catId = getComboId(hBookFilter);
        if (catId <= 0) refreshBooks();
        else {
            std::vector<Book> rows;
            if (!filterBooksByCategory(gConn, catId, rows, err)) msgErr("Database error: " + err);
            else fillBooks(rows);
        }
    } else if (id == ID_BOOK_RESET_BTN) {
        SetWindowTextA(hBookSearch, "");
        SendMessageA(hBookFilter, CB_SETCURSEL, 0, 0);
        refreshBooks();
    } else if (id == ID_BOOK_ADD || id == ID_BOOK_UPD) {
        if (id == ID_BOOK_UPD && gSelBook <= 0) { msgErr("Please select a book first."); return; }
        std::string title = getText(hBookTitle);
        int aId = getComboId(hBookAuthor), cId = getComboId(hBookCat), stock = 0;
        if (title.empty() || aId <= 0 || cId <= 0) { msgErr("Please fill all fields."); return; }
        if (!parseInt(getText(hBookStock), stock)) { msgErr("Invalid stock value."); return; }
        bool ok = (id == ID_BOOK_ADD) ? addBook(gConn, title, aId, cId, stock, err)
                                      : updateBook(gConn, gSelBook, title, aId, cId, stock, err);
        if (!ok) msgErr("Database error: " + err);
        else { clearBookForm(); refreshCombos(); refreshBooks(); refreshLoans(); refreshReports(); }
    } else if (id == ID_BOOK_DEL) {
        if (gSelBook <= 0) { msgErr("Please select a book first."); return; }
        if (!confirmDel("Delete selected book?")) return;
        if (!deleteBook(gConn, gSelBook, err)) msgErr("Database error: " + err);
        else { clearBookForm(); refreshCombos(); refreshBooks(); refreshReports(); }
    } else if (id == ID_BOOK_CLR) {
        clearBookForm();
    } else if (id == ID_MEM_SEARCH_BTN) {
        std::vector<Member> rows;
        if (!searchMembers(gConn, getText(hMemSearch), rows, err)) msgErr("Database error: " + err);
        else fillMembers(rows);
    } else if (id == ID_MEM_RESET_BTN) {
        SetWindowTextA(hMemSearch, "");
        refreshMembers();
    } else if (id == ID_MEM_ADD || id == ID_MEM_UPD) {
        if (id == ID_MEM_UPD && gSelMem <= 0) { msgErr("Please select a member first."); return; }
        std::string name = getText(hMemName), email = getText(hMemEmail);
        if (name.empty() || email.empty()) { msgErr("Please fill all fields."); return; }
        bool ok = (id == ID_MEM_ADD) ? addMember(gConn, name, email, err)
                                     : updateMember(gConn, gSelMem, name, email, err);
        if (!ok) msgErr("Database error: " + err);
        else { clearMemForm(); refreshCombos(); refreshMembers(); refreshLoans(); refreshReports(); }
    } else if (id == ID_MEM_DEL) {
        if (gSelMem <= 0) { msgErr("Please select a member first."); return; }
        if (!confirmDel("Delete selected member?")) return;
        if (!deleteMember(gConn, gSelMem, err)) msgErr("Database error: " + err);
        else { clearMemForm(); refreshCombos(); refreshMembers(); refreshReports(); }
    } else if (id == ID_MEM_CLR) {
        clearMemForm();
    } else if (id == ID_LOAN_ACTIVE || id == ID_LOAN_REFRESH_BTN) {
        SendMessageA(hLoanFilter, CB_SETCURSEL, 0, 0);
        refreshLoans();
    } else if (id == ID_LOAN_FILTER_BTN) {
        int mId = getComboId(hLoanFilter);
        if (mId <= 0) refreshLoans();
        else {
            std::vector<Loan> rows;
            if (!getLoansByMember(gConn, mId, rows, err)) msgErr("Database error: " + err);
            else fillLoans(rows);
        }
    } else if (id == ID_LOAN_ADD || id == ID_LOAN_UPD) {
        if (id == ID_LOAN_UPD && gSelLoan <= 0) { msgErr("Please select a loan first."); return; }
        int bId = getComboId(hLoanBook), mId = getComboId(hLoanMem);
        std::string lDate = getText(hLoanDate), rDate = getText(hLoanRet);
        if (bId <= 0 || mId <= 0 || lDate.empty()) { msgErr("Please fill all required fields."); return; }
        bool ok = (id == ID_LOAN_ADD) ? addLoan(gConn, bId, mId, lDate, rDate, err)
                                      : updateLoan(gConn, gSelLoan, bId, mId, lDate, rDate, err);
        if (!ok) msgErr("Database error: " + err);
        else { clearLoanForm(); refreshLoans(); refreshReports(); }
    } else if (id == ID_LOAN_DEL) {
        if (gSelLoan <= 0) { msgErr("Please select a loan first."); return; }
        if (!confirmDel("Delete selected loan?")) return;
        if (!deleteLoan(gConn, gSelLoan, err)) msgErr("Database error: " + err);
        else { clearLoanForm(); refreshLoans(); refreshReports(); }
    } else if (id == ID_LOAN_CLR) {
        clearLoanForm();
    } else if (id == ID_REP_REFRESH) {
        refreshReports();
    }
}

static void onNotify(NMHDR* hdr) {
    if (hdr->idFrom == ID_TAB && hdr->code == TCN_SELCHANGE) {
        int t = (int)SendMessageA(gTab, TCM_GETCURSEL, 0, 0);
        switchTab(t);
        if (t == 3) refreshReports();
        return;
    }
    if (hdr->code != LVN_ITEMCHANGED) return;
    NMLISTVIEW* lv = (NMLISTVIEW*)hdr;
    if (!(lv->uNewState & LVIS_SELECTED) || lv->iItem < 0) return;

    if (hdr->idFrom == ID_BOOK_LIST && (size_t)lv->iItem < gBooks.size()) {
        const Book& b = gBooks[lv->iItem];
        gSelBook = b.id;
        SetWindowTextA(hBookTitle, b.title.c_str());
        SetWindowTextA(hBookStock, std::to_string(b.stock).c_str());
        setComboId(hBookAuthor, b.authorId);
        setComboId(hBookCat, b.categoryId);
    } else if (hdr->idFrom == ID_MEM_LIST && (size_t)lv->iItem < gMembers.size()) {
        const Member& m = gMembers[lv->iItem];
        gSelMem = m.id;
        SetWindowTextA(hMemName, m.name.c_str());
        SetWindowTextA(hMemEmail, m.email.c_str());
    } else if (hdr->idFrom == ID_LOAN_LIST && (size_t)lv->iItem < gLoans.size()) {
        const Loan& l = gLoans[lv->iItem];
        gSelLoan = l.id;
        setComboId(hLoanBook, l.bookId);
        setComboId(hLoanMem, l.memberId);
        SetWindowTextA(hLoanDate, l.loanDate.c_str());
        SetWindowTextA(hLoanRet, l.returnDate.c_str());
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_CREATE) {
        buildUI(hwnd);
        refreshCombos();
        refreshBooks();
        refreshMembers();
        refreshLoans();
        refreshReports();
        return 0;
    }
    if (msg == WM_COMMAND && HIWORD(wp) == BN_CLICKED) {
        onCommand(LOWORD(wp));
        return 0;
    }
    if (msg == WM_NOTIFY) {
        onNotify((NMHDR*)lp);
        return 0;
    }
    if (msg == WM_DESTROY) {
        closeDB(gConn);
        gConn = NULL;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nCmdShow) {
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_TAB_CLASSES};
    InitCommonControlsEx(&icc);

    std::string err;
    gConn = connectDB("127.0.0.1", "root", "YOUR_PASSWORD", "library_db", 3306, err);
    if (!gConn) {
        MessageBoxA(NULL, ("Database error: " + err).c_str(), "Error", MB_OK | MB_ICONERROR);
        return 1;
    }

    WNDCLASSA wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = "LibraryApp";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowA(
        "LibraryApp", "Library Management System",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 900, 580, NULL, NULL, hInst, NULL);

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);S
    }
    return (int)msg.wParam;
}
