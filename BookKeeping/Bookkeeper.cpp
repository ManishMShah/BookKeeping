#include "Bookkeeper.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

// Uncomment this line (or define USE_OPENXLSX in Project Properties -> C/C++ -> Preprocessor)
// after installing OpenXLSX via `vcpkg install openxlsx:x64-windows`
// #define USE_OPENXLSX

//#ifdef USE_OPENXLSX
//#include <OpenXLSX.hpp>
//#endif

namespace fs = std::filesystem;

namespace {
    std::string trim(const std::string& s) {
        size_t start = 0;
        while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
        size_t end = s.size();
        while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
        return s.substr(start, end - start);
    }

    std::string toLower(std::string s) {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }

    std::vector<std::string> parseCsvLine(const std::string& line) {
        std::vector<std::string> fields;
        std::string cur;
        bool inQuotes = false;
        for (size_t i = 0; i < line.size(); ++i) {
            char c = line[i];
            if (c == '"') {
                if (inQuotes && i + 1 < line.size() && line[i + 1] == '"') {
                    cur += '"';
                    ++i;
                }
                else {
                    inQuotes = !inQuotes;
                }
            }
            else if (c == ',' && !inQuotes) {
                fields.push_back(trim(cur));
                cur.clear();
            }
            else {
                cur += c;
            }
        }
        fields.push_back(trim(cur));
        return fields;
    }

    bool parseAccountType(const std::string& raw, AccountType& out) {
        std::string low = toLower(raw);
        if (low == "asset") { out = AccountType::Asset; return true; }
        if (low == "liability") { out = AccountType::Liability; return true; }
        if (low == "equity") { out = AccountType::Equity; return true; }
        if (low == "revenue") { out = AccountType::Revenue; return true; }
        if (low == "expense") { out = AccountType::Expense; return true; }
        return false;
    }
} // namespace

bool Bookkeeper::importFile(const std::string& filepath, Ledger& ledger) {
    issues_.clear();
    fs::path p(filepath);
    if (!fs::exists(p)) {
        issues_.push_back({ 0, "-", "ERROR", "File not found: " + filepath,
                            "Verify the file path and extension (.csv or .xlsx)." });
        return false;
    }

    std::string ext = toLower(p.extension().string());
    if (ext == ".csv")  return importCsv(filepath, ledger);
    if (ext == ".xlsx") return importXlsx(filepath, ledger);

    issues_.push_back({ 0, "-", "ERROR", "Unsupported file format: " + ext,
                        "Use a .csv or .xlsx file." });
    return false;
}

bool Bookkeeper::importCsv(const std::string& filepath, Ledger& ledger) {
    std::ifstream in(filepath);
    if (!in) {
        issues_.push_back({ 0, "-", "ERROR", "Unable to open CSV file.",
                            "Close Excel if the file is locked, or check file permissions." });
        return false;
    }

    std::vector<std::vector<std::string>> rows;
    std::string line;
    while (std::getline(in, line)) {
        rows.push_back(parseCsvLine(line));
    }

    processParsedRows(rows, ledger);
    return !hasErrors();
}

bool Bookkeeper::importXlsx(const std::string& filepath, Ledger& ledger) {
#ifdef USE_OPENXLSX
    try {
        OpenXLSX::XLDocument doc;
        doc.open(filepath);
        auto wks = doc.workbook().worksheet(1); // First sheet

        std::vector<std::vector<std::string>> rows;
        for (uint32_t r = 1; r <= wks.rowCount(); ++r) {
            std::vector<std::string> rowVals;
            uint16_t maxCols = std::max<uint16_t>(8, wks.columnCount());
            for (uint16_t c = 1; c <= maxCols; ++c) {
                auto cell = wks.cell(r, c);
                switch (cell.value().type()) {
                case OpenXLSX::XLValueType::String:
                    rowVals.push_back(trim(cell.value().get<std::string>()));
                    break;
                case OpenXLSX::XLValueType::Integer:
                    rowVals.push_back(std::to_string(cell.value().get<int64_t>()));
                    break;
                case OpenXLSX::XLValueType::Float: {
                    char buf[64];
                    std::snprintf(buf, sizeof(buf), "%.2f", cell.value().get<double>());
                    rowVals.push_back(buf);
                    break;
                }
                default:
                    rowVals.push_back("");
                    break;
                }
            }
            rows.push_back(std::move(rowVals));
        }
        doc.close();

        processParsedRows(rows, ledger);
        return !hasErrors();
    }
    catch (const std::exception& ex) {
        issues_.push_back({ 0, "-", "ERROR",
            std::string("Failed reading Excel file: ") + ex.what(),
            "Ensure the .xlsx file is not password-protected or corrupted." });
        return false;
    }
#else
    (void)ledger;
    issues_.push_back({ 0, "-", "ERROR",
        "OpenXLSX is not enabled in this build (" + filepath + ").",
        "Install OpenXLSX via vcpkg and define USE_OPENXLSX, or save your sheet as .csv." });
    return false;
#endif
}

