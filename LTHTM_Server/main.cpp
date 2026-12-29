// =============================================================================
// main.cpp - Điểm bắt đầu của chương trình FTP Server
// -----------------------------------------------------------------------------
// Nhiệm vụ: chuẩn bị cửa sổ console rồi tạo giao diện quản trị ServerCLI.
// ServerCLI sẽ tự bật Server và chờ người quản trị gõ lệnh (start, stop,
// restart, status, help, quit).
// =============================================================================

// Bỏ bớt các phần ít dùng của windows.h cho biên dịch nhanh hơn và tránh
// xung đột với winsock2.h (thư viện socket mà dự án dùng).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <iostream>
#include "servercli.h"

// Báo cho trình liên kết (linker) dùng thư viện Winsock của Windows (ws2_32.lib).
// Không có dòng này thì các hàm socket như socket(), bind(), recv()... sẽ báo lỗi
// "unresolved external" khi build.
#pragma comment(lib, "ws2_32.lib")

using namespace std;

int main()
{
    // Cho console in chữ theo bảng mã UTF-8 để hiện đúng tên tệp tiếng Việt
    // (Client gửi tên tệp dạng UTF-8).
    SetConsoleOutputCP(CP_UTF8);

    // Tắt chế độ QuickEdit của console.
    // Khi QuickEdit bật, chỉ cần bấm chuột vào cửa sổ là Windows "đóng băng"
    // việc in ra màn hình -> mọi luồng đang gọi cout bị chặn -> Server như bị treo.
    // Cách làm: lấy chế độ hiện tại (mode), xóa bit ENABLE_QUICK_EDIT_MODE,
    // bật ENABLE_EXTENDED_FLAGS (bắt buộc phải có thì thay đổi mới có tác dụng).
    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode;
    if (GetConsoleMode(hIn, &mode))
        SetConsoleMode(hIn, (mode & ~ENABLE_QUICK_EDIT_MODE) | ENABLE_EXTENDED_FLAGS);

    cout << "Hello FTP TCP/IP world!" << endl;

    // Tạo giao diện quản trị. Hàm tạo của ServerCLI tự gọi start() để bật Server.
    ServerCLI cli;
    // Vòng lặp đọc lệnh quản trị từ bàn phím, chạy tới khi người dùng gõ "quit".
    cli.run();
    return 0;
}
