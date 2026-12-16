#include <cstring>
#include <iostream>
#include <mutex>
#include "ftpsession.h"

const int DATA_CONNECT_TIMEOUT = 10; // so giay cho Client mo kenh du lieu

// Nhieu phien cung in ra man hinh nen can khoa de cac dong khong bi tron vao nhau
static std::mutex consoleMutex;

void printTrace(int sessionId, const string& remote, const string& text)
{
    std::lock_guard<std::mutex> lock(consoleMutex);
    cout << "[#" << sessionId << " " << remote << "] " << text << endl;
}

// Dat duong dan trong dau nhay kep: /docs -> "/docs"
static string quotePath(const string& path)
{
    return "\"" + path + "\"";
}

FTPSession::FTPSession(TcpSocket* slave, ServerConfig* conf, int id, const string& remote)
    : Session(slave, conf), fileSystem(((FTPServerConfig*)conf)->getRootDir())
{
    this->info = new FTPSessionInfo();
    this->id = id;
    this->remote = remote;
    reset();
}

FTPSession::~FTPSession()
{
    dataChannel.close();
    delete info;
}

void FTPSession::reset()
{
    info->status = STATUS_INIT;
    info->userName.clear();
    info->currentDir = "/";
    info->renameFrom.clear();
    info->transferType = 'A';
}

// Gui mot dong toi Client, dong thoi luu lai (ghi log) va in ra man hinh
void FTPSession::sendLine(const string& line)
{
    response += line + "\n";
    slave->send(line + "\r\n");
    printTrace(id, remote, "S: " + line);
}

// Gui phan hoi dang "<ma> <noi dung>"
void FTPSession::reply(int code, const string& text)
{
    sendLine(to_string(code) + " " + text);
}

void FTPSession::sendGreeting()
{
    response.clear();
    reply(220, "Server san sang");
}

// Goi truoc moi lenh: xoa phan hoi cu. Neu lenh nay khong phai RNFR/RNTO
// thi huy yeu cau doi ten dang cho (RNTO phai di ngay sau RNFR).
void FTPSession::beginCommand(const char* cmdName)
{
    response.clear();
    if (_stricmp(cmdName, FTP_RNFR) != 0 && _stricmp(cmdName, FTP_RNTO) != 0)
        info->renameFrom.clear();
}

// Goi tu luong khac khi tat Server: ngat kenh du lieu va kenh dieu khien
void FTPSession::close()
{
    quitSession = true;
    dataChannel.abort();
    int how = SHUTDOWN_BOTH;
    slave->shutdown(how);
    // Tren Windows, shutdown() khong danh thuc duoc luong dang cho recv(),
    // phai dong han socket thi luong cua phien moi thoat ra ngay.
    slave->close();
}

bool FTPSession::checkLogin()
{
    if (info->status != STATUS_LOGGED_IN)
    {
        reply(530, "Please log in with USER and PASS first.");
        return false;
    }
    return true;
}

// Lay tham so cua lenh ("" neu khong co)
string FTPSession::getArg(char* cmd_argv[], int cmd_argc)
{
    if (cmd_argc >= 2)
        return cmd_argv[1];
    return "";
}

// ---------------- Dang nhap ----------------

void FTPSession::doUser(char* cmd_argv[], int cmd_argc)
{
    string user = getArg(cmd_argv, cmd_argc);
    if (user.empty())
    {
        reply(501, "Syntax error in parameters or arguments.");
        return;
    }
    reset();
    info->userName = user;
    info->status = STATUS_USER;
    reply(331, "Password required for " + user);
}

void FTPSession::doPass(char* cmd_argv[], int cmd_argc)
{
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
    if (getServerConfig()->login(info->userName, pass))
    {
        info->status = STATUS_LOGGED_IN;
        info->currentDir = "/";
        reply(230, "Logged on");
    }
    else
    {
        info->status = STATUS_INIT;
        reply(530, "Login or password incorrect!");
    }
}

// ---------------- Thu muc ----------------

void FTPSession::doPwd(char* cmd_argv[], int cmd_argc)
{
    if (!checkLogin())
        return;
    reply(257, quotePath(info->currentDir) + " is current directory.");
}

void FTPSession::doCwd(char* cmd_argv[], int cmd_argc)
{
    if (!checkLogin())
        return;
    string arg = getArg(cmd_argv, cmd_argc);
    if (arg.empty())
    {
        reply(501, "Syntax error in parameters or arguments.");
        return;
    }
    string path;
    if (!fileSystem.resolvePath(info->currentDir, arg, path))
    {
        reply(550, "CWD failed. " + quotePath(arg) + ": directory not found.");
        return;
    }
    if (!fileSystem.isDirectory(path))
    {
        reply(550, "CWD failed. " + quotePath(path) + ": directory not found.");
        return;
    }
    info->currentDir = path;
    reply(250, "CWD successful. " + quotePath(path) + " is current directory.");
}

// CDUP = CWD ..
void FTPSession::doCdup(char* cmd_argv[], int cmd_argc)
{
    char up[] = "..";
    char* argv[] = {cmd_argv[0], up};
    doCwd(argv, 2);
}

