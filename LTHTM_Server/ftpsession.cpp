// =============================================================================
// ftpsession.cpp - Xử lý từng lệnh FTP của một Client
// -----------------------------------------------------------------------------
// Mã phản hồi FTP gồm 3 chữ số, chữ số đầu cho biết loại kết quả:
//   1xx: đã nhận, đang xử lý (150 - bắt đầu truyền dữ liệu)
//   2xx: thành công         (200, 220, 221, 226, 227, 230, 250, 257)
//   3xx: cần thêm thông tin  (331 - cần mật khẩu, 350 - cần tên mới)
//   4xx: lỗi tạm thời, thử lại có thể được (421, 425, 426, 452)
//   5xx: lỗi hẳn            (500, 501, 503, 504, 530, 550)
// =============================================================================
#include <cstring>
#include <iostream>
#include <mutex>
#include "ftpsession.h"

// Số giây chờ Client kết nối vào cổng dữ liệu sau RETR/STOR/LIST.
// Quá thời gian này Server trả 425 và đóng cổng để không giữ cổng mãi.
const int DATA_CONNECT_TIMEOUT = 10;

// Khóa dùng chung cho mọi luồng khi in ra console, tránh các dòng in bị trộn lẫn.
static std::mutex consoleMutex;

// In một dòng theo dõi ra console: "[#2 127.0.0.1:53000] C: USER hai".
// Ghép thành một chuỗi hoàn chỉnh trước rồi mới khóa và in một lần.
void printTrace(int sessionId, const string& remote, const string& text)
{
    string line = "[#" + to_string(sessionId) + " " + remote + "] " + text + "\n";
    consoleMutex.lock();
    cout << line;
    consoleMutex.unlock();
}

// Đặt đường dẫn trong dấu ngoặc kép: /docs -> "/docs" (theo mẫu phản hồi 257 của RFC 959).
static string quotePath(const string& path)
{
    return "\"" + path + "\"";
}

// Hàm tạo phiên: lưu socket, cấu hình (qua lớp cha Session) và tạo FileSystem
// với thư mục gốc lấy từ cấu hình.
FTPSession::FTPSession(TcpSocket* slave, ServerConfig* conf, int id, const string& remote)
    : Session(slave, conf), fileSystem(getServerConfig()->getRootDir())
{
    this->info = new FTPSessionInfo();
    this->id = id;
    this->remote = remote;
    reset();
}

FTPSession::~FTPSession()
{
    // Đóng kênh dữ liệu nếu còn mở (ví dụ Client gửi PASV rồi thoát luôn).
    dataChannel.close();
    delete info;
}

// Trạng thái ban đầu: chưa đăng nhập, thư mục "/", kiểu truyền mặc định ASCII.
void FTPSession::reset()
{
    info->status = STATUS_INIT;
    info->userName.clear();
    info->currentDir = "/";
    info->renameFrom.clear();
    info->transferType = 'A';
}

// Gửi một dòng cho Client. FTP quy định mỗi dòng kết thúc bằng "\r\n".
// Đồng thời lưu lại vào response (để ghi log) và in ra console.
void FTPSession::sendLine(const string& line)
{
    response += line + "\n";
    slave->send(line + "\r\n");
    printTrace(id, remote, "S: " + line);
}

// Ghép mã và nội dung: reply(230, "Logged on") -> gửi "230 Logged on".
void FTPSession::reply(int code, const string& text)
{
    sendLine(to_string(code) + " " + text);
}

void FTPSession::sendGreeting()
{
    response.clear();
    reply(220, "Server san sang");
}

// Gọi trước khi xử lý mỗi lệnh.
void FTPSession::beginCommand(const char* cmdName)
{
    // Xóa phản hồi của lệnh trước để log chỉ ghi phản hồi của lệnh này.
    response.clear();
    // Đổi tên phải là RNFR rồi RNTO liền nhau. Có lệnh khác chen vào giữa thì hủy
    // tên cũ đã lưu, để RNTO sau đó trả 503 thay vì đổi nhầm tệp.
    if (_stricmp(cmdName, FTP_RNFR) != 0 && _stricmp(cmdName, FTP_RNTO) != 0)
        info->renameFrom.clear();
}

