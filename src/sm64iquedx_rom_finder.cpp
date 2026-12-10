// Locates the iQue ROM used as the module's read-only asset source.

#include <filesystem>
#include <sstream>

extern "C" {
#include "pc/platform.h"
#include "pc/mods/mods_utils.h" // for path_ends_with
#include "pc/mods/mod_cache.h"  // for md5 hashing
#include "pc/fs/fs.h"
#include "sm64iquedx.h"
}

namespace fs = std::filesystem;

// Supported iQue dump size and MD5.
#define IQUE_ROM_MD5  "29047fba820695bd14c5bd7aa1aa4400"
#define IQUE_ROM_SIZE 8060928

static bool is_ique_rom(const std::string &romPath) {
    std::error_code ec;
    auto size = fs::file_size(romPath, ec);
    // Reject on size before hashing: an 8 MB MD5 per candidate .z64 in the
    // game folder would be a visible startup cost, and this check rules out
    // the US rom and every partial dump for free.
    if (ec || size != IQUE_ROM_SIZE) { return false; }

    u8 dataHash[16] = { 0 };
    mod_cache_md5(romPath.c_str(), dataHash);

    std::stringstream ss;
    for (int i = 0; i < 16; i++) {
        ss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(dataHash[i]);
    }
    return ss.str() == IQUE_ROM_MD5;
}

// Stable user-folder copy used on later launches.
#define IQUE_ROM_COPY_NAME "baserom.cn.z64"

static bool is_direct_child_of(const std::string &path, const char *dir) {
    std::error_code ec;
    fs::path const child = fs::weakly_canonical(path, ec);
    if (ec) { return false; }
    fs::path const parent = fs::weakly_canonical(dir, ec);
    if (ec) { return false; }
    return child.parent_path() == parent;
}

// Returns false when the copy cannot be written; the source remains usable.
static bool copy_into_user_folder(const std::string &src, const char *dst, std::string *out) {
    if (dst == NULL) { return false; }

    std::error_code ec;
    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
    if (ec) { return false; }

    // Hash the copy rather than trusting the write: a half-flushed file would
    // be picked up as "the dump" next launch and then fail every anchor check.
    if (!is_ique_rom(dst)) { return false; }

    *out = dst;
    return true;
}

// `depth` is how many levels of subdirectories to descend into. The game folder
// is scanned with depth 1 because a dumped release usually arrives as its own
// folder (iQue_Mario_CHN_iQP-SUXXORS/0010cd30.z64) rather than loose at the
// root, while mod folders one level deeper are not worth walking.
static bool scan_dir_for_ique_rom(const std::string &dir, int depth, std::string *out) {
    std::error_code ec;
    fs::directory_iterator it(dir, ec), itEnd;
    if (ec) { return false; }

    for (; it != itEnd; it.increment(ec)) {
        if (ec) { break; }

        const fs::path &entryPath = it->path();
        std::error_code typeEc;
        if (it->is_directory(typeEc)) {
            if (depth > 0 && !typeEc && scan_dir_for_ique_rom(entryPath.generic_string(), depth - 1, out)) {
                return true;
            }
            continue;
        }

        std::string path = entryPath.generic_string();
        if (path_ends_with(path.c_str(), ".z64") && is_ique_rom(path)) {
            if (out != NULL) { *out = path; }
            return true;
        }
    }
    return false;
}

// Is a genuine 神游 rom available next to the game or in the user folder, and
// if so, where is it?
//
// Cached for the process lifetime.
static std::string sIqueRomPath;
static bool        sIqueRomScanned = false;
static bool        sIqueRomPresent = false;

// The executable directory and the user directory are the only search roots.
static void find_ique_rom(void) {
    if (sIqueRomScanned) { return; }
    sIqueRomScanned = true;

    // fs_get_write_path() returns a pointer into one static buffer, so the
    // folder has to be copied out before it is called a second time for the
    // destination path below.
    const char *writeRaw = fs_get_write_path("");
    std::string const writePath = (writeRaw != NULL) ? writeRaw : "";
    const char *exePath = sys_exe_path_dir();

    std::string found;

    // Prefer the persistent user-folder copy.
    if (!writePath.empty() && scan_dir_for_ique_rom(writePath, 1, &found)) {
        sIqueRomPath = found;
        sIqueRomPresent = true;
        return;
    }

    if (exePath == NULL || !scan_dir_for_ique_rom(exePath, 1, &found)) { return; }

    // The source remains usable when copying fails.
    sIqueRomPath = found;
    sIqueRomPresent = true;

    if (writePath.empty() || is_direct_child_of(found, writePath.c_str())) { return; }

    // Join the user folder and the fixed copy name.
    std::string copy;
    if (copy_into_user_folder(found, fs_get_write_path(IQUE_ROM_COPY_NAME), &copy)) {
        sIqueRomPath = copy;
    }
}

bool sm64iquedx_rom_finder_present(void) {
    find_ique_rom();
    return sIqueRomPresent;
}

const char *sm64iquedx_rom_finder_path(void) {
    find_ique_rom();
    return sIqueRomPresent ? sIqueRomPath.c_str() : NULL;
}
