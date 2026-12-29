// Database portion of the session launcher (ported from session.ps1).
#include "native.h"

#include <algorithm>
#include <atomic>
#include <cstdio>

namespace native {
namespace {

const DWORD queryTimeout = 120000;
// Wait for backup and migration tools to release their files before shutdown.

// Credentials come from keys.json (32 hex each). Restrict them so they can be
// embedded in the fixed statements below without any quoting concerns.
bool sqlSafe(const std::string& value) {
    if (value.empty()) return false;
    for (unsigned char c : value) {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        c == '_' || c == '-' || c == '.';
        if (!ok) return false;
    }
    return true;
}

std::string credential(const Context& ctx, const char* name) {
    const auto it = ctx.keys.find(name);
    if (it == ctx.keys.end() || !it->is_string()) {
        throw std::runtime_error("Missing database credentials. Existing world preserved.");
    }
    const std::string value = it->get<std::string>();
    if (!sqlSafe(value)) throw std::runtime_error("Invalid database credentials.");
    return value;
}

std::string trimSpace(const std::string& value) {
    size_t first = 0, last = value.size();
    while (first < last && (unsigned char)value[first] <= ' ') ++first;
    while (last > first && (unsigned char)value[last - 1] <= ' ') --last;
    return value.substr(first, last - first);
}

std::string lower(std::string value) {
    for (char& c : value) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return value;
}

// MariaDB escapes backslashes in batch output and Windows paths compare
// case-insensitively; both sides are reduced to the same form.
std::string normalizePath(const std::string& value) {
    std::string out;
    for (char c : trimSpace(value)) {
        if (c == '/') c = '\\';
        if (c == '\\' && !out.empty() && out.back() == '\\') continue;
        out += c;
    }
    out = lower(out);
    while (!out.empty() && out.back() == '\\') out.pop_back();
    return out;
}

std::string stamp() {
    SYSTEMTIME t{};
    GetLocalTime(&t);
    char buf[32]{};
    std::snprintf(buf, sizeof buf, "%04d%02d%02d-%02d%02d%02d",
                  (int)t.wYear, (int)t.wMonth, (int)t.wDay, (int)t.wHour, (int)t.wMinute, (int)t.wSecond);
    return buf;
}

// MYSQL_PWD is only visible to the one child that needs it.
struct ScopedPassword {
    ~ScopedPassword() {
        try { env(L"MYSQL_PWD", L""); } catch (...) {}
    }
};

DWORD runWithPassword(const Context& ctx, const fs::path& exe, const std::wstring& args,
                      const fs::path& out, const fs::path& err, DWORD timeout) {
    env(L"MYSQL_PWD", wide(credential(ctx, "root")));
    ScopedPassword clear;
    Process child = spawn(exe, args, ctx.bin, out, err, true);
    return child.wait(timeout);
}

void runDbm(Context& ctx, const std::wstring& mode) {
    Process child = spawn(ctx.bin / "dbm.exe", L"--mode " + mode, ctx.bin,
                          ctx.save / "dbm.out", ctx.save / "dbm.err", true);
    if (child.wait()) {
        throw std::runtime_error("Database " + utf8(mode) + " failed. See local/dbm.out");
    }
}

bool hasPendingMigrations(const Context& ctx, const std::string& done) {
    std::vector<std::string> applied;
    std::istringstream lines(done);
    std::string line;
    while (std::getline(lines, line)) {
        line = lower(trimSpace(line));
        if (!line.empty()) applied.push_back(line);
    }
    const fs::path dir = ctx.bin / "sql" / "migrations";
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) throw std::runtime_error("Missing sql/migrations in the server directory.");
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (ec) break;
        const fs::path file = entry.path();
        if (!entry.is_regular_file(ec)) continue;
        if (lower(utf8(file.extension().wstring())) != ".sql") continue;
        if (std::find(applied.begin(), applied.end(), lower(utf8(file.filename().wstring()))) == applied.end()) {
            return true;
        }
    }
    if (ec) throw std::runtime_error("Cannot read sql/migrations in the server directory.");
    return false;
}

} // namespace

std::string getSQL(Context& ctx, const std::string& sql) {
    if (sql.empty()) throw std::runtime_error("Database query failed.");
    static std::atomic<unsigned long> sequence{ 0 };
    const std::string stem = "mariadb-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(++sequence);
    const fs::path out = ctx.save / (stem + ".out");
    const fs::path err = ctx.save / (stem + ".err");
    const std::wstring args = L"--no-defaults --protocol=tcp --host=127.0.0.1 -P" + std::to_wstring(ctx.port) +
                              L" -uroot -B -N -e " + quote(wide(sql));
    DWORD code = 0;
    try {
        code = runWithPassword(ctx, ctx.db / "bin" / "mariadb.exe", args, out, err, queryTimeout);
    } catch (...) {
        std::error_code ec;
        fs::remove(out, ec);
        fs::remove(err, ec);
        throw;
    }
    std::error_code ec;
    if (code != 0) {
        fs::remove(out, ec);
        throw std::runtime_error("Database query failed. See local/" + stem + ".err");
    }
    std::string rows;
    if (fs::exists(out, ec)) rows = read(out);
    fs::remove(out, ec);
    fs::remove(err, ec);
    while (!rows.empty() && (rows.back() == '\n' || rows.back() == '\r')) rows.pop_back();
    return rows;
}

