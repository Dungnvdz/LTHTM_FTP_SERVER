// =============================================================================
// ftpserver.cpp - Cài đặt lớp FTPServer
// -----------------------------------------------------------------------------
// Luồng chạy tổng quát:
//   start()  -> configServer() đọc cấu hình -> mở cổng -> chờ Client kết nối
//   Có Client kết nối -> thư viện tạo luồng mới -> startNewSession(slave)
//   startNewSession: gửi lời chào 220, rồi lặp:
//        đọc 1 dòng lệnh -> tách tên lệnh -> gọi hàm doXxx của FTPSession
//        -> ghi log, cho tới khi Client gửi QUIT hoặc mất kết nối
//   stop()   -> cleanServer() ngắt mọi phiên, chờ chúng kết thúc, đóng log
// =============================================================================
#include <iostream>
#include <cstring>
#include <fstream>
#include <vector>
#include <sstream>
#include <ctime>
#include <filesystem>
#include "ftpserver.h"

// Tên các tệp cấu hình, nằm cùng thư mục với chương trình.
const char FTP_CONF_FILE_NAME[] = "ftp.conf";
const char FTP_ACC_FILE_NAME[] = "ftpaccount.conf";
// Tên tệp log mặc định khi bật logging=yes mà không ghi logfile=...
const char FTP_DEFAULT_LOG_FILE[] = "ftp.log";

// Độ dài tối đa của một dòng lệnh (kể cả \r\n). Dòng dài hơn bị từ chối với 500.
const int FTP_CMD_BUF_LEN = 1024;

// Các mã đặc biệt mà readCmd() trả về (số âm để phân biệt với độ dài dòng lệnh):
const int READ_CLOSED = -1;    // Client đã đóng kết nối hoặc lỗi mạng
const int READ_TIMEOUT = -2;   // Client im lặng quá conn-timeout giây
const int READ_TOO_LONG = -3;  // dòng lệnh dài quá FTP_CMD_BUF_LEN

FTPServer::FTPServer(unsigned short port) : TCPServer(port)
{
    // Đăng ký bảng lệnh FTP một lần duy nhất khi tạo Server.
    initCmd();
    // Tạo đối tượng cấu hình riêng của FTP (con trỏ conf khai báo ở lớp cha).
    conf = new FTPServerConfig();
}

FTPServer::~FTPServer()
{
    // Nếu thoát chương trình khi Server còn chạy thì tắt cho gọn trước khi xóa.
    if (isRunning())
    {
        stop();
        cout << "FTP Server stopped!\n";
    }
    delete conf;
}

// Ghi phản hồi của Server vào log, mỗi dòng có tiền tố "Server: ".
// Một lệnh có thể sinh nhiều dòng phản hồi, ví dụ RETR, STOR, LIST trả cả
// "150 Opening..." lẫn "226 Successfully...", nên phải tách theo '\n' để dòng
// nào cũng có tiền tố.
static void logServer(ostringstream& log, const string& response)
{
    size_t pos = 0;
    while (pos < response.size())
    {
        // Tìm cuối dòng hiện tại; nếu không còn '\n' thì lấy tới hết chuỗi.
        size_t end = response.find('\n', pos);
        if (end == string::npos)
            end = response.size() - 1;
        log << "Server: " << response.substr(pos, end - pos + 1);
        // Chuyển sang dòng tiếp theo.
        pos = end + 1;
    }
}

// Lấy ngày giờ hiện tại dạng "2026-12-29 10:30:00" để ghi vào log.
static string currentTime()
{
    time_t now = time(NULL);
    tm t;
    // localtime_s là bản an toàn cho đa luồng của localtime (trên Windows).
    localtime_s(&t, &now);
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
    return buf;
}

