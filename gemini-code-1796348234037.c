#define _WIN32_IE 0x0500
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma comment(lib, "comctl32.lib")

#define MAX_HO 100
#define SO_BAC 6

// ID các điều khiển trên cửa sổ
enum {
    ID_EDIT_MA = 101,
    ID_EDIT_TEN,
    ID_EDIT_CU,
    ID_EDIT_MOI,
    ID_BTN_THEM,
    ID_BTN_MAU,
    ID_BTN_TINH_ALL,
    ID_BTN_HOADON,
    ID_BTN_THONGKE,
    ID_BTN_TONG_TB,
    ID_BTN_SAPXEP,
    ID_BTN_XOA_DS,
    ID_LIST_HO,
    ID_EDIT_LOG
};

typedef struct {
    char maHo[10];
    char chuHo[50];
    int chiSoCu;
    int chiSoMoi;
    int soKwh;
    double tienDien; // Đã gồm 8% thuế GTGT
} HoGiaDinh;

// Mảng ngưỡng tích lũy và đơn giá bậc thang theo đề bài
int nguong[SO_BAC] = {50, 100, 200, 300, 400, 1000000};
int donGia[SO_BAC] = {1984, 2050, 2380, 2998, 3350, 3460};

HoGiaDinh dsHo[MAX_HO];
int soLuongHo = 0;

// Con trỏ các control giao diện
HWND hEditMa, hEditTen, hEditCu, hEditMoi;
HWND hListHo, hEditLog;
HFONT hFontUI, hFontMono;

// Chuyển chuỗi UTF-8 sang WideChar (wchar_t) để hiển thị tiếng Việt chuẩn trên Win32
void utf8ToWide(const char *src, wchar_t *dst, int dstCount) {
    MultiByteToWideChar(CP_UTF8, 0, src, -1, dst, dstCount);
}

// Chuyển chuỗi WideChar sang UTF-8 để xử lý lưu trữ
void wideToUtf8(const wchar_t *src, char *dst, int dstCount) {
    WideCharToMultiByte(CP_UTF8, 0, src, -1, dst, dstCount, NULL, NULL);
}

// Định dạng số nguyên có dấu chấm phân cách hàng nghìn (VD: 346356 -> "346.356")
void formatMoney(long long val, char *out) {
    int neg = 0;
    if (val < 0) {
        neg = 1;
        val = -val;
    }
    char raw[64];
    snprintf(raw, sizeof(raw), "%lld", val);
    int len = (int)strlen(raw);
    char tmp[96];
    int idx = 0, count = 0;
    for (int i = len - 1; i >= 0; i--) {
        tmp[idx++] = raw[i];
        count++;
        if (count % 3 == 0 && i > 0) {
            tmp[idx++] = '.';
        }
    }
    if (neg) tmp[idx++] = '-';
    tmp[idx] = '\0';

    int tLen = (int)strlen(tmp);
    for (int i = 0; i < tLen; i++) {
        out[i] = tmp[tLen - 1 - i];
    }
    out[tLen] = '\0';
}

// Ghi nội dung vào khung hóa đơn / báo cáo bên dưới
void setLogText(const char *utf8Text) {
    // Đổi \n thành \r\n cho EDIT đa dòng trên Windows
    size_t len = strlen(utf8Text);
    char *winText = (char *)malloc(len * 2 + 16);
    if (!winText) return;
    int j = 0;
    for (size_t i = 0; i < len; i++) {
        if (utf8Text[i] == '\n' && (i == 0 || utf8Text[i - 1] != '\r')) {
            winText[j++] = '\r';
        }
        winText[j++] = utf8Text[i];
    }
    winText[j] = '\0';

    wchar_t *wBuf = (wchar_t *)malloc((j + 16) * sizeof(wchar_t));
    if (wBuf) {
        utf8ToWide(winText, wBuf, j + 16);
        SetWindowTextW(hEditLog, wBuf);
        free(wBuf);
    }
    free(winText);
}

