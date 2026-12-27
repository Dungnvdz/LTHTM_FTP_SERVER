#ifndef FTP_FILE_SYSTEM_H_
#define FTP_FILE_SYSTEM_H_

#include <string>
#include <filesystem>

class FileSystem
{
private:
    std::filesystem::path root;
public:
    explicit FileSystem(const std::filesystem::path& rootDir);

    bool resolvePath(const std::string& currentDir, const std::string& arg, std::string& result) const;

    std::filesystem::path toRealPath(const std::string& virtualPath) const;

    bool exists(const std::string& virtualPath) const;
    bool isDirectory(const std::string& virtualPath) const;
    bool isFile(const std::string& virtualPath) const;
    bool rename(const std::string& fromVirtual, const std::string& toVirtual) const;
    bool listDirectory(const std::string& virtualPath, std::string& result) const;
};

#endif
