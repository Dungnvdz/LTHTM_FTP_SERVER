#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <iostream>
#include "servercli.h"

#pragma comment(lib, "ws2_32.lib")

using namespace std;

int main()
{
    SetConsoleOutputCP(CP_UTF8);
    cout << "Hello FTP TCP/IP world!" << endl;
    ServerCLI cli;
    cli.run();
    return 0;
}
