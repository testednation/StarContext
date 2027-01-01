#pragma once
#include <windows.h>
#include <string>

namespace starctx {

bool is_process_elevated();
bool enable_backup_restore_privileges(HANDLE hToken = nullptr);
bool take_ownership_and_grant_admin(const std::wstring& path);

// Acquires a reusable NT SERVICE\TrustedInstaller impersonation token on Vista–Win11
// and falls back gracefully to Administrator SeBackup/SeRestore/SeTakeOwnership on Windows XP/2003.
class TrustedInstallerContext {
public:
    TrustedInstallerContext() = default;
    ~TrustedInstallerContext();

    TrustedInstallerContext(const TrustedInstallerContext&) = delete;
    TrustedInstallerContext& operator=(const TrustedInstallerContext&) = delete;

    bool acquire(std::wstring& status_msg);
    void release();
    HANDLE token() const { return ti_token_; }
    bool has_backup_privs() const { return backup_privs_ok_; }

    class ThreadGuard {
    public:
        explicit ThreadGuard(const TrustedInstallerContext* ctx);
        ~ThreadGuard();
    private:
        bool impersonating_ = false;
    };

private:
    HANDLE ti_token_ = nullptr;
    bool backup_privs_ok_ = false;
};

} // namespace starctx