// Đọc tệp ftp.conf. Mỗi dòng dạng   ten-tham-so=gia-tri   ví dụ:
//   port=21  pasv-min=50000  pasv-max=50100  root=ftproot
//   conn-timeout=0  max-sessions=50  logging=yes  logfile=ftp.log
// Giá trị sai -> ném ServerConfigException kèm tên tham số để người dùng biết sửa.
void FTPServer::loadServerConfig(const string& confFileName)
{
    ifstream f(confFileName);
    if (!f.good())
        throw ServerConfigException("can not open FTP configure file\n");

    // Đặt lại toàn bộ giá trị mặc định trước khi đọc. Nhờ vậy khi restart, một
    // tham số bị xóa khỏi ftp.conf sẽ quay về mặc định chứ không giữ giá trị cũ.
    port = 21;
    connTimeout = 0;
    logging = false;
    logFileName = "";
    logFile.close();
    unsigned short pasvMin = 50000, pasvMax = 50100;
    getServerConfig()->setRootDir("ftproot");
    getServerConfig()->setConnTimeout(0);
    getServerConfig()->setMaxSessions(50);

    string line;
    char *name, *value;
    while (getline(f, line))
    {
        // Bỏ qua dòng trống và dòng chú thích bắt đầu bằng '#'.
        if (line.empty() || line[0] == '#')
            continue;
        // Chép dòng ra mảng char có số 0 ở cuối vì readAttribute cần char* sửa được.
        vector<char> buf(line.begin(), line.end());
        buf.push_back(0);
        char* str = buf.data();
        // Tách "ten=gia-tri"; dòng không có dấu '=' thì bỏ qua.
        if (!readAttribute(str, &name, &value, "="))
            continue;
        string key = trim(name);
        string val = trim(value);
        // So tên tham số và lưu giá trị, số thì kiểm tra khoảng hợp lệ.
        if (key == "port")
            port = (unsigned short)parseNumber(key, val, 1, 65535);
        else if (key == "pasv-min")
            pasvMin = (unsigned short)parseNumber(key, val, 1, 65535);
        else if (key == "pasv-max")
            pasvMax = (unsigned short)parseNumber(key, val, 1, 65535);
        else if (key == "root")
            getServerConfig()->setRootDir(val);
        else if (key == "conn-timeout")
        {
            // Lưu ở hai nơi: FTPServer dùng khi đọc lệnh, FTPServerConfig để hiển thị.
            connTimeout = (unsigned short)parseNumber(key, val, 0, 65535);
            getServerConfig()->setConnTimeout(connTimeout);
        }
        else if (key == "max-sessions")
            getServerConfig()->setMaxSessions((unsigned int)parseNumber(key, val, 1, 10000));
        else if (key == "logging")
        {
            // Chỉ chấp nhận đúng "yes" hoặc "no".
            if (val != "yes" && val != "no")
                throw ServerConfigException("ftp.conf: logging phai la yes hoac no");
            logging = (val == "yes");
        }
        else if (key == "logfile")
            logFileName = val;
    }
    // Dải cổng Passive phải hợp lệ: số đầu không được lớn hơn số cuối.
    if (pasvMin > pasvMax)
        throw ServerConfigException("ftp.conf: pasv-min phai nho hon hoac bang pasv-max");
    getServerConfig()->setPasvRange(pasvMin, pasvMax);

    // Bật ghi log: mở tệp ở chế độ ghi nối tiếp (ios::app) để không xóa log cũ.
    if (logging)
    {
        if (logFileName.empty())
            logFileName = FTP_DEFAULT_LOG_FILE;
        logFile.open(logFileName, ios::app);
        if (!logFile.is_open())
            throw ServerConfigException("ftp.conf: khong mo duoc tep log " + logFileName);
    }
}

// Đổi chuỗi val sang số nguyên và kiểm tra trong khoảng [minVal, maxVal].
// strtol dừng ở ký tự đầu tiên không phải chữ số và cho con trỏ end trỏ vào đó;
// nếu *end khác 0 nghĩa là còn ký tự thừa (ví dụ "21a") -> không hợp lệ.
long FTPServer::parseNumber(const string& key, const string& val, long minVal, long maxVal)
{
    char* end = NULL;
    long n = strtol(val.c_str(), &end, 10);
    if (val.empty() || *end != 0 || n < minVal || n > maxVal)
        throw ServerConfigException("ftp.conf: gia tri khong hop le cho '" + key + "': " + val);
    return n;
}

