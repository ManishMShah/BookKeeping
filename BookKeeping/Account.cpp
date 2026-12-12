#include "Account.hpp"
#include <utility>

Account::Account(std::string name, AccountType type)
    : name_(std::move(name)), type_(type) {}

bool Account::isDebitNormal() const {
    return type_ == AccountType::Asset || type_ == AccountType::Expense;
}

void Account::apply(const Entry& entry) {
    if (entry.side == Side::Debit) debits_ += entry.amountCents;
    else                           credits_ += entry.amountCents;
}

long long Account::balance() const {
    return isDebitNormal() ? debits_ - credits_ : credits_ - debits_;
}

std::string toString(AccountType type) {
    switch (type) {
    case AccountType::Asset:     return "Asset";
    case AccountType::Liability: return "Liability";
    case AccountType::Equity:    return "Equity";
    case AccountType::Revenue:   return "Revenue";
    case AccountType::Expense:   return "Expense";
    }
    return "Unknown";
}