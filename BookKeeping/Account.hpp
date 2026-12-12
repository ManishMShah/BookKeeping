#pragma once
#include <string>
#include "Entry.hpp"

enum class AccountType { Asset, Liability, Equity, Revenue, Expense };

class Account {
public:
    Account(std::string name, AccountType type);

    const std::string& name() const { return name_; }
    AccountType type() const { return type_; }

    // Assets and Expenses increase with debits; the others with credits.
    bool isDebitNormal() const;

    // Updates the running totals. Called only by Ledger when posting.
    void apply(const Entry& entry);

    long long totalDebits() const { return debits_; }
    long long totalCredits() const { return credits_; }

    // Balance on the account's normal side (positive = normal).
    long long balance() const;

private:
    std::string name_;
    AccountType type_;
    long long debits_ = 0;
    long long credits_ = 0;
};

std::string toString(AccountType type);