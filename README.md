# C++20 Double-Entry Bookkeeping & MSSQL Engine

A C++20 double-entry accounting and bookkeeping application built for Windows with Visual Studio created by using Claude and Gemeni AI. It ingests financial transactions from CSV (and optionally Excel `.xlsx`) files, audits entries with automated error detection and typo suggestions, generates **Trial Balance**, **Income Statement (P&L)**, and **Balance Sheet** reports, and persists all accounting records directly into a **Microsoft SQL Server (MSSQL)** database via ODBC.

---

## Features

- **Strict Double-Entry Accounting Core:** Enforces $Debits = Credits$ on every `Transaction` object at construction and stores all monetary values in integer cents (`long long`) to eliminate floating-point rounding errors.
- **CSV & Excel Ingestion:** Parses Chart of Accounts (`ACCOUNT`) and transaction (`TXN`) rows from `.csv` files out of the box, with optional native `.xlsx` support via `OpenXLSX`.
- **Automated Bookkeeping Audit & Smart Suggestions:**
  - Flags unbalanced transactions and calculates the exact debit or credit adjustment needed.
  - Detects unknown account names and suggests the closest valid account using Levenshtein edit distance.
  - Identifies single-sided entries, missing dates, invalid amounts, and abnormal negative asset/expense balances.
- **Financial Statement Generation:** Automatically computes and formats:
  - General Journal & Trial Balance
  - Income Statement (Profit & Loss)
  - Balance Sheet ($\text{Assets} = \text{Liabilities} + \text{Equity} + \text{Net Income}$)
- **Direct MSSQL Database Export:** Connects via native Windows ODBC (`odbc32.lib`), automatically creates the target database and schema if they do not exist, and commits all records inside an atomic SQL transaction.

---

## Project Structure

```text
BookKeeping/
├── Entry.hpp            # Debit/Credit side enum and Entry struct
├── Account.hpp / .cpp   # Account types (Asset, Liability, Equity, Revenue, Expense) and normal balance rules
├── Transaction.hpp/.cpp # Immutable double-entry transaction validation
├── Ledger.hpp / .cpp    # Chart of accounts, journal posting, P&L, and Balance Sheet builders
├── Bookkeeper.hpp/.cpp  # CSV/XLSX parser, audit diagnostics, and Levenshtein typo suggester
├── SqlExporter.hpp/.cpp # Native Windows ODBC exporter for Microsoft SQL Server
├── main.cpp             # CLI entry point
└── transactions.csv     # Sample bookkeeping input file