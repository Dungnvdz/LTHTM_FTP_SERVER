#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <iostream>
#include "servercli.h"

ServerCLI::ServerCLI() : CmdLineInterface("server>")
{
    ftp = new FTPServer();
    initConsole();
    initCmd();

    if (ftp->start())
        cout << "FTP Server started" << endl;
    else
        cout << "FTP Server failed to start" << endl;
}

ServerCLI::~ServerCLI()
{
    delete ftp;
}

void ServerCLI::initConsole()
{
    system("color f0");
    SetConsoleTitleW(L"Chuong trinh FTP Server");
    SetConsoleOutputCP(CP_UTF8);
    HANDLE hdlConsole = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_FONT_INFOEX consoleFont;
    consoleFont.cbSize = sizeof(consoleFont);
    if (GetCurrentConsoleFontEx(hdlConsole, FALSE, &consoleFont))
    {
        wcscpy_s(consoleFont.FaceName, L"Consolas");
        consoleFont.dwFontSize = {11, 24};
        SetCurrentConsoleFontEx(hdlConsole, FALSE, &consoleFont);
    }
}

void ServerCLI::initCmd()
{
    addCmd("start", CLI_CAST(&ServerCLI::doStart));
    addCmd("stop", CLI_CAST(&ServerCLI::doStop));
    addCmd("restart", CLI_CAST(&ServerCLI::doRestart));
    addCmd("status", CLI_CAST(&ServerCLI::doStatus));
    addCmd("help", CLI_CAST(&ServerCLI::doHelp));
    addCmd("trace", CLI_CAST(&ServerCLI::doTrace));
}

void ServerCLI::doTrace(char* cmd_argv[], int cmd_argc)
{
    if (cmd_argc >= 2 && _stricmp(cmd_argv[1], "on") == 0)
        ftp->setTrace(true);
    else if (cmd_argc >= 2 && _stricmp(cmd_argv[1], "off") == 0)
        ftp->setTrace(false);
    cout << "Trace: " << (ftp->getTrace() ? "on" : "off") << endl;
}

void ServerCLI::doStart(char* cmd_argv[], int cmd_argc)
{
    if (ftp->isRunning())
        cout << "FTP server is running!" << endl;
    else if (ftp->start())
        cout << "FTP Server started" << endl;
    else
        cout << "FTP Server failed to start" << endl;
}

void ServerCLI::doStop(char* cmd_argv[], int cmd_argc)
{
    ftp->stop();
    cout << "FTP Server stopped" << endl;
}

void ServerCLI::doRestart(char* cmd_argv[], int cmd_argc)
{
    if (ftp->isRunning())
        ftp->stop();
    if (ftp->start())
        cout << "FTP Server restarted" << endl;
    else
        cout << "FTP Server failed to restart" << endl;
}

void ServerCLI::doStatus(char* cmd_argv[], int cmd_argc)
{
    cout << ftp->getStatus();
}

void ServerCLI::doHelp(char* cmd_argv[], int cmd_argc)
{
    cout << "Cac lenh cua chuong trinh:" << endl;
    cout << "- start               Bat FTP server" << endl;
    cout << "- stop                Tat FTP server" << endl;
    cout << "- restart             Khoi dong lai FTP server" << endl;
    cout << "- status              Trang thai FTP server" << endl;
    cout << "- trace on|off        Bat/tat hien thi lenh va ma phan hoi" << endl;
    cout << "- help                Tro giup" << endl;
    cout << "- quit                Thoat" << endl;
}
