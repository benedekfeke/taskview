#include "startup_info.h"

void startup_list_init(StartupList *sl) {
    memset(sl, 0, sizeof(*sl));
}

void startup_list_free(StartupList *sl) {
    free(sl->items);
    memset(sl, 0, sizeof(*sl));
}

static StartupEntry *add_entry(StartupList *sl) {
    if (sl->count >= sl->capacity) {
        size_t nc = sl->capacity ? sl->capacity * 2 : 64;
        StartupEntry *ni = (StartupEntry *)realloc(sl->items, nc * sizeof(StartupEntry));
        if (!ni) return NULL;
        sl->items = ni;
        sl->capacity = nc;
    }
    StartupEntry *e = &sl->items[sl->count++];
    memset(e, 0, sizeof(*e));
    e->enabled = true;
    return e;
}

static void extract_exe_path(const wchar_t *cmd, wchar_t *out_exe, size_t cap) {
    out_exe[0] = L'\0';
    if (!cmd) return;
    while (*cmd == L' ' || *cmd == L'\t') cmd++;
    if (*cmd == L'\0') return;

    wchar_t raw[512] = {0};
    if (*cmd == L'"') {
        cmd++;
        size_t i = 0;
        while (*cmd && *cmd != L'"' && i + 1 < 512) {
            raw[i++] = *cmd++;
        }
        raw[i] = L'\0';
    } else {
        /* Try up to .exe or first space */
        size_t i = 0;
        while (*cmd && i + 1 < 512) {
            raw[i++] = *cmd++;
            if (i >= 4 && _wcsnicmp(&raw[i - 4], L".exe", 4) == 0 && (*cmd == L' ' || *cmd == L'\0')) {
                break;
            }
            if (*cmd == L' ' && i > 0 && raw[i - 1] != L'\\') {
                /* Keep scanning only if file doesn't exist yet */
                raw[i] = L'\0';
                if (GetFileAttributesW(raw) != INVALID_FILE_ATTRIBUTES) break;
            }
        }
        raw[i] = L'\0';
    }

    ExpandEnvironmentStringsW(raw, out_exe, (DWORD)cap);
}

static void query_publisher_w(const wchar_t *wpath, char *pub, size_t pub_cap) {
    pub[0] = '\0';
    if (!wpath || wpath[0] == L'\0') return;
    DWORD dummy = 0;
    DWORD sz = GetFileVersionInfoSizeW(wpath, &dummy);
    if (sz == 0) return;
    void *buf = malloc(sz);
    if (!buf) return;
    if (GetFileVersionInfoW(wpath, 0, sz, buf)) {
        struct { WORD lang; WORD cp; } *tr = NULL;
        UINT tr_sz = 0;
        WORD l = 0x0409, cp = 0x04B0;
        if (VerQueryValueW(buf, L"\\VarFileInfo\\Translation", (LPVOID *)&tr, &tr_sz) && tr_sz >= sizeof(*tr)) {
            l = tr[0].lang;
            cp = tr[0].cp;
        }
        wchar_t sub[96];
        wchar_t *val = NULL;
        UINT vlen = 0;
        _snwprintf(sub, 96, L"\\StringFileInfo\\%04x%04x\\CompanyName", l, cp);
        if (VerQueryValueW(buf, sub, (LPVOID *)&val, &vlen) && val && vlen > 0) {
            utf16_to_utf8(val, pub, pub_cap);
        }
    }
    free(buf);
}

static void approved_key_for_source(StartupSource src, HKEY *out_root, const wchar_t **out_subkey) {
    switch (src) {
        case STARTUP_SRC_HKCU_RUN:
            *out_root = HKEY_CURRENT_USER;
            *out_subkey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
            break;
        case STARTUP_SRC_HKLM_RUN:
            *out_root = HKEY_LOCAL_MACHINE;
            *out_subkey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
            break;
        case STARTUP_SRC_HKLM_RUN32:
            *out_root = HKEY_LOCAL_MACHINE;
            *out_subkey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run32";
            break;
        case STARTUP_SRC_USER_FOLDER:
            *out_root = HKEY_CURRENT_USER;
            *out_subkey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\StartupFolder";
            break;
        case STARTUP_SRC_COMMON_FOLDER:
        default:
            *out_root = HKEY_LOCAL_MACHINE;
            *out_subkey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\StartupFolder";
            break;
    }
}