void Bookkeeper::processParsedRows(const std::vector<std::vector<std::string>>& rows, Ledger& ledger) {
    std::map<std::string, std::vector<RawTxnRow>> groupedTxns;
    std::vector<std::string> txnOrder;

    for (size_t idx = 0; idx < rows.size(); ++idx) {
        int lineNum = static_cast<int>(idx + 1);
        const auto& cols = rows[idx];

        bool allEmpty = std::all_of(cols.begin(), cols.end(), [](const std::string& s) { return s.empty(); });
        if (allEmpty) continue;

        if (lineNum == 1 && !cols.empty() && toLower(cols[0]) == "rowtype") {
            continue; // skip header row
        }

        if (cols.size() < 7) {
            issues_.push_back({ lineNum, "-", "ERROR",
                "Incomplete row (found " + std::to_string(cols.size()) + " columns, expected 8).",
                "Format columns as: RowType,Date,TxnID,Account,Type,Side,Amount,Description" });
            continue;
        }

        std::string rowType = toLower(cols[0]);
        if (rowType == "account") {
            std::string acctName = cols[3];
            AccountType type;
            if (acctName.empty()) {
                issues_.push_back({ lineNum, "-", "ERROR", "Account row has blank Account name.",
                                    "Provide a valid account name in column 4." });
            }
            else if (!parseAccountType(cols[4], type)) {
                issues_.push_back({ lineNum, "-", "ERROR",
                    "Invalid Account Type '" + cols[4] + "' for account '" + acctName + "'.",
                    "Use one of: Asset, Liability, Equity, Revenue, Expense." });
            }
            else if (!ledger.hasAccount(acctName)) {
                ledger.addAccount(acctName, type);
            }
        }
        else if (rowType == "txn") {
            std::string date = cols[1];
            std::string txnId = cols[2].empty() ? ("LINE-" + std::to_string(lineNum)) : cols[2];
            std::string acctName = cols[3];
            std::string sideStr = toLower(cols[5]);
            std::string amtStr = cols[6];
            std::string desc = cols.size() >= 8 ? cols[7] : "";

            Side side;
            if (sideStr == "debit" || sideStr == "dr") {
                side = Side::Debit;
            }
            else if (sideStr == "credit" || sideStr == "cr") {
                side = Side::Credit;
            }
            else {
                issues_.push_back({ lineNum, txnId, "ERROR",
                    "Invalid Side '" + cols[5] + "'.",
                    "Set Side column to 'Debit' (Dr) or 'Credit' (Cr)." });
                continue;
            }

            bool ok = false;
            long long cents = parseAmountToCents(amtStr, ok);
            if (!ok || cents <= 0) {
                issues_.push_back({ lineNum, txnId, "ERROR",
                    "Invalid or non-positive amount '" + amtStr + "'.",
                    "Enter a positive number (e.g., 1250.00) without currency symbols." });
                continue;
            }

            if (date.empty()) {
                issues_.push_back({ lineNum, txnId, "WARNING",
                    "Missing transaction date.",
                    "Add an ISO date (YYYY-MM-DD) for chronological reporting." });
            }

            if (!groupedTxns.count(txnId)) txnOrder.push_back(txnId);
            groupedTxns[txnId].push_back({ lineNum, date, acctName, side, cents, desc });
        }
        else {
            issues_.push_back({ lineNum, "-", "ERROR",
                "Unknown RowType '" + cols[0] + "'.",
                "Start each row with 'ACCOUNT' or 'TXN'." });
        }
    }

    auto validAccounts = ledger.accountNames();
    for (const std::string& txnId : txnOrder) {
        const auto& txnRows = groupedTxns[txnId];

        if (txnRows.size() < 2) {
            const auto& r = txnRows[0];
            std::string missingSide = (r.side == Side::Debit) ? "Credit" : "Debit";
            issues_.push_back({ r.line, txnId, "ERROR",
                "Single-sided transaction (only 1 entry found).",
                "Add an offsetting " + missingSide + " entry of " + formatCents(r.cents) + "." });
            continue;
        }

        long long debits = 0, credits = 0;
        bool unknownAcctFound = false;
        std::vector<Entry> entries;

        for (const auto& r : txnRows) {
            if (!ledger.hasAccount(r.account)) {
                unknownAcctFound = true;
                std::string match = suggestClosestAccount(r.account, validAccounts);
                std::string hint = match.empty()
                    ? "Define '" + r.account + "' with an ACCOUNT row first."
                    : "Did you mean '" + match + "'? Otherwise, declare '" + r.account + "' in the Chart of Accounts.";
                issues_.push_back({ r.line, txnId, "ERROR",
                    "Unknown account '" + r.account + "'.", hint });
            }

            if (r.side == Side::Debit) debits += r.cents;
            else                       credits += r.cents;

            entries.push_back({ r.account, r.side, r.cents });
        }

        if (debits != credits) {
            long long diff = std::llabs(debits - credits);
            std::string neededSide = (debits > credits) ? "Credit" : "Debit";
            issues_.push_back({ txnRows.front().line, txnId, "ERROR",
                "Unbalanced transaction: Debits (" + formatCents(debits) +
                ") != Credits (" + formatCents(credits) + ").",
                "Add or adjust a " + neededSide + " entry by " + formatCents(diff) + "." });
            continue;
        }

        if (unknownAcctFound) continue;

        try {
            ledger.post(Transaction(txnRows.front().date, txnRows.front().description, std::move(entries)));
        }
        catch (const std::exception& ex) {
            issues_.push_back({ txnRows.front().line, txnId, "ERROR", ex.what(), "Review transaction entries." });
        }
    }

    auditLedger(ledger);
}

