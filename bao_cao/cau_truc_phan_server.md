# Cấu trúc phần FTP Server để thêm vào báo cáo Nhóm 5

Dựa trên:
- Báo cáo Client hiện có (`Báo cáo đồ án FTP theo mẫu.docx`): đã có sẵn các mục Server nhưng còn để `[Điền: ...]`.
- Rubric: báo cáo phải có (I) kiến trúc, cấu trúc mã nguồn, cơ chế theo kịch bản; (II) kiểm thử: môi trường, ma trận ca thử, phân tích lỗi; (III) phụ lục làm việc nhóm.
- Rubric ưu tiên **sơ đồ + bảng + lời giải thích**, không chép dài mã nguồn.

Quy ước:
- **[CÓ]** = mục đã có trong báo cáo, chỉ cần điền.
- **[MỚI]** = mục cần thêm.
- Số hình/bảng nối tiếp số đang có trong báo cáo (Client dùng đến Hình 4.1, Bảng 5.11, Bảng A.4).
- Mã chức năng Server đặt là **S1–S9** cho giống C1–C7 của Client.

---

## Phần đầu báo cáo

| Vị trí | Việc cần làm |
|---|---|
| Đóng góp cá nhân (trang đầu) | Thay dòng "[Điền: họ tên thành viên làm FTP Server]" bằng 2 dòng: Dũng (phần 1, 2, 4 Server), Đạt (phần 3, 5 Server) |
| MỞ ĐẦU, đoạn cuối | Điền: mã nguồn Server tại `github.com/Dungnvdz/LTHTM_FTP_SERVER`, nhánh `main`, phiên bản `<commit nộp>` |
| Danh mục thuật ngữ | Thêm: CLI, UTF-8, mutex, thread (nếu chưa có) |

---

## CHƯƠNG 1 – 1.2 FTP Server  [CÓ, bổ sung]

- **Bảng 1.2** (đã có, 5 dòng): đổi sang dạng có mã S1–S9:

| Mã | Chức năng | Lệnh FTP / lệnh quản trị |
|---|---|---|
| S1 | Đăng nhập | USER, PASS |
| S2 | Xem / chuyển thư mục | PWD, CWD, CDUP |
| S3 | Chế độ Passive | PASV, TYPE |
| S4 | Tải về / tải lên | RETR, STOR |
| S5 | Đổi tên | RNFR, RNTO |
| S6 | Liệt kê thư mục | LIST |
| S7 | Kết thúc phiên | QUIT |
| S8 | Quản trị dịch vụ | start, stop, restart, status, help (reload nếu đã làm) |
| S9 | Cấu hình, nhiều Client, ghi log | ftp.conf, ftpaccount.conf, ftp.log |

- 1 đoạn: chức năng làm thêm ngoài đề bài (LIST, PWD/XPWD, NOOP, SYST, FEAT, OPTS UTF8, tên tiếng Việt, giới hạn số phiên, ghi log).

---

## CHƯƠNG 3 – 3.2 Thiết kế FTP Server  (rubric I.1 và I.3)

### 3.2.1. Kiến trúc và tệp cấu hình  [CÓ, điền]
- **Hình 3.9. Kiến trúc tổng thể của Server**
  `ServerCLI` → `FTPServer` → luồng nhận kết nối (`TCPServer::run`) → mỗi Client một luồng `FTPSession` → `DataChannel` (kênh dữ liệu) và `FileSystem` (→ thư mục `ftproot`). Bên cạnh: đọc `ftp.conf`, `ftpaccount.conf`, ghi `ftp.log`.
- **Bảng 3.4. Các tham số trong ftp.conf**: tham số | ý nghĩa | mặc định | ràng buộc
  (port, pasv-min, pasv-max, root, conn-timeout, max-sessions, logging, logfile).
- **Bảng 3.5. Lệnh quản trị Server**: start, stop, restart, status, help → hàm xử lý → kết quả in ra.
- **Hình 3.10. Vòng đời Server**: start → `configServer` (đọc cấu hình, tạo ftproot) → listen → `run`; stop → đóng socket chính → `cleanServer` (đóng mọi phiên, chờ tối đa 10 giây, đóng log).
- 1 đoạn về `ftpaccount.conf`: định dạng `user=password`, tên không phân biệt hoa thường.

