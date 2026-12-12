#pragma once
#include <map>
#include <string>
#include <vector>
#include "Account.hpp"
#include "Transaction.hpp"

struct StatementLine {
    std::string section; // "Revenue", "Expense", "Asset", "Liability", "Equity"
    std::string name;
    long long amountCents;
};

struct FinancialStatements {
    std::vector<StatementLine> incomeStatement;
    long long totalRevenue = 0;
    long long totalExpenses = 0;
    long long netIncome = 0;

    std::vector<StatementLine> balanceSheet;
    long long totalAssets = 0;
    long long totalLiabilities = 0;
    long long totalEquity = 0;
    bool isBalanced = false;
};

// Owns the chart of accounts and the journal of posted transactions.
class Ledger {
public:
    // Throws if an account with this name already exists.
    void addAccount(const std::string& name, AccountType type);

    bool hasAccount(const std::string& name) const { return accounts_.count(name) > 0; }
    std::vector<std::string> accountNames() const;

    // Throws if any entry refers to an unknown account.
    void post(const Transaction& txn);

    const Account& account(const std::string& name) const;
    const std::map<std::string, Account>& accounts() const { return accounts_; }
    const std::vector<Transaction>& journal() const { return journal_; }

    FinancialStatements buildStatements() const;

    void printBalances() const;
    void printJournal() const;
    void printIncomeStatement(const std::string& periodLabel = "") const;
    void printBalanceSheet(const std::string& asOfDate = "") const;

private:
    std::map<std::string, Account> accounts_; // keyed by name, kept sorted
    std::vector<Transaction> journal_;        // in posting order
};

// Formats cents as "1234.56" (or "-1234.56").
std::string formatCents(long long cents);