#include <cstring>
#include <iostream>
#include <mutex>
#include "ftpsession.h"

const int DATA_CONNECT_TIMEOUT = 10;

static std::mutex consoleMutex;

void printTrace(int sessionId, const string& remote, const string& text)
{
    string line = "[#" + to_string(sessionId) + " " + remote + "] " + text + "\n";
    std::lock_guard<std::mutex> lock(consoleMutex);
    cout << line;
}

static string quotePath(const string& path)
{
    return "\"" + path + "\"";
}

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

void FTPSession::sendLine(const string& line)
{
    response += line + "\n";
    slave->send(line + "\r\n");
    printTrace(id, remote, "S: " + line);
}

void FTPSession::reply(int code, const string& text)
{
    sendLine(to_string(code) + " " + text);
}

void FTPSession::sendGreeting()
{
    response.clear();
    reply(220, "Server san sang");
}

void FTPSession::beginCommand(const char* cmdName)
{
    response.clear();
    if (_stricmp(cmdName, FTP_RNFR) != 0 && _stricmp(cmdName, FTP_RNTO) != 0)
        info->renameFrom.clear();
}

void FTPSession::close()
{
    quitSession = true;
    dataChannel.abort();
    int how = SHUTDOWN_BOTH;
    slave->shutdown(how);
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

string FTPSession::getArg(char* cmd_argv[], int cmd_argc)
{
    if (cmd_argc >= 2)
        return cmd_argv[1];
    return "";
}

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

void FTPSession::doPwd(char* cmd_argv[], int cmd_argc)
{
    if (!checkLogin())
        return;
    reply(257, quotePath(info->currentDir) + " is current directory.");
}

void FTPSession::doCwd(char* cmd_argv[], int cmd_argc)
{
    changeDir(getArg(cmd_argv, cmd_argc));
}

void FTPSession::changeDir(const string& arg)
{
    if (!checkLogin())
        return;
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

void FTPSession::doCdup(char* cmd_argv[], int cmd_argc)
{
    changeDir("..");
}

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
    string ip = slave->getLocalAddress();
    for (int i = 0; i < (int)ip.size(); i++)
    {
        if (ip[i] == '.')
            ip[i] = ',';
    }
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
    string path;
    if (!fileSystem.resolvePath(info->currentDir, arg, path) || !fileSystem.isFile(path))
    {
        dataChannel.close();
        reply(550, "File not found");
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
    int result = dataChannel.receiveFile(fileSystem.toRealPath(path));
    dataChannel.close();
    if (result == TRANSFER_OK)
        reply(226, "Successfully transferred " + quotePath(path));
    else if (result == TRANSFER_WRITE_ERROR)
        reply(452, "Insufficient storage space or write error.");
    else
        reply(426, "Connection closed; transfer aborted.");
}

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
    info->renameFrom = path;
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

void FTPSession::doList(char* cmd_argv[], int cmd_argc)
{
    if (!checkLogin())
        return;
    string arg = getArg(cmd_argv, cmd_argc);
    if (!arg.empty() && arg[0] == '-')
        arg = "";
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
