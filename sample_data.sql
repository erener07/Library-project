USE library_db;

INSERT INTO Authors (full_name) VALUES
    ('George Orwell'),
    ('J.R.R. Tolkien'),
    ('Jane Austen'),
    ('Frank Herbert'),
    ('Fyodor Dostoevsky'),
    ('Ursula K. Le Guin');

INSERT INTO Categories (category_name) VALUES
    ('Dystopian'),
    ('Fantasy'),
    ('Classic'),
    ('Science Fiction'),
    ('Philosophy');

INSERT INTO Books (title, author_id, category_id, stock) VALUES
    ('1984', 1, 1, 5),
    ('Animal Farm', 1, 1, 4),
    ('The Hobbit', 2, 2, 3),
    ('The Lord of the Rings', 2, 2, 2),
    ('Pride and Prejudice', 3, 3, 4),
    ('Crime and Punishment', 5, 3, 3),
    ('Dune', 4, 4, 6),
    ('A Wizard of Earthsea', 6, 2, 2);

INSERT INTO Members (full_name, email) VALUES
    ('John Smith', 'john.smith@example.com'),
    ('Emily Davis', 'emily.davis@example.com'),
    ('Michael Brown', 'michael.brown@example.com'),
    ('Sarah Wilson', 'sarah.wilson@example.com'),
    ('David Miller', 'david.miller@example.com');

INSERT INTO Loans (book_id, member_id, loan_date, return_date) VALUES
    (1, 1, '2026-11-10', '2026-11-20'),
    (3, 1, '2026-11-22', NULL),
    (5, 2, '2026-11-15', '2026-11-25'),
    (7, 2, '2026-12-01', NULL),
    (2, 3, '2026-12-05', NULL),
    (6, 4, '2026-12-02', '2026-12-12');
