#include <iostream>
#include <string>
#include "Bookkeeper.hpp"
#include "Ledger.hpp"
#include "SqlExporter.hpp"

int main(int argc, char* argv[]) {
    std::string inputPath = (argc > 1) ? argv[1] : "transactions.csv";
    std::string periodLabel = (argc > 2) ? argv[2] : "2026-01-31";
    std::string sqlServer = (argc > 3) ? argv[3] : "localhost";      // Change to ".\\SQLEXPRESS" if using SQL Server Express
    std::string database = (argc > 4) ? argv[4] : "BookkeepingDB";

    Ledger ledger;
    Bookkeeper bookkeeper;

    std::cout << "Importing bookkeeping data from: " << inputPath << "\n\n";
    bookkeeper.importFile(inputPath, ledger);

    // 1. Audit & Error Suggestions
    bookkeeper.printAuditReport();

    // 2. General Journal & Trial Balance
    std::cout << "=== GENERAL JOURNAL ===\n";
    ledger.printJournal();
    std::cout << "\n=== TRIAL BALANCE ===\n";
    ledger.printBalances();
    std::cout << '\n';

    // 3. Income Statement (P&L)
    ledger.printIncomeStatement(periodLabel);
    std::cout << '\n';

    // 4. Balance Sheet
    ledger.printBalanceSheet(periodLabel);
    std::cout << '\n';

    // 5. Create database in MSSQL and store all bookkeeping tables
    if (SqlExporter::exportToMssql(sqlServer, database, ledger, bookkeeper.issues(), periodLabel)) {
        std::cout << "[OK] Saved bookkeeping database '" << database
            << "' on SQL Server '" << sqlServer << "'.\n";
    }
    else {
        std::cerr << "[FAILED] Could not export to MSSQL.\n";
        return 1;
    }

    return bookkeeper.hasErrors() ? 1 : 0;
}