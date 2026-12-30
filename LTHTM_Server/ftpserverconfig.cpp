#include <fstream>
#include <vector>
#include <cstring>
#include <algorithm>
#include <cctype>
#include "ftpserverconfig.h"

string trim(const string& s)
{
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == string::npos)
        return "";
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

string toLower(string s)
{
    transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)tolower(c); });
    return s;
}

string toUpper(string s)
{
    transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)toupper(c); });
    return s;
}

FTPServerConfig::FTPServerConfig()
{
}

FTPServerConfig::~FTPServerConfig()
{
}

void FTPServerConfig::loadServerConfig(const string& confFileName)
{
}

void FTPServerConfig::loadAccountsFromFile(const string& fileName)
{
    ifstream f(fileName, ios::in);
    if (!f.good())
    {
        throw ServerConfigException("can not open FTP account list file\n");
    }
    string line;
    char *name, *value;
    while (getline(f, line))
    {
        if (line.empty() || line[0] == '#')
            continue;
        vector<char> buf(line.begin(), line.end());
        buf.push_back(0);
        char* str = buf.data();
        if (readAttribute( str, &name, &value, "="))
        {
            string user = toLower(trim(name));
            if (user.empty())
                continue;
            Account* acc = new Account(user);
            acc->setPassword(trim(value));
            Account* old = getAccount(user);
            if (old != NULL)
            {
                removeAccount(user);
                delete old;
            }
            addAccount(acc);
        }
    }
    f.close();
}

bool FTPServerConfig::login(const string& username, const string& password)
{
    return authenticate(toLower(username), password);
}