void Bookkeeper::auditLedger(const Ledger& ledger) {
    for (const std::string& name : ledger.accountNames()) {
        const Account& acct = ledger.account(name);
        if (acct.balance() < 0) {
            issues_.push_back({ 0, "LEDGER", "WARNING",
                "Abnormal negative balance in " + toString(acct.type()) + " account '" + name +
                "' (" + formatCents(acct.balance()) + ").",
                "Check if Debit and Credit sides were reversed on an entry for '" + name + "'." });
        }
    }
}

void Bookkeeper::printAuditReport() const {
    std::cout << "====================================================\n";
    std::cout << "            BOOKKEEPING AUDIT & DIAGNOSTICS         \n";
    std::cout << "====================================================\n";
    if (issues_.empty()) {
        std::cout << "[PASS] No errors or bookkeeping anomalies detected.\n\n";
        return;
    }

    for (const auto& issue : issues_) {
        std::cout << "[" << issue.severity << "] ";
        if (issue.lineNumber > 0) std::cout << "Line " << issue.lineNumber << " | ";
        std::cout << "Txn: " << issue.txnId << "\n"
            << "  Problem   : " << issue.problem << "\n"
            << "  Suggestion: " << issue.suggestion << "\n\n";
    }
}

bool Bookkeeper::hasErrors() const {
    return std::any_of(issues_.begin(), issues_.end(),
        [](const AuditIssue& i) { return i.severity == "ERROR"; });
}

bool Bookkeeper::exportReportsToCsv(const std::string& outputPrefix, const Ledger& ledger,
    const std::string& periodOrDate) const {
    FinancialStatements fs = ledger.buildStatements();

    // 1. Export Audit Report CSV
    {
        std::ofstream out(outputPrefix + "_audit.csv");
        if (!out) return false;
        out << "Line,TxnID,Severity,Problem,Suggestion\n";
        if (issues_.empty()) {
            out << "0,-,PASS,No errors or bookkeeping anomalies detected.,None\n";
        }
        else {
            for (const auto& i : issues_) {
                out << i.lineNumber << ","
                    << escapeCsv(i.txnId) << ","
                    << escapeCsv(i.severity) << ","
                    << escapeCsv(i.problem) << ","
                    << escapeCsv(i.suggestion) << "\n";
            }
        }
    }

    // 2. Export Income Statement (P&L) CSV
    {
        std::ofstream out(outputPrefix + "_income_statement.csv");
        if (!out) return false;
        if (!periodOrDate.empty()) out << "Period," << escapeCsv(periodOrDate) << "\n";
        out << "Section,Account,Amount\n";
        for (const auto& line : fs.incomeStatement) {
            out << escapeCsv(line.section) << ","
                << escapeCsv(line.name) << ","
                << formatCents(line.amountCents) << "\n";
        }
        out << "Summary,Total Revenue," << formatCents(fs.totalRevenue) << "\n";
        out << "Summary,Total Expenses," << formatCents(fs.totalExpenses) << "\n";
        out << "Summary," << (fs.netIncome >= 0 ? "Net Income" : "Net Loss") << ","
            << formatCents(fs.netIncome) << "\n";
    }

    // 3. Export Balance Sheet CSV
    {
        std::ofstream out(outputPrefix + "_balance_sheet.csv");
        if (!out) return false;
        if (!periodOrDate.empty()) out << "AsOfDate," << escapeCsv(periodOrDate) << "\n";
        out << "Section,Account,Balance\n";
        for (const auto& line : fs.balanceSheet) {
            out << escapeCsv(line.section) << ","
                << escapeCsv(line.name) << ","
                << formatCents(line.amountCents) << "\n";
        }
        out << "Summary,Total Assets," << formatCents(fs.totalAssets) << "\n";
        out << "Summary,Total Liabilities," << formatCents(fs.totalLiabilities) << "\n";
        out << "Summary,Total Equity," << formatCents(fs.totalEquity) << "\n";
        out << "Summary,Total Liabilities & Equity," << formatCents(fs.totalLiabilities + fs.totalEquity) << "\n";
        out << "Status,Balanced," << (fs.isBalanced ? "YES" : "NO") << "\n";
    }

    return true;
}