// --- NHÓM HÀM NGHIỆP VỤ CHÍNH (ĐỀ 04) ---

// Tính số kWh và tiền điện (gồm 8% thuế) thông qua con trỏ HoGiaDinh *h
void tinhTien(HoGiaDinh *h) {
    if (h == NULL) return;
    if (h->chiSoMoi < h->chiSoCu) {
        h->soKwh = 0;
        h->tienDien = 0.0;
        return;
    }

    h->soKwh = h->chiSoMoi - h->chiSoCu;
    double tienTruocThue = 0.0;
    int bacDuoi = 0;

    for (int i = 0; i < SO_BAC; i++) {
        if (h->soKwh > bacDuoi) {
            int kwhTrongBac = (h->soKwh < nguong[i]) ? (h->soKwh - bacDuoi) : (nguong[i] - bacDuoi);
            if (kwhTrongBac > 0) {
                tienTruocThue += (double)kwhTrongBac * donGia[i];
            }
            bacDuoi = nguong[i];
        } else {
            break;
        }
    }

    h->tienDien = tienTruocThue * 1.08; // Cộng thêm 8% thuế GTGT
}

// Hàm trả về con trỏ tới hộ dùng điện nhiều nhất
HoGiaDinh* timHoDungNhieuNhat(HoGiaDinh ds[], int n) {
    if (n <= 0) return NULL;
    HoGiaDinh *maxPtr = &ds[0];
    for (int i = 1; i < n; i++) {
        if (ds[i].soKwh > maxPtr->soKwh) {
            maxPtr = &ds[i];
        }
    }
    return maxPtr;
}

// Hàm trả về con trỏ tới hộ dùng điện ít nhất
HoGiaDinh* timHoDungItNhat(HoGiaDinh ds[], int n) {
    if (n <= 0) return NULL;
    HoGiaDinh *minPtr = &ds[0];
    for (int i = 1; i < n; i++) {
        if (ds[i].soKwh < minPtr->soKwh) {
            minPtr = &ds[i];
        }
    }
    return minPtr;
}

// Sắp xếp danh sách hộ theo số kWh giảm dần
void sapXepGiamDanTheoKwh(HoGiaDinh ds[], int n) {
    for (int i = 0; i < n - 1; i++) {
        for (int j = i + 1; j < n; j++) {
            if (ds[j].soKwh > ds[i].soKwh) {
                HoGiaDinh temp = ds[i];
                ds[i] = ds[j];
                ds[j] = temp;
            }
        }
    }
}

// Cập nhật dữ liệu lên bảng ListView
void refreshListView(void) {
    ListView_DeleteAllItems(hListHo);
    for (int i = 0; i < soLuongHo; i++) {
        wchar_t wBuf[128];
        char sTien[64];
        formatMoney((long long)(dsHo[i].tienDien + 0.5), sTien);

        LVITEMW lvi;
        ZeroMemory(&lvi, sizeof(lvi));
        lvi.mask = LVIF_TEXT;
        lvi.iItem = i;

        // Cột 0: Mã hộ
        utf8ToWide(dsHo[i].maHo, wBuf, 128);
        lvi.iSubItem = 0;
        lvi.pszText = wBuf;
        ListView_InsertItem(hListHo, &lvi);

        // Cột 1: Chủ hộ
        utf8ToWide(dsHo[i].chuHo, wBuf, 128);
        ListView_SetItemText(hListHo, i, 1, wBuf);

        // Cột 2: Chỉ số cũ
        swprintf(wBuf, 128, L"%d", dsHo[i].chiSoCu);
        ListView_SetItemText(hListHo, i, 2, wBuf);

        // Cột 3: Chỉ số mới
        swprintf(wBuf, 128, L"%d", dsHo[i].chiSoMoi);
        ListView_SetItemText(hListHo, i, 3, wBuf);

        // Cột 4: Số kWh
        swprintf(wBuf, 128, L"%d", dsHo[i].soKwh);
        ListView_SetItemText(hListHo, i, 4, wBuf);

        // Cột 5: Tiền điện (đã gồm thuế)
        char sTienDayDu[80];
        snprintf(sTienDayDu, sizeof(sTienDayDu), "%s đ", sTien);
        utf8ToWide(sTienDayDu, wBuf, 128);
        ListView_SetItemText(hListHo, i, 5, wBuf);
    }
}

