#include <vector>
#include <sstream>
#include <chrono>
#include <ctime>
#include <cstring>
#include <cctype>
#include "ftpfilesystem.h"

using namespace std;
namespace fs = std::filesystem;

static fs::path utf8ToPath(const string& s)
{
    return fs::path(u8string(s.begin(), s.end()));
}

// Ten tep/thu muc hop le tren Windows: khong co ky tu dieu khien hay < > : " | ? *,
// khong ket thuc bang dau cham hoac dau cach, khong phai ten thiet bi (CON, NUL, COM1...)
static bool isValidName(const string& name)
{
    for (unsigned char c : name)
    {
        if (c < 32 || strchr("<>:\"|?*", c) != NULL)
            return false;
    }
    char last = name[name.size() - 1];
    if (last == '.' || last == ' ')
        return false;
    string base = name.substr(0, name.find('.'));
    while (!base.empty() && base[base.size() - 1] == ' ')
        base.erase(base.size() - 1);
    for (char& c : base)
        c = (char)toupper((unsigned char)c);
    if (base == "CON" || base == "PRN" || base == "AUX" || base == "NUL")
        return false;
    if (base.size() == 4 && (base.compare(0, 3, "COM") == 0 || base.compare(0, 3, "LPT") == 0) && base[3] >= '1' && base[3] <= '9')
        return false;
    return true;
}

FileSystem::FileSystem(const fs::path& rootDir)
{
    root = rootDir;
}

bool FileSystem::resolvePath(const string& currentDir, const string& arg, string& result) const
{
    string full;
    if (!arg.empty() && (arg[0] == '/' || arg[0] == '\\'))
        full = arg;
    else
        full = currentDir + "/" + arg;
    for (char& c : full)
    {
        if (c == '\\')
            c = '/';
    }

    vector<string> parts;
    stringstream ss(full);
    string item;
    while (getline(ss, item, '/'))
    {
        if (item.empty() || item == ".")
            continue;
        if (item == "..")
        {
            if (parts.empty())
                return false;
            parts.pop_back();
            continue;
        }
        if (!isValidName(item))
            return false;
        parts.push_back(item);
    }

    result = "";
    for (const string& p : parts)
        result += "/" + p;
    if (result.empty())
        result = "/";
    return true;
}

fs::path FileSystem::toRealPath(const string& virtualPath) const
{
    return root / utf8ToPath(virtualPath.substr(1));
}

bool FileSystem::exists(const string& virtualPath) const
{
    error_code ec;
    return fs::exists(toRealPath(virtualPath), ec);
}

bool FileSystem::isDirectory(const string& virtualPath) const
{
    error_code ec;
    return fs::is_directory(toRealPath(virtualPath), ec);
}

bool FileSystem::isFile(const string& virtualPath) const
{
    error_code ec;
    return fs::is_regular_file(toRealPath(virtualPath), ec);
}

bool FileSystem::rename(const string& fromVirtual, const string& toVirtual) const
{
    if (fromVirtual == "/" || toVirtual == "/" || exists(toVirtual))
        return false;
    error_code ec;
    fs::rename(toRealPath(fromVirtual), toRealPath(toVirtual), ec);
    return !ec;
}

bool FileSystem::listDirectory(const string& virtualPath, string& result) const
{
    error_code ec;
    fs::directory_iterator it(toRealPath(virtualPath), ec);
    if (ec)
        return false;
    result = "";
    for (const fs::directory_entry& e : it)
    {
        bool isDir = e.is_directory(ec);
        uintmax_t size = isDir ? 0 : e.file_size(ec);
        if (ec)
            size = 0;
        fs::file_time_type ft = e.last_write_time(ec);
        time_t t = 0;
        if (!ec)
            t = chrono::system_clock::to_time_t(chrono::clock_cast<chrono::system_clock>(ft));
        tm lt;
        localtime_s(&lt, &t);
        char date[32];
        strftime(date, sizeof(date), "%b %d %H:%M", &lt);
        u8string u8 = e.path().filename().u8string();
        string name(u8.begin(), u8.end());
        result += string(isDir ? "drwxr-xr-x" : "-rw-r--r--") + " 1 ftp ftp " + to_string(size) + " " + date + " " + name + "\r\n";
    }
    return true;
}
