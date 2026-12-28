#ifndef FTPSERVERCONFIG_H_
#define FTPSERVERCONFIG_H_
#include "serverconfig.h"

class FTPAccount : public Account
{
public:
    FTPAccount();
    FTPAccount(const string& username);
    ~FTPAccount();
};

class FTPServerConfig : public ServerConfig
{
private:
    unsigned short connTimeout = 0;
    unsigned short pasvMin = 50000;
    unsigned short pasvMax = 50100;
    unsigned int maxSessions = 50;
    string rootDir = "ftproot";

public:
    FTPServerConfig();
    ~FTPServerConfig();
    void setConnTimeout(unsigned short timeout) { connTimeout = timeout; }
    unsigned short getConnTimeout() const { return connTimeout; }
    void setPasvRange(unsigned short minPort, unsigned short maxPort) { pasvMin = minPort; pasvMax = maxPort; }
    unsigned short getPasvMin() const { return pasvMin; }
    unsigned short getPasvMax() const { return pasvMax; }
    void setMaxSessions(unsigned int n) { maxSessions = n; }
    unsigned int getMaxSessions() const { return maxSessions; }
    void setRootDir(const string& dir) { rootDir = dir; }
    const string& getRootDir() const { return rootDir; }

    void loadAccountsFromFile(const string& fileName);
    void loadServerConfig(const string& confFileName);
    bool login(const string& username, const string& password);
};

string trim(const string& s);
string toLower(string s);
string toUpper(string s);

#endif