// Ngắt phiên từ luồng khác (lệnh stop của Server gọi hàm này).
void FTPSession::close()
{
    // Bật cờ kết thúc để vòng lặp đọc lệnh dừng lại.
    quitSession = true;
    // Dừng việc truyền tệp đang dở (nếu có).
    dataChannel.abort();
    // Đóng socket điều khiển. Trên Windows chỉ shutdown() không đánh thức được
    // luồng đang chờ recv(), nên phải close() hẳn thì recv() mới trả lỗi ngay
    // và luồng phiên thoát ra (nếu không, stop sẽ bị treo vài giây).
    int how = SHUTDOWN_BOTH;
    slave->shutdown(how);
    slave->close();
}

// Các lệnh thao tác tệp/thư mục đều gọi hàm này đầu tiên.
bool FTPSession::checkLogin()
{
    if (info->status != STATUS_LOGGED_IN)
    {
        reply(530, "Please log in with USER and PASS first.");
        return false;
    }
    return true;
}

// cmd_argv[1] là toàn bộ phần sau dấu cách đầu tiên (xem FTPServer::parseCmd).
string FTPSession::getArg(char* cmd_argv[], int cmd_argc)
{
    if (cmd_argc >= 2)
        return cmd_argv[1];
    return "";
}

// USER <tên>: bắt đầu đăng nhập. Chưa kiểm tra tên có tồn tại hay không (để kẻ
// xấu không dò được tên nào có thật); chỉ kiểm tra khi có PASS.
void FTPSession::doUser(char* cmd_argv[], int cmd_argc)
{
    string user = getArg(cmd_argv, cmd_argc);
    if (user.empty())
    {
        reply(501, "Syntax error in parameters or arguments.");
        return;
    }
    // Gửi USER lần nữa = đăng nhập lại từ đầu, kể cả khi đang đăng nhập.
    reset();
    info->userName = user;
    info->status = STATUS_USER;
    reply(331, "Password required for " + user);
}

// PASS <mật khẩu>: phải đi ngay sau USER.
void FTPSession::doPass(char* cmd_argv[], int cmd_argc)
{
    // Chưa gửi USER -> sai thứ tự lệnh.
    if (info->status != STATUS_USER)
    {
        reply(503, "Bad sequence of commands.");
        return;
    }
    string pass = getArg(cmd_argv, cmd_argc);
    if (pass.empty())
    {
        info->status = STATUS_INIT;
        reply(501, "Syntax error in parameters or arguments.");
        return;
    }
    // So tên và mật khẩu với danh sách tài khoản đọc từ ftpaccount.conf.
    if (getServerConfig()->login(info->userName, pass))
    {
        info->status = STATUS_LOGGED_IN;
        info->currentDir = "/";
        reply(230, "Logged on");
    }
    else
    {
        // Sai -> quay về trạng thái đầu, phải gửi lại USER rồi PASS.
        // Kết nối vẫn giữ nguyên để Client thử lại.
        info->status = STATUS_INIT;
        reply(530, "Login or password incorrect!");
    }
}

// PWD: trả thư mục hiện tại, ví dụ   257 "/docs" is current directory.
void FTPSession::doPwd(char* cmd_argv[], int cmd_argc)
{
    if (!checkLogin())
        return;
    reply(257, quotePath(info->currentDir) + " is current directory.");
}

// CWD <thư mục>: chuyển thư mục.
void FTPSession::doCwd(char* cmd_argv[], int cmd_argc)
{
    changeDir(getArg(cmd_argv, cmd_argc));
}

// Phần dùng chung của CWD và CDUP.
void FTPSession::changeDir(const string& arg)
{
    if (!checkLogin())
        return;
    if (arg.empty())
    {
        reply(501, "Syntax error in parameters or arguments.");
        return;
    }
    // Ghép thư mục hiện tại với tham số và chuẩn hóa thành đường dẫn ảo.
    // Thất bại khi đường dẫn đi ra ngoài thư mục gốc hoặc có tên không hợp lệ.
    string path;
    if (!fileSystem.resolvePath(info->currentDir, arg, path))
    {
        reply(550, "CWD failed. " + quotePath(arg) + ": directory not found.");
        return;
    }
    // Đường dẫn hợp lệ nhưng không có thư mục đó trên đĩa.
    if (!fileSystem.isDirectory(path))
    {
        reply(550, "CWD failed. " + quotePath(path) + ": directory not found.");
        return;
    }
    info->currentDir = path;
    reply(250, "CWD successful. " + quotePath(path) + " is current directory.");
}