// Nạp bộ dữ liệu mẫu (gồm cả H01 theo ví dụ đề bài)
void napDuLieuMau(void) {
    soLuongHo = 0;
    HoGiaDinh mau[] = {
        {"H01", "Nguyễn Văn An", 1200, 1350, 0, 0.0}, // 150 kWh -> 346.356đ
        {"H02", "Trần Thị Bình", 850, 895, 0, 0.0},    // 45 kWh
        {"H03", "Lê Hoàng Minh", 2100, 2340, 0, 0.0},  // 240 kWh (> 200)
        {"H04", "Phạm Thu Hà", 1500, 1580, 0, 0.0},    // 80 kWh
        {"H05", "Đỗ Quang Dũng", 3000, 3320, 0, 0.0}   // 320 kWh (> 200)
    };
    int nMau = (int)(sizeof(mau) / sizeof(mau[0]));
    for (int i = 0; i < nMau && i < MAX_HO; i++) {
        dsHo[soLuongHo] = mau[i];
        tinhTien(&dsHo[soLuongHo]);
        soLuongHo++;
    }
    refreshListView();
    setLogText("Đã nạp 5 hộ mẫu (H01 có 150 kWh = 346.356đ theo ví dụ đề bài).\n"
               "Chọn một dòng trên bảng rồi bấm 'In hóa đơn chi tiết' để xem từng bậc.");
}

// In hóa đơn chi tiết của hộ đang chọn trên bảng
void inHoaDonChiTiet(void) {
    if (soLuongHo == 0) {
        setLogText("Danh sách hộ đang trống. Vui lòng nhập hộ hoặc bấm 'Nạp mẫu'.");
        return;
    }
    int sel = ListView_GetNextItem(hListHo, -1, LVNI_SELECTED);
    if (sel < 0 || sel >= soLuongHo) {
        sel = 0; // Mặc định hộ đầu tiên nếu chưa chọn dòng
    }

    HoGiaDinh *h = &dsHo[sel];
    tinhTien(h);

    char buf[4096];
    char sTienBac[64], sTruocThue[64], sThue[64], sTong[64], sDonGia[64];
    double tienTruocThue = 0.0;
    int bacDuoi = 0;

    int offset = snprintf(buf, sizeof(buf),
        "==================== HÓA ĐƠN TIỀN ĐIỆN CHI TIẾT ====================\n"
        "Mã hộ: %-8s | Chủ hộ: %s\n"
        "Chỉ số cũ: %d   | Chỉ số mới: %d   | Tiêu thụ: %d kWh\n"
        "--------------------------------------------------------------------\n"
        "Bậc | Khoảng (kWh) | Đơn giá  | Số kWh | Thành tiền bậc\n",
        h->maHo, h->chuHo, h->chiSoCu, h->chiSoMoi, h->soKwh);

    for (int i = 0; i < SO_BAC; i++) {
        int kwhBac = 0;
        if (h->soKwh > bacDuoi) {
            kwhBac = (h->soKwh < nguong[i]) ? (h->soKwh - bacDuoi) : (nguong[i] - bacDuoi);
            if (kwhBac < 0) kwhBac = 0;
        }
        double thanhTienBac = (double)kwhBac * donGia[i];
        tienTruocThue += thanhTienBac;

        formatMoney(donGia[i], sDonGia);
        formatMoney((long long)(thanhTienBac + 0.5), sTienBac);

        char khoangStr[24];
        if (i == 0) snprintf(khoangStr, sizeof(khoangStr), "0 - 50");
        else if (i == SO_BAC - 1) snprintf(khoangStr, sizeof(khoangStr), "> 400");
        else snprintf(khoangStr, sizeof(khoangStr), "%d - %d", nguong[i - 1] + 1, nguong[i]);

        offset += snprintf(buf + offset, sizeof(buf) - offset,
            " %-2d | %-12s | %-8s | %-6d | %s đ\n",
            i + 1, khoangStr, sDonGia, kwhBac, sTienBac);

        bacDuoi = nguong[i];
    }

    double tienThue = tienTruocThue * 0.08;
    double tongCong = tienTruocThue + tienThue;

    formatMoney((long long)(tienTruocThue + 0.5), sTruocThue);
    formatMoney((long long)(tienThue + 0.5), sThue);
    formatMoney((long long)(tongCong + 0.5), sTong);

    snprintf(buf + offset, sizeof(buf) - offset,
        "--------------------------------------------------------------------\n"
        "Tiền điện trước thuế : %s đ\n"
        "Thuế GTGT (8%%)       : %s đ\n"
        "TỔNG CỘNG PHẢI TRẢ   : %s đ\n",
        sTruocThue, sThue, sTong);

    setLogText(buf);
}

