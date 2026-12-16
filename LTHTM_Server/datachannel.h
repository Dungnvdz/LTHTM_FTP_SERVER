#ifndef DATA_CHANNEL_H_
#define DATA_CHANNEL_H_

#include <mutex>
#include <atomic>
#include <filesystem>
#include "tcpserversocket.h"

// Ket qua truyen tep (trung voi ma phan hoi FTP)
const int TRANSFER_OK = 226;
const int TRANSFER_ABORTED = 426;
const int TRANSFER_FILE_ERROR = 550;
const int TRANSFER_WRITE_ERROR = 452;

// Kenh du lieu che do Passive:
//   openPassive()      Server mo cong P va lang nghe
//   acceptConnection() cho Client ket noi vao cong P
//   sendFile() / receiveFile()  truyen noi dung tep
//   close()            dong kenh
class DataChannel
{
private:
    TcpServerSocket* listenSocket = nullptr; // socket lang nghe cong P
    TcpSocket* dataSocket = nullptr;         // ket noi du lieu voi Client
    std::mutex mtx;                          // abort() duoc goi tu luong khac (khi tat Server)
    std::atomic<bool> aborted{false};        // true khi Server dang tat

    static const int BLOCK_SIZE = 8192;      // doc/ghi tep theo tung khoi 8 KB
public:
    DataChannel() = default;
    ~DataChannel();
    DataChannel(const DataChannel&) = delete;
    DataChannel& operator=(const DataChannel&) = delete;

    bool openPassive(unsigned short minPort, unsigned short maxPort, unsigned short& port);
    bool isPassiveOpen();
    bool acceptConnection(int timeoutSec, const std::string& expectedIp);
    int sendFile(const std::filesystem::path& path);
    int receiveFile(const std::filesystem::path& path);
    void close();
    void abort();
};

#endif
