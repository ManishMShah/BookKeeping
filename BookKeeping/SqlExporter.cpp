#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <sql.h>
#include <sqlext.h>

#include "SqlExporter.hpp"
#include <iostream>
#include <sstream>
#include <vector>

#pragma comment(lib, "odbc32.lib")

namespace {

    void printOdbcError(SQLSMALLINT handleType, SQLHANDLE handle, const std::string& context) {
        SQLCHAR sqlState[6] = {};
        SQLCHAR message[SQL_MAX_MESSAGE_LENGTH] = {};
        SQLINTEGER nativeError = 0;
        SQLSMALLINT msgLen = 0;
        SQLSMALLINT rec = 1;

        std::cerr << "[MSSQL Error] " << context << ":\n";
        while (SQLGetDiagRecA(handleType, handle, rec++, sqlState, &nativeError,
            message, sizeof(message), &msgLen) == SQL_SUCCESS) {
            std::cerr << "  (" << sqlState << ") " << message << "\n";
        }
    }

    bool execDirect(SQLHSTMT stmt, const std::string& sql) {
        SQLRETURN ret = SQLExecDirectA(stmt, reinterpret_cast<SQLCHAR*>(const_cast<char*>(sql.c_str())), SQL_NTS);
        if (ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO && ret != SQL_NO_DATA) {
            printOdbcError(SQL_HANDLE_STMT, stmt, "Executing SQL: " + sql);
            return false;
        }
        SQLFreeStmt(stmt, SQL_CLOSE);
        return true;
    }

    // Automatically picks the newest installed SQL Server ODBC driver on the machine
    std::string detectSqlDriver() {
        SQLHENV env = SQL_NULL_HENV;
        if (SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &env) != SQL_SUCCESS)
            return "ODBC Driver 17 for SQL Server";

        SQLSetEnvAttr(env, SQL_ATTR_ODBC_VERSION, reinterpret_cast<SQLPOINTER>(SQL_OV_ODBC3), 0);

        std::string bestDriver = "SQL Server";
        SQLCHAR desc[256] = {};
        SQLCHAR attr[256] = {};
        SQLSMALLINT descLen = 0, attrLen = 0;
        SQLUSMALLINT dir = SQL_FETCH_FIRST;

        while (SQLDriversA(env, dir, desc, sizeof(desc), &descLen, attr, sizeof(attr), &attrLen) == SQL_SUCCESS) {
            dir = SQL_FETCH_NEXT;
            std::string name(reinterpret_cast<char*>(desc));
            if (name == "ODBC Driver 18 for SQL Server") { bestDriver = name; break; }
            if (name == "ODBC Driver 17 for SQL Server") { bestDriver = name; }
        }
        SQLFreeHandle(SQL_HANDLE_ENV, env);
        return bestDriver;
    }

    struct OdbcGuard {
        SQLHENV env = SQL_NULL_HENV;
        SQLHDBC dbc = SQL_NULL_HDBC;
        SQLHSTMT stmt = SQL_NULL_HSTMT;

        ~OdbcGuard() {
            if (stmt != SQL_NULL_HSTMT) SQLFreeHandle(SQL_HANDLE_STMT, stmt);
            if (dbc != SQL_NULL_HDBC) {
                SQLDisconnect(dbc);
                SQLFreeHandle(SQL_HANDLE_DBC, dbc);
            }
            if (env != SQL_NULL_HENV) SQLFreeHandle(SQL_HANDLE_ENV, env);
        }
    };

} // namespace