// Được TCPServer::start() gọi trước khi mở cổng lắng nghe.
// Có lỗi thì ném SocketException -> start() trả về false, Server không chạy.
void FTPServer::configServer()
{
    // Nếu lần start trước thất bại ở bước bind() (ví dụ cổng bị chiếm), socket cũ
    // vẫn còn mở và lần start sau không bind lại được. Đóng nó để thư viện tạo
    // socket mới.
    master.close();
    try
    {
        // Xóa tài khoản cũ rồi đọc lại cả hai tệp (để restart cập nhật được).
        conf->removeAllAccount();
        loadServerConfig(FTP_CONF_FILE_NAME);
        conf->loadAccountsFromFile(FTP_ACC_FILE_NAME);
    }
    catch (ServerConfigException& e)
    {
        // Đổi loại lỗi sang SocketException vì TCPServer::start() chỉ bắt loại này.
        throw SocketException(string("Loi cau hinh: ") + e.what());
    }
    // Đổi thư mục gốc sang đường dẫn tuyệt đối (ví dụ D:\demo\ftproot) và tạo nó
    // nếu chưa có. Dùng error_code để hàm không ném ngoại lệ mà trả lỗi qua ec.
    std::error_code ec;
    std::filesystem::path root = std::filesystem::absolute(getServerConfig()->getRootDir(), ec);
    std::filesystem::create_directories(root, ec);
    if (!std::filesystem::is_directory(root, ec))
        throw SocketException("Loi cau hinh: khong tao duoc thu muc goc " + getServerConfig()->getRootDir());
    getServerConfig()->setRootDir(root.string());
}

// Được TCPServer::stop() gọi sau khi đã đóng cổng lắng nghe.
void FTPServer::cleanServer()
{
    {
        std::unique_lock<std::mutex> lock(sessionMutex);
        // Đóng socket của mọi phiên: luồng phiên đang chờ recv() sẽ bị đánh thức
        // với lỗi và tự thoát khỏi vòng lặp.
        for (FTPSession* s : sessions)
            s->close();
        // Chờ tới khi mọi phiên đã tự xóa khỏi danh sách, tối đa 10 giây.
        // wait_for tạm mở khóa sessionMutex trong lúc chờ để các luồng phiên
        // vào xóa được; mỗi lần được đánh thức nó kiểm tra lại sessions.empty().
        sessionCv.wait_for(lock, std::chrono::seconds(10), [this] { return sessions.empty(); });
    }
    // Đóng tệp log (khóa logMutex phòng có phiên đang ghi dở).
    std::lock_guard<std::mutex> lock(logMutex);
    logFile.close();
}

// Bảng lệnh FTP: mỗi tên lệnh ứng với một hàm của FTPSession.
// Thứ tự đăng ký là số thứ tự lệnh mà parseCmd() trả về; doCmd() của thư viện
// dùng số đó để gọi đúng hàm. Lệnh không có trong bảng -> doUnknown (trả 500).
// XPWD, XCWD là tên cũ của PWD, CWD mà ftp.exe của Windows vẫn dùng.
void FTPServer::initCmd()
{
    addCmd(FTP_USER, FUNC_CAST(&FTPSession::doUser));
    addCmd(FTP_PASS, FUNC_CAST(&FTPSession::doPass));
    addCmd(FTP_PWD, FUNC_CAST(&FTPSession::doPwd));
    addCmd(FTP_XPWD, FUNC_CAST(&FTPSession::doPwd));
    addCmd(FTP_CWD, FUNC_CAST(&FTPSession::doCwd));
    addCmd(FTP_XCWD, FUNC_CAST(&FTPSession::doCwd));
    addCmd(FTP_CDUP, FUNC_CAST(&FTPSession::doCdup));
    addCmd(FTP_PASV, FUNC_CAST(&FTPSession::doPasv));
    addCmd(FTP_TYPE, FUNC_CAST(&FTPSession::doType));
    addCmd(FTP_RETR, FUNC_CAST(&FTPSession::doRetr));
    addCmd(FTP_STOR, FUNC_CAST(&FTPSession::doStor));
    addCmd(FTP_RNFR, FUNC_CAST(&FTPSession::doRnfr));
    addCmd(FTP_RNTO, FUNC_CAST(&FTPSession::doRnto));
    addCmd(FTP_QUIT, FUNC_CAST(&FTPSession::doQuit));
    addCmd(FTP_NOOP, FUNC_CAST(&FTPSession::doNoop));
    addCmd(FTP_SYST, FUNC_CAST(&FTPSession::doSyst));
    addCmd(FTP_FEAT, FUNC_CAST(&FTPSession::doFeat));
    addCmd(FTP_OPTS, FUNC_CAST(&FTPSession::doOpts));
    addCmd(FTP_LIST, FUNC_CAST(&FTPSession::doList));
}