// Thống kê hộ dùng nhiều nhất, ít nhất và danh sách hộ > 200 kWh
void thongKeHo(void) {
    if (soLuongHo == 0) {
        setLogText("Danh sách hộ đang trống.");
        return;
    }
    for (int i = 0; i < soLuongHo; i++) {
        tinhTien(&dsHo[i]);
    }
    refreshListView();

    HoGiaDinh *maxH = timHoDungNhieuNhat(dsHo, soLuongHo);
    HoGiaDinh *minH = timHoDungItNhat(dsHo, soLuongHo);

    char sMaxTien[64], sMinTien[64];
    formatMoney((long long)(maxH->tienDien + 0.5), sMaxTien);
    formatMoney((long long)(minH->tienDien + 0.5), sMinTien);

    char buf[4096];
    int offset = snprintf(buf, sizeof(buf),
        "======================== THỐNG KÊ TIÊU THỤ ========================\n"
        "1. Hộ dùng ĐIỆN NHIỀU NHẤT : [%s] %s - %d kWh (%s đ)\n"
        "2. Hộ dùng ĐIỆN ÍT NHẤT    : [%s] %s - %d kWh (%s đ)\n"
        "3. Các hộ dùng TRÊN 200 kWh:\n",
        maxH->maHo, maxH->chuHo, maxH->soKwh, sMaxTien,
        minH->maHo, minH->chuHo, minH->soKwh, sMinTien);

    int demTren200 = 0;
    for (int i = 0; i < soLuongHo; i++) {
        if (dsHo[i].soKwh > 200) {
            char sTien[64];
            formatMoney((long long)(dsHo[i].tienDien + 0.5), sTien);
            offset += snprintf(buf + offset, sizeof(buf) - offset,
                "   - [%s] %s: %d kWh (%s đ)\n",
                dsHo[i].maHo, dsHo[i].chuHo, dsHo[i].soKwh, sTien);
            demTren200++;
        }
    }
    if (demTren200 == 0) {
        snprintf(buf + offset, sizeof(buf) - offset, "   (Không có hộ nào tiêu thụ trên 200 kWh)\n");
    }

    setLogText(buf);
}

