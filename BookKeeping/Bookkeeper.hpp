#pragma once
#include <string>
#include <vector>
#include "Ledger.hpp"

struct AuditIssue {
    int lineNumber;
    std::string txnId;
    std::string severity;    // "ERROR" or "WARNING"
    std::string problem;
    std::string suggestion;
};

class Bookkeeper {
public:
    bool importFile(const std::string& filepath, Ledger& ledger);
    void auditLedger(const Ledger& ledger);
    void printAuditReport() const;
    bool hasErrors() const;
    const std::vector<AuditIssue>& issues() const { return issues_; }

    bool exportReportsToCsv(const std::string& outputPrefix, const Ledger& ledger,
        const std::string& periodOrDate = "") const;

    bool exportReportsToXlsx(const std::string& xlsxPath, const Ledger& ledger,
        const std::string& periodOrDate = "") const;

private:
    std::vector<AuditIssue> issues_;

    struct RawTxnRow {
        int line;
        std::string date;
        std::string account;
        Side side;
        long long cents;
        std::string description;
    };

    bool importCsv(const std::string& filepath, Ledger& ledger);
    bool importXlsx(const std::string& filepath, Ledger& ledger);

    void processParsedRows(const std::vector<std::vector<std::string>>& rows, Ledger& ledger);

    static long long parseAmountToCents(const std::string& raw, bool& ok);
    static std::string suggestClosestAccount(const std::string& input,
        const std::vector<std::string>& validAccounts);
    static int levenshtein(const std::string& a, const std::string& b);
    static std::string escapeCsv(const std::string& field);
};