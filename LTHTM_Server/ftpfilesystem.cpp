#include <vector>
#include <sstream>
#include "ftpfilesystem.h"

using namespace std;
namespace fs = std::filesystem;

static fs::path utf8ToPath(const string& s)
{
    return fs::path(u8string(s.begin(), s.end()));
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
        if (item.find(':') != string::npos)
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
