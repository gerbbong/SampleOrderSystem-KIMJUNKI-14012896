#include "View.h"
#include <iostream>
#include <iomanip>
#include <sstream>
#include <chrono>
#include <ctime>

static std::string nowStr() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    struct tm tm_info;
    localtime_s(&tm_info, &t);
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm_info);
    return buf;
}

void printSeparator(char ch, int len) {
    std::cout << std::string(len, ch) << "\n";
}

void printHeader(const std::string& title) {
    printSeparator();
    std::cout << "  " << title << "\n";
    printSeparator();
}

void printMsg(const std::string& msg) {
    std::cout << "  [완료] " << msg << "\n";
}

void printErr(const std::string& msg) {
    std::cout << "  [오류] " << msg << "\n";
}

// ============================================================
//  메인 메뉴
// ============================================================
void showMainMenu(const AppData& data) {
    std::cout << "\n";
    printHeader("반도체 시료 생산 주문 관리 시스템");
    std::cout << "  현재 시각   : " << nowStr() << "\n";
    std::cout << "  등록 시료   : " << data.samples.size() << " 개\n";
    std::cout << "  총 재고     : " << data.totalInventory() << " ea\n";
    std::cout << "  전체 주문   : " << data.orders.size() << " 건\n";
    std::cout << "  생산 라인   : "
        << data.producingCount() << "건 생산중, "
        << data.waitingCount() << "건 대기중\n";
    printSeparator('-');
    std::cout << "  [1] 시료 관리\n";
    std::cout << "  [2] 주문 (접수/승인/거절)\n";
    std::cout << "  [3] 모니터링\n";
    std::cout << "  [4] 출고 처리\n";
    std::cout << "  [5] 생산 라인\n";
    std::cout << "  [0] 종료\n";
    printSeparator();
    std::cout << "  >> ";
}

// ============================================================
//  시료 관리
// ============================================================
void showSampleMenu() {
    std::cout << "\n";
    printHeader("시료 관리");
    std::cout << "  [1] 시료 등록\n";
    std::cout << "  [2] 시료 조회\n";
    std::cout << "  [3] 시료 검색\n";
    std::cout << "  [0] 뒤로\n";
    printSeparator();
    std::cout << "  >> ";
}

void showSampleList(const AppData& data) {
    std::cout << "\n";
    printHeader("등록 시료 목록");
    if (data.samples.empty()) {
        std::cout << "  등록된 시료가 없습니다.\n";
        return;
    }
    std::cout << std::left
        << std::setw(8)  << "  시료ID"
        << std::setw(22) << "이름"
        << std::setw(14) << "생산시간(min/ea)"
        << std::setw(8)  << "수율"
        << std::setw(10) << "재고(ea)"
        << "\n";
    printSeparator('-');
    for (auto& s : data.samples) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%.2f", s.avgProductionTime);
        char buf2[16];
        snprintf(buf2, sizeof(buf2), "%.2f", s.yieldRate);
        std::cout << "  " << std::left
            << std::setw(6)  << s.id
            << std::setw(22) << s.name
            << std::setw(14) << buf
            << std::setw(8)  << buf2
            << std::setw(10) << s.inventory
            << "\n";
    }
    printSeparator();
}

void showSampleSearchResult(const std::vector<const Sample*>& results) {
    std::cout << "\n";
    printHeader("시료 검색 결과");
    if (results.empty()) {
        std::cout << "  검색 결과가 없습니다.\n";
        return;
    }
    std::cout << std::left
        << std::setw(8)  << "  시료ID"
        << std::setw(22) << "이름"
        << std::setw(14) << "생산시간(min/ea)"
        << std::setw(8)  << "수율"
        << std::setw(10) << "재고(ea)"
        << "\n";
    printSeparator('-');
    for (auto* s : results) {
        char buf[16], buf2[16];
        snprintf(buf, sizeof(buf), "%.2f", s->avgProductionTime);
        snprintf(buf2, sizeof(buf2), "%.2f", s->yieldRate);
        std::cout << "  " << std::left
            << std::setw(6)  << s->id
            << std::setw(22) << s->name
            << std::setw(14) << buf
            << std::setw(8)  << buf2
            << std::setw(10) << s->inventory
            << "\n";
    }
    printSeparator();
}

