// =============================================================================
// ftpfilesystem.cpp - Chuẩn hóa đường dẫn, kiểm tra tên tệp, đổi tên, liệt kê
// =============================================================================
#include <vector>
#include <sstream>
#include <chrono>
#include <ctime>
#include <cstring>
#include <cctype>
#include "ftpfilesystem.h"

using namespace std;
namespace fs = std::filesystem;

// Đổi chuỗi UTF-8 (tên tệp Client gửi lên) sang kiểu path của C++.
// Nếu đưa thẳng string vào path, Windows hiểu chuỗi theo bảng mã ANSI cũ và tên
// tiếng Việt bị lỗi. Đưa qua u8string thì C++ biết đây là UTF-8 và chuyển đúng
// sang Unicode mà Windows dùng.
static fs::path utf8ToPath(const string& s)
{
    return fs::path(u8string(s.begin(), s.end()));
}

// Kiểm tra một tên tệp/thư mục (một phần của đường dẫn) có hợp lệ trên Windows:
//  - không chứa ký tự điều khiển (mã < 32) hay các ký tự cấm < > : " | ? *
//    (riêng dấu ':' còn chặn kiểu "C:" để không nhảy sang ổ đĩa khác)
//  - không kết thúc bằng dấu chấm hoặc dấu cách (Windows tự cắt đi -> sai tên)
//  - không phải tên thiết bị CON, PRN, AUX, NUL, COM1-9, LPT1-9, kể cả có đuôi
//    như "nul.txt": ghi vào đó dữ liệu biến mất nhưng vẫn báo thành công.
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
    // Lấy phần tên trước dấu chấm đầu tiên ("con.txt" -> "con"), bỏ dấu cách cuối,
    // đổi sang chữ hoa rồi so với danh sách tên thiết bị.
    string base = name.substr(0, name.find('.'));
    while (!base.empty() && base[base.size() - 1] == ' ')
        base.erase(base.size() - 1);
    for (char& c : base)
        c = (char)toupper((unsigned char)c);
    if (base == "CON" || base == "PRN" || base == "AUX" || base == "NUL")
        return false;
    // COM1..COM9, LPT1..LPT9: 3 chữ đầu là COM/LPT và chữ thứ 4 là số 1-9.
    if (base.size() == 4 && (base.compare(0, 3, "COM") == 0 || base.compare(0, 3, "LPT") == 0) && base[3] >= '1' && base[3] <= '9')
        return false;
    return true;
}

FileSystem::FileSystem(const fs::path& rootDir)
{
    root = rootDir;
}

// Chuẩn hóa đường dẫn. Ví dụ đang ở "/docs":
//   "a.txt"          -> "/docs/a.txt"
//   "../b.txt"       -> "/b.txt"
//   "/x/./y//z/.."   -> "/x/y"
//   ".." khi ở "/"   -> false (đi ra ngoài thư mục gốc)
//   "C:\Windows"     -> false (tên chứa ':')
bool FileSystem::resolvePath(const string& currentDir, const string& arg, string& result) const
{
    // Bắt đầu bằng "/" hoặc "\" là đường dẫn tuyệt đối (tính từ gốc),
    // còn lại là đường dẫn tương đối -> ghép sau thư mục hiện tại.
    string full;
    if (!arg.empty() && (arg[0] == '/' || arg[0] == '\\'))
        full = arg;
    else
        full = currentDir + "/" + arg;
    // Chấp nhận cả dấu "\" kiểu Windows: đổi hết thành "/".
    for (char& c : full)
    {
        if (c == '\\')
            c = '/';
    }

    // Tách theo dấu "/" và xử lý từng phần, giống như đi từng bước trong cây thư mục.
    // parts đóng vai trò ngăn xếp: vào thư mục con thì thêm, gặp ".." thì bỏ phần cuối.
    vector<string> parts;
    stringstream ss(full);
    string item;
    while (getline(ss, item, '/'))
    {
        // "" (do "//") và "." (thư mục hiện tại) không làm thay đổi vị trí.
        if (item.empty() || item == ".")
            continue;
        if (item == "..")
        {
            // Đang ở gốc mà còn muốn lên nữa -> cố ra ngoài thư mục gốc -> từ chối.
            if (parts.empty())
                return false;
            parts.pop_back();
            continue;
        }
        if (!isValidName(item))
            return false;
        parts.push_back(item);
    }

    // Ghép lại thành đường dẫn ảo chuẩn: "/" + các phần nối bằng "/".
    result = "";
    for (const string& p : parts)
        result += "/" + p;
    if (result.empty())
        result = "/";
    return true;
}

