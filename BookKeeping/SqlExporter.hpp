#pragma once
#include <string>
#include <vector>
#include "Bookkeeper.hpp"
#include "Ledger.hpp"

class SqlExporter {
public:
    // Connects to SQL Server, creates `dbName` if missing, builds the schema,
    // and saves Accounts, Journal, Audit Issues, Income Statement, and Balance Sheet.
    static bool exportToMssql(
        const std::string& serverInstance,   // e.g., "localhost" or ".\\SQLEXPRESS"
        const std::string& dbName,           // e.g., "BookkeepingDB"
        const Ledger& ledger,
        const std::vector<AuditIssue>& issues,
        const std::string& periodOrDate,
        const std::string& username = "",    // leave empty for Windows Authentication
        const std::string& password = ""
    );
};