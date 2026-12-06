#include <fstream>
#include "datachannel.h"

using namespace std;
namespace fs = std::filesystem;

static atomic<unsigned int> nextPortOffset{0};
static atomic<unsigned int> nextTempId{0};

DataChannel::~DataChannel()
{
    close();
}

bool DataChannel::openPassive(unsigned short minPort, unsigned short maxPort, unsigned short& port)
{
    close();
    aborted = false;
    unsigned int range = (unsigned int)maxPort - minPort + 1;
    unsigned int start = nextPortOffset.fetch_add(1) % range;
    for (unsigned int i = 0; i < range; i++)
    {
        unsigned short p = (unsigned short)(minPort + (start + i) % range);
        try
        {
            TcpServerSocket* s = new TcpServerSocket(p, 1);
            lock_guard<mutex> lock(mtx);
            listenSocket = s;
            port = p;
            nextPortOffset = (p - minPort + 1) % range;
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
            if (s && !expectedIp.empty() && s->getRemoteAddress() != expectedIp)
            {
                delete s;
                s = nullptr;
            }
        }
        catch (SocketException&)
        {
            delete s;
            return false;
        }
        if (s)
        {
            lock_guard<mutex> lock(mtx);
            dataSocket = s;
            return true;
        }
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
        while (in)
        {
            in.read(buffer, BLOCK_SIZE);
            streamsize n = in.gcount();
            if (n > 0)
                dataSocket->send(buffer, (int)n);
        }
    }
    catch (SocketException&)
    {
        return TRANSFER_ABORTED;
    }
    if (in.bad())
        return TRANSFER_FILE_ERROR;
    return aborted ? TRANSFER_ABORTED : TRANSFER_OK;
}

int DataChannel::receiveFile(const fs::path& path)
{
    fs::path tmp = path;
    tmp += L".part" + to_wstring(nextTempId.fetch_add(1));
    int result = receiveToFile(tmp);
    error_code ec;
    if (result == TRANSFER_OK)
    {
        fs::rename(tmp, path, ec);
        if (ec)
            result = TRANSFER_WRITE_ERROR;
    }
    if (result != TRANSFER_OK)
        fs::remove(tmp, ec);
    return result;
}

int DataChannel::receiveToFile(const fs::path& path)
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
            out.write(buffer, n);
            if (!out.good())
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
