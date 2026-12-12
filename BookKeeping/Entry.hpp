#pragma once
#include <string>

// Which side of the ledger an entry goes on.
enum class Side { Debit, Credit };

// A single line in a transaction: plain data, no rules to protect -> struct.
struct Entry {
    std::string account;   // name of the account, e.g. "Cash"
    Side side;             // Debit or Credit
    long long amountCents; // always positive; money stored as whole cents
};