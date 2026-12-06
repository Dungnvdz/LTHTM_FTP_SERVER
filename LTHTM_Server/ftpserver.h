#ifndef FTPSERVER_H_
#define FTPSERVER_H_

#include <mutex>
#include <condition_variable>
#include <set>
#include <atomic>
#include <fstream>
#include "tcpserver.h"
#include "ftpsession.h"
#include "ftpserverconfig.h"

class FTPServer : public TCPServer
{
private:
    unsigned short connTimeout = 0;
    std::mutex* logMutex = NULL;
    std::fstream* logFile = NULL;
    std::set<FTPSession*> sessions;
    std::mutex sessionMutex;
    std::condition_variable sessionCv;
    std::atomic<int> nextSessionId{1};
    std::atomic<bool> trace{true};
    std::mutex consoleMutex;
    void printTrace(int sessionId, const string& remote, const string& text, const string& prefix = "");
public:
    FTPServer(unsigned short port = 21);
    ~FTPServer();
    string getStatus();
    void setTrace(bool on) { trace = on; }
    bool getTrace() const { return trace; }

protected:
    void configServer();
    void cleanServer();
    FTPServerConfig* getServerConfig() { return (FTPServerConfig*)conf; }
    void loadServerConfig(const string& confFileName);
    void startNewSession(TcpSocket* slave);
    void initCmd();
private:
    long parseNumber(const string& key, const string& val, long minVal, long maxVal);
    int readCmd(TcpSocket* slave, char* buffer, int buflen);
    unsigned short parseCmd(char* sCmdBuf, int len, char* cmd_argv[], int& cmd_argc);
};

#endif