// Tính tổng tiền cả tổ và trung bình mỗi hộ
void tinhTongVaTrungBinh(void) {
    if (soLuongHo == 0) {
        setLogText("Danh sách hộ đang trống.");
        return;
    }
    double tongTien = 0.0;
    long long tongKwh = 0;
    for (int i = 0; i < soLuongHo; i++) {
        tinhTien(&dsHo[i]);
        tongTien += dsHo[i].tienDien;
        tongKwh += dsHo[i].soKwh;
    }
    refreshListView();

    double trungBinh = tongTien / soLuongHo;
    char sTongTien[64], sTrungBinh[64];
    formatMoney((long long)(tongTien + 0.5), sTongTien);
    formatMoney((long long)(trungBinh + 0.5), sTrungBinh);

    char buf[1024];
    snprintf(buf, sizeof(buf),
        "==================== TỔNG KẾT TỔ DÂN PHỐ ====================\n"
        "Số hộ đang quản lý    : %d hộ\n"
        "Tổng điện năng tiêu thụ : %lld kWh\n"
        "Tổng tiền điện cả tổ  : %s đ\n"
        "Tiền trung bình / hộ  : %s đ\n",
        soLuongHo, tongKwh, sTongTien, sTrungBinh);

    setLogText(buf);
}

// Thêm hộ mới từ ô nhập liệu và kiểm tra chỉ số
void themHoTuForm(HWND hwnd) {
    if (soLuongHo >= MAX_HO) {
        MessageBoxW(hwnd, L"Đã đạt số lượng hộ tối đa!", L"Thông báo", MB_ICONWARNING);
        return;
    }

    wchar_t wMa[32], wTen[128], wCu[32], wMoi[32];
    GetWindowTextW(hEditMa, wMa, 32);
    GetWindowTextW(hEditTen, wTen, 128);
    GetWindowTextW(hEditCu, wCu, 32);
    GetWindowTextW(hEditMoi, wMoi, 32);

    char ma[16], ten[64], sCu[32], sMoi[32];
    wideToUtf8(wMa, ma, sizeof(ma));
    wideToUtf8(wTen, ten, sizeof(ten));
    wideToUtf8(wCu, sCu, sizeof(sCu));
    wideToUtf8(wMoi, sMoi, sizeof(sMoi));

    if (strlen(ma) == 0 || strlen(ten) == 0 || strlen(sCu) == 0 || strlen(sMoi) == 0) {
        MessageBoxW(hwnd, L"Vui lòng nhập đầy đủ Mã hộ, Chủ hộ, Chỉ số cũ và Chỉ số mới.",
                    L"Thiếu thông tin", MB_ICONWARNING);
        return;
    }

    int chiSoCu = atoi(sCu);
    int chiSoMoi = atoi(sMoi);

    if (chiSoMoi < chiSoCu) {
        MessageBoxW(hwnd, L"Chỉ số mới phải lớn hơn hoặc bằng chỉ số cũ!",
                    L"Lỗi dữ liệu", MB_ICONERROR);
        return;
    }

    HoGiaDinh h;
    ZeroMemory(&h, sizeof(h));
    strncpy(h.maHo, ma, sizeof(h.maHo) - 1);
    strncpy(h.chuHo, ten, sizeof(h.chuHo) - 1);
    h.chiSoCu = chiSoCu;
    h.chiSoMoi = chiSoMoi;
    tinhTien(&h);

    dsHo[soLuongHo++] = h;
    refreshListView();

    // Xóa trắng ô nhập liệu và focus lại ô Mã hộ
    SetWindowTextW(hEditMa, L"");
    SetWindowTextW(hEditTen, L"");
    SetWindowTextW(hEditCu, L"");
    SetWindowTextW(hEditMoi, L"");
    SetFocus(hEditMa);

    char msg[256];
    char sTien[64];
    formatMoney((long long)(h.tienDien + 0.5), sTien);
    snprintf(msg, sizeof(msg), "Đã thêm hộ [%s] %s (%d kWh) -> Thành tiền: %s đ.",
             h.maHo, h.chuHo, h.soKwh, sTien);
    setLogText(msg);
}