// Làm sạch dòng lệnh khi Client là Telnet (người gõ tay):
//  - Bỏ các chuỗi điều khiển Telnet: bắt đầu bằng byte 0xFF (IAC). Nếu byte sau
//    là 251-254 (WILL, WONT, DO, DONT) thì chuỗi dài 3 byte, còn lại dài 2 byte.
//  - Thực hiện phím xóa: Backspace (0x08) hoặc DEL (0x7F) xóa ký tự đứng trước.
// Ví dụ người gõ "NOOPX" rồi Backspace -> buffer nhận "NOOPX\b" -> còn "NOOP".
// Trả về độ dài dòng sau khi làm sạch.
static int cleanLine(char* buffer, int n)
{
    const unsigned char IAC = 0xFF;
    // out = vị trí ghi; ghi đè ngay trên buffer vì kết quả không dài hơn đầu vào.
    int out = 0;
    for (int i = 0; i < n; i++)
    {
        unsigned char c = (unsigned char)buffer[i];
        if (c == IAC)
        {
            // Nhảy qua phần còn lại của chuỗi điều khiển (vòng for tự cộng thêm 1).
            if (i + 1 < n && (unsigned char)buffer[i + 1] >= 251 && (unsigned char)buffer[i + 1] <= 254)
                i += 2;
            else
                i += 1;
            continue;
        }
        if (c == 0x08 || c == 0x7F)
        {
            // Xóa trọn một ký tự UTF-8 (chữ có dấu dài 2-4 byte): lùi qua các byte
            // tiếp nối dạng 10xxxxxx, rồi lùi thêm 1 để xóa byte đầu của ký tự.
            while (out > 0 && ((unsigned char)buffer[out - 1] & 0xC0) == 0x80)
                out--;
            if (out > 0)
                out--;
            continue;
        }
        // Ký tự bình thường: giữ lại.
        buffer[out++] = (char)c;
    }
    // Kết thúc chuỗi bằng số 0 để dùng được như chuỗi C.
    buffer[out] = 0;
    return out;
}

// Đọc một dòng lệnh của Client (kết thúc bằng "\r\n" hoặc "\n").
// Trả về độ dài dòng (đã bỏ \r\n), hoặc READ_CLOSED / READ_TIMEOUT / READ_TOO_LONG.
int FTPServer::readCmd(TcpSocket* slave, char* buffer, int buflen)
{
    try
    {
        // Đọc tới '\n' hoặc đầy buffer, chờ tối đa connTimeout giây (0 = chờ mãi).
        // Chừa 1 byte cuối buffer để ghi số 0 kết thúc chuỗi.
        int n = slave->recvLine(buffer, buflen - 1, connTimeout);
        if (n == -2)
            return READ_TIMEOUT;
        if (n <= 0)
            return READ_CLOSED;
        // Đầy buffer mà chưa gặp '\n' -> dòng quá dài. Đọc bỏ phần còn lại của
        // dòng tới '\n' để lệnh sau không bị lẫn rác, rồi báo READ_TOO_LONG.
        if (buffer[n - 1] != '\n')
        {
            char c = 0;
            while (slave->recv(&c, 1) > 0 && c != '\n')
            {
            }
            return c == '\n' ? READ_TOO_LONG : READ_CLOSED;
        }
        // Bỏ '\n' cuối, rồi bỏ '\r' nếu có (Client chuẩn gửi "\r\n").
        n--;
        if (n > 0 && buffer[n - 1] == '\r')
            n--;
        return cleanLine(buffer, n);
    }
    catch (SocketException&)
    {
        // Lỗi socket (bị ngắt đột ngột, stop đóng socket...) coi như mất kết nối.
        return READ_CLOSED;
    }
}

