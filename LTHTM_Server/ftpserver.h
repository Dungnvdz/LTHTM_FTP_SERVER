// =============================================================================
// ftpserver.h - Lớp FTPServer: nhận kết nối và điều phối các phiên làm việc
// -----------------------------------------------------------------------------
// FTPServer kế thừa TCPServer (thư viện của giảng viên). TCPServer đã lo:
//   - mở cổng lắng nghe (master socket),
//   - vòng lặp accept() nhận kết nối mới,
//   - tạo một luồng (thread) mới cho mỗi kết nối rồi gọi startNewSession().
// FTPServer bổ sung phần riêng của FTP: đọc cấu hình, đọc và tách lệnh FTP,
// quản lý danh sách phiên, ghi nhật ký ftp.log.
// =============================================================================
#ifndef FTPSERVER_H_
#define FTPSERVER_H_

#include <mutex>
#include <condition_variable>
#include <set>
#include <fstream>
#include "tcpserver.h"
#include "ftpsession.h"
#include "ftpserverconfig.h"

class FTPServer : public TCPServer
{
private:
    // Số giây chờ lệnh của Client trước khi ngắt (0 = không giới hạn).
    unsigned short connTimeout = 0;
    // Tệp nhật ký ftp.log và khóa bảo vệ nó: nhiều luồng phiên cùng ghi vào một
    // tệp, phải khóa để các dòng của các phiên không bị trộn lẫn vào nhau.
    std::ofstream logFile;
    std::mutex logMutex;
    // Danh sách các phiên đang hoạt động (mỗi Client đang kết nối là một phiên).
    // Luồng chính (lệnh stop, status) và các luồng phiên cùng dùng danh sách này
    // nên phải có khóa sessionMutex.
    std::set<FTPSession*> sessions;
    std::mutex sessionMutex;
    // Biến điều kiện: khi stop, luồng chính "ngủ" chờ ở đây tới khi danh sách phiên
    // rỗng; mỗi phiên kết thúc sẽ đánh thức nó dậy kiểm tra lại.
    std::condition_variable sessionCv;
    // Số thứ tự gán cho phiên tiếp theo, dùng để in log trên console ([#1], [#2]...).
    int nextSessionId = 1;
public:
    // Cổng mặc định 21; giá trị thật được đọc lại từ ftp.conf mỗi lần start.
    FTPServer(unsigned short port = 21);
    ~FTPServer();
    // Chuỗi mô tả trạng thái Server cho lệnh status.
    string getStatus();

protected:
    // Các hàm ảo của TCPServer được viết lại cho FTP:
    // configServer   : chạy trong start(), trước khi mở cổng -> đọc cấu hình.
    void configServer();
    // cleanServer    : chạy trong stop() -> ngắt các phiên, đóng tệp log.
    void cleanServer();
    // Ép kiểu con trỏ cấu hình chung (conf) về đúng kiểu FTPServerConfig.
    FTPServerConfig* getServerConfig() { return (FTPServerConfig*)conf; }
    // Đọc tệp ftp.conf.
    void loadServerConfig(const string& confFileName);
    // Chạy trong luồng riêng của mỗi Client: vòng lặp đọc lệnh - xử lý - trả lời.
    void startNewSession(TcpSocket* slave);
    // Đăng ký bảng lệnh FTP: tên lệnh -> hàm xử lý trong FTPSession.
    void initCmd();
private:
    // Đổi chuỗi sang số và kiểm tra nằm trong [minVal, maxVal], sai thì báo lỗi.
    long parseNumber(const string& key, const string& val, long minVal, long maxVal);
    // Đọc một dòng lệnh từ Client.
    int readCmd(TcpSocket* slave, char* buffer, int buflen);
    // Tách dòng lệnh thành tên lệnh + tham số, trả về số thứ tự lệnh trong bảng.
    unsigned short parseCmd(char* sCmdBuf, int len, char* cmd_argv[], int& cmd_argc);
};

#endif
