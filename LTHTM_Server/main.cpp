#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <iostream>
#include "servercli.h"

#pragma comment(lib, "ws2_32.lib")

using namespace std;

int main()
{
    SetConsoleOutputCP(CP_UTF8);
    // Tat QuickEdit: neu bat, chi can bam chuot vao cua so console la Server bi dung lai
    // (moi phien dang in ra man hinh deu bi treo) cho toi khi bam Esc.
    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode;
    if (GetConsoleMode(hIn, &mode))
        SetConsoleMode(hIn, (mode & ~ENABLE_QUICK_EDIT_MODE) | ENABLE_EXTENDED_FLAGS);
    cout << "Hello FTP TCP/IP world!" << endl;
    ServerCLI cli;
    cli.run();
    return 0;
}
