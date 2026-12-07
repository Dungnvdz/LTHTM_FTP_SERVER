#include <iostream>
#include <cstring>
#include <fstream>
#include <sstream>
#include <ctime>
#include <filesystem>
#include "ftpserver.h"

const char FTP_CONF_FILE_NAME[] = "ftp.conf";
const char FTP_ACC_FILE_NAME[] = "ftpaccount.conf";

const char FTP_DELIMITER = ' ';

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
    if (logMutex)
        delete logMutex;
    if (logFile)
    {
        logFile->close();
        delete logFile;
    }
    delete conf;
}

static string forLog(const string& s)
{
    string r;
    for (char c : s)
    {
        if (c != '\r')
            r += c;
    }
    return r;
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
    ifstream f(confFileName, ios::in);
    if (!f.good())
    {
        throw ServerConfigException("can not open FTP configure file\n");
    }
    port = 21;
    connTimeout = 0;
    logging = false;
    unsigned short pasvMin = 50000, pasvMax = 50100;
    getServerConfig()->setRootDir("ftproot");
    getServerConfig()->setConnTimeout(0);
    getServerConfig()->setMaxSessions(50);

    char str[256];
    char *name, *value;
    while (f.getline(str, 256))
    {
        if (str[0] == '#')
            continue;
        if (readAttribute(str, &name, &value, "="))
        {
            string key = trim(name);
            string val = trim(value);
            if (key == "port")
            {
                port = (unsigned short)parseNumber(key, val, 1, 65535);
            }
            else if (key == "pasv-min")
            {
                pasvMin = (unsigned short)parseNumber(key, val, 1, 65535);
            }
            else if (key == "pasv-max")
            {
                pasvMax = (unsigned short)parseNumber(key, val, 1, 65535);
            }
            else if (key == "root")
            {
                getServerConfig()->setRootDir(val);
            }
            else if (key == "conn-timeout")
            {
                connTimeout = (unsigned short)parseNumber(key, val, 0, 65535);
                getServerConfig()->setConnTimeout(connTimeout);
            }
            else if (key == "max-sessions")
            {
                getServerConfig()->setMaxSessions((unsigned int)parseNumber(key, val, 1, 10000));
            }
            else if (key == "logging")
            {
                if (val != "yes" && val != "no")
                    throw ServerConfigException("ftp.conf: logging phai la yes hoac no");
                logging = (val == "yes");
            }
            else if (key == "logfile")
            {
                if (!logMutex)
                    logMutex = new std::mutex();
                std::lock_guard<std::mutex> lock(*logMutex);
                if (logFile)
                {
                    logFile->close();
                    delete logFile;
                }
                logFile = new std::fstream(val, ios::out | ios::app);
                logFileName = val;
            }
        }
    }
    f.close();
    if (pasvMin > pasvMax)
        throw ServerConfigException("ftp.conf: pasv-min phai nho hon hoac bang pasv-max");
    getServerConfig()->setPasvRange(pasvMin, pasvMax);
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
    if (!ec && !std::filesystem::exists(root, ec))
        std::filesystem::create_directories(root, ec);
    if (ec || !std::filesystem::is_directory(root, ec))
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
    if (logMutex)
    {
        std::lock_guard<std::mutex> lock(*logMutex);
        if (logFile)
        {
            logFile->close();
            delete logFile;
            logFile = NULL;
        }
    }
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
}