### 3.2.2. Trạng thái phiên và kịch bản xử lý lệnh  [CÓ, bổ sung]
- **Hình 3.11. Sơ đồ trạng thái phiên phía Server**: `STATUS_INIT` → (USER) → `STATUS_USER` → (PASS đúng) → `STATUS_LOGGED_IN`; PASS sai → về INIT; nhánh "chờ RNTO" khi `renameFrom` khác rỗng.
- **Bảng 3.3** (đã có, 10 dòng): thêm các dòng PWD, CDUP, TYPE, LIST.
- **Hình 3.12. Sơ đồ tuần tự S3–S4: PASV + RETR/STOR phía Server**:
  PASV → `openPassive` (thử lần lượt cổng pasv-min..pasv-max) → 227 → RETR/STOR → `acceptConnection` (chờ 10 giây, chỉ nhận đúng IP của Client) → 150 → `sendFile`/`receiveFile` → 226 / 426 / 452.
- **Hình 3.13. Sơ đồ tuần tự S5: RNFR/RNTO** (lệnh chen giữa làm xóa `renameFrom` → RNTO trả 503).
- 1 đoạn giải thích công thức 227: IP lấy từ `getLocalAddress()`, cổng = port/256, port%256 (nối với công thức 2.1).

### 3.2.3. Phục vụ nhiều Client đồng thời  [CÓ, điền]
- Mô hình: mỗi Client một luồng (thread detach), phiên quá `max-sessions` → trả 421 rồi đóng.
- **Bảng 3.6. Dữ liệu dùng chung và cách bảo vệ**:

| Dữ liệu dùng chung | Ai dùng | Cách bảo vệ |
|---|---|---|
| `sessions` (danh sách phiên) | luồng phiên, luồng giao diện (status, stop) | `sessionMutex` + `condition_variable` |
| `logFile` | mọi phiên | gom log mỗi phiên vào bộ nhớ, ghi 1 lần cuối phiên dưới `logMutex` |
| `nextSessionId` | luồng nhận kết nối | `sessionMutex` |
| Danh sách tài khoản | mọi phiên (chỉ đọc) | (+ `accMutex` nếu đã làm reload) |
| `DataChannel` | 1 phiên + stop | `mtx` riêng, cờ `aborted` |

### 3.2.4. Ánh xạ đường dẫn và bảo vệ thư mục gốc  [MỚI]
- Đường dẫn ảo `/a/b` ↔ đường dẫn thật `ftproot\a\b` (`toRealPath`, hỗ trợ UTF-8).
- **Bảng 3.7. Ví dụ chuẩn hóa đường dẫn** (thư mục hiện tại, tham số → kết quả):
  `/docs` + `../x` → `/x`; `/` + `../..` → từ chối; `C:\Windows` → từ chối; `NUL` → từ chối; `báo cáo.txt` → `/báo cáo.txt`.

### 3.2.5. Xử lý lỗi và giải phóng tài nguyên phía Server  [MỚI]
- **Bảng 3.8. Xử lý lỗi theo tình huống** (tình huống | mã trả | tài nguyên được giải phóng):
  Client ngắt đột ngột; hết `conn-timeout` (421); dòng lệnh > 1024 byte (500); PASV xong không kết nối trong 10 giây (425); lỗi ghi đĩa (452); kênh dữ liệu đứt giữa chừng (426); `stop` khi đang truyền (`abort`).

---

## CHƯƠNG 4 – 4.2 FTP Server  (rubric I.2)

### 4.2.1. Tổ chức mã nguồn và các lớp  [CÓ, điền]
- **Hình 4.2. Sơ đồ lớp của Server** (giống Hình 4.1: nền xám = thư viện giảng viên, nền xanh = nhóm viết)
  - Xám: `TCPServer`, `Session`, `ServerConfig`, `Account`, `TcpServerSocket`, `TcpSocket`, `CmdLineInterface`.
  - Xanh: `FTPServer : TCPServer`, `FTPSession : Session`, `FTPServerConfig : ServerConfig`, `FTPAccount : Account`, `ServerCLI : CmdLineInterface`, `DataChannel`, `FileSystem`.
- **Bảng 4.5. Các tệp mã nguồn của Server**: tệp | vai trò | nguồn
  (main.cpp, servercli, ftpserver, ftpsession, ftpserverconfig, datachannel, ftpfilesystem, ftp.conf, ftpaccount.conf, libs/).
