#ifndef FTPSERVER_H_
#define FTPSERVER_H_

#include <mutex>
#include <condition_variable>
#include <set>
#include <fstream>
#include "tcpserver.h"
#include "ftpsession.h"
#include "ftpserverconfig.h"

class FTPServer : public TCPServer
{
private:
    unsigned short connTimeout = 0;   // so giay cho lenh cua Client (0 = cho mai)
    std::ofstream logFile;            // tep log (ftp.log)
    std::mutex logMutex;              // khoa khi ghi log (nhieu phien cung ghi)
    std::set<FTPSession*> sessions;   // cac phien dang chay
    std::mutex sessionMutex;          // khoa khi them/xoa/doc danh sach phien
    std::condition_variable sessionCv;// bao hieu khi co phien ket thuc (dung khi tat Server)
    int nextSessionId = 1;            // so thu tu cua phien tiep theo
public:
    FTPServer(unsigned short port = 21);
    ~FTPServer();
    string getStatus();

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