// Đường dẫn thật = thư mục gốc + đường dẫn ảo bỏ dấu "/" đầu.
// Ví dụ "/docs/a.txt" -> root / "docs/a.txt". Toán tử "/" của path tự chèn dấu
// phân cách đúng kiểu của Windows.
fs::path FileSystem::toRealPath(const string& virtualPath) const
{
    return root / utf8ToPath(virtualPath.substr(1));
}

// Ba hàm kiểm tra dưới đây truyền error_code để hàm của std::filesystem không ném
// ngoại lệ khi có lỗi (ví dụ không có quyền đọc), lỗi thì đơn giản trả về false.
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

// Đổi tên (hoặc di chuyển sang thư mục khác trong gốc).
// Không cho đổi tên thư mục gốc, không đổi thành "/", và không ghi đè tên đã tồn
// tại (fs::rename trên Windows sẽ ghi đè tệp đích nếu không kiểm tra trước).
bool FileSystem::rename(const string& fromVirtual, const string& toVirtual) const
{
    if (fromVirtual == "/" || toVirtual == "/" || exists(toVirtual))
        return false;
    error_code ec;
    fs::rename(toRealPath(fromVirtual), toRealPath(toVirtual), ec);
    // ec rỗng (false) = không có lỗi -> trả về true.
    return !ec;
}

// Tạo danh sách thư mục, mỗi mục một dòng theo định dạng ls -l của Unix, ví dụ:
//   drwxr-xr-x 1 ftp ftp 0 Dec 29 10:30 docs
//   -rw-r--r-- 1 ftp ftp 11 Dec 29 10:31 a.txt
// Chữ đầu 'd' là thư mục, '-' là tệp. Dùng định dạng này vì FileZilla, curl...
// đều đọc hiểu được. Quyền, "1 ftp ftp" là giá trị cố định cho đúng mẫu.
bool FileSystem::listDirectory(const string& virtualPath, string& result) const
{
    error_code ec;
    fs::directory_iterator it(toRealPath(virtualPath), ec);
    // Không mở được (không phải thư mục, không tồn tại) -> false.
    if (ec)
        return false;
    result = "";
    for (const fs::directory_entry& e : it)
    {
        bool isDir = e.is_directory(ec);
        // Thư mục ghi kích thước 0; tệp lỗi khi đọc kích thước cũng ghi 0.
        uintmax_t size = isDir ? 0 : e.file_size(ec);
        if (ec)
            size = 0;
        // Thời gian sửa đổi cuối: đổi từ đồng hồ của hệ thống tệp sang đồng hồ
        // hệ thống (clock_cast, C++20) rồi sang time_t để định dạng được.
        fs::file_time_type ft = e.last_write_time(ec);
        time_t t = 0;
        if (!ec)
            t = chrono::system_clock::to_time_t(chrono::clock_cast<chrono::system_clock>(ft));
        tm lt;
        localtime_s(&lt, &t);
        // Định dạng ngày giờ kiểu Unix: "Dec 29 10:30".
        char date[32];
        strftime(date, sizeof(date), "%b %d %H:%M", &lt);
        // Lấy tên tệp dạng UTF-8 để gửi cho Client (tên tiếng Việt hiển thị đúng).
        u8string u8 = e.path().filename().u8string();
        string name(u8.begin(), u8.end());
        // Mỗi dòng kết thúc bằng "\r\n" theo quy định của FTP.
        result += string(isDir ? "drwxr-xr-x" : "-rw-r--r--") + " 1 ftp ftp " + to_string(size) + " " + date + " " + name + "\r\n";
    }
    return true;
}