static bool query_startup_approved(StartupSource src, const wchar_t *val_name) {
    HKEY root = NULL;
    const wchar_t *subkey = NULL;
    approved_key_for_source(src, &root, &subkey);

    HKEY hk = NULL;
    bool enabled = true;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ, &hk) == ERROR_SUCCESS) {
        BYTE data[32];
        DWORD sz = sizeof(data);
        DWORD type = 0;
        if (RegQueryValueExW(hk, val_name, NULL, &type, data, &sz) == ERROR_SUCCESS &&
            type == REG_BINARY && sz >= 1) {
            if ((data[0] & 0x01) != 0) {
                enabled = false;
            }
        }
        RegCloseKey(hk);
    }
    return enabled;
}

static void enum_run_key(StartupList *sl, HKEY root, const wchar_t *subkey, StartupSource src, const char *label) {
    HKEY hk = NULL;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ, &hk) != ERROR_SUCCESS) return;

    DWORD idx = 0;
    while (1) {
        wchar_t vname[160];
        wchar_t vdata[512];
        DWORD vname_len = 160;
        DWORD vdata_sz = sizeof(vdata);
        DWORD type = 0;
        LONG rc = RegEnumValueW(hk, idx++, vname, &vname_len, NULL, &type, (LPBYTE)vdata, &vdata_sz);
        if (rc == ERROR_NO_MORE_ITEMS) break;
        if (rc != ERROR_SUCCESS) continue;
        if (type != REG_SZ && type != REG_EXPAND_SZ) continue;

        vname[159] = L'\0';
        vdata[511] = L'\0';

        StartupEntry *e = add_entry(sl);
        if (!e) break;
        e->source = src;
        str_copy(e->source_label, sizeof(e->source_label), label);
        wcsncpy(e->reg_value_name, vname, 159);
        utf16_to_utf8(vname, e->name, sizeof(e->name));
        utf16_to_utf8(vdata, e->command, sizeof(e->command));
        e->enabled = query_startup_approved(src, vname);

        wchar_t wexe[512];
        extract_exe_path(vdata, wexe, 512);
        utf16_to_utf8(wexe, e->exe_path, sizeof(e->exe_path));
        query_publisher_w(wexe, e->publisher, sizeof(e->publisher));
    }
    RegCloseKey(hk);
}