// CDUP: lên thư mục cha, tương đương "CWD ..". Ở "/" thì trả 550.
void FTPSession::doCdup(char* cmd_argv[], int cmd_argc)
{
    changeDir("..");
}

// PASV: chuẩn bị kênh dữ liệu ở chế độ bị động.
// Server mở một cổng trong dải pasv-min..pasv-max và báo cho Client dạng
//   227 Entering Passive Mode (h1,h2,h3,h4,p1,p2)
// h1..h4 là 4 số của địa chỉ IP, cổng = p1 * 256 + p2.
// Ví dụ IP 192.168.1.5, cổng 50000 = 195*256 + 80 -> (192,168,1,5,195,80).
void FTPSession::doPasv(char* cmd_argv[], int cmd_argc)
{
    if (!checkLogin())
        return;
    unsigned short port;
    // Không còn cổng trống nào trong dải -> 425.
    if (!dataChannel.openPassive(getServerConfig()->getPasvMin(), getServerConfig()->getPasvMax(), port))
    {
        reply(425, "Can't open data connection.");
        return;
    }
    // Lấy IP của Server trên chính kết nối mà Client đang dùng (không dùng
    // 0.0.0.0 hay IP card mạng khác, vì Client chỉ tới được địa chỉ này).
    // Đổi dấu chấm thành dấu phẩy theo đúng định dạng 227.
    string ip = slave->getLocalAddress();
    for (int i = 0; i < (int)ip.size(); i++)
    {
        if (ip[i] == '.')
            ip[i] = ',';
    }
    reply(227, "Entering Passive Mode (" + ip + "," + to_string(port / 256) + "," + to_string(port % 256) + ")");
}

// TYPE A | TYPE I: chọn kiểu truyền. Server luôn gửi nguyên từng byte nên cả hai
// kiểu đều truyền giống nhau; lệnh này có để Client chuẩn (curl, FileZilla) chạy được.
void FTPSession::doType(char* cmd_argv[], int cmd_argc)
{
    if (!checkLogin())
        return;
    string t = toUpper(trim(getArg(cmd_argv, cmd_argc)));
    if (t.empty())
    {
        reply(501, "Syntax error in parameters or arguments.");
        return;
    }
    // Kiểu khác A và I (ví dụ E - EBCDIC) không hỗ trợ.
    if (t != "A" && t != "I")
    {
        reply(504, "Command not implemented for that parameter.");
        return;
    }
    info->transferType = t[0];
    reply(200, "Type set to " + t);
}

// RETR <tệp>: gửi tệp từ Server cho Client qua kênh dữ liệu.
// Trình tự: kiểm tra tệp -> chờ Client kết nối kênh dữ liệu -> 150 -> gửi tệp
//           -> đóng kênh dữ liệu (Client biết là hết tệp) -> 226.
void FTPSession::doRetr(char* cmd_argv[], int cmd_argc)
{
    if (!checkLogin())
        return;
    string arg = getArg(cmd_argv, cmd_argc);
    if (arg.empty())
    {
        reply(501, "Syntax error in parameters or arguments.");
        return;
    }
    // Đường dẫn sai hoặc không phải tệp (không có, hoặc là thư mục) -> 550.
    // Đóng luôn cổng PASV đã mở vì lần truyền này bị hủy.
    string path;
    if (!fileSystem.resolvePath(info->currentDir, arg, path) || !fileSystem.isFile(path))
    {
        dataChannel.close();
        reply(550, "File not found");
        return;
    }
    // Phải gửi PASV trước RETR.
    if (!dataChannel.isPassiveOpen())
    {
        reply(425, "Can't open data connection. Use PASV first.");
        return;
    }
    // Chờ Client kết nối vào cổng dữ liệu, chỉ nhận kết nối từ đúng IP của Client
    // này (máy khác dò ra cổng và chen vào sẽ bị từ chối).
    if (!dataChannel.acceptConnection(DATA_CONNECT_TIMEOUT, slave->getRemoteAddress()))
    {
        dataChannel.close();
        reply(425, "Can't open data connection.");
        return;
    }
    reply(150, "Opening data channel for file download from server of " + quotePath(path));
    // toRealPath đổi đường dẫn ảo (/docs/a.txt) sang đường dẫn thật trên đĩa.
    int result = dataChannel.sendFile(fileSystem.toRealPath(path));
    // Đóng kênh dữ liệu: đây chính là tín hiệu "hết tệp" cho Client.
    dataChannel.close();
    if (result == TRANSFER_OK)
        reply(226, "Successfully transferred " + quotePath(path));
    else if (result == TRANSFER_FILE_ERROR)
        reply(550, "Can't read file " + quotePath(path));
    else
        reply(426, "Connection closed; transfer aborted.");
}

