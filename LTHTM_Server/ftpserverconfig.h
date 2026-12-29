// =============================================================================
// ftpserverconfig.h - Cấu hình của FTP Server và tài khoản người dùng
// -----------------------------------------------------------------------------
// FTPAccount     : một tài khoản đăng nhập (tên + mật khẩu).
// FTPServerConfig: lưu các thông số đọc từ ftp.conf và danh sách tài khoản đọc
//                  từ ftpaccount.conf. Kế thừa ServerConfig của thư viện, lớp cha
//                  đã có sẵn danh sách tài khoản và hàm authenticate() để kiểm tra
//                  tên/mật khẩu.
// =============================================================================
#ifndef FTPSERVERCONFIG_H_
#define FTPSERVERCONFIG_H_
#include "serverconfig.h"

// Tài khoản FTP. Không thêm gì so với Account của thư viện, chỉ đặt tên riêng
// cho dễ hiểu và để sau này có thể bổ sung (ví dụ thư mục riêng cho từng người).
class FTPAccount : public Account
{
public:
    FTPAccount();
    FTPAccount(const string& username);
    ~FTPAccount();
};

class FTPServerConfig : public ServerConfig
{
private:
    // Các giá trị mặc định, dùng khi ftp.conf không ghi tham số tương ứng.
    // connTimeout: số giây Client được phép im lặng; 0 = chờ mãi không ngắt.
    unsigned short connTimeout = 0;
    // Dải cổng dùng cho chế độ Passive: mỗi lệnh PASV lấy một cổng trống trong dải này.
    unsigned short pasvMin = 50000;
    unsigned short pasvMax = 50100;
    // Số Client tối đa được kết nối cùng lúc, quá số này Server trả 421.
    unsigned int maxSessions = 50;
    // Thư mục gốc chứa tệp của FTP. Client chỉ nhìn thấy và thao tác trong thư mục này.
    string rootDir = "ftproot";

public:
    FTPServerConfig();
    ~FTPServerConfig();
    // Các hàm get/set đơn giản để đọc và ghi từng thông số.
    void setConnTimeout(unsigned short timeout) { connTimeout = timeout; }
    unsigned short getConnTimeout() const { return connTimeout; }
    void setPasvRange(unsigned short minPort, unsigned short maxPort) { pasvMin = minPort; pasvMax = maxPort; }
    unsigned short getPasvMin() const { return pasvMin; }
    unsigned short getPasvMax() const { return pasvMax; }
    void setMaxSessions(unsigned int n) { maxSessions = n; }
    unsigned int getMaxSessions() const { return maxSessions; }
    void setRootDir(const string& dir) { rootDir = dir; }
    const string& getRootDir() const { return rootDir; }

    // Đọc tệp tài khoản (mỗi dòng dạng ten=matkhau).
    void loadAccountsFromFile(const string& fileName);
    // Hàm ảo của lớp cha; việc đọc ftp.conf thật sự nằm ở FTPServer::loadServerConfig.
    void loadServerConfig(const string& confFileName);
    // Kiểm tra tên và mật khẩu, trả về true nếu đúng.
    bool login(const string& username, const string& password);
};

// Các hàm tiện ích xử lý chuỗi dùng chung cho cả dự án.
string trim(const string& s);    // bỏ khoảng trắng ở hai đầu chuỗi
string toLower(string s);        // đổi sang chữ thường
string toUpper(string s);        // đổi sang chữ hoa

#endif