// Tách dòng lệnh thành hai phần tại dấu cách ĐẦU TIÊN:
//   "STOR bao cao.txt" -> cmd_argv[0] = "STOR", cmd_argv[1] = "bao cao.txt"
// Chỉ tách một lần để tên tệp có dấu cách vẫn giữ nguyên.
// Trả về số thứ tự lệnh trong bảng initCmd(), không có thì SERVER_CMD_UNKNOWN.
unsigned short FTPServer::parseCmd(char* sCmdBuf, int len, char* cmd_argv[], int& cmd_argc)
{
    cmd_argc = 0;
    if (len <= 0)
        return SERVER_CMD_UNKNOWN;
    cmd_argv[cmd_argc++] = sCmdBuf;
    char* sp = strchr(sCmdBuf, ' ');
    if (sp != NULL)
    {
        // Thay dấu cách bằng 0 để cắt chuỗi: phần trước là tên lệnh, phần sau là tham số.
        *sp = 0;
        cmd_argv[cmd_argc++] = sp + 1;
    }
    // Tìm tên lệnh trong bảng, so không phân biệt hoa thường (_stricmp),
    // nên "user", "User", "USER" đều được.
    for (int i = 0; i < numCmd; i++)
    {
        if (_stricmp(cmd_argv[0], cmdNameList[i].c_str()) == 0)
            return i;
    }
    return SERVER_CMD_UNKNOWN;
}

