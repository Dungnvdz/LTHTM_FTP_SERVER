#include <fstream>
#include "datachannel.h"

using namespace std;
namespace fs = std::filesystem;

DataChannel::~DataChannel()
{
    close();
}

// Thu lan luot cac cong tu minPort den maxPort, cong nao mo duoc thi dung cong do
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
            // cong dang bi chiem, thu cong tiep theo
        }
    }
    return false;
}

bool DataChannel::isPassiveOpen()
{
    lock_guard<mutex> lock(mtx);
    return listenSocket != nullptr;
}

// Cho Client ket noi vao cong Passive, toi da timeoutSec giay.
// Chi nhan ket noi tu dung IP cua Client tren kenh dieu khien.
bool DataChannel::acceptConnection(int timeoutSec, const string& expectedIp)
{
    if (!isPassiveOpen())
        return false;
    for (int waited = 0; waited < timeoutSec && !aborted; waited++)
    {
        TcpSocket* s = nullptr;
        try
        {
            s = listenSocket->accept(1); // cho toi da 1 giay, khong co ai thi tra ve NULL
        }
        catch (SocketException&)
        {
            return false;
        }
        if (s == nullptr)
            continue;
        if (s->getRemoteAddress() != expectedIp)
        {
            delete s; // ket noi la, bo qua
            continue;
        }
        lock_guard<mutex> lock(mtx);
        dataSocket = s;
        return true;
    }
    return false;
}

// Doc tep theo tung khoi 8 KB va gui qua kenh du lieu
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

// Nhan du lieu tu kenh du lieu va ghi vao tep cho toi khi Client dong ket noi.
// Neu loi giua chung thi xoa tep dang ghi do.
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
                result = TRANSFER_WRITE_ERROR; // loi ghi / day dia
                break;
            }
        }
    }
    catch (SocketException&)
    {
        result = TRANSFER_ABORTED; // Client ngat ket noi dot ngot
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

// Goi tu luong khac khi tat Server: ngat ket noi du lieu dang truyen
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