// STOR <tệp>: nhận tệp Client gửi lên và lưu vào Server (ghi đè nếu đã có).
void FTPSession::doStor(char* cmd_argv[], int cmd_argc)
{
    if (!checkLogin())
        return;
    string arg = getArg(cmd_argv, cmd_argc);
    if (arg.empty())
    {
        reply(501, "Syntax error in parameters or arguments.");
        return;
    }
    // Không cho ghi khi: đường dẫn ra ngoài thư mục gốc / tên không hợp lệ,
    // là thư mục gốc "/", hoặc trùng tên một thư mục đang có.
    string path;
    if (!fileSystem.resolvePath(info->currentDir, arg, path) || path == "/" || fileSystem.isDirectory(path))
    {
        dataChannel.close();
        reply(550, "Permission denied");
        return;
    }
    // Lấy thư mục cha của tệp: "/docs/a.txt" -> "/docs"; "/a.txt" -> "" -> "/".
    // Thư mục cha phải có sẵn (Server không tự tạo thư mục).
    string parent = path.substr(0, path.find_last_of('/'));
    if (parent.empty())
        parent = "/";
    if (!fileSystem.isDirectory(parent))
    {
        dataChannel.close();
        reply(550, "Directory not found");
        return;
    }
    if (!dataChannel.isPassiveOpen())
    {
        reply(425, "Can't open data connection. Use PASV first.");
        return;
    }
    if (!dataChannel.acceptConnection(DATA_CONNECT_TIMEOUT, slave->getRemoteAddress()))
    {
        dataChannel.close();
        reply(425, "Can't open data connection.");
        return;
    }
    reply(150, "Opening data channel for file upload to server of " + quotePath(path));
    // Nhận cho tới khi Client đóng kênh dữ liệu (= gửi hết tệp).
    int result = dataChannel.receiveFile(fileSystem.toRealPath(path));
    dataChannel.close();
    if (result == TRANSFER_OK)
        reply(226, "Successfully transferred " + quotePath(path));
    else if (result == TRANSFER_WRITE_ERROR)
        // Ghi đĩa lỗi (đầy đĩa, không có quyền...). Tệp dở đã bị xóa.
        reply(452, "Insufficient storage space or write error.");
    else
        // Kết nối dữ liệu bị ngắt giữa chừng. Tệp dở đã bị xóa.
        reply(426, "Connection closed; transfer aborted.");
}

// RNFR <tên cũ>: bước 1 của đổi tên, chỉ kiểm tra và ghi nhớ tên cũ.
void FTPSession::doRnfr(char* cmd_argv[], int cmd_argc)
{
    if (!checkLogin())
        return;
    info->renameFrom.clear();
    string arg = getArg(cmd_argv, cmd_argc);
    if (arg.empty())
    {
        reply(501, "Syntax error in parameters or arguments.");
        return;
    }
    // Không cho đổi tên thư mục gốc; tệp/thư mục phải tồn tại.
    string path;
    if (!fileSystem.resolvePath(info->currentDir, arg, path) || path == "/" || !fileSystem.exists(path))
    {
        reply(550, "file/directory not found");
        return;
    }
    info->renameFrom = path;
    reply(350, "File exists, ready for destination name.");
}

