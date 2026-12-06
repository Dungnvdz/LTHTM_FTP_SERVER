#include <iostream>
#include "servercli.h"

#pragma comment(lib, "ws2_32.lib")

using namespace std;

int main()
{
    cout << "Hello FTP TCP/IP world!" << endl;
    ServerCLI cli;
    cli.run();
    return 0;
}
