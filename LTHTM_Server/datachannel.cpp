// =============================================================================
// datachannel.cpp - Mở cổng Passive, nhận kết nối dữ liệu, gửi và nhận tệp
// =============================================================================
#include <fstream>
#include "datachannel.h"

using namespace std;
// Viết tắt cho gọn: fs::path thay cho std::filesystem::path.
namespace fs = std::filesystem;

DataChannel::~DataChannel()
{
    close();
}

// Thử lần lượt từng cổng từ minPort tới maxPort, cổng nào mở được thì dùng.
// Cổng đang bị phiên khác hoặc chương trình khác dùng sẽ ném lỗi -> thử cổng sau.
bool DataChannel::openPassive(unsigned short minPort, unsigned short maxPort, unsigned short& port)
{
    // Client gửi PASV nhiều lần liên tiếp -> đóng cổng cũ trước khi mở cổng mới.
    close();
    aborted = false;
    // Dùng unsigned int cho biến đếm: nếu maxPort = 65535 mà dùng unsigned short
    // thì p++ quay về 0 và vòng lặp chạy mãi.
    for (unsigned int p = minPort; p <= maxPort; p++)
    {
        try
        {
            // Tham số 1 = hàng đợi chỉ cần chứa 1 kết nối (chỉ một Client sẽ kết nối vào).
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
    // Hết dải cổng mà không mở được cổng nào.
    return false;
}

bool DataChannel::isPassiveOpen()
{
    lock_guard<mutex> lock(mtx);
    return listenSocket != nullptr;
}

// Chờ Client kết nối vào cổng Passive.
// Chờ từng giây một (accept với timeout 1 giây) thay vì chờ một lần dài, để mỗi
// giây kiểm tra cờ aborted: Server stop thì thoát ngay, không phải chờ hết 10 giây.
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
        // Hết 1 giây mà chưa có ai kết nối -> chờ tiếp.
        if (s == nullptr)
            continue;
        // Bảo mật: chỉ nhận kết nối từ đúng IP của Client đã gửi PASV. Máy khác dò
        // được cổng và kết nối chen vào (để lấy trộm tệp) sẽ bị đóng ngay, rồi
        // tiếp tục chờ Client thật.
        if (s->getRemoteAddress() != expectedIp)
        {
            delete s;
            continue;
        }
        lock_guard<mutex> lock(mtx);
        dataSocket = s;
        return true;
    }
    // Hết thời gian chờ hoặc bị hủy.
    return false;
}

// Gửi tệp cho Client: đọc từng khối 64 KB từ đĩa rồi gửi qua socket.
int DataChannel::sendFile(const fs::path& path)
{
    // ios::binary: đọc nguyên từng byte, không đổi "\r\n" -> ảnh, video không bị hỏng.
    ifstream in(path, ios::binary);
    if (!in.good())
        return TRANSFER_FILE_ERROR;
    char buffer[BLOCK_SIZE];
    try
    {
        // in.read đọc tối đa BLOCK_SIZE byte; gcount() = số byte thật sự đọc được.
        // Khối cuối thường ngắn hơn 64 KB: read trả false nhưng gcount() > 0,
        // nên điều kiện "|| in.gcount() > 0" giúp không bỏ sót khối cuối.
        while (in.read(buffer, BLOCK_SIZE) || in.gcount() > 0)
            dataSocket->send(buffer, (int)in.gcount());
    }
    catch (SocketException&)
    {
        // Client ngắt kênh dữ liệu giữa chừng -> gửi lỗi.
        return TRANSFER_ABORTED;
    }
    // Gửi hết nhưng trong lúc đó Server bị stop -> coi như bị hủy.
    if (aborted)
        return TRANSFER_ABORTED;
    return TRANSFER_OK;
}

// Nhận tệp từ Client: đọc từ socket tới khi Client đóng kết nối, ghi dần ra đĩa.
// FTP không gửi trước kích thước tệp; Client đóng kênh dữ liệu nghĩa là đã gửi hết.
int DataChannel::receiveFile(const fs::path& path)
{
    // ios::trunc: nếu tệp đã có thì xóa nội dung cũ (ghi đè).
    ofstream out(path, ios::binary | ios::trunc);
    if (!out.good())
        return TRANSFER_WRITE_ERROR;
    char buffer[BLOCK_SIZE];
    int result = TRANSFER_OK;
    try
    {
        int n;
        // recv trả về số byte nhận được; 0 = Client đã đóng kết nối (hết tệp).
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
        // Kết nối bị ngắt đột ngột (mất mạng, Client bị tắt) -> lỗi nhận.
        result = TRANSFER_ABORTED;
    }
    if (result == TRANSFER_OK && aborted)
        result = TRANSFER_ABORTED;
    // Đóng tệp để đẩy hết dữ liệu còn trong bộ đệm xuống đĩa; lỗi lúc này (ví dụ
    // đĩa đầy) cũng được tính là lỗi ghi.
    out.close();
    if (result == TRANSFER_OK && out.fail())
        result = TRANSFER_WRITE_ERROR;
    // Có lỗi thì xóa tệp đang ghi dở, không để lại tệp hỏng trên Server.
    if (result != TRANSFER_OK)
    {
        error_code ec;
        fs::remove(path, ec);
    }
    return result;
}

// Đóng kênh dữ liệu. delete một con trỏ nullptr là an toàn nên không cần kiểm tra.
// Gán lại nullptr để lần sau isPassiveOpen() trả false và không bị xóa hai lần.
void DataChannel::close()
{
    lock_guard<mutex> lock(mtx);
    delete dataSocket;
    dataSocket = nullptr;
    delete listenSocket;
    listenSocket = nullptr;
}

// Hủy việc truyền từ luồng khác (Server stop).
// Bật cờ aborted (acceptConnection sẽ dừng chờ), và shutdown socket dữ liệu để
// lệnh send/recv đang chạy trong luồng phiên trả lỗi ngay lập tức.
// Chỉ shutdown chứ không delete vì luồng phiên vẫn đang dùng socket; luồng phiên
// sẽ tự close() sau khi thoát vòng truyền.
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

// Gửi danh sách thư mục (chuỗi văn bản) cho lệnh LIST.
// Thư mục rỗng thì không gửi gì, Client nhận được danh sách rỗng.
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