bool Bookkeeper::exportReportsToXlsx(const std::string& xlsxPath, const Ledger& ledger,
    const std::string& periodOrDate) const {
#ifdef USE_OPENXLSX
    try {
        FinancialStatements fs = ledger.buildStatements();
        OpenXLSX::XLDocument doc;
        doc.create(xlsxPath, OpenXLSX::XLForceOverwrite);

        // Sheet 1: Audit Report
        auto wb = doc.workbook();
        wb.worksheet(1).setName("Audit_Report");
        auto auditSheet = wb.worksheet("Audit_Report");
        auditSheet.cell("A1").value() = "Line";
        auditSheet.cell("B1").value() = "TxnID";
        auditSheet.cell("C1").value() = "Severity";
        auditSheet.cell("D1").value() = "Problem";
        auditSheet.cell("E1").value() = "Suggestion";

        uint32_t row = 2;
        if (issues_.empty()) {
            auditSheet.cell(row, 1).value() = 0;
            auditSheet.cell(row, 2).value() = "-";
            auditSheet.cell(row, 3).value() = "PASS";
            auditSheet.cell(row, 4).value() = "No errors or bookkeeping anomalies detected.";
            auditSheet.cell(row, 5).value() = "None";
        }
        else {
            for (const auto& i : issues_) {
                auditSheet.cell(row, 1).value() = i.lineNumber;
                auditSheet.cell(row, 2).value() = i.txnId;
                auditSheet.cell(row, 3).value() = i.severity;
                auditSheet.cell(row, 4).value() = i.problem;
                auditSheet.cell(row, 5).value() = i.suggestion;
                ++row;
            }
        }

        // Sheet 2: Income Statement (P&L)
        wb.addWorksheet("Income_Statement");
        auto pnlSheet = wb.worksheet("Income_Statement");
        pnlSheet.cell("A1").value() = "Period";
        pnlSheet.cell("B1").value() = periodOrDate;
        pnlSheet.cell("A3").value() = "Section";
        pnlSheet.cell("B3").value() = "Account";
        pnlSheet.cell("C3").value() = "Amount";

        row = 4;
        for (const auto& line : fs.incomeStatement) {
            pnlSheet.cell(row, 1).value() = line.section;
            pnlSheet.cell(row, 2).value() = line.name;
            pnlSheet.cell(row, 3).value() = static_cast<double>(line.amountCents) / 100.0;
            ++row;
        }
        ++row;
        pnlSheet.cell(row, 1).value() = "Summary";
        pnlSheet.cell(row, 2).value() = "Total Revenue";
        pnlSheet.cell(row, 3).value() = static_cast<double>(fs.totalRevenue) / 100.0;
        ++row;
        pnlSheet.cell(row, 1).value() = "Summary";
        pnlSheet.cell(row, 2).value() = "Total Expenses";
        pnlSheet.cell(row, 3).value() = static_cast<double>(fs.totalExpenses) / 100.0;
        ++row;
        pnlSheet.cell(row, 1).value() = "Summary";
        pnlSheet.cell(row, 2).value() = (fs.netIncome >= 0 ? "Net Income" : "Net Loss");
        pnlSheet.cell(row, 3).value() = static_cast<double>(fs.netIncome) / 100.0;

        // Sheet 3: Balance Sheet
        wb.addWorksheet("Balance_Sheet");
        auto bsSheet = wb.worksheet("Balance_Sheet");
        bsSheet.cell("A1").value() = "As Of Date";
        bsSheet.cell("B1").value() = periodOrDate;
        bsSheet.cell("A3").value() = "Section";
        bsSheet.cell("B3").value() = "Account";
        bsSheet.cell("C3").value() = "Balance";

        row = 4;
        for (const auto& line : fs.balanceSheet) {
            bsSheet.cell(row, 1).value() = line.section;
            bsSheet.cell(row, 2).value() = line.name;
            bsSheet.cell(row, 3).value() = static_cast<double>(line.amountCents) / 100.0;
            ++row;
        }
        ++row;
        bsSheet.cell(row, 1).value() = "Summary";
        bsSheet.cell(row, 2).value() = "Total Assets";
        bsSheet.cell(row, 3).value() = static_cast<double>(fs.totalAssets) / 100.0;
        ++row;
        bsSheet.cell(row, 1).value() = "Summary";
        bsSheet.cell(row, 2).value() = "Total Liabilities";
        bsSheet.cell(row, 3).value() = static_cast<double>(fs.totalLiabilities) / 100.0;
        ++row;
        bsSheet.cell(row, 1).value() = "Summary";
        bsSheet.cell(row, 2).value() = "Total Equity";
        bsSheet.cell(row, 3).value() = static_cast<double>(fs.totalEquity) / 100.0;
        ++row;
        bsSheet.cell(row, 1).value() = "Summary";
        bsSheet.cell(row, 2).value() = "Total Liabilities & Equity";
        bsSheet.cell(row, 3).value() = static_cast<double>(fs.totalLiabilities + fs.totalEquity) / 100.0;
        ++row;
        bsSheet.cell(row, 1).value() = "Status";
        bsSheet.cell(row, 2).value() = "In Balance";
        bsSheet.cell(row, 3).value() = fs.isBalanced ? "YES" : "NO";

        doc.save();
        doc.close();
        return true;
    }
    catch (const std::exception& ex) {
        std::cerr << "Excel export failed: " << ex.what() << '\n';
        return false;
    }
#else
    (void)xlsxPath;
    (void)ledger;
    (void)periodOrDate;
    return false;
#endif
}

