// =============================================================================
// ftpserverconfig.cpp - Đọc tài khoản, kiểm tra đăng nhập, hàm xử lý chuỗi
// =============================================================================
#include <fstream>
#include <vector>
#include <cstring>
#include <algorithm>
#include <cctype>
#include "ftpserverconfig.h"

// Bỏ dấu cách, tab, ký tự xuống dòng ở đầu và cuối chuỗi.
// Ví dụ: "  hai \r\n" -> "hai". Cần thiết vì tệp cấu hình soạn trên Windows có
// "\r" ở cuối dòng và người dùng hay gõ thừa dấu cách quanh dấu "=".
string trim(const string& s)
{
    // b = vị trí ký tự đầu tiên không phải khoảng trắng.
    size_t b = s.find_first_not_of(" \t\r\n");
    // Toàn khoảng trắng -> trả về chuỗi rỗng.
    if (b == string::npos)
        return "";
    // e = vị trí ký tự cuối cùng không phải khoảng trắng.
    size_t e = s.find_last_not_of(" \t\r\n");
    // Lấy đoạn từ b đến e (độ dài e - b + 1).
    return s.substr(b, e - b + 1);
}

// Đổi cả chuỗi sang chữ thường. Ép sang unsigned char trước khi gọi tolower vì
// gọi tolower với số âm (byte UTF-8 > 127 khi char có dấu) là lỗi không xác định.
string toLower(string s)
{
    transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)tolower(c); });
    return s;
}

// Đổi cả chuỗi sang chữ hoa (dùng cho tên lệnh, tham số TYPE, OPTS...).
string toUpper(string s)
{
    transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)toupper(c); });
    return s;
}

FTPAccount::FTPAccount()
{
}

// Gọi hàm tạo của lớp cha Account để lưu tên đăng nhập.
FTPAccount::FTPAccount(const string& username) : Account(username)
{
}

FTPAccount::~FTPAccount()
{
}

FTPServerConfig::FTPServerConfig()
{
}

FTPServerConfig::~FTPServerConfig()
{
}

// Để trống vì lớp cha bắt buộc phải có hàm này; ftp.conf được đọc ở
// FTPServer::loadServerConfig (cần ghi trực tiếp vào các biến của FTPServer).
void FTPServerConfig::loadServerConfig(const string& confFileName)
{
}

// Đọc tệp tài khoản. Mỗi dòng có dạng:   ten=matkhau
// Dòng trống hoặc bắt đầu bằng '#' là chú thích, bỏ qua.
void FTPServerConfig::loadAccountsFromFile(const string& fileName)
{
    ifstream f(fileName, ios::in);
    // Không mở được tệp -> ném lỗi, FTPServer::configServer sẽ bắt lỗi này và
    // không cho Server khởi động.
    if (!f.good())
    {
        throw ServerConfigException("can not open FTP account list file\n");
    }
    string line;
    char *name, *value;
    // Đọc từng dòng bằng getline: dòng dài bao nhiêu cũng đọc đủ, không bị cắt.
    while (getline(f, line))
    {
        if (line.empty() || line[0] == '#')
            continue;
        // readAttribute của thư viện cần chuỗi char* sửa được (nó chèn ký tự 0
        // vào chỗ dấu "="), nên chép dòng ra một mảng char tạm, thêm 0 ở cuối.
        vector<char> buf(line.begin(), line.end());
        buf.push_back(0);
        char* str = buf.data();
        // Tách "ten=matkhau" thành name = "ten", value = "matkhau".
        if (readAttribute( str, &name, &value, "="))
        {
            // Tên đăng nhập lưu dạng chữ thường -> đăng nhập không phân biệt hoa thường.
            string user = toLower(trim(name));
            if (user.empty())
                continue;
            FTPAccount* acc = new FTPAccount(user);
            // Mật khẩu giữ nguyên chữ hoa/thường, chỉ bỏ khoảng trắng hai đầu.
            acc->setPassword(trim(value));
            // Nếu tên này đã có (ghi trùng trong tệp) thì xóa tài khoản cũ,
            // dòng ghi sau cùng sẽ có hiệu lực.
            Account* old = getAccount(user);
            if (old != NULL)
            {
                removeAccount(user);
                delete old;
            }
            addAccount(acc);
        }
    }
    f.close();
}

// Kiểm tra đăng nhập: đổi tên sang chữ thường cho khớp cách lưu ở trên, rồi nhờ
// hàm authenticate() của lớp cha so tên và mật khẩu.
bool FTPServerConfig::login(const string& username, const string& password)
{
    return authenticate(toLower(username), password);
}
