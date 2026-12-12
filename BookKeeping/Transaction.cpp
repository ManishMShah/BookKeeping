#include "Transaction.hpp"
#include <stdexcept>
#include <utility>

Transaction::Transaction(std::string date, std::string description, std::vector<Entry> entries)
    : date_(std::move(date)), description_(std::move(description)), entries_(std::move(entries)) {
    validate(); // a Transaction object can never exist in an unbalanced state
}

void Transaction::validate() const {
    if (entries_.size() < 2)
        throw std::invalid_argument("A transaction needs at least two entries.");

    long long debits = 0, credits = 0;
    for (const Entry& e : entries_) {
        if (e.amountCents <= 0)
            throw std::invalid_argument("Entry amounts must be positive.");
        if (e.side == Side::Debit) debits += e.amountCents;
        else                       credits += e.amountCents;
    }
    if (debits != credits)
        throw std::invalid_argument("Unbalanced transaction: debits != credits.");
}