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
```

## Prerequisites
OS: Windows 10 / 11
Compiler / IDE: Visual Studio 2022 or newer with Desktop development with C++ (MSVC, ISO C++20 /std:c++20)
Database: Microsoft SQL Server (Express or Developer Edition) + SQL Server Management Studio (SSMS)
Optional: OpenXLSX (via vcpkg) if you want direct .xlsx reading without saving spreadsheets as .csv

## Getting Started
1. Build the Project
1.  Clone this repository and open BookKeeping.sln (or BookKeeping.vcxproj) in Visual Studio.
2.  Select x64 (Debug or Release) as the target platform.
3.  Build the solution (Ctrl + Shift + B). odbc32.lib links automatically via #pragma comment(lib, "odbc32.lib").
(Optional .xlsx support: Install openxlsx:x64-windows via vcpkg, enable vcpkg manifest mode in Project Properties, and define USE_OPENXLSX in Preprocessor Definitions.)

2. Prepare Your Input CSV (transactions.csv)
Format your spreadsheet with the following 8 columns:

## Code Snippet:
```csv
RowType,Date,TxnID,Account,Type,Side,Amount,Description
ACCOUNT,,,Cash,Asset,,,
ACCOUNT,,,Accounts Payable,Liability,,,
ACCOUNT,,,Owner Capital,Equity,,,
ACCOUNT,,,Sales,Revenue,,,
ACCOUNT,,,Rent Expense,Expense,,,
TXN,2026-01-01,T001,Cash,,Debit,10000.00,Owner invests cash
TXN,2026-01-01,T001,Owner Capital,,Credit,10000.00,Owner invests cash
TXN,2026-01-05,T002,Cash,,Debit,2500.50,Cash sale
TXN,2026-01-05,T002,Sales,,Credit,2500.50,Cash sale
TXN,2026-01-10,T003,Rent Expense,,Debit,1200.00,Pay rent
TXN,2026-01-10,T003,Cash,,Credit,1200.00,Pay rent
```

3. Run the Application
```
Run from Visual Studio (Ctrl + F5) or pass arguments via command line:
-  BookKeeping.exe transactions.csv 2026-01-31 ".\SQLEXPRESS" BookkeepingDB

MSSQL Database Schema & Queries
-  On execution, the application creates BookkeepingDB (if not present) with four tables:
-  dbo.Accounts — Chart of Accounts with total debits, credits, and ending balances
-  dbo.JournalEntries — Full double-entry transaction log
-  dbo.AuditIssues — Line-by-line errors, warnings, and corrective suggestions
-  dbo.FinancialStatements — Generated Income Statement and Balance Sheet line items
```

## Run the following in SSMS to view formatted decimal reports:
```
USE BookkeepingDB;
GO
SELECT 
    ReportPeriod,
    StatementType,
    Section,
    LineItem,
    CAST(AmountCents / 100.0 AS DECIMAL(18, 2)) AS Amount
FROM dbo.FinancialStatements
ORDER BY RowID;
```

## License
This project is open-source and available under the MIT License.
