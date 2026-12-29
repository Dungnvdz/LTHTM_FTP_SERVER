// =============================================================================
// ftpfilesystem.h - Lớp FileSystem: quản lý đường dẫn ảo và thao tác tệp
// -----------------------------------------------------------------------------
// Client không biết và không được thấy đường dẫn thật trên ổ đĩa của Server.
// Client chỉ thấy "đường dẫn ảo" bắt đầu bằng "/", trong đó "/" chính là thư
// mục gốc (root) trong cấu hình. Ví dụ root = D:\demo\ftproot:
//     đường dẫn ảo  /docs/a.txt   <->   đường dẫn thật  D:\demo\ftproot\docs\a.txt
// Mọi lệnh liên quan tới tệp đều đi qua lớp này, nên đây là chốt chặn để Client
// không truy cập được tệp nằm ngoài thư mục gốc.
// =============================================================================
#ifndef FTP_FILE_SYSTEM_H_
#define FTP_FILE_SYSTEM_H_

#include <string>
#include <filesystem>

class FileSystem
{
private:
    // Đường dẫn thật (tuyệt đối) của thư mục gốc.
    std::filesystem::path root;
public:
    // explicit: không cho trình biên dịch tự đổi ngầm một path thành FileSystem.
    explicit FileSystem(const std::filesystem::path& rootDir);

    // Ghép thư mục hiện tại với tham số Client gửi, chuẩn hóa thành đường dẫn ảo.
    // Trả về false nếu đường dẫn vượt ra ngoài thư mục gốc hoặc có tên không hợp lệ.
    bool resolvePath(const std::string& currentDir, const std::string& arg, std::string& result) const;

    // Đổi đường dẫn ảo sang đường dẫn thật trên ổ đĩa.
    std::filesystem::path toRealPath(const std::string& virtualPath) const;

    // Các hàm kiểm tra và thao tác, đều nhận đường dẫn ảo đã chuẩn hóa.
    bool exists(const std::string& virtualPath) const;       // có tồn tại không
    bool isDirectory(const std::string& virtualPath) const;  // có phải thư mục không
    bool isFile(const std::string& virtualPath) const;       // có phải tệp thường không
    bool rename(const std::string& fromVirtual, const std::string& toVirtual) const;
    // Tạo danh sách nội dung thư mục theo định dạng của lệnh "ls -l" trên Unix.
    bool listDirectory(const std::string& virtualPath, std::string& result) const;
};

#endif