void showSampleDetail(const Sample& s) {
    std::cout << "\n";
    printHeader("시료 상세 정보");
    std::cout << "  시료 ID       : " << s.id << "\n";
    std::cout << "  이름          : " << s.name << "\n";
    std::cout << "  평균생산시간  : " << s.avgProductionTime << " min/ea\n";
    std::cout << "  수율          : " << s.yieldRate << "\n";
    std::cout << "  현재 재고     : " << s.inventory << " ea\n";
    printSeparator();
}

// ============================================================
//  주문 관리
// ============================================================
void showOrderMenu() {
    std::cout << "\n";
    printHeader("주문 관리");
    std::cout << "  [1] 시료 예약 (주문 접수)\n";
    std::cout << "  [2] 주문 승인 / 거절\n";
    std::cout << "  [0] 뒤로\n";
    printSeparator();
    std::cout << "  >> ";
}

void showReservedOrders(const AppData& data) {
    std::cout << "\n";
    printHeader("접수 대기 주문 (RESERVED)");
    bool found = false;
    std::cout << std::left
        << std::setw(12) << "  주문번호"
        << std::setw(18) << "고객명"
        << std::setw(8)  << "시료ID"
        << std::setw(10) << "수량(ea)"
        << std::setw(22) << "접수시각"
        << "\n";
    printSeparator('-');
    for (auto& o : data.orders) {
        if (o.status != OrderStatus::RESERVED) continue;
        found = true;
        std::cout << "  " << std::left
            << std::setw(10) << o.orderNumber
            << std::setw(18) << o.customer
            << std::setw(8)  << o.sampleId
            << std::setw(10) << o.quantity
            << std::setw(22) << o.createdAt
            << "\n";
    }
    if (!found) std::cout << "  RESERVED 상태의 주문이 없습니다.\n";
    printSeparator();
}

void showApproveRejectMenu() {
    std::cout << "  [1] 승인\n";
    std::cout << "  [2] 거절\n";
    std::cout << "  [0] 뒤로\n";
    printSeparator('-');
    std::cout << "  >> ";
}

// ============================================================
//  모니터링
// ============================================================
void showMonitorMenu() {
    std::cout << "\n";
    printHeader("모니터링");
    std::cout << "  [1] 주문량 확인\n";
    std::cout << "  [2] 재고량 확인\n";
    std::cout << "  [0] 뒤로\n";
    printSeparator();
    std::cout << "  >> ";
}

void showOrderMonitor(const AppData& data) {
    std::cout << "\n";
    printHeader("주문 현황 모니터링");

    auto countByStatus = [&](OrderStatus s) {
        int cnt = 0;
        for (auto& o : data.orders) if (o.status == s) cnt++;
        return cnt;
    };

    std::cout << "  RESERVED  (접수)    : " << countByStatus(OrderStatus::RESERVED)  << " 건\n";
    std::cout << "  PRODUCING (생산중)  : " << countByStatus(OrderStatus::PRODUCING) << " 건\n";
    std::cout << "  CONFIRMED (출고대기): " << countByStatus(OrderStatus::CONFIRMED) << " 건\n";
    std::cout << "  RELEASE   (출고완료): " << countByStatus(OrderStatus::RELEASE)   << " 건\n";
    printSeparator('-');

    // 상태별 목록
    for (auto statusVal : { OrderStatus::RESERVED, OrderStatus::PRODUCING,
                            OrderStatus::CONFIRMED, OrderStatus::RELEASE }) {
        std::vector<const Order*> list;
        for (auto& o : data.orders)
            if (o.status == statusVal) list.push_back(&o);
        if (list.empty()) continue;

        std::cout << "\n  [" << orderStatusToString(statusVal) << "]\n";
        std::cout << std::left
            << std::setw(12) << "  주문번호"
            << std::setw(18) << "고객명"
            << std::setw(8)  << "시료ID"
            << std::setw(10) << "수량(ea)"
            << "\n";
        for (auto* o : list) {
            std::cout << "  " << std::left
                << std::setw(10) << o->orderNumber
                << std::setw(18) << o->customer
                << std::setw(8)  << o->sampleId
                << std::setw(10) << o->quantity
                << "\n";
        }
    }
    printSeparator();
}