int FTPServer::readCmd(TcpSocket* slave, char* buffer, int buflen)
{
    try
    {
        buffer[0] = 0;
        int byteRead = slave->recvLine(buffer, buflen - 1, connTimeout);
        if (byteRead == -2)
            return READ_TIMEOUT;
        if (byteRead <= 0)
            return READ_CLOSED;
        if (buffer[byteRead - 1] != '\n')
        {
            char c = 0;
            int n;
            do
            {
                n = slave->recv(&c, 1);
            } while (n > 0 && c != '\n');
            buffer[0] = 0;
            return n > 0 ? READ_TOO_LONG : READ_CLOSED;
        }
        int out = 0;
        for (int i = 0; i < byteRead; i++)
        {
            unsigned char c = (unsigned char)buffer[i];
            if (c == 0xFF && i + 1 < byteRead)
            {
                unsigned char op = (unsigned char)buffer[i + 1];
                if (op == 0xFF)
                {
                    buffer[out++] = (char)0xFF;
                    i++;
                }
                else if (op >= 0xFB && op <= 0xFE)
                    i += 2;
                else if (op == 0xFA)
                {
                    i += 2;
                    while (i + 1 < byteRead && !((unsigned char)buffer[i] == 0xFF && (unsigned char)buffer[i + 1] == 0xF0))
                        i++;
                    i++;
                }
                else
                    i++;
            }
            else if (c == 0x08 || c == 0x7F)
            {
                if (out > 0)
                    out--;
            }
            else if (c >= 0x20 || c == '\t')
                buffer[out++] = (char)c;
        }
        buffer[out] = 0;
        return out;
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
    char* sp = strchr(sCmdBuf, FTP_DELIMITER);
    if (sp != NULL)
    {
        *sp = 0;
        cmd_argv[cmd_argc++] = sp + 1;
    }
    for (int i = 0; i < this->numCmd; i++)
    {
        if (_stricmp(cmd_argv[0], cmdNameList[i].c_str()) == 0)
            return i;
    }
    return SERVER_CMD_UNKNOWN;
}

void FTPServer::startNewSession(TcpSocket* slave)
{
    FTPSession* session;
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
        session = new FTPSession(slave, conf);
        sessions.insert(session);
    }

    char cmdBuffer[FTP_CMD_BUF_LEN];
    int cmdLen;
    char* cmdArgv[SERVER_CMD_ARG_NUM];
    int cmdArgc;
    unsigned short cmdId;
    ostringstream log;
    int sessionId = nextSessionId++;
    string remote = "?";
    try
    {
        remote = slave->getRemoteAddress() + ":" + to_string(slave->getRemotePort());
    }
    catch (SocketException&)
    {
    }
    printTrace(sessionId, remote, "*** Ket noi moi");
    session->onReply = [this, sessionId, &remote](const string& line) { printTrace(sessionId, remote, line, "S: "); };
    try
    {
        if (logging)
        {
            log << "--- Session start ---\n";
            log << "Remote IP: " << slave->getRemoteAddress() << endl;
            log << "Time: " << currentTime() << endl;
        }
        session->sendGreeting();
        if (logging)
            log << "Server: " << forLog(session->getResponse());
        while (!session->isQuit())
        {
            cmdLen = readCmd(slave, cmdBuffer, FTP_CMD_BUF_LEN);
            if (cmdLen == READ_CLOSED)
                break;
            if (cmdLen == READ_TIMEOUT)
            {
                session->beginCommand("");
                session->reply(421, "Login time exceeded. Closing control connection.");
                if (logging)
                    log << "Server: " << forLog(session->getResponse());
                break;
            }
            if (cmdLen == READ_TOO_LONG)
            {
                session->beginCommand("");
                session->reply(500, "Command line too long.");
                if (logging)
                    log << "Client: (dong lenh qua dai)\nServer: " << forLog(session->getResponse());
                continue;
            }
            string cmdText = (_strnicmp(cmdBuffer, "PASS ", 5) == 0) ? string("PASS ****") : string(cmdBuffer);
            printTrace(sessionId, remote, cmdText, "C: ");
            if (logging)
            {
                log << "Client: " << cmdText << endl;
            }
            cmdId = parseCmd(cmdBuffer, cmdLen, cmdArgv, cmdArgc);
            session->beginCommand(cmdArgc > 0 ? cmdArgv[0] : "");
            if (cmdArgc == 0)
                session->doUnknown(cmdArgv, cmdArgc);
            else
                doCmd(session, (uint8_t)cmdId, cmdArgv, cmdArgc);
            if (logging)
            {
                log << "Server: " << forLog(session->getResponse());
            }
        }
    }
    catch (SocketException& e)
    {
        cerr << e.what() << endl;
    }
    printTrace(sessionId, remote, "*** Ket thuc phien");
    if (logging)
    {
        log << "--- Session end ---\n";
        if (logMutex)
        {
            logMutex->lock();
            if (logFile)
                (*logFile) << log.str() << flush;
            logMutex->unlock();
        }
    }
    {
        std::lock_guard<std::mutex> lock(sessionMutex);
        sessions.erase(session);
        sessionCv.notify_all();
    }
    delete session;
}

void FTPServer::printTrace(int sessionId, const string& remote, const string& text, const string& prefix)
{
    std::lock_guard<std::mutex> lock(consoleMutex);
    size_t start = 0;
    while (start < text.size())
    {
        size_t end = text.find('\n', start);
        string line = text.substr(start, end == string::npos ? string::npos : end - start);
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (!line.empty())
            cout << "[#" << sessionId << " " << remote << "] " << prefix << line << "\n";
        if (end == string::npos)
            break;
        start = end + 1;
    }
    cout << flush;
}

string FTPServer::getStatus()
{
    ostringstream os;
    if (!isRunning())
    {
        os << "FTP Server is not running\n";
        return os.str();
    }
    std::lock_guard<std::mutex> lock(sessionMutex);
    os << "FTP Server is running\n";
    os << "  Port        : " << port << "\n";
    os << "  Passive     : " << getServerConfig()->getPasvMin() << "-" << getServerConfig()->getPasvMax() << "\n";
    os << "  Root        : " << getServerConfig()->getRootDir() << "\n";
    os << "  Sessions    : " << sessions.size() << "/" << getServerConfig()->getMaxSessions() << "\n";
    return os.str();
}
