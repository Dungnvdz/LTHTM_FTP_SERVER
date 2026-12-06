#ifndef DATA_CHANNEL_H_
#define DATA_CHANNEL_H_

#include <mutex>
#include <atomic>
#include <filesystem>
#include "tcpserversocket.h"

const int TRANSFER_OK = 226;
const int TRANSFER_ABORTED = 426;
const int TRANSFER_FILE_ERROR = 550;
const int TRANSFER_WRITE_ERROR = 452;

class DataChannel
{
private:
    TcpServerSocket* listenSocket = nullptr;
    TcpSocket* dataSocket = nullptr;
    std::mutex mtx;
    std::atomic<bool> aborted{false};

    static const int BLOCK_SIZE = 8192;
    int receiveToFile(const std::filesystem::path& path);
public:
    DataChannel() = default;
    ~DataChannel();
    DataChannel(const DataChannel&) = delete;
    DataChannel& operator=(const DataChannel&) = delete;

    bool openPassive(unsigned short minPort, unsigned short maxPort, unsigned short& port);
    bool isPassiveOpen();
    bool acceptConnection(int timeoutSec, const std::string& expectedIp = "");
    int sendFile(const std::filesystem::path& path);
    int receiveFile(const std::filesystem::path& path);
    void close();
    void abort();
};

#endif
