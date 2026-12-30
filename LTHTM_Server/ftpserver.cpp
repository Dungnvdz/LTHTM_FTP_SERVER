#include <iostream>
#include <cstring>
#include <fstream>
#include <vector>
#include <sstream>
#include <ctime>
#include <filesystem>
#include "ftpserver.h"

const char FTP_CONF_FILE_NAME[] = "ftp.conf";
const char FTP_ACC_FILE_NAME[] = "ftpaccount.conf";
const char FTP_DEFAULT_LOG_FILE[] = "ftp.log";

const int FTP_CMD_BUF_LEN = 1024;

const int READ_CLOSED = -1;
const int READ_TIMEOUT = -2;
const int READ_TOO_LONG = -3;

FTPServer::FTPServer(unsigned short port) : TCPServer(port)
{
    initCmd();
    conf = new FTPServerConfig();
}

FTPServer::~FTPServer()
{
    if (isRunning())
    {
        stop();
        cout << "FTP Server stopped!\n";
    }
    delete conf;
}

// Ghi phan hoi cua Server vao log, moi dong mot tien to "Server: "
// (RETR, STOR, LIST tra hai dong 150 va 226 trong cung mot lenh)
static void logServer(ostringstream& log, const string& response)
{
    size_t pos = 0;
    while (pos < response.size())
    {
        size_t end = response.find('\n', pos);
        if (end == string::npos)
            end = response.size() - 1;
        log << "Server: " << response.substr(pos, end - pos + 1);
        pos = end + 1;
    }
}

static string currentTime()
{
    time_t now = time(NULL);
    tm t;
    localtime_s(&t, &now);
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
    return buf;
}

void FTPServer::loadServerConfig(const string& confFileName)
{
    ifstream f(confFileName);
    if (!f.good())
        throw ServerConfigException("can not open FTP configure file\n");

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
        if (line.empty() || line[0] == '#')
            continue;
        vector<char> buf(line.begin(), line.end());
        buf.push_back(0);
        char* str = buf.data();
        if (!readAttribute(str, &name, &value, "="))
            continue;
        string key = trim(name);
        string val = trim(value);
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
            connTimeout = (unsigned short)parseNumber(key, val, 0, 65535);
            getServerConfig()->setConnTimeout(connTimeout);
        }
        else if (key == "max-sessions")
            getServerConfig()->setMaxSessions((unsigned int)parseNumber(key, val, 1, 10000));
        else if (key == "logging")
        {
            if (val != "yes" && val != "no")
                throw ServerConfigException("ftp.conf: logging phai la yes hoac no");
            logging = (val == "yes");
        }
        else if (key == "logfile")
            logFileName = val;
    }
    if (pasvMin > pasvMax)
        throw ServerConfigException("ftp.conf: pasv-min phai nho hon hoac bang pasv-max");
    getServerConfig()->setPasvRange(pasvMin, pasvMax);

    if (logging)
    {
        if (logFileName.empty())
            logFileName = FTP_DEFAULT_LOG_FILE;
        logFile.open(logFileName, ios::app);
        if (!logFile.is_open())
            throw ServerConfigException("ftp.conf: khong mo duoc tep log " + logFileName);
    }
}

long FTPServer::parseNumber(const string& key, const string& val, long minVal, long maxVal)
{
    char* end = NULL;
    long n = strtol(val.c_str(), &end, 10);
    if (val.empty() || *end != 0 || n < minVal || n > maxVal)
        throw ServerConfigException("ftp.conf: gia tri khong hop le cho '" + key + "': " + val);
    return n;
}

void FTPServer::configServer()
{
    // Neu lan start truoc that bai o bind(), socket cu van mo va khong bind lai duoc.
    // Dong no de setListen() tao socket moi.
    master.close();
    try
    {
        conf->removeAllAccount();
        loadServerConfig(FTP_CONF_FILE_NAME);
        conf->loadAccountsFromFile(FTP_ACC_FILE_NAME);
    }
    catch (ServerConfigException& e)
    {
        throw SocketException(string("Loi cau hinh: ") + e.what());
    }
    std::error_code ec;
    std::filesystem::path root = std::filesystem::absolute(getServerConfig()->getRootDir(), ec);
    std::filesystem::create_directories(root, ec);
    if (!std::filesystem::is_directory(root, ec))
        throw SocketException("Loi cau hinh: khong tao duoc thu muc goc " + getServerConfig()->getRootDir());
    getServerConfig()->setRootDir(root.string());
}

void FTPServer::cleanServer()
{
    {
        std::unique_lock<std::mutex> lock(sessionMutex);
        for (FTPSession* s : sessions)
            s->close();
        sessionCv.wait_for(lock, std::chrono::seconds(10), [this] { return sessions.empty(); });
    }
    std::lock_guard<std::mutex> lock(logMutex);
    logFile.close();
}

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

