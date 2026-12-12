#pragma once
#include <string>
#include <vector>
#include "Entry.hpp"

// Has a rule to protect (debits must equal credits) -> class with private data.
class Transaction {
public:
    // Throws std::invalid_argument if the entries are not valid and balanced.
    Transaction(std::string date, std::string description, std::vector<Entry> entries);

    const std::string& date() const { return date_; }
    const std::string& description() const { return description_; }
    const std::vector<Entry>& entries() const { return entries_; }

private:
    void validate() const;

    std::string date_;        // "YYYY-MM-DD" for now
    std::string description_;
    std::vector<Entry> entries_;
};