bool SqlExporter::exportToMssql(
    const std::string& serverInstance,
    const std::string& dbName,
    const Ledger& ledger,
    const std::vector<AuditIssue>& issues,
    const std::string& periodOrDate,
    const std::string& username,
    const std::string& password)
{
    OdbcGuard db;
    if (SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &db.env) != SQL_SUCCESS) return false;
    SQLSetEnvAttr(db.env, SQL_ATTR_ODBC_VERSION, reinterpret_cast<SQLPOINTER>(SQL_OV_ODBC3), 0);

    if (SQLAllocHandle(SQL_HANDLE_DBC, db.env, &db.dbc) != SQL_SUCCESS) return false;

    std::string driver = detectSqlDriver();
    std::ostringstream connStr;
    connStr << "Driver={" << driver << "};Server=" << serverInstance << ";Database=master;TrustServerCertificate=Yes;";
    if (username.empty()) {
        connStr << "Trusted_Connection=Yes;";
    }
    else {
        connStr << "UID=" << username << ";PWD=" << password << ";";
    }

    SQLCHAR outConn[1024] = {};
    SQLSMALLINT outLen = 0;
    std::string cs = connStr.str();
    SQLRETURN ret = SQLDriverConnectA(
        db.dbc, nullptr,
        reinterpret_cast<SQLCHAR*>(const_cast<char*>(cs.c_str())), SQL_NTS,
        outConn, sizeof(outConn), &outLen, SQL_DRIVER_NOPROMPT
    );

    if (ret != SQL_SUCCESS && ret != SQL_SUCCESS_WITH_INFO) {
        printOdbcError(SQL_HANDLE_DBC, db.dbc, "Connecting to MSSQL Server (" + serverInstance + ")");
        return false;
    }

    if (SQLAllocHandle(SQL_HANDLE_STMT, db.dbc, &db.stmt) != SQL_SUCCESS) return false;

    // 1. Create the database if it doesn't exist yet (must run with autocommit ON)
    std::string createDbSql =
        "IF DB_ID(N'" + dbName + "') IS NULL CREATE DATABASE [" + dbName + "];";
    if (!execDirect(db.stmt, createDbSql)) return false;

    // 2. Switch context to the target database
    if (!execDirect(db.stmt, "USE [" + dbName + "];")) return false;

    // 3. Create tables if they do not exist
    const std::vector<std::string> ddlStatements = {
        R"(IF OBJECT_ID('dbo.Accounts', 'U') IS NULL
           CREATE TABLE dbo.Accounts (
               AccountName NVARCHAR(150) PRIMARY KEY,
               AccountType NVARCHAR(30) NOT NULL,
               TotalDebitsCents BIGINT NOT NULL,
               TotalCreditsCents BIGINT NOT NULL,
               BalanceCents BIGINT NOT NULL,
               UpdatedAt DATETIME2 NOT NULL DEFAULT SYSUTCDATETIME()
           );)",

        R"(IF OBJECT_ID('dbo.JournalEntries', 'U') IS NULL
           CREATE TABLE dbo.JournalEntries (
               EntryID INT IDENTITY(1,1) PRIMARY KEY,
               TxnDate NVARCHAR(20) NOT NULL,
               Description NVARCHAR(300) NULL,
               AccountName NVARCHAR(150) NOT NULL,
               Side NVARCHAR(10) NOT NULL,
               AmountCents BIGINT NOT NULL,
               CreatedAt DATETIME2 NOT NULL DEFAULT SYSUTCDATETIME()
           );)",

        R"(IF OBJECT_ID('dbo.AuditIssues', 'U') IS NULL
           CREATE TABLE dbo.AuditIssues (
               IssueID INT IDENTITY(1,1) PRIMARY KEY,
               ReportPeriod NVARCHAR(50) NULL,
               LineNumber INT NOT NULL,
               TxnID NVARCHAR(60) NOT NULL,
               Severity NVARCHAR(20) NOT NULL,
               Problem NVARCHAR(500) NOT NULL,
               Suggestion NVARCHAR(500) NOT NULL,
               LoggedAt DATETIME2 NOT NULL DEFAULT SYSUTCDATETIME()
           );)",

        R"(IF OBJECT_ID('dbo.FinancialStatements', 'U') IS NULL
           CREATE TABLE dbo.FinancialStatements (
               RowID INT IDENTITY(1,1) PRIMARY KEY,
               ReportPeriod NVARCHAR(50) NOT NULL,
               StatementType NVARCHAR(30) NOT NULL,
               Section NVARCHAR(30) NOT NULL,
               LineItem NVARCHAR(150) NOT NULL,
               AmountCents BIGINT NOT NULL,
               GeneratedAt DATETIME2 NOT NULL DEFAULT SYSUTCDATETIME()
           );)"
    };

    for (const auto& ddl : ddlStatements) {
        if (!execDirect(db.stmt, ddl)) return false;
    }

    // 4. Begin atomic SQL transaction for inserting data
    SQLSetConnectAttr(db.dbc, SQL_ATTR_AUTOCOMMIT, reinterpret_cast<SQLPOINTER>(SQL_AUTOCOMMIT_OFF), 0);

    auto rollbackAndFail = [&](const std::string& step) -> bool {
        printOdbcError(SQL_HANDLE_STMT, db.stmt, step);
        SQLEndTran(SQL_HANDLE_DBC, db.dbc, SQL_ROLLBACK);
        return false;
        };

    // Refresh current snapshot tables for this run
    if (!execDirect(db.stmt, "DELETE FROM dbo.Accounts;") ||
        !execDirect(db.stmt, "DELETE FROM dbo.JournalEntries;") ||
        !execDirect(db.stmt, "DELETE FROM dbo.AuditIssues WHERE ReportPeriod = '" + periodOrDate + "';") ||
        !execDirect(db.stmt, "DELETE FROM dbo.FinancialStatements WHERE ReportPeriod = '" + periodOrDate + "';")) {
        SQLEndTran(SQL_HANDLE_DBC, db.dbc, SQL_ROLLBACK);
        return false;
    }

    // 5. Insert Chart of Accounts & Balances
    {
        const char* sql = "INSERT INTO dbo.Accounts (AccountName, AccountType, TotalDebitsCents, TotalCreditsCents, BalanceCents) VALUES (?, ?, ?, ?, ?);";
        if (SQLPrepareA(db.stmt, reinterpret_cast<SQLCHAR*>(const_cast<char*>(sql)), SQL_NTS) != SQL_SUCCESS)
            return rollbackAndFail("Prepare Accounts");

        for (const auto& [name, acct] : ledger.accounts()) {
            std::string typeStr = toString(acct.type());
            SQLBIGINT deb = acct.totalDebits();
            SQLBIGINT cred = acct.totalCredits();
            SQLBIGINT bal = acct.balance();
            SQLLEN lenName = SQL_NTS, lenType = SQL_NTS;

            SQLBindParameter(db.stmt, 1, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 150, 0, const_cast<char*>(name.c_str()), 0, &lenName);
            SQLBindParameter(db.stmt, 2, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 30, 0, const_cast<char*>(typeStr.c_str()), 0, &lenType);
            SQLBindParameter(db.stmt, 3, SQL_PARAM_INPUT, SQL_C_SBIGINT, SQL_BIGINT, 0, 0, &deb, 0, nullptr);
            SQLBindParameter(db.stmt, 4, SQL_PARAM_INPUT, SQL_C_SBIGINT, SQL_BIGINT, 0, 0, &cred, 0, nullptr);
            SQLBindParameter(db.stmt, 5, SQL_PARAM_INPUT, SQL_C_SBIGINT, SQL_BIGINT, 0, 0, &bal, 0, nullptr);

            if (SQLExecute(db.stmt) != SQL_SUCCESS) return rollbackAndFail("Insert Account: " + name);
            SQLFreeStmt(db.stmt, SQL_RESET_PARAMS);
        }
    }

    // 6. Insert Posted Journal Entries
    {
        const char* sql = "INSERT INTO dbo.JournalEntries (TxnDate, Description, AccountName, Side, AmountCents) VALUES (?, ?, ?, ?, ?);";
        if (SQLPrepareA(db.stmt, reinterpret_cast<SQLCHAR*>(const_cast<char*>(sql)), SQL_NTS) != SQL_SUCCESS)
            return rollbackAndFail("Prepare JournalEntries");

        for (const Transaction& txn : ledger.journal()) {
            for (const Entry& e : txn.entries()) {
                std::string sideStr = (e.side == Side::Debit) ? "Debit" : "Credit";
                SQLBIGINT amt = e.amountCents;
                SQLLEN lenDate = SQL_NTS, lenDesc = SQL_NTS, lenAcct = SQL_NTS, lenSide = SQL_NTS;

                SQLBindParameter(db.stmt, 1, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 20, 0, const_cast<char*>(txn.date().c_str()), 0, &lenDate);
                SQLBindParameter(db.stmt, 2, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 300, 0, const_cast<char*>(txn.description().c_str()), 0, &lenDesc);
                SQLBindParameter(db.stmt, 3, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 150, 0, const_cast<char*>(e.account.c_str()), 0, &lenAcct);
                SQLBindParameter(db.stmt, 4, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 10, 0, const_cast<char*>(sideStr.c_str()), 0, &lenSide);
                SQLBindParameter(db.stmt, 5, SQL_PARAM_INPUT, SQL_C_SBIGINT, SQL_BIGINT, 0, 0, &amt, 0, nullptr);

                if (SQLExecute(db.stmt) != SQL_SUCCESS) return rollbackAndFail("Insert JournalEntry");
                SQLFreeStmt(db.stmt, SQL_RESET_PARAMS);
            }
        }
    }

    // 7. Insert Audit Report Issues
    {
        const char* sql = "INSERT INTO dbo.AuditIssues (ReportPeriod, LineNumber, TxnID, Severity, Problem, Suggestion) VALUES (?, ?, ?, ?, ?, ?);";
        if (SQLPrepareA(db.stmt, reinterpret_cast<SQLCHAR*>(const_cast<char*>(sql)), SQL_NTS) != SQL_SUCCESS)
            return rollbackAndFail("Prepare AuditIssues");

        for (const AuditIssue& issue : issues) {
            SQLINTEGER lineNum = issue.lineNumber;
            SQLLEN lenPer = SQL_NTS, lenTxn = SQL_NTS, lenSev = SQL_NTS, lenProb = SQL_NTS, lenSug = SQL_NTS;

            SQLBindParameter(db.stmt, 1, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 50, 0, const_cast<char*>(periodOrDate.c_str()), 0, &lenPer);
            SQLBindParameter(db.stmt, 2, SQL_PARAM_INPUT, SQL_C_SLONG, SQL_INTEGER, 0, 0, &lineNum, 0, nullptr);
            SQLBindParameter(db.stmt, 3, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 60, 0, const_cast<char*>(issue.txnId.c_str()), 0, &lenTxn);
            SQLBindParameter(db.stmt, 4, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 20, 0, const_cast<char*>(issue.severity.c_str()), 0, &lenSev);
            SQLBindParameter(db.stmt, 5, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 500, 0, const_cast<char*>(issue.problem.c_str()), 0, &lenProb);
            SQLBindParameter(db.stmt, 6, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 500, 0, const_cast<char*>(issue.suggestion.c_str()), 0, &lenSug);

            if (SQLExecute(db.stmt) != SQL_SUCCESS) return rollbackAndFail("Insert AuditIssue");
            SQLFreeStmt(db.stmt, SQL_RESET_PARAMS);
        }
    }

    // 8. Insert Income Statement & Balance Sheet Lines
    {
        FinancialStatements fs = ledger.buildStatements();
        const char* sql = "INSERT INTO dbo.FinancialStatements (ReportPeriod, StatementType, Section, LineItem, AmountCents) VALUES (?, ?, ?, ?, ?);";
        if (SQLPrepareA(db.stmt, reinterpret_cast<SQLCHAR*>(const_cast<char*>(sql)), SQL_NTS) != SQL_SUCCESS)
            return rollbackAndFail("Prepare FinancialStatements");

        auto insertRow = [&](const std::string& stmtType, const std::string& section,
            const std::string& item, long long cents) -> bool {
                SQLBIGINT amt = cents;
                SQLLEN l1 = SQL_NTS, l2 = SQL_NTS, l3 = SQL_NTS, l4 = SQL_NTS;
                SQLBindParameter(db.stmt, 1, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 50, 0, const_cast<char*>(periodOrDate.c_str()), 0, &l1);
                SQLBindParameter(db.stmt, 2, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 30, 0, const_cast<char*>(stmtType.c_str()), 0, &l2);
                SQLBindParameter(db.stmt, 3, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 30, 0, const_cast<char*>(section.c_str()), 0, &l3);
                SQLBindParameter(db.stmt, 4, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 150, 0, const_cast<char*>(item.c_str()), 0, &l4);
                SQLBindParameter(db.stmt, 5, SQL_PARAM_INPUT, SQL_C_SBIGINT, SQL_BIGINT, 0, 0, &amt, 0, nullptr);
                bool ok = (SQLExecute(db.stmt) == SQL_SUCCESS);
                SQLFreeStmt(db.stmt, SQL_RESET_PARAMS);
                return ok;
            };

        for (const auto& line : fs.incomeStatement) {
            if (!insertRow("Income Statement", line.section, line.name, line.amountCents))
                return rollbackAndFail("Insert P&L line");
        }
        if (!insertRow("Income Statement", "Summary", "Total Revenue", fs.totalRevenue) ||
            !insertRow("Income Statement", "Summary", "Total Expenses", fs.totalExpenses) ||
            !insertRow("Income Statement", "Summary", fs.netIncome >= 0 ? "Net Income" : "Net Loss", fs.netIncome)) {
            return rollbackAndFail("Insert P&L summary");
        }

        for (const auto& line : fs.balanceSheet) {
            if (!insertRow("Balance Sheet", line.section, line.name, line.amountCents))
                return rollbackAndFail("Insert Balance Sheet line");
        }
        if (!insertRow("Balance Sheet", "Summary", "Total Assets", fs.totalAssets) ||
            !insertRow("Balance Sheet", "Summary", "Total Liabilities", fs.totalLiabilities) ||
            !insertRow("Balance Sheet", "Summary", "Total Equity", fs.totalEquity) ||
            !insertRow("Balance Sheet", "Summary", "Total Liabilities & Equity", fs.totalLiabilities + fs.totalEquity)) {
            return rollbackAndFail("Insert Balance Sheet summary");
        }
    }

    SQLEndTran(SQL_HANDLE_DBC, db.dbc, SQL_COMMIT);
    return true;
}