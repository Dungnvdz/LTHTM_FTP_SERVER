#ifndef FTPSESSION_H_INCLUDED
#define FTPSESSION_H_INCLUDED
#include <string>
#include <cstdint>
#include "tcpserversocket.h"
#include "session.h"
#include "ftpserverconfig.h"
#include "datachannel.h"
#include "ftpfilesystem.h"

#define STATUS_INIT       0
#define STATUS_USER       1
#define STATUS_LOGGED_IN  2

const char FTP_USER[] = "USER";
const char FTP_PASS[] = "PASS";
const char FTP_PWD[]  = "PWD";
const char FTP_XPWD[] = "XPWD";
const char FTP_CWD[]  = "CWD";
const char FTP_XCWD[] = "XCWD";
const char FTP_CDUP[] = "CDUP";
const char FTP_PASV[] = "PASV";
const char FTP_TYPE[] = "TYPE";
const char FTP_RETR[] = "RETR";
const char FTP_STOR[] = "STOR";
const char FTP_RNFR[] = "RNFR";
const char FTP_RNTO[] = "RNTO";
const char FTP_QUIT[] = "QUIT";
const char FTP_NOOP[] = "NOOP";
const char FTP_SYST[] = "SYST";
const char FTP_FEAT[] = "FEAT";
const char FTP_OPTS[] = "OPTS";
const char FTP_LIST[] = "LIST";

void printTrace(int sessionId, const string& remote, const string& text);

struct FTPSessionInfo
{
    uint8_t status;
    string userName;
    string currentDir;
    string renameFrom;
    char transferType;
};

class FTPSession : public Session
{
    FTPSessionInfo* info;
    string response;
    DataChannel dataChannel;
    FileSystem fileSystem;
    int id;
    string remote;

    void reset();
    void sendLine(const string& line);
    FTPServerConfig* getServerConfig() { return (FTPServerConfig*)conf; }
    bool checkLogin();
    string getArg(char* cmd_argv[], int cmd_argc);
    void changeDir(const string& arg);
public:
    FTPSession(TcpSocket* slave, ServerConfig* conf, int id, const string& remote);
    ~FTPSession();
    const string& getResponse() const { return response; }
    void sendGreeting();
    void reply(int code, const string& text);
    void beginCommand(const char* cmdName);
    void close();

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
    void doUnknown(char* cmd_argv[], int cmd_argc);
};

#endif