void startDatabase(Context& ctx, Process& maria, bool& verified) {
    verified = false;
    const fs::path data = ctx.save / "database";
    if (!fs::exists(data / "mysql")) {
        if (fs::exists(data)) throw std::runtime_error("Incomplete database directory. Preserved for recovery.");
        ctx.status("Creating your local database", 5);
        // mariadb-install-db only accepts the root password as an argument.
        const std::wstring initArgs = L"--datadir=" + quote(data.wstring()) +
                                      L" --password=" + wide(credential(ctx, "root"));
        Process init = spawn(ctx.db / "bin" / "mariadb-install-db.exe", initArgs, ctx.bin,
                             ctx.save / "mariadb-install-db.out", ctx.save / "mariadb-install-db.err", true);
        const DWORD code = init.wait();
        if (code != 0 || !fs::exists(data / "mysql" / "db.frm")) {
            throw std::runtime_error("Database setup failed. See local/mariadb-install-db.err");
        }
    }
    ctx.status("Starting the local database", 10);
    const std::wstring serverArgs = L"--no-defaults --basedir=" + quote(ctx.db.wstring()) +
                                    L" --datadir=" + quote(data.wstring()) +
                                    L" --port=" + std::to_wstring(ctx.port) +
                                    L" --bind-address=127.0.0.1 --innodb-buffer-pool-size=128M --wait-timeout=86400" +
                                    L" --log-error=" + quote((ctx.save / "database.log").wstring());
    maria = spawn(ctx.db / "bin" / "mariadbd.exe", serverArgs, ctx.bin,
                  ctx.save / "mariadbd.out", ctx.save / "mariadbd.err", true);
    awaitPort(ctx, maria, ctx.port, "mariadbd");
    if (normalizePath(getSQL(ctx, "select @@datadir")) != normalizePath(utf8(data.wstring()))) {
        throw std::runtime_error("Unexpected database directory");
    }
    verified = true;
    const std::string app = credential(ctx, "app");
    getSQL(ctx, "CREATE DATABASE IF NOT EXISTS sapphire; CREATE USER IF NOT EXISTS 'xiv'@'localhost' IDENTIFIED BY '" +
                app + "'; GRANT ALL ON sapphire.* TO 'xiv'@'localhost';");
    const std::string tables = trimSpace(getSQL(
        ctx, "select count(*) from information_schema.tables where table_schema='sapphire'"));
    if (tables == "0") {
        ctx.status("Installing Sapphire world data", 15);
        runDbm(ctx, L"initialize");
        return;
    }
    const std::string done = getSQL(ctx, "SELECT MigrationName FROM sapphire.__Migration");
    if (hasPendingMigrations(ctx, done)) {
        ctx.status("Backing up before migration", 15);
        const fs::path backup = ctx.save / ("backup-" + stamp() + ".sql");
        const std::wstring dumpArgs = L"--no-defaults --protocol=tcp --host=127.0.0.1 -P" + std::to_wstring(ctx.port) +
                                      L" -uroot --result-file=" + quote(backup.wstring()) + L" sapphire";
        DWORD dumped = 0;
        try {
            dumped = runWithPassword(ctx, ctx.db / "bin" / "mariadb-dump.exe", dumpArgs,
                                     ctx.save / "mariadb-dump.out", ctx.save / "mariadb-dump.err", INFINITE);
        } catch (const std::exception&) {
            dumped = 1;
        }
        if (dumped || !fs::exists(backup) || !fs::file_size(backup)) throw std::runtime_error("Backup failed. Migration cancelled.");
        ctx.status("Updating world data", 18);
        runDbm(ctx, L"migrate");
    }
}

void saveCharacters(Context& ctx) {
    std::string rows = getSQL(ctx,
        "SELECT c.CharacterId, c.Name, COALESCE(c.GMRank, 0) FROM sapphire.charainfo c "
        "JOIN sapphire.accounts a ON a.account_id=c.AccountId WHERE a.account_name='offline' "
        "AND c.CharacterId IS NOT NULL ORDER BY c.Name");
    rows.erase(std::remove(rows.begin(),rows.end(),'\r'),rows.end());
    write(ctx.save / "characters.tsv", rows);
}

void setRank(Context& ctx, uint64_t id, int rank) {
    if (rank < 0 || rank > 255) throw std::runtime_error("Invalid GM rank");
    const std::string character = std::to_string(id);
    const std::string owner = "FROM sapphire.charainfo c JOIN sapphire.accounts a ON a.account_id=c.AccountId "
                              "WHERE a.account_name='offline' AND c.CharacterId=" + character;
    if (trimSpace(getSQL(ctx, "SELECT COUNT(*) " + owner)) != "1") {
        throw std::runtime_error("Unknown offline character ID");
    }
    getSQL(ctx, "UPDATE sapphire.charainfo c JOIN sapphire.accounts a ON a.account_id=c.AccountId SET c.GMRank=" +
                std::to_string(rank) + " WHERE a.account_name='offline' AND c.CharacterId=" + character);
    if (trimSpace(getSQL(ctx, "SELECT c.GMRank " + owner)) != std::to_string(rank)) {
        throw std::runtime_error("Could not verify GM rank");
    }
}

} // namespace native
