#include <vector>
#include "ftpfilesystem.h"

using namespace std;
namespace fs = std::filesystem;

static fs::path utf8ToPath(const string& s)
{
    return fs::path(u8string(s.begin(), s.end()));
}

FileSystem::FileSystem(const fs::path& rootDir)
{
    error_code ec;
    root = fs::weakly_canonical(fs::absolute(rootDir, ec), ec);
    if (ec)
        root = fs::absolute(rootDir);
}

bool FileSystem::resolvePath(const string& currentDir, const string& arg, string& result) const
{
    string full;
    if (!arg.empty() && (arg[0] == '/' || arg[0] == '\\'))
        full = arg;
    else
        full = currentDir + "/" + arg;

    vector<string> parts;
    string item;
    for (size_t i = 0; i <= full.size(); i++)
    {
        if (i == full.size() || full[i] == '/' || full[i] == '\\')
        {
            if (item.empty() || item == ".")
            {
            }
            else if (item == "..")
            {
                if (parts.empty())
                    return false;
                parts.pop_back();
            }
            else
            {
                for (unsigned char c : item)
                {
                    if (c == ':' || c < 0x20)
                        return false;
                }
                parts.push_back(item);
            }
            item.clear();
        }
        else
        {
            item += full[i];
        }
    }

    result = "/";
    for (size_t i = 0; i < parts.size(); i++)
    {
        if (i > 0)
            result += "/";
        result += parts[i];
    }
    return true;
}

fs::path FileSystem::toRealPath(const string& virtualPath) const
{
    fs::path p = root;
    string item;
    for (size_t i = 0; i <= virtualPath.size(); i++)
    {
        if (i == virtualPath.size() || virtualPath[i] == '/')
        {
            if (!item.empty())
                p /= utf8ToPath(item);
            item.clear();
        }
        else
        {
            item += virtualPath[i];
        }
    }
    return p;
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
    if (fromVirtual == "/" || toVirtual == "/")
        return false;
    fs::path from = toRealPath(fromVirtual);
    fs::path to = toRealPath(toVirtual);
    error_code ec;
    if (!fs::exists(from, ec) || fs::exists(to, ec))
        return false;
    fs::rename(from, to, ec);
    return !ec;
}
