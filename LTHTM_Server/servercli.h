// =============================================================================
// servercli.h - Giao diện dòng lệnh cho người quản trị Server
// -----------------------------------------------------------------------------
// Lớp ServerCLI kế thừa CmdLineInterface (thư viện của giảng viên). Lớp cha đã
// có sẵn vòng lặp: in dấu nhắc "server>", đọc một dòng, tách lệnh, gọi đúng hàm
// đã đăng ký. Lớp con chỉ cần đăng ký các lệnh và viết hàm xử lý cho từng lệnh.
// =============================================================================
#ifndef SERVERCLI_H_INCLUDED
#define SERVERCLI_H_INCLUDED

#include "cli.h"
#include "ftpserver.h"

class ServerCLI : public CmdLineInterface
{
private:
    // Đối tượng FTP Server mà giao diện này điều khiển (bật, tắt, xem trạng thái).
    FTPServer* ftp;
public:
    // Hàm tạo: tạo FTPServer, đăng ký lệnh và bật Server ngay.
    ServerCLI();
    // Hàm hủy: xóa FTPServer (hàm hủy của FTPServer sẽ tự stop nếu còn chạy).
    ~ServerCLI();
protected:
    // Đăng ký tên lệnh -> hàm xử lý (được lớp cha gọi khi khởi tạo).
    virtual void initCmd();

private:
    // Mỗi lệnh quản trị là một hàm. Tham số theo quy ước của thư viện:
    // cmd_argv[] là các từ của dòng lệnh, cmd_argc là số từ.
    void doStart(char* cmd_argv[], int cmd_argc);   // start   : bật Server
    void doStop(char* cmd_argv[], int cmd_argc);    // stop    : tắt Server
    void doStatus(char* cmd_argv[], int cmd_argc);  // status  : xem trạng thái
    void doRestart(char* cmd_argv[], int cmd_argc); // restart : tắt rồi bật lại (đọc lại cấu hình)
    void doHelp(char* cmd_argv[], int cmd_argc);    // help    : in danh sách lệnh
};

#endif
