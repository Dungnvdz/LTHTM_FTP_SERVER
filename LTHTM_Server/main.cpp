#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <iostream>
#include "servercli.h"

#pragma comment(lib, "ws2_32.lib")

using namespace std;

int main()
{
    SetConsoleOutputCP(CP_UTF8);
    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode;
    if (GetConsoleMode(hIn, &mode))
        SetConsoleMode(hIn, (mode & ~ENABLE_QUICK_EDIT_MODE) | ENABLE_EXTENDED_FLAGS);
    cout << "Hello FTP TCP/IP world!" << endl;
    ServerCLI cli;
    cli.run();
    return 0;
}