void showInventoryMonitor(const AppData& data) {
    std::cout << "\n";
    printHeader("재고 현황 모니터링");
    std::cout << std::left
        << std::setw(8)  << "  시료ID"
        << std::setw(22) << "이름"
        << std::setw(10) << "재고(ea)"
        << std::setw(10) << "상태"
        << "\n";
    printSeparator('-');

    for (auto& s : data.samples) {
        // 해당 시료의 CONFIRMED/PRODUCING 주문 수량 합산
        int ordered = 0;
        for (auto& o : data.orders) {
            if (o.sampleId == s.id &&
                (o.status == OrderStatus::CONFIRMED || o.status == OrderStatus::PRODUCING))
                ordered += o.quantity;
        }

        std::string state;
        if (s.inventory == 0)           state = "고갈";
        else if (s.inventory < ordered) state = "부족";
        else                            state = "여유";

        std::cout << "  " << std::left
            << std::setw(6)  << s.id
            << std::setw(22) << s.name
            << std::setw(10) << s.inventory
            << std::setw(10) << state
            << "\n";
    }
    printSeparator();
}

// ============================================================
//  생산 라인
// ============================================================
void showProductionLine(const AppData& data) {
    std::cout << "\n";
    printHeader("생산 라인 현황");

    if (data.prodQueue.empty()) {
        std::cout << "  현재 생산 중인 작업이 없습니다.\n";
        printSeparator();
        return;
    }

    // 현재 생산 중인 작업
    const ProductionJob& cur = data.prodQueue.front();
    const Sample* s = data.getSampleById(cur.sampleId);

    if (cur.started) {
        std::cout << "  [현재 생산 중]\n";
        std::cout << "  주문번호  : " << cur.orderNumber << "\n";
        std::cout << "  시료      : " << cur.sampleId;
        if (s) std::cout << " (" << s->name << ")";
        std::cout << "\n";
        std::cout << "  생산량    : " << cur.producedCount << " / " << cur.actualProdCount << " ea\n";
        if (s) {
            double totalSec = s->avgProductionTime * cur.actualProdCount;
            std::cout << "  총 생산시간: " << totalSec << " 초 (시뮬레이션)\n";
        }
    }

    // 대기 중인 작업
    if (data.prodQueue.size() > 1) {
        std::cout << "\n  [생산 대기 목록]\n";
        std::cout << std::left
            << std::setw(6) << "  순번"
            << std::setw(12) << "주문번호"
            << std::setw(8)  << "시료ID"
            << std::setw(12) << "생산량(ea)"
            << "\n";
        printSeparator('-');
        int seq = 1;
        for (size_t i = 1; i < data.prodQueue.size(); i++) {
            auto& job = data.prodQueue[i];
            std::cout << "  " << std::left
                << std::setw(4)  << seq++
                << std::setw(12) << job.orderNumber
                << std::setw(8)  << job.sampleId
                << std::setw(12) << job.actualProdCount
                << "\n";
        }
    }
    printSeparator();
}

// ============================================================
//  출고 처리
// ============================================================
void showShipmentMenu(const AppData& data) {
    std::cout << "\n";
    printHeader("출고 처리 (CONFIRMED 주문)");
    bool found = false;
    std::cout << std::left
        << std::setw(12) << "  주문번호"
        << std::setw(18) << "고객명"
        << std::setw(8)  << "시료ID"
        << std::setw(10) << "수량(ea)"
        << "\n";
    printSeparator('-');
    for (auto& o : data.orders) {
        if (o.status != OrderStatus::CONFIRMED) continue;
        found = true;
        std::cout << "  " << std::left
            << std::setw(10) << o.orderNumber
            << std::setw(18) << o.customer
            << std::setw(8)  << o.sampleId
            << std::setw(10) << o.quantity
            << "\n";
    }
    if (!found) std::cout << "  출고 가능한 주문이 없습니다.\n";
    printSeparator();
}
