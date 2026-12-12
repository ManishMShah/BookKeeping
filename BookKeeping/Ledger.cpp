#include "Ledger.hpp"
#include <cstdio>
#include <iostream>
#include <stdexcept>

void Ledger::addAccount(const std::string& name, AccountType type) {
    if (accounts_.count(name))
        throw std::invalid_argument("Account already exists: " + name);
    accounts_.emplace(name, Account(name, type));
}

void Ledger::post(const Transaction& txn) {
    // Check every account first, so a bad transaction changes nothing.
    for (const Entry& e : txn.entries())
        if (!accounts_.count(e.account))
            throw std::invalid_argument("Unknown account: " + e.account);

    for (const Entry& e : txn.entries())
        accounts_.at(e.account).apply(e);

    journal_.push_back(txn);
}

const Account& Ledger::account(const std::string& name) const {
    auto it = accounts_.find(name);
    if (it == accounts_.end())
        throw std::invalid_argument("Unknown account: " + name);
    return it->second;
}

std::vector<std::string> Ledger::accountNames() const {
    std::vector<std::string> names;
    names.reserve(accounts_.size());
    for (const auto& [name, _] : accounts_)
        names.push_back(name);
    return names;
}

FinancialStatements Ledger::buildStatements() const {
    FinancialStatements fs;

    for (const auto& [name, acct] : accounts_) {
        long long bal = acct.balance();
        switch (acct.type()) {
        case AccountType::Revenue:
            fs.incomeStatement.push_back({ "Revenue", name, bal });
            fs.totalRevenue += bal;
            break;
        case AccountType::Expense:
            fs.incomeStatement.push_back({ "Expense", name, bal });
            fs.totalExpenses += bal;
            break;
        case AccountType::Asset:
            fs.balanceSheet.push_back({ "Asset", name, bal });
            fs.totalAssets += bal;
            break;
        case AccountType::Liability:
            fs.balanceSheet.push_back({ "Liability", name, bal });
            fs.totalLiabilities += bal;
            break;
        case AccountType::Equity:
            fs.balanceSheet.push_back({ "Equity", name, bal });
            fs.totalEquity += bal;
            break;
        }
    }

    fs.netIncome = fs.totalRevenue - fs.totalExpenses;
    fs.balanceSheet.push_back({ "Equity", "Current Period Net Income", fs.netIncome });
    fs.totalEquity += fs.netIncome;
    fs.isBalanced = (fs.totalAssets == (fs.totalLiabilities + fs.totalEquity));

    return fs;
}

void Ledger::printBalances() const {
    std::printf("%-20s %-10s %12s\n", "Account", "Type", "Balance");
    for (const auto& [name, acct] : accounts_)
        std::printf("%-20s %-10s %12s\n", name.c_str(),
            toString(acct.type()).c_str(),
            formatCents(acct.balance()).c_str());
}

void Ledger::printJournal() const {
    for (const Transaction& t : journal_) {
        std::cout << t.date() << "  " << t.description() << '\n';
        for (const Entry& e : t.entries()) {
            bool debit = e.side == Side::Debit;
            std::printf("    %s%-18s %12s\n", debit ? "" : "    ",
                e.account.c_str(), formatCents(e.amountCents).c_str());
        }
    }
}

void Ledger::printIncomeStatement(const std::string& periodLabel) const {
    FinancialStatements fs = buildStatements();

    std::cout << "====================================================\n";
    std::cout << "             INCOME STATEMENT (P&L)                 \n";
    if (!periodLabel.empty())
        std::cout << "             Period: " << periodLabel << "\n";
    std::cout << "====================================================\n\n";

    std::cout << "REVENUE\n";
    for (const auto& line : fs.incomeStatement) {
        if (line.section == "Revenue")
            std::printf("  %-28s %18s\n", line.name.c_str(), formatCents(line.amountCents).c_str());
    }
    std::printf("  %-28s %18s\n\n", "Total Revenue", formatCents(fs.totalRevenue).c_str());

    std::cout << "EXPENSES\n";
    for (const auto& line : fs.incomeStatement) {
        if (line.section == "Expense")
            std::printf("  %-28s %18s\n", line.name.c_str(), formatCents(line.amountCents).c_str());
    }
    std::printf("  %-28s %18s\n\n", "Total Expenses", formatCents(fs.totalExpenses).c_str());

    std::cout << "----------------------------------------------------\n";
    const char* label = (fs.netIncome >= 0) ? "NET INCOME" : "NET LOSS";
    std::printf("  %-28s %18s\n", label, formatCents(fs.netIncome).c_str());
    std::cout << "====================================================\n";
}

void Ledger::printBalanceSheet(const std::string& asOfDate) const {
    FinancialStatements fs = buildStatements();

    std::cout << "====================================================\n";
    std::cout << "                   BALANCE SHEET                    \n";
    if (!asOfDate.empty())
        std::cout << "                 As of " << asOfDate << "\n";
    std::cout << "====================================================\n\n";

    std::cout << "ASSETS\n";
    for (const auto& line : fs.balanceSheet) {
        if (line.section == "Asset")
            std::printf("  %-28s %18s\n", line.name.c_str(), formatCents(line.amountCents).c_str());
    }
    std::printf("  %-28s %18s\n\n", "Total Assets", formatCents(fs.totalAssets).c_str());

    std::cout << "LIABILITIES\n";
    for (const auto& line : fs.balanceSheet) {
        if (line.section == "Liability")
            std::printf("  %-28s %18s\n", line.name.c_str(), formatCents(line.amountCents).c_str());
    }
    std::printf("  %-28s %18s\n\n", "Total Liabilities", formatCents(fs.totalLiabilities).c_str());

    std::cout << "EQUITY\n";
    for (const auto& line : fs.balanceSheet) {
        if (line.section == "Equity")
            std::printf("  %-28s %18s\n", line.name.c_str(), formatCents(line.amountCents).c_str());
    }
    std::printf("  %-28s %18s\n\n", "Total Equity", formatCents(fs.totalEquity).c_str());

    long long totalLiabAndEquity = fs.totalLiabilities + fs.totalEquity;
    std::cout << "----------------------------------------------------\n";
    std::printf("  %-28s %18s\n", "TOTAL LIABILITIES & EQUITY", formatCents(totalLiabAndEquity).c_str());
    std::cout << "====================================================\n";

    if (fs.isBalanced) {
        std::cout << "[OK] Balance Sheet is in balance (Assets = Liabilities + Equity).\n";
    }
    else {
        long long diff = fs.totalAssets - totalLiabAndEquity;
        std::cout << "[WARNING] Out of balance by " << formatCents(diff) << "!\n";
    }
}

std::string formatCents(long long cents) {
    bool negative = cents < 0;
    if (negative) cents = -cents;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%s%lld.%02lld", negative ? "-" : "",
        cents / 100, cents % 100);
    return buf;
}