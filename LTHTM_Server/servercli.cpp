// =============================================================================
// servercli.cpp - Cài đặt các lệnh quản trị: start, stop, restart, status, help
// =============================================================================
#include <iostream>
#include "servercli.h"

// Hàm tạo: "server>" là dấu nhắc hiện ra mỗi khi chờ người quản trị gõ lệnh.
ServerCLI::ServerCLI() : CmdLineInterface("server>")
{
    // Tạo đối tượng Server (chưa mở cổng, chỉ mới khởi tạo).
    ftp = new FTPServer();
    // Đăng ký các lệnh quản trị.
    initCmd();

    // Bật Server luôn khi chạy chương trình, người dùng không phải gõ start.
    // start() đọc ftp.conf, ftpaccount.conf rồi mở cổng lắng nghe; trả về false
    // nếu cấu hình sai hoặc cổng đã bị chương trình khác chiếm.
    if (ftp->start())
        cout << "FTP Server started" << endl;
    else
        cout << "FTP Server failed to start" << endl;
}

ServerCLI::~ServerCLI()
{
    delete ftp;
}

// Gắn tên lệnh với hàm xử lý. CLI_CAST ép kiểu con trỏ hàm về kiểu mà lớp
// cha CmdLineInterface lưu trữ. Lệnh "quit" đã có sẵn ở lớp cha.
void ServerCLI::initCmd()
{
    addCmd("start", CLI_CAST(&ServerCLI::doStart));
    addCmd("stop", CLI_CAST(&ServerCLI::doStop));
    addCmd("restart", CLI_CAST(&ServerCLI::doRestart));
    addCmd("status", CLI_CAST(&ServerCLI::doStatus));
    addCmd("help", CLI_CAST(&ServerCLI::doHelp));
}

// Lệnh start: nếu Server đang chạy thì báo, không bật thêm lần nữa.
void ServerCLI::doStart(char* cmd_argv[], int cmd_argc)
{
    if (ftp->isRunning())
        cout << "FTP server is running!" << endl;
    else if (ftp->start())
        cout << "FTP Server started" << endl;
    else
        cout << "FTP Server failed to start" << endl;
}

// Lệnh stop: đóng cổng lắng nghe, ngắt mọi Client đang kết nối và chờ các luồng
// phiên kết thúc (xem FTPServer::cleanServer).
void ServerCLI::doStop(char* cmd_argv[], int cmd_argc)
{
    ftp->stop();
    cout << "FTP Server stopped" << endl;
}

// Lệnh restart: tắt (nếu đang chạy) rồi bật lại. Dùng khi vừa sửa ftp.conf hoặc
// thêm tài khoản vào ftpaccount.conf, không cần thoát chương trình.
void ServerCLI::doRestart(char* cmd_argv[], int cmd_argc)
{
    if (ftp->isRunning())
        ftp->stop();
    if (ftp->start())
        cout << "FTP Server restarted" << endl;
    else
        cout << "FTP Server failed to restart" << endl;
}

// Lệnh status: in cổng, dải cổng Passive, thư mục gốc, số phiên đang mở.
void ServerCLI::doStatus(char* cmd_argv[], int cmd_argc)
{
    cout << ftp->getStatus();
}

// Lệnh help: in danh sách lệnh (viết không dấu để console nào cũng hiện được).
void ServerCLI::doHelp(char* cmd_argv[], int cmd_argc)
{
    cout << "Cac lenh cua chuong trinh:" << endl;
    cout << "- start               Bat FTP server" << endl;
    cout << "- stop                Tat FTP server" << endl;
    cout << "- restart             Khoi dong lai FTP server" << endl;
    cout << "- status              Trang thai FTP server" << endl;
    cout << "- help                Tro giup" << endl;
    cout << "- quit                Thoat" << endl;
}