std::string Bookkeeper::escapeCsv(const std::string& field) {
    if (field.find_first_of(",\"\n\r") == std::string::npos) return field;
    std::string escaped = "\"";
    for (char c : field) {
        if (c == '"') escaped += "\"\"";
        else          escaped += c;
    }
    escaped += "\"";
    return escaped;
}

long long Bookkeeper::parseAmountToCents(const std::string& raw, bool& ok) {
    ok = false;
    std::string s = trim(raw);
    if (s.empty()) return 0;
    s.erase(std::remove(s.begin(), s.end(), ','), s.end());

    size_t dot = s.find('.');
    try {
        if (dot == std::string::npos) {
            long long whole = std::stoll(s);
            ok = true;
            return whole * 100;
        }
        std::string wholePart = s.substr(0, dot);
        std::string fracPart = s.substr(dot + 1);
        if (fracPart.size() > 2) return 0;
        while (fracPart.size() < 2) fracPart += '0';

        long long whole = wholePart.empty() ? 0 : std::stoll(wholePart);
        long long cents = std::stoll(fracPart);
        ok = true;
        return whole * 100 + (whole < 0 ? -cents : cents);
    }
    catch (...) {
        return 0;
    }
}

int Bookkeeper::levenshtein(const std::string& a, const std::string& b) {
    std::string la = toLower(a), lb = toLower(b);
    std::vector<size_t> dp(lb.size() + 1);
    for (size_t j = 0; j <= lb.size(); ++j) dp[j] = j;
    for (size_t i = 1; i <= la.size(); ++i) {
        size_t prev = dp[0];
        dp[0] = i;
        for (size_t j = 1; j <= lb.size(); ++j) {
            size_t temp = dp[j];
            dp[j] = (la[i - 1] == lb[j - 1]) ? prev : 1 + std::min({ prev, dp[j], dp[j - 1] });
            prev = temp;
        }
    }
    return static_cast<int>(dp[lb.size()]);
}

std::string Bookkeeper::suggestClosestAccount(const std::string& input,
    const std::vector<std::string>& validAccounts) {
    std::string best;
    int bestDist = 4;
    for (const auto& candidate : validAccounts) {
        int d = levenshtein(input, candidate);
        if (d < bestDist) {
            bestDist = d;
            best = candidate;
        }
    }
    return best;
}