// RNTO <tên mới>: bước 2 của đổi tên.
void FTPSession::doRnto(char* cmd_argv[], int cmd_argc)
{
    if (!checkLogin())
        return;
    // Chưa có RNFR hợp lệ ngay trước đó -> sai thứ tự.
    if (info->renameFrom.empty())
    {
        reply(503, "Bad sequence of commands!");
        return;
    }
    // Lấy tên cũ ra và xóa luôn: mỗi RNFR chỉ dùng được cho một RNTO.
    string from = info->renameFrom;
    info->renameFrom.clear();
    string arg = getArg(cmd_argv, cmd_argc);
    if (arg.empty())
    {
        reply(501, "Syntax error in parameters or arguments.");
        return;
    }
    string to;
    if (!fileSystem.resolvePath(info->currentDir, arg, to))
    {
        reply(550, "Rename failed: invalid name.");
        return;
    }
    // Tên mới đã tồn tại hoặc hệ điều hành từ chối -> 550 (không ghi đè tệp khác).
    if (!fileSystem.rename(from, to))
    {
        reply(550, "Rename failed: file exists or permission denied.");
        return;
    }
    reply(250, "file renamed successfully");
}

// QUIT: chào tạm biệt và bật cờ kết thúc; vòng lặp trong startNewSession sẽ dừng.
void FTPSession::doQuit(char* cmd_argv[], int cmd_argc)
{
    reply(221, "Goodbye");
    quitSession = true;
}

// NOOP: không làm gì, Client dùng để giữ kết nối hoặc kiểm tra Server còn sống.
void FTPSession::doNoop(char* cmd_argv[], int cmd_argc)
{
    reply(200, "OK");
}

// SYST: báo kiểu hệ thống. Trả "UNIX" vì danh sách LIST định dạng giống Unix
// (ls -l), Client như FileZilla dựa vào đây để hiểu danh sách.
void FTPSession::doSyst(char* cmd_argv[], int cmd_argc)
{
    reply(215, "UNIX emulated by Nhom 5 FTP Server");
}

// FEAT: liệt kê tính năng mở rộng. Phản hồi nhiều dòng: dòng đầu "211-", các dòng
// giữa bắt đầu bằng dấu cách, dòng cuối "211 " (dấu cách sau mã = dòng kết thúc).
void FTPSession::doFeat(char* cmd_argv[], int cmd_argc)
{
    sendLine("211-Features:");
    sendLine(" UTF8");
    sendLine("211 End");
}

// OPTS UTF8 ON: Client xin dùng UTF-8 cho tên tệp. Server vốn đã dùng UTF-8 nên
// chỉ cần đồng ý. Tùy chọn khác -> 501.
void FTPSession::doOpts(char* cmd_argv[], int cmd_argc)
{
    if (toUpper(trim(getArg(cmd_argv, cmd_argc))) == "UTF8 ON")
        reply(200, "UTF8 mode enabled");
    else
        reply(501, "Option not understood");
}

// Lệnh không có trong bảng lệnh (ví dụ MKD, PORT, EPSV, SIZE...).
void FTPSession::doUnknown(char* cmd_argv[], int cmd_argc)
{
    reply(500, "Syntax error, command unrecognized.");
}

// LIST [thư mục]: gửi danh sách tệp qua kênh dữ liệu (giống RETR nhưng nội dung
// là danh sách tạo ra trong bộ nhớ chứ không phải tệp trên đĩa).
void FTPSession::doList(char* cmd_argv[], int cmd_argc)
{
    if (!checkLogin())
        return;
    string arg = getArg(cmd_argv, cmd_argc);
    // Một số Client gửi "LIST -a" hoặc "LIST -l": bỏ qua tùy chọn, liệt kê thư mục hiện tại.
    if (!arg.empty() && arg[0] == '-')
        arg = "";
    // Tham số rỗng -> resolvePath trả về chính thư mục hiện tại.
    // Tạo sẵn danh sách (text) trước khi chờ kết nối, lỗi thì báo 550 ngay.
    string path, text;
    if (!fileSystem.resolvePath(info->currentDir, arg, path) || !fileSystem.listDirectory(path, text))
    {
        dataChannel.close();
        reply(550, "Directory not found");
        return;
    }
    if (!dataChannel.isPassiveOpen())
    {
        reply(425, "Can't open data connection. Use PASV first.");
        return;
    }
    if (!dataChannel.acceptConnection(DATA_CONNECT_TIMEOUT, slave->getRemoteAddress()))
    {
        dataChannel.close();
        reply(425, "Can't open data connection.");
        return;
    }
    reply(150, "Opening data channel for directory listing of " + quotePath(path));
    int result = dataChannel.sendText(text);
    dataChannel.close();
    if (result == TRANSFER_OK)
        reply(226, "Successfully transferred " + quotePath(path));
    else
        reply(426, "Connection closed; transfer aborted.");
}
