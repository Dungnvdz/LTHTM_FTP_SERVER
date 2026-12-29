// =============================================================================
// ftpsession.h - Lớp FTPSession: một phiên làm việc với một Client
// -----------------------------------------------------------------------------
// Mỗi Client kết nối tới Server được tạo một FTPSession. Phiên lưu trạng thái
// riêng của Client đó (đã đăng nhập chưa, tên người dùng, thư mục hiện tại...)
// và có một hàm doXxx cho mỗi lệnh FTP. Kế thừa Session của thư viện, lớp cha
// giữ socket điều khiển (slave), cấu hình chung (conf) và cờ kết thúc phiên.
// =============================================================================
#ifndef FTPSESSION_H_INCLUDED
#define FTPSESSION_H_INCLUDED
#include <string>
#include <cstdint>
#include "tcpserversocket.h"
#include "session.h"
#include "ftpserverconfig.h"
#include "datachannel.h"
#include "ftpfilesystem.h"

// Ba trạng thái đăng nhập của một phiên:
//   INIT      : mới kết nối, chưa gửi USER (hoặc đăng nhập sai, phải làm lại)
//   USER      : đã gửi USER, đang chờ PASS
//   LOGGED_IN : đăng nhập thành công, được dùng các lệnh thao tác tệp
#define STATUS_INIT       0
#define STATUS_USER       1
#define STATUS_LOGGED_IN  2

// Tên các lệnh FTP mà Server hỗ trợ (theo RFC 959).
const char FTP_USER[] = "USER";   // gửi tên đăng nhập
const char FTP_PASS[] = "PASS";   // gửi mật khẩu
const char FTP_PWD[]  = "PWD";    // hỏi thư mục hiện tại
const char FTP_XPWD[] = "XPWD";   // tên cũ của PWD (ftp.exe của Windows dùng)
const char FTP_CWD[]  = "CWD";    // chuyển thư mục
const char FTP_XCWD[] = "XCWD";   // tên cũ của CWD
const char FTP_CDUP[] = "CDUP";   // lên thư mục cha
const char FTP_PASV[] = "PASV";   // yêu cầu Server mở cổng dữ liệu (chế độ bị động)
const char FTP_TYPE[] = "TYPE";   // chọn kiểu truyền: A (văn bản) hoặc I (nhị phân)
const char FTP_RETR[] = "RETR";   // tải tệp từ Server về Client
const char FTP_STOR[] = "STOR";   // tải tệp từ Client lên Server
const char FTP_RNFR[] = "RNFR";   // đổi tên: bước 1, tên cũ
const char FTP_RNTO[] = "RNTO";   // đổi tên: bước 2, tên mới
const char FTP_QUIT[] = "QUIT";   // kết thúc phiên
const char FTP_NOOP[] = "NOOP";   // không làm gì, chỉ để kiểm tra kết nối còn sống
const char FTP_SYST[] = "SYST";   // hỏi loại hệ điều hành của Server
const char FTP_FEAT[] = "FEAT";   // hỏi các tính năng mở rộng Server hỗ trợ
const char FTP_OPTS[] = "OPTS";   // bật tùy chọn (ở đây là OPTS UTF8 ON)
const char FTP_LIST[] = "LIST";   // liệt kê nội dung thư mục

// In một dòng theo dõi ra console, dạng "[#id IP:cổng] nội dung".
void printTrace(int sessionId, const string& remote, const string& text);

// Thông tin trạng thái của một phiên.
struct FTPSessionInfo
{
    uint8_t status;       // trạng thái đăng nhập (STATUS_...)
    string userName;      // tên đã gửi trong lệnh USER
    string currentDir;    // thư mục hiện tại (đường dẫn ảo, bắt đầu bằng "/")
    string renameFrom;    // tên cũ đã nhận ở RNFR, chờ RNTO; rỗng = chưa có
    char transferType;    // 'A' (ASCII) hoặc 'I' (Image = nhị phân)
};

class FTPSession : public Session
{
    FTPSessionInfo* info;
    // Các dòng phản hồi đã gửi cho lệnh hiện tại (để FTPServer ghi vào log).
    string response;
    // Kênh dữ liệu riêng của phiên (dùng cho RETR, STOR, LIST).
    DataChannel dataChannel;
    // Bộ xử lý đường dẫn: đổi đường dẫn ảo sang đường dẫn thật trong thư mục gốc.
    FileSystem fileSystem;
    // Số thứ tự phiên và địa chỉ Client, chỉ dùng để in log.
    int id;
    string remote;

    // Đưa phiên về trạng thái ban đầu (chưa đăng nhập, ở thư mục "/").
    void reset();
    // Gửi một dòng cho Client (tự thêm "\r\n").
    void sendLine(const string& line);
    FTPServerConfig* getServerConfig() { return (FTPServerConfig*)conf; }
    // Kiểm tra đã đăng nhập chưa; chưa thì tự trả 530 và trả về false.
    bool checkLogin();
    // Lấy tham số của lệnh (phần sau dấu cách), không có thì trả chuỗi rỗng.
    string getArg(char* cmd_argv[], int cmd_argc);
    // Phần xử lý chung của CWD và CDUP.
    void changeDir(const string& arg);
public:
    FTPSession(TcpSocket* slave, ServerConfig* conf, int id, const string& remote);
    ~FTPSession();
    const string& getResponse() const { return response; }
    // Gửi lời chào 220 ngay khi Client vừa kết nối.
    void sendGreeting();
    // Gửi phản hồi dạng "<mã 3 chữ số> <nội dung>".
    void reply(int code, const string& text);
    // Gọi trước mỗi lệnh: xóa phản hồi cũ, hủy RNFR đang chờ nếu lệnh mới không phải RNFR/RNTO.
    void beginCommand(const char* cmdName);
    // Ngắt phiên từ bên ngoài (khi Server stop).
    void close();

    // Các hàm xử lý lệnh FTP, mỗi lệnh một hàm.
    void doUser(char* cmd_argv[], int cmd_argc);
    void doPass(char* cmd_argv[], int cmd_argc);
    void doPwd(char* cmd_argv[], int cmd_argc);
    void doCwd(char* cmd_argv[], int cmd_argc);
    void doCdup(char* cmd_argv[], int cmd_argc);
    void doPasv(char* cmd_argv[], int cmd_argc);
    void doType(char* cmd_argv[], int cmd_argc);
    void doRetr(char* cmd_argv[], int cmd_argc);
    void doStor(char* cmd_argv[], int cmd_argc);
    void doRnfr(char* cmd_argv[], int cmd_argc);
    void doRnto(char* cmd_argv[], int cmd_argc);
    void doQuit(char* cmd_argv[], int cmd_argc);
    void doNoop(char* cmd_argv[], int cmd_argc);
    void doSyst(char* cmd_argv[], int cmd_argc);
    void doFeat(char* cmd_argv[], int cmd_argc);
    void doOpts(char* cmd_argv[], int cmd_argc);
    void doList(char* cmd_argv[], int cmd_argc);
    // Lệnh không có trong bảng -> trả 500.
    void doUnknown(char* cmd_argv[], int cmd_argc);
};

#endif