- **Bảng 4.6. Các tính chất OOP trong mã nguồn Server**:
  - Kế thừa: 5 lớp kế thừa thư viện.
  - Đa hình: hàm ảo `configServer`, `startNewSession`, `cleanServer`, `initCmd`.
  - Đóng gói: `FileSystem` giấu đường dẫn thật, `DataChannel` giấu socket dữ liệu.
  - Bảng con trỏ hàm thành viên: `addCmd`/`doCmd` gọi `doXxx` theo tên lệnh.

### 4.2.2. Cấu trúc dữ liệu  [MỚI – rubric yêu cầu rõ]
- **Bảng 4.7. Các cấu trúc dữ liệu chính của Server**:

| Dữ liệu | Khai báo | Ý nghĩa |
|---|---|---|
| Bản tin yêu cầu | `char cmdBuffer[1024]`, `cmdArgv[]`, `cmdArgc` | tách tên lệnh và tham số tại dấu cách đầu tiên |
| Bản tin phản hồi | `reply(code, text)` → `"<mã> <text>\r\n"` | |
| Trạng thái phiên | `struct FTPSessionInfo { status, userName, currentDir, renameFrom, transferType }` | |
| Bảng lệnh | `cmdNameList[]`, `cmdDoFunc[]` | tên lệnh ↔ hàm xử lý |
| Danh sách phiên | `std::set<FTPSession*> sessions` | |
| Tài khoản | `unordered_map<string, Account*> accMap` | |
| Cấu hình | `FTPServerConfig` (pasvMin, pasvMax, rootDir, connTimeout, maxSessions) | |
| Bộ đệm truyền tệp | `char buffer[BLOCK_SIZE]` trong `DataChannel` | |

### 4.2.3. Các hàm then chốt  [CÓ là 4.2.2, đổi số]
- **Bảng 4.8. Các hàm then chốt của Server** (hàm | vai trò):
  `TCPServer::start/run`, `FTPServer::configServer`, `loadServerConfig`, `parseNumber`, `startNewSession`, `readCmd`, `parseCmd`, `doCmd`, `FTPSession::doPasv`, `doRetr`, `doStor`, `doRnfr/doRnto`, `DataChannel::openPassive`, `acceptConnection`, `sendFile`, `receiveFile`, `abort`, `FileSystem::resolvePath`, `toRealPath`, `listDirectory`, `cleanServer`.
- 2 trích đoạn ngắn (không quá 10 dòng mỗi đoạn):
  1. `doPasv` – tạo phản hồi 227.
  2. Vòng lặp chuẩn hóa trong `resolvePath` – chặn `..` vượt gốc.

---

## CHƯƠNG 5 – Kiểm thử Server  (rubric II)

### 5.1 Môi trường  [CÓ, bổ sung]
- **Bảng 5.1**: thêm dòng **M7**: Server nhóm trên Windows 11, Client = FileZilla Client / `ftp.exe` / Client nhóm, cùng máy 127.0.0.1. M6 (LAN 192.168.11.115) đã có.
- **Bảng 5.2** thêm công cụ: FileZilla Client, `ftp.exe`, `telnet`/`ncat` (gửi lệnh thô, sai giao thức), Wireshark, `certutil -hashfile ... MD5`, nhiều cửa sổ Client cùng lúc, `ftp.log` của Server.
- 1 khối trích `ftp.log` cho 1 phiên thật của Server nhóm (giống đoạn tcpdump của Client).

### 5.2 Ma trận ca thử – thêm 5 tiểu mục [MỚI]
Mọi bảng dùng chung cột: **Ca | Đầu vào | Kỳ vọng | Thực tế | Trạng thái**.

