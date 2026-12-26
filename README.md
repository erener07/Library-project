# Library Management System (COMP 337)

A simple desktop Library Management System built with C++, Win32 API, and MySQL C API.

## Features
- Manage books, members, and loans (Add, Update, Delete, Search)
- Multi-table JOIN view for loan records
- Summary reports using COUNT, SUM, and GROUP BY

## Files
- `main.cpp` - Win32 GUI and application entry point
- `db.h` / `db.cpp` - MySQL connection and prepared SQL queries
- `schema.sql` - Database tables and foreign key constraints
- `sample_data.sql` - Sample records for testing

## How to Run
1. Import `schema.sql` and `sample_data.sql` into MySQL.
2. Update your MySQL connection settings in `main.cpp`.
3. Compile with `g++`:
   ```bash
   g++ main.cpp db.cpp -o library.exe -I"C:\Program Files\MySQL\MySQL Server 8.0\include" -L"C:\Program Files\MySQL\MySQL Server 8.0\lib" -lmysql -lcomctl32 -lgdi32 -mwindows