// ---------------- Kenh du lieu ----------------

void FTPSession::doPasv(char* cmd_argv[], int cmd_argc)
{
    if (!checkLogin())
        return;
    unsigned short port;
    if (!dataChannel.openPassive(getServerConfig()->getPasvMin(), getServerConfig()->getPasvMax(), port))
    {
        reply(425, "Can't open data connection.");
        return;
    }
    // IP gui cho Client la IP cua Server tren kenh dieu khien, vd 127.0.0.1 -> 127,0,0,1
    string ip = slave->getLocalAddress();
    for (char& c : ip)
    {
        if (c == '.')
            c = ',';
    }
    // Cong P gui duoi dang 2 so: p1 = P / 256, p2 = P % 256
    reply(227, "Entering Passive Mode (" + ip + "," + to_string(port / 256) + "," + to_string(port % 256) + ")");
}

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
    if (t != "A" && t != "I")
    {
        reply(504, "Command not implemented for that parameter.");
        return;
    }
    info->transferType = t[0];
    reply(200, "Type set to " + t);
}

// ---------------- Tai tep ----------------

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
    // 1. Kiem tra tep
    string path;
    if (!fileSystem.resolvePath(info->currentDir, arg, path) || !fileSystem.isFile(path))
    {
        dataChannel.close();
        reply(550, "File not found");
        return;
    }
    // 2. Cho Client ket noi vao cong Passive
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
    // 3. Gui tep roi dong kenh du lieu
    reply(150, "Opening data channel for file download from server of " + quotePath(path));
    int result = dataChannel.sendFile(fileSystem.toRealPath(path));
    dataChannel.close();
    if (result == TRANSFER_OK)
        reply(226, "Successfully transferred " + quotePath(path));
    else if (result == TRANSFER_FILE_ERROR)
        reply(550, "Can't read file " + quotePath(path));
    else
        reply(426, "Connection closed; transfer aborted.");
}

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
    // 1. Kiem tra duong dan dich: khong duoc la thu muc, thu muc chua phai ton tai
    string path;
    if (!fileSystem.resolvePath(info->currentDir, arg, path) || path == "/" || fileSystem.isDirectory(path))
    {
        dataChannel.close();
        reply(550, "Permission denied");
        return;
    }
    string parent = path.substr(0, path.find_last_of('/'));
    if (parent.empty())
        parent = "/";
    if (!fileSystem.isDirectory(parent))
    {
        dataChannel.close();
        reply(550, "Directory not found");
        return;
    }
    // 2. Cho Client ket noi vao cong Passive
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
    // 3. Nhan tep roi dong kenh du lieu
    reply(150, "Opening data channel for file upload to server of " + quotePath(path));
    int result = dataChannel.receiveFile(fileSystem.toRealPath(path));
    dataChannel.close();
    if (result == TRANSFER_OK)
        reply(226, "Successfully transferred " + quotePath(path));
    else if (result == TRANSFER_WRITE_ERROR)
        reply(452, "Insufficient storage space or write error.");
    else
        reply(426, "Connection closed; transfer aborted.");
}

// ---------------- Doi ten ----------------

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
    string path;
    if (!fileSystem.resolvePath(info->currentDir, arg, path) || path == "/" || !fileSystem.exists(path))
    {
        reply(550, "file/directory not found");
        return;
    }
    info->renameFrom = path; // nho lai, doi lenh RNTO
    reply(350, "File exists, ready for destination name.");
}

void FTPSession::doRnto(char* cmd_argv[], int cmd_argc)
{
    if (!checkLogin())
        return;
    if (info->renameFrom.empty())
    {
        reply(503, "Bad sequence of commands!");
        return;
    }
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
    if (!fileSystem.rename(from, to))
    {
        reply(550, "Rename failed: file exists or permission denied.");
        return;
    }
    reply(250, "file renamed successfully");
}

// ---------------- Lenh khac ----------------

void FTPSession::doQuit(char* cmd_argv[], int cmd_argc)
{
    reply(221, "Goodbye");
    quitSession = true;
}

void FTPSession::doNoop(char* cmd_argv[], int cmd_argc)
{
    reply(200, "OK");
}

void FTPSession::doSyst(char* cmd_argv[], int cmd_argc)
{
    reply(215, "UNIX emulated by Nhom 5 FTP Server");
}

// Phan hoi nhieu dong: dong dau "211-", dong cuoi "211 "
void FTPSession::doFeat(char* cmd_argv[], int cmd_argc)
{
    sendLine("211-Features:");
    sendLine(" UTF8");
    sendLine("211 End");
}

void FTPSession::doOpts(char* cmd_argv[], int cmd_argc)
{
    if (toUpper(trim(getArg(cmd_argv, cmd_argc))) == "UTF8 ON")
        reply(200, "UTF8 mode enabled");
    else
        reply(501, "Option not understood");
}

void FTPSession::doUnknown(char* cmd_argv[], int cmd_argc)
{
    reply(500, "Syntax error, command unrecognized.");
}