| Mục | Bảng | Nội dung ca thử (mã ca) |
|---|---|---|
| 5.2.8 Server – chức năng cốt lõi | Bảng 5.12 | S-A: USER/PASS đúng-sai, PWD, CWD, CDUP, PASV, RETR, STOR, RNFR/RNTO, LIST, QUIT, tên tiếng Việt |
| 5.2.9 Server – lệnh sai và tình huống biên | Bảng 5.13 | S-B: lệnh trước đăng nhập (530), lệnh lạ (500), thiếu tham số (501), RNTO khi chưa RNFR (503), lệnh chen giữa RNFR/RNTO, đổi tên trùng, `CWD ../..`, `CWD C:\Windows`, CWD vào tệp, RETR khi chưa PASV (425), `STOR NUL`, dòng > 1024 byte |
| 5.2.10 Server – lỗi mạng và nhiều Client | Bảng 5.14 | S-N: Client ngắt giữa STOR/RETR, PASV xong không kết nối (425 sau 10 s), conn-timeout (421), vượt max-sessions (421), 3–5 Client tải cùng lúc (so MD5), kết nối kênh dữ liệu từ IP khác bị từ chối, `stop` khi đang truyền |
| 5.2.11 Server – cấu hình và quản trị | Bảng 5.15 | S-K: thiếu ftp.conf, `port=abc`, pasv-min > pasv-max, cổng 21 bị chiếm, restart đọc lại tài khoản, status, stop 2 lần, (port nằm trong dải PASV, reload – nếu đã sửa theo `huong_dan_sua/`) |
| 5.2.12 Server – hiệu năng | Bảng 5.16 | S-P: RETR/STOR 10 MB, 100 MB, 500 MB; 1 Client và 3 Client đồng thời; thời gian + MB/s; so sánh trước/sau commit "tối ưu tốc độ" (c8962c8) |

### 5.3 Phân tích lỗi  [CÓ, bổ sung]
- **Bảng 5.10** thêm dòng L6, L7, … cho lỗi phía Server. Gợi ý từ lịch sử Git:
  - truyền chậm → sửa ở `e4238b8` / `c8962c8` (ghi nguyên nhân gốc, ví dụ `setNoDelay`, kích thước khối)
  - `STOR NUL` (tên thiết bị Windows)
  - dòng cấu hình > 256 ký tự
  - `stop` khi chưa chạy
  Mỗi dòng: lỗi | nguyên nhân gốc | cách sửa (commit) | kết quả chạy lại.

### 5.4 Hạn chế  [CÓ, bổ sung]
- **Bảng 5.17. Hạn chế còn lại của Server**: không có chế độ Active (PORT), chưa có MKD/RMD/DELE, mật khẩu lưu chữ rõ trong `ftpaccount.conf`, không có FTPS, chỉ IPv4, chưa phân quyền theo người dùng (chung 1 ftproot).

---

## KẾT LUẬN  [CÓ, điền]
- Thay "[Điền: kết quả của Server ...]" bằng 2–3 câu: số ca đạt / tổng số ca của Server; đã chạy với Client nhóm, FileZilla Client, `ftp.exe`; start/stop/restart, cấu hình, nhiều Client đều đạt.

---

## PHỤ LỤC A  (rubric III)

| Mục | Việc cần làm |
|---|---|
| A.1 – Bảng A.1 | Thêm các mốc Git của kho Server: 24/11 first commit, 03/12 update lib, 07/12 update features + PR #1–#5, 17/12 sửa lỗi chậm, 26/12 update list, 28/12 tối ưu |
| A.1 – họp, rà soát chéo | Ghi rõ ai trong nhóm Server rà soát code của ai |
| A.2 – Bảng A.2 | Thêm 2 dòng: Dũng (phần 1, 2, 4), Đạt (phần 3, 5) – hạng mục, % hoàn thành, commit/PR minh chứng |
| A.2 – Bảng A.3 | Thêm tự nhận xét của Dũng, Đạt |
| A.2 – Bảng A.4 | Thêm các dòng yêu cầu Server: 9 lệnh FTP, start/stop/restart, đọc cấu hình, nhiều Client |
| A.2 – Sản phẩm | Thay "[Điền: phần Server]" |
| A.2 – Công cụ AI | Thêm phần Server nếu có dùng |
| A.3 | Thêm khó khăn của phần Server (ví dụ: truyền chậm, xử lý tên tiếng Việt, tên thiết bị Windows) và cách giải quyết |

---

## Tổng hợp hình/bảng mới cần vẽ

- **Hình:** 3.9 kiến trúc Server, 3.10 vòng đời Server, 3.11 trạng thái phiên, 3.12 tuần tự PASV+RETR/STOR, 3.13 tuần tự RNFR/RNTO, 4.2 sơ đồ lớp Server.
- **Bảng:** 3.4–3.8, 4.5–4.8, 5.12–5.17 (và bổ sung vào 1.2, 3.3, 5.1, 5.2, 5.10, A.1–A.4).
