#ifndef FTP_FILE_SYSTEM_H_
#define FTP_FILE_SYSTEM_H_

#include <string>
#include <filesystem>

// Client chi nhin thay "duong dan ao" bat dau tu "/" (vd "/docs/a.txt").
// "/" tuong ung voi thu muc goc tren may Server (vd D:\...\ftproot).
class FileSystem
{
private:
    std::filesystem::path root; // thu muc goc that tren may Server
public:
    explicit FileSystem(const std::filesystem::path& rootDir);

    // Ghep thu muc hien tai voi tham so cua Client, xu ly "." va "..".
    // Tra ve false neu duong dan thoat ra ngoai thu muc goc.
    bool resolvePath(const std::string& currentDir, const std::string& arg, std::string& result) const;

    // Duong dan ao -> duong dan that, vd "/docs/a.txt" -> D:\...\ftproot\docs\a.txt
    std::filesystem::path toRealPath(const std::string& virtualPath) const;

    bool exists(const std::string& virtualPath) const;
    bool isDirectory(const std::string& virtualPath) const;
    bool isFile(const std::string& virtualPath) const;
    bool rename(const std::string& fromVirtual, const std::string& toVirtual) const;
};

#endif