// Bo chuoi dieu khien telnet (0xFF ...) va thuc hien phim xoa (Backspace 0x08, DEL 0x7F)
// cho Client go tay bang telnet. Tra ve do dai dong sau khi xu ly.
static int cleanLine(char* buffer, int n)
{
    const unsigned char IAC = 0xFF;
    int out = 0;
    for (int i = 0; i < n; i++)
    {
        unsigned char c = (unsigned char)buffer[i];
        if (c == IAC)
        {
            if (i + 1 < n && (unsigned char)buffer[i + 1] >= 251 && (unsigned char)buffer[i + 1] <= 254)
                i += 2;
            else
                i += 1;
            continue;
        }
        if (c == 0x08 || c == 0x7F)
        {
            // xoa ca mot ky tu UTF-8 (cac byte 10xxxxxx va byte dau)
            while (out > 0 && ((unsigned char)buffer[out - 1] & 0xC0) == 0x80)
                out--;
            if (out > 0)
                out--;
            continue;
        }
        buffer[out++] = (char)c;
    }
    buffer[out] = 0;
    return out;
}

int FTPServer::readCmd(TcpSocket* slave, char* buffer, int buflen)
{
    try
    {
        int n = slave->recvLine(buffer, buflen - 1, connTimeout);
        if (n == -2)
            return READ_TIMEOUT;
        if (n <= 0)
            return READ_CLOSED;
        if (buffer[n - 1] != '\n')
        {
            char c = 0;
            while (slave->recv(&c, 1) > 0 && c != '\n')
            {
            }
            return c == '\n' ? READ_TOO_LONG : READ_CLOSED;
        }
        n--;
        if (n > 0 && buffer[n - 1] == '\r')
            n--;
        return cleanLine(buffer, n);
    }
    catch (SocketException&)
    {
        return READ_CLOSED;
    }
}

unsigned short FTPServer::parseCmd(char* sCmdBuf, int len, char* cmd_argv[], int& cmd_argc)
{
    cmd_argc = 0;
    if (len <= 0)
        return SERVER_CMD_UNKNOWN;
    cmd_argv[cmd_argc++] = sCmdBuf;
    char* sp = strchr(sCmdBuf, ' ');
    if (sp != NULL)
    {
        *sp = 0;
        cmd_argv[cmd_argc++] = sp + 1;
    }
    for (int i = 0; i < numCmd; i++)
    {
        if (_stricmp(cmd_argv[0], cmdNameList[i].c_str()) == 0)
            return i;
    }
    return SERVER_CMD_UNKNOWN;
}

void FTPServer::startNewSession(TcpSocket* slave)
{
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
        std::lock_guard<std::mutex> lock(sessionMutex);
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
        id = nextSessionId++;
        session = new FTPSession(slave, conf, id, remote);
        sessions.insert(session);
    }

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
        session->sendGreeting();
        if (logging)
            logServer(log, session->getResponse());

        char cmdBuffer[FTP_CMD_BUF_LEN];
        char* cmdArgv[SERVER_CMD_ARG_NUM];
        int cmdArgc;
        while (!session->isQuit())
        {
            int len = readCmd(slave, cmdBuffer, FTP_CMD_BUF_LEN);
            if (len == READ_CLOSED)
                break;
            if (len == READ_TIMEOUT)
            {
                session->beginCommand("");
                session->reply(421, "Login time exceeded. Closing control connection.");
                if (logging)
                    logServer(log, session->getResponse());
                break;
            }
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

            string shown = cmdBuffer;
            if (_strnicmp(cmdBuffer, "PASS ", 5) == 0)
                shown = "PASS ****";
            printTrace(id, remote, "C: " + shown);
            if (logging)
                log << "Client: " << shown << "\n";

            unsigned short cmdId = parseCmd(cmdBuffer, len, cmdArgv, cmdArgc);
            session->beginCommand(cmdArgc > 0 ? cmdArgv[0] : "");
            doCmd(session, (uint8_t)cmdId, cmdArgv, cmdArgc);
            if (logging)
                logServer(log, session->getResponse());
        }
    }
    catch (SocketException& e)
    {
        cerr << e.what() << endl;
    }
    printTrace(id, remote, "*** Ket thuc phien");

    if (logging)
    {
        log << "--- Session end ---\n";
        std::lock_guard<std::mutex> lock(logMutex);
        logFile << log.str() << flush;
    }
    {
        std::lock_guard<std::mutex> lock(sessionMutex);
        sessions.erase(session);
        sessionCv.notify_all();
    }
    delete session;
}

string FTPServer::getStatus()
{
    if (!isRunning())
        return "FTP Server is not running\n";
    std::lock_guard<std::mutex> lock(sessionMutex);
    ostringstream os;
    os << "FTP Server is running\n";
    os << "  Port        : " << port << "\n";
    os << "  Passive     : " << getServerConfig()->getPasvMin() << "-" << getServerConfig()->getPasvMax() << "\n";
    os << "  Root        : " << getServerConfig()->getRootDir() << "\n";
    os << "  Sessions    : " << sessions.size() << "/" << getServerConfig()->getMaxSessions() << "\n";
    return os.str();
}