static void enum_startup_folder(StartupList *sl, const wchar_t *env_var, const wchar_t *rel_path,
                                StartupSource src, const char *label) {
    wchar_t base[260];
    DWORD n = GetEnvironmentVariableW(env_var, base, 260);
    if (n == 0 || n >= 260) return;

    wchar_t dir[512], pattern[512];
    _snwprintf(dir, 512, L"%s\\%s", base, rel_path);
    _snwprintf(pattern, 512, L"%s\\*", dir);

    WIN32_FIND_DATAW ffd;
    HANDLE hf = FindFirstFileW(pattern, &ffd);
    if (hf == INVALID_HANDLE_VALUE) return;

    do {
        if (ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (_wcsicmp(ffd.cFileName, L"desktop.ini") == 0) continue;

        StartupEntry *e = add_entry(sl);
        if (!e) break;
        e->source = src;
        str_copy(e->source_label, sizeof(e->source_label), label);
        wcsncpy(e->reg_value_name, ffd.cFileName, 159);
        utf16_to_utf8(ffd.cFileName, e->name, sizeof(e->name));

        wchar_t full[512];
        _snwprintf(full, 512, L"%s\\%s", dir, ffd.cFileName);
        utf16_to_utf8(full, e->command, sizeof(e->command));
        utf16_to_utf8(full, e->exe_path, sizeof(e->exe_path));
        e->enabled = query_startup_approved(src, ffd.cFileName);
        query_publisher_w(full, e->publisher, sizeof(e->publisher));
    } while (FindNextFileW(hf, &ffd));

    FindClose(hf);
}

void startup_list_refresh(StartupList *sl) {
    sl->count = 0;
    enum_run_key(sl, HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                 STARTUP_SRC_HKCU_RUN, "HKCU\\Run");
    enum_run_key(sl, HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                 STARTUP_SRC_HKLM_RUN, "HKLM\\Run");
    enum_run_key(sl, HKEY_LOCAL_MACHINE, L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Run",
                 STARTUP_SRC_HKLM_RUN32, "HKLM\\Run32");
    enum_startup_folder(sl, L"APPDATA", L"Microsoft\\Windows\\Start Menu\\Programs\\Startup",
                        STARTUP_SRC_USER_FOLDER, "User Startup");
    enum_startup_folder(sl, L"ProgramData", L"Microsoft\\Windows\\Start Menu\\Programs\\Startup",
                        STARTUP_SRC_COMMON_FOLDER, "Common Startup");
}

static const StartupList *g_ssort_list = NULL;
static StartupSortCol g_ssort_col = STARTUP_SORT_NAME;
static bool g_ssort_desc = false;

static int startup_cmp(const void *pa, const void *pb) {
    size_t ia = *(const size_t *)pa;
    size_t ib = *(const size_t *)pb;
    const StartupEntry *a = &g_ssort_list->items[ia];
    const StartupEntry *b = &g_ssort_list->items[ib];
    int r = 0;
    switch (g_ssort_col) {
        case STARTUP_SORT_PUBLISHER: r = stricmp_ascii(a->publisher, b->publisher); break;
        case STARTUP_SORT_STATUS:    r = (int)a->enabled - (int)b->enabled; break;
        case STARTUP_SORT_SOURCE:    r = stricmp_ascii(a->source_label, b->source_label); break;
        default:                     r = stricmp_ascii(a->name, b->name); break;
    }
    if (g_ssort_desc) r = -r;
    if (r == 0) r = stricmp_ascii(a->name, b->name);
    return r;
}

size_t startup_filter_and_sort(
    const StartupList *sl,
    const char *query,
    StartupSortCol sort_col,
    bool sort_desc,
    size_t *out_indices,
    size_t out_cap)
{
    if (!sl || !out_indices || out_cap == 0) return 0;
    size_t n = 0;
    for (size_t i = 0; i < sl->count && n < out_cap; i++) {
        const StartupEntry *e = &sl->items[i];
        if (query && query[0] != '\0') {
            if (!stristr_ascii(e->name, query) &&
                !stristr_ascii(e->publisher, query) &&
                !stristr_ascii(e->command, query)) {
                continue;
            }
        }
        out_indices[n++] = i;
    }
    g_ssort_list = sl;
    g_ssort_col = sort_col;
    g_ssort_desc = sort_desc;
    qsort(out_indices, n, sizeof(size_t), startup_cmp);
    return n;
}

bool startup_toggle_enabled(StartupEntry *entry, DWORD *out_err) {
    if (!entry) return false;
    HKEY root = NULL;
    const wchar_t *subkey = NULL;
    approved_key_for_source(entry->source, &root, &subkey);

    HKEY hk = NULL;
    LONG rc = RegCreateKeyExW(root, subkey, 0, NULL, 0, KEY_SET_VALUE, NULL, &hk, NULL);
    if (rc != ERROR_SUCCESS) {
        if (out_err) *out_err = (DWORD)rc;
        return false;
    }

    bool new_enabled = !entry->enabled;
    BYTE data[12] = {0};
    if (new_enabled) {
        data[0] = 0x02;
    } else {
        data[0] = 0x03;
        FILETIME ft;
        GetSystemTimeAsFileTime(&ft);
        memcpy(&data[4], &ft, 8);
    }

    rc = RegSetValueExW(hk, entry->reg_value_name, 0, REG_BINARY, data, sizeof(data));
    RegCloseKey(hk);
    if (rc != ERROR_SUCCESS) {
        if (out_err) *out_err = (DWORD)rc;
        return false;
    }
    entry->enabled = new_enabled;
    if (out_err) *out_err = 0;
    return true;
}
