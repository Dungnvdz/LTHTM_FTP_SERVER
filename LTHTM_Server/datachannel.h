// =============================================================================
// datachannel.h - Lớp DataChannel: kênh dữ liệu của FTP (chế độ Passive)
// -----------------------------------------------------------------------------
// FTP dùng hai kết nối TCP:
//   - Kênh điều khiển (cổng 21): gửi lệnh và mã phản hồi, tồn tại suốt phiên.
//   - Kênh dữ liệu: chỉ mở khi cần truyền nội dung (tệp hoặc danh sách thư mục),
//     truyền xong thì đóng. Mỗi lần RETR/STOR/LIST là một kênh dữ liệu mới.
// Ở chế độ Passive: Server mở một cổng lắng nghe (listenSocket), báo cổng cho
// Client qua phản hồi 227, Client kết nối tới -> được dataSocket để truyền.
// =============================================================================
#ifndef DATA_CHANNEL_H_
#define DATA_CHANNEL_H_

#include <mutex>
#include <atomic>
#include <filesystem>
#include "tcpserversocket.h"

// Kết quả truyền dữ liệu. Đặt trùng giá trị với mã phản hồi FTP tương ứng cho dễ nhớ.
const int TRANSFER_OK = 226;           // truyền xong
const int TRANSFER_ABORTED = 426;      // kết nối dữ liệu bị ngắt / bị hủy
const int TRANSFER_FILE_ERROR = 550;   // không mở được tệp để đọc
const int TRANSFER_WRITE_ERROR = 452;  // không ghi được tệp (đầy đĩa, không có quyền)

class DataChannel
{
private:
    // Socket lắng nghe ở cổng Passive (nullptr = chưa gửi PASV hoặc đã đóng).
    TcpServerSocket* listenSocket = nullptr;
    // Socket đã kết nối với Client, dùng để gửi/nhận dữ liệu.
    TcpSocket* dataSocket = nullptr;
    // Khóa bảo vệ hai con trỏ trên: luồng phiên đang truyền, trong khi luồng chính
    // (lệnh stop) có thể gọi abort() cùng lúc.
    std::mutex mtx;
    // Cờ "đã bị hủy". atomic = đọc/ghi an toàn giữa các luồng mà không cần khóa.
    std::atomic<bool> aborted{false};

    // Kích thước mỗi khối đọc/gửi: 64 KB. Khối lớn -> ít lần gọi hàm hệ thống hơn,
    // đo thực tế nhanh gần gấp đôi so với khối 8 KB lúc đầu.
    static const int BLOCK_SIZE = 65536;
public:
    DataChannel() = default;
    ~DataChannel();
    // Cấm sao chép: một kênh dữ liệu giữ socket riêng, sao chép sẽ khiến hai đối
    // tượng cùng xóa một socket.
    DataChannel(const DataChannel&) = delete;
    DataChannel& operator=(const DataChannel&) = delete;

    // Mở cổng lắng nghe đầu tiên còn trống trong [minPort, maxPort]; trả cổng qua port.
    bool openPassive(unsigned short minPort, unsigned short maxPort, unsigned short& port);
    // Đã mở cổng Passive chưa (Client đã gửi PASV chưa).
    bool isPassiveOpen();
    // Chờ Client kết nối vào cổng Passive, tối đa timeoutSec giây,
    // chỉ nhận kết nối đến từ địa chỉ expectedIp.
    bool acceptConnection(int timeoutSec, const std::string& expectedIp);
    // Gửi nội dung tệp trên đĩa cho Client (RETR).
    int sendFile(const std::filesystem::path& path);
    // Nhận dữ liệu từ Client và ghi vào tệp (STOR).
    int receiveFile(const std::filesystem::path& path);
    // Gửi một chuỗi văn bản (danh sách thư mục cho LIST).
    int sendText(const std::string& text);
    // Đóng cả hai socket.
    void close();
    // Hủy việc truyền đang diễn ra (gọi từ luồng khác khi Server stop).
    void abort();
};

#endif