// Tạo các cột cho bảng danh sách hộ
void initListColumns(HWND hList) {
    ListView_SetExtendedListViewStyle(hList, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);

    const wchar_t *headers[] = {
        L"Mã hộ", L"Chủ hộ", L"Chỉ số cũ", L"Chỉ số mới", L"Số kWh", L"Tiền điện (8% VAT)"
    };
    int widths[] = {90, 210, 100, 100, 95, 160};

    LVCOLUMNW lvc;
    ZeroMemory(&lvc, sizeof(lvc));
    lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
    lvc.fmt = LVCFMT_LEFT;

    for (int i = 0; i < 6; i++) {
        lvc.pszText = (wchar_t *)headers[i];
        lvc.cx = widths[i];
        lvc.fmt = (i >= 2) ? LVCFMT_RIGHT : LVCFMT_LEFT;
        ListView_InsertColumn(hList, i, &lvc);
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            hFontUI = CreateFontW(17, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
            hFontMono = CreateFontW(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                   CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");

            // Khung nhập liệu phía trên
            HWND hLblMa = CreateWindowW(L"STATIC", L"Mã hộ:", WS_CHILD | WS_VISIBLE,
                                      18, 18, 65, 22, hwnd, NULL, NULL, NULL);
            hEditMa = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                    WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                    85, 15, 95, 26, hwnd, (HMENU)ID_EDIT_MA, NULL, NULL);

            HWND hLblTen = CreateWindowW(L"STATIC", L"Chủ hộ:", WS_CHILD | WS_VISIBLE,
                                       195, 18, 65, 22, hwnd, NULL, NULL, NULL);
            hEditTen = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                     WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                     262, 15, 210, 26, hwnd, (HMENU)ID_EDIT_TEN, NULL, NULL);

            HWND hLblCu = CreateWindowW(L"STATIC", L"Chỉ số cũ:", WS_CHILD | WS_VISIBLE,
                                      488, 18, 75, 22, hwnd, NULL, NULL, NULL);
            hEditCu = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                    WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_AUTOHSCROLL,
                                    565, 15, 90, 26, hwnd, (HMENU)ID_EDIT_CU, NULL, NULL);

            HWND hLblMoi = CreateWindowW(L"STATIC", L"Chỉ số mới:", WS_CHILD | WS_VISIBLE,
                                       670, 18, 82, 22, hwnd, NULL, NULL, NULL);
            hEditMoi = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                     WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_AUTOHSCROLL,
                                     755, 15, 90, 26, hwnd, (HMENU)ID_EDIT_MOI, NULL, NULL);

            HWND hBtnThem = CreateWindowW(L"BUTTON", L"+ Thêm hộ", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                        860, 14, 115, 28, hwnd, (HMENU)ID_BTN_THEM, NULL, NULL);

            // Thanh nút điều hành chức năng
            int bx = 18, by = 54, bw = 152, bh = 32, gap = 10;
            HWND hBtnMau = CreateWindowW(L"BUTTON", L"Nạp dữ liệu mẫu", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                       bx, by, bw, bh, hwnd, (HMENU)ID_BTN_MAU, NULL, NULL);
            HWND hBtnTinhAll = CreateWindowW(L"BUTTON", L"Tính tiền tất cả", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                          bx + (bw + gap) * 1, by, bw, bh, hwnd, (HMENU)ID_BTN_TINH_ALL, NULL, NULL);
            HWND hBtnHoaDon = CreateWindowW(L"BUTTON", L"In hóa đơn chi tiết", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                          bx + (bw + gap) * 2, by, bw + 15, bh, hwnd, (HMENU)ID_BTN_HOADON, NULL, NULL);
            HWND hBtnThongKe = CreateWindowW(L"BUTTON", L"Thống kê (Max/Min/>200)", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                           bx + (bw + gap) * 3 + 15, by, bw + 45, bh, hwnd, (HMENU)ID_BTN_THONGKE, NULL, NULL);
            HWND hBtnTongTB = CreateWindowW(L"BUTTON", L"Tổng tiền & TB hộ", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                          bx + (bw + gap) * 4 + 60, by, bw + 10, bh, hwnd, (HMENU)ID_BTN_TONG_TB, NULL, NULL);

            HWND hBtnSapXep = CreateWindowW(L"BUTTON", L"Sắp xếp kWh giảm dần", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                          18, 94, 180, 30, hwnd, (HMENU)ID_BTN_SAPXEP, NULL, NULL);
            HWND hBtnXoaDS = CreateWindowW(L"BUTTON", L"Xóa danh sách", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                         208, 94, 130, 30, hwnd, (HMENU)ID_BTN_XOA_DS, NULL, NULL);

            // Bảng danh sách hộ
            hListHo = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                                    WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL,
                                    18, 134, 957, 235, hwnd, (HMENU)ID_LIST_HO, NULL, NULL);
            initListColumns(hListHo);

            // Khung hiển thị hóa đơn chi tiết & báo cáo
            hEditLog = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                    WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | WS_VSCROLL,
                                    18, 380, 957, 240, hwnd, (HMENU)ID_EDIT_LOG, NULL, NULL);

            // Áp dụng font
            HWND ctrls[] = {
                hLblMa, hEditMa, hLblTen, hEditTen, hLblCu, hEditCu,
                hLblMoi, hEditMoi, hBtnThem, hBtnMau, hBtnTinhAll,
                hBtnHoaDon, hBtnThongKe, hBtnTongTB, hBtnSapXep, hBtnXoaDS, hListHo
            };
            for (size_t i = 0; i < sizeof(ctrls) / sizeof(ctrls[0]); i++) {
                SendMessageW(ctrls[i], WM_SETFONT, (WPARAM)hFontUI, TRUE);
            }
            SendMessageW(hEditLog, WM_SETFONT, (WPARAM)hFontMono, TRUE);

            napDuLieuMau();
            break;
        }

        case WM_COMMAND: {
            switch (LOWORD(wParam)) {
                case ID_BTN_THEM:
                    themHoTuForm(hwnd);
                    break;

                case ID_BTN_MAU:
                    napDuLieuMau();
                    break;

                case ID_BTN_TINH_ALL:
                    for (int i = 0; i < soLuongHo; i++) {
                        tinhTien(&dsHo[i]);
                    }
                    refreshListView();
                    setLogText("Đã tính lại số kWh và tiền điện (gồm 8% thuế GTGT) cho toàn bộ danh sách hộ.");
                    break;

                case ID_BTN_HOADON:
                    inHoaDonChiTiet();
                    break;

                case ID_BTN_THONGKE:
                    thongKeHo();
                    break;

                case ID_BTN_TONG_TB:
                    tinhTongVaTrungBinh();
                    break;

                case ID_BTN_SAPXEP:
                    if (soLuongHo > 0) {
                        sapXepGiamDanTheoKwh(dsHo, soLuongHo);
                        refreshListView();
                        setLogText("Đã sắp xếp danh sách các hộ theo số kWh tiêu thụ giảm dần.");
                    } else {
                        setLogText("Danh sách hộ đang trống.");
                    }
                    break;

                case ID_BTN_XOA_DS:
                    soLuongHo = 0;
                    refreshListView();
                    setLogText("Đã xóa toàn bộ danh sách hộ.");
                    break;
            }
            break;
        }

        case WM_CLOSE:
            DestroyWindow(hwnd);
            break;

        case WM_DESTROY:
            if (hFontUI) DeleteObject(hFontUI);
            if (hFontMono) DeleteObject(hFontMono);
            PostQuitMessage(0);
            break;

        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)lpCmdLine;

    INITCOMMONCONTROLSEX icex;
    icex.dwSize = sizeof(icex);
    icex.dwICC = ICC_LISTVIEW_CLASSES;
    InitCommonControlsEx(&icex);

    const wchar_t CLASS_NAME[] = L"QuanLyTienDienToDanPhoWin";

    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);

    RegisterClassW(&wc);

    HWND hwnd = CreateWindowExW(
        0,
        CLASS_NAME,
        L"Hệ thống Tính Tiền Điện Tổ Dân Phố Số 5 - Phường Dịch Vọng (Đề 04)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 1005, 675,
        NULL, NULL, hInstance, NULL
    );

    if (!hwnd) return 0;

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return (int)msg.wParam;
}