// Hàm chính của một phiên, chạy trong luồng riêng cho mỗi Client.
// slave là socket của kết nối điều khiển với Client đó.
void FTPServer::startNewSession(TcpSocket* slave)
{
    // Lấy địa chỉ "IP:cổng" của Client để in log. Bật TCP_NODELAY để phản hồi
    // ngắn được gửi đi ngay, không bị thuật toán Nagle giữ lại khoảng 200 ms.
    string remote = "?";
    try
    {
        remote = slave->getRemoteAddress() + ":" + to_string(slave->getRemotePort());
        slave->setNoDelay();
    }
    catch (SocketException&)
    {
    }

    FTPSession* session;
    int id;
    {
        // Khóa danh sách phiên trong lúc kiểm tra số lượng và thêm phiên mới.
        std::lock_guard<std::mutex> lock(sessionMutex);
        // Đã đủ số phiên tối đa -> trả 421 rồi đóng kết nối luôn.
        if (sessions.size() >= getServerConfig()->getMaxSessions())
        {
            try
            {
                slave->send("421 Too many connections. Try again later.\r\n");
            }
            catch (SocketException&)
            {
            }
            delete slave;
            return;
        }
        // Tạo phiên mới, cấp số thứ tự và thêm vào danh sách.
        id = nextSessionId++;
        session = new FTPSession(slave, conf, id, remote);
        sessions.insert(session);
    }

    // Nhật ký của phiên được gom vào bộ nhớ (ostringstream), cuối phiên mới ghi
    // một lần vào ftp.log -> các phiên chạy song song không bị xen dòng lẫn nhau.
    ostringstream log;
    if (logging)
    {
        log << "--- Session start ---\n";
        log << "Remote IP: " << remote << "\n";
        log << "Time: " << currentTime() << "\n";
    }
    printTrace(id, remote, "*** Ket noi moi");
    try
    {
        // Gửi lời chào "220 Server san sang".
        session->sendGreeting();
        if (logging)
            logServer(log, session->getResponse());

        char cmdBuffer[FTP_CMD_BUF_LEN];
        char* cmdArgv[SERVER_CMD_ARG_NUM];
        int cmdArgc;
        // Vòng lặp chính: đọc lệnh -> xử lý -> ghi log, tới khi QUIT.
        while (!session->isQuit())
        {
            int len = readCmd(slave, cmdBuffer, FTP_CMD_BUF_LEN);
            // Client đóng kết nối -> kết thúc phiên.
            if (len == READ_CLOSED)
                break;
            // Client im lặng quá lâu -> báo 421 rồi ngắt.
            if (len == READ_TIMEOUT)
            {
                session->beginCommand("");
                session->reply(421, "Login time exceeded. Closing control connection.");
                if (logging)
                    logServer(log, session->getResponse());
                break;
            }
            // Dòng lệnh quá dài -> báo 500 nhưng vẫn giữ phiên để Client gửi lệnh khác.
            if (len == READ_TOO_LONG)
            {
                session->beginCommand("");
                session->reply(500, "Command line too long.");
                if (logging)
                {
                    log << "Client: (dong lenh qua dai)\n";
                    logServer(log, session->getResponse());
                }
                continue;
            }

            // Che mật khẩu: lệnh PASS chỉ hiện "PASS ****" trên console và trong log.
            string shown = cmdBuffer;
            if (_strnicmp(cmdBuffer, "PASS ", 5) == 0)
                shown = "PASS ****";
            printTrace(id, remote, "C: " + shown);
            if (logging)
                log << "Client: " << shown << "\n";

            // Tách lệnh, chuẩn bị phiên cho lệnh mới, rồi gọi hàm xử lý tương ứng.
            // doCmd (thư viện) tra số thứ tự cmdId trong bảng lệnh để gọi doXxx.
            unsigned short cmdId = parseCmd(cmdBuffer, len, cmdArgv, cmdArgc);
            session->beginCommand(cmdArgc > 0 ? cmdArgv[0] : "");
            doCmd(session, (uint8_t)cmdId, cmdArgv, cmdArgc);
            // Ghi các dòng phản hồi mà lệnh vừa gửi cho Client.
            if (logging)
                logServer(log, session->getResponse());
        }
    }
    catch (SocketException& e)
    {
        // Lỗi gửi dữ liệu (Client mất kết nối giữa chừng): in lỗi rồi dọn phiên.
        cerr << e.what() << endl;
    }
    printTrace(id, remote, "*** Ket thuc phien");

    // Ghi cả khối nhật ký của phiên vào ftp.log (có khóa vì nhiều luồng cùng ghi).
    if (logging)
    {
        log << "--- Session end ---\n";
        std::lock_guard<std::mutex> lock(logMutex);
        logFile << log.str() << flush;
    }
    {
        // Xóa phiên khỏi danh sách và đánh thức cleanServer() nếu nó đang chờ.
        std::lock_guard<std::mutex> lock(sessionMutex);
        sessions.erase(session);
        sessionCv.notify_all();
    }
    // Hủy phiên (đóng kênh dữ liệu còn mở, giải phóng bộ nhớ).
    delete session;
}

// Lệnh status: trả về chuỗi mô tả trạng thái hiện tại.
string FTPServer::getStatus()
{
    if (!isRunning())
        return "FTP Server is not running\n";
    // Khóa để đọc số phiên chính xác trong lúc các luồng khác thêm/xóa phiên.
    std::lock_guard<std::mutex> lock(sessionMutex);
    ostringstream os;
    os << "FTP Server is running\n";
    os << "  Port        : " << port << "\n";
    os << "  Passive     : " << getServerConfig()->getPasvMin() << "-" << getServerConfig()->getPasvMax() << "\n";
    os << "  Root        : " << getServerConfig()->getRootDir() << "\n";
    os << "  Sessions    : " << sessions.size() << "/" << getServerConfig()->getMaxSessions() << "\n";
    return os.str();
}
