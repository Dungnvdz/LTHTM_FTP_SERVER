#include <vector>
#include <sstream>
#include "ftpfilesystem.h"

using namespace std;
namespace fs = std::filesystem;

// Ten tep Client gui len la UTF-8 (co the co tieng Viet)
static fs::path utf8ToPath(const string& s)
{
    return fs::path(u8string(s.begin(), s.end()));
}

FileSystem::FileSystem(const fs::path& rootDir)
{
    root = rootDir;
}

// Vi du: currentDir = "/docs", arg = "../b.txt"  ->  result = "/b.txt"
//        currentDir = "/",     arg = ".."        ->  false (ra ngoai thu muc goc)
bool FileSystem::resolvePath(const string& currentDir, const string& arg, string& result) const
{
    // 1. Duong dan tuyet doi (bat dau bang /) thi dung luon, nguoc lai ghep voi thu muc hien tai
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

    // 2. Tach theo dau '/' va xu ly tung phan
    vector<string> parts;
    stringstream ss(full);
    string item;
    while (getline(ss, item, '/'))
    {
        if (item.empty() || item == ".")
            continue;                   // bo qua "//" va "."
        if (item == "..")
        {
            if (parts.empty())
                return false;           // ".." o thu muc goc: khong cho ra ngoai
            parts.pop_back();           // ".." : lui ra thu muc cha
            continue;
        }
        if (item.find(':') != string::npos)
            return false;               // chan "C:" (o dia khac)
        parts.push_back(item);
    }

    // 3. Ghep lai thanh "/a/b/c"
    result = "";
    for (const string& p : parts)
        result += "/" + p;
    if (result.empty())
        result = "/";
    return true;
}

fs::path FileSystem::toRealPath(const string& virtualPath) const
{
    return root / utf8ToPath(virtualPath.substr(1)); // bo dau "/" o dau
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

// Doi ten; that bai neu ten moi da ton tai
bool FileSystem::rename(const string& fromVirtual, const string& toVirtual) const
{
    if (fromVirtual == "/" || toVirtual == "/" || exists(toVirtual))
        return false;
    error_code ec;
    fs::rename(toRealPath(fromVirtual), toRealPath(toVirtual), ec);
    return !ec;
}
