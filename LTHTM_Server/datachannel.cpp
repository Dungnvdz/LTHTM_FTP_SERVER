#include <fstream>
#include "datachannel.h"

using namespace std;
namespace fs = std::filesystem;

DataChannel::~DataChannel()
{
    close();
}

bool DataChannel::openPassive(unsigned short minPort, unsigned short maxPort, unsigned short& port)
{
    close();
    aborted = false;
    for (unsigned int p = minPort; p <= maxPort; p++)
    {
        try
        {
            TcpServerSocket* s = new TcpServerSocket((unsigned short)p, 1);
            lock_guard<mutex> lock(mtx);
            listenSocket = s;
            port = (unsigned short)p;
            return true;
        }
        catch (SocketException&)
        {
        }
    }
    return false;
}

bool DataChannel::isPassiveOpen()
{
    lock_guard<mutex> lock(mtx);
    return listenSocket != nullptr;
}

bool DataChannel::acceptConnection(int timeoutSec, const string& expectedIp)
{
    if (!isPassiveOpen())
        return false;
    for (int waited = 0; waited < timeoutSec && !aborted; waited++)
    {
        TcpSocket* s = nullptr;
        try
        {
            s = listenSocket->accept(1);
        }
        catch (SocketException&)
        {
            return false;
        }
        if (s == nullptr)
            continue;
        if (s->getRemoteAddress() != expectedIp)
        {
            delete s;
            continue;
        }
        lock_guard<mutex> lock(mtx);
        dataSocket = s;
        return true;
    }
    return false;
}

int DataChannel::sendFile(const fs::path& path)
{
    ifstream in(path, ios::binary);
    if (!in.good())
        return TRANSFER_FILE_ERROR;
    char buffer[BLOCK_SIZE];
    try
    {
        while (in.read(buffer, BLOCK_SIZE) || in.gcount() > 0)
            dataSocket->send(buffer, (int)in.gcount());
    }
    catch (SocketException&)
    {
        return TRANSFER_ABORTED;
    }
    if (aborted)
        return TRANSFER_ABORTED;
    return TRANSFER_OK;
}

int DataChannel::receiveFile(const fs::path& path)
{
    ofstream out(path, ios::binary | ios::trunc);
    if (!out.good())
        return TRANSFER_WRITE_ERROR;
    char buffer[BLOCK_SIZE];
    int result = TRANSFER_OK;
    try
    {
        int n;
        while ((n = dataSocket->recv(buffer, BLOCK_SIZE)) > 0)
        {
            if (!out.write(buffer, n))
            {
                result = TRANSFER_WRITE_ERROR;
                break;
            }
        }
    }
    catch (SocketException&)
    {
        result = TRANSFER_ABORTED;
    }
    if (result == TRANSFER_OK && aborted)
        result = TRANSFER_ABORTED;
    out.close();
    if (result == TRANSFER_OK && out.fail())
        result = TRANSFER_WRITE_ERROR;
    if (result != TRANSFER_OK)
    {
        error_code ec;
        fs::remove(path, ec);
    }
    return result;
}

void DataChannel::close()
{
    lock_guard<mutex> lock(mtx);
    delete dataSocket;
    dataSocket = nullptr;
    delete listenSocket;
    listenSocket = nullptr;
}

void DataChannel::abort()
{
    aborted = true;
    lock_guard<mutex> lock(mtx);
    if (dataSocket)
    {
        int how = SHUTDOWN_BOTH;
        dataSocket->shutdown(how);
    }
}

int DataChannel::sendText(const string& text)
{
    try
    {
        if (!text.empty())
            dataSocket->send(text);
    }
    catch (SocketException&)
    {
        return TRANSFER_ABORTED;
    }
    if (aborted)
        return TRANSFER_ABORTED;
    return TRANSFER_OK;
}
