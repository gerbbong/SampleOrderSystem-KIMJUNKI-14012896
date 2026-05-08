#include "Controller.h"
#include "View.h"
#include "DataManager.h"
#include <iostream>
#include <string>
#include <algorithm>
#include <cctype>
#include <cstdio>

// ============================================================
//  입력 헬퍼
// ============================================================
std::string inputLine(const std::string& prompt) {
    if (!prompt.empty()) std::cout << "  " << prompt;
    std::string s;
    std::getline(std::cin, s);
    return s;
}

int inputInt(const std::string& prompt) {
    std::string s = inputLine(prompt);
    try { return std::stoi(s); } catch (...) { return -1; }
}

double inputDouble(const std::string& prompt) {
    std::string s = inputLine(prompt);
    try { return std::stod(s); } catch (...) { return -1.0; }
}

static void saveData(AppData& data, const std::string& dataFile) {
    DataManager::save(dataFile, data);
}

// ============================================================
//  시료 관리
// ============================================================
static void registerSample(AppData& data, const std::string& dataFile) {
    std::cout << "\n";
    printHeader("시료 등록");

    // 다음 시료 ID 자동 생성
    int nextNum = 1;
    for (auto& s : data.samples) {
        if (s.id.size() >= 6 && s.id.substr(0, 2) == "S-") {
            try {
                int n = std::stoi(s.id.substr(2));
                if (n >= nextNum) nextNum = n + 1;
            } catch (...) {}
        }
    }
    char suggestId[16];
    snprintf(suggestId, sizeof(suggestId), "S-%03d", nextNum);
    std::cout << "  다음 시료 ID: " << suggestId << "\n";

    Sample s;
    s.id = inputLine("시료 ID (Enter: " + std::string(suggestId) + "): ");
    if (s.id.empty()) s.id = suggestId;

    s.name = inputLine("시료 이름: ");
    if (s.name.empty()) { printErr("이름은 필수입니다."); return; }

    s.avgProductionTime = inputDouble("평균 생산시간 (min/ea): ");
    if (s.avgProductionTime <= 0) { printErr("생산시간은 0보다 커야 합니다."); return; }

    s.yieldRate = inputDouble("수율 (예: 0.92): ");
    if (s.yieldRate <= 0 || s.yieldRate > 1) { printErr("수율은 0~1 범위여야 합니다."); return; }

    s.inventory = inputInt("초기 재고 (ea): ");
    if (s.inventory < 0) s.inventory = 0;

    std::lock_guard<std::mutex> lock(data.mtx);
    if (data.addSample(s)) {
        printMsg("시료 '" + s.id + " " + s.name + "' 등록 완료.");
        saveData(data, dataFile);
    } else {
        printErr("등록 실패 (ID 중복 또는 최대 수 초과).");
    }
}

static void searchSample(const AppData& data) {
    std::cout << "\n";
    printHeader("시료 검색");
    std::string keyword = inputLine("검색어 (ID 또는 이름): ");
    if (keyword.empty()) return;

    std::string kw = keyword;
    std::transform(kw.begin(), kw.end(), kw.begin(), ::tolower);

    std::lock_guard<std::mutex> lock(data.mtx);
    std::vector<const Sample*> results;
    for (auto& s : data.samples) {
        std::string id_low = s.id, name_low = s.name;
        std::transform(id_low.begin(), id_low.end(), id_low.begin(), ::tolower);
        std::transform(name_low.begin(), name_low.end(), name_low.begin(), ::tolower);
        if (id_low.find(kw) != std::string::npos || name_low.find(kw) != std::string::npos)
            results.push_back(&s);
    }
    showSampleSearchResult(results);
}

void runSampleMenu(AppData& data, const std::string& dataFile) {
    while (true) {
        showSampleMenu();
        int choice = inputInt("");
        switch (choice) {
        case 1: registerSample(data, dataFile); break;
        case 2: {
            std::lock_guard<std::mutex> lock(data.mtx);
            showSampleList(data);
            break;
        }
        case 3: searchSample(data); break;
        case 0: return;
        default: printErr("잘못된 입력입니다.");
        }
    }
}

// ============================================================
//  주문 관리
// ============================================================
static void reserveOrder(AppData& data, const std::string& dataFile) {
    std::cout << "\n";
    printHeader("시료 예약 (주문 접수)");

    {
        std::lock_guard<std::mutex> lock(data.mtx);
        if (data.orders.size() >= 100) {
            printErr("주문이 최대 100건에 도달하여 신규 주문을 받을 수 없습니다.");
            return;
        }
        showSampleList(data);
    }

    Order o;
    o.sampleId = inputLine("시료 ID: ");
    {
        std::lock_guard<std::mutex> lock(data.mtx);
        if (!data.getSampleById(o.sampleId)) {
            printErr("등록되지 않은 시료 ID입니다.");
            return;
        }
    }

    o.customer = inputLine("고객명: ");
    if (o.customer.empty()) { printErr("고객명은 필수입니다."); return; }

    o.quantity = inputInt("주문 수량 (ea): ");
    if (o.quantity <= 0) { printErr("수량은 1 이상이어야 합니다."); return; }

    std::lock_guard<std::mutex> lock(data.mtx);
    if (data.createOrder(o)) {
        printMsg("주문 접수 완료: " + o.orderNumber + " (상태: RESERVED)");
        saveData(data, dataFile);
    } else {
        printErr("주문 접수 실패 (최대 주문 수 초과).");
    }
}

static void approveRejectOrder(AppData& data, const std::string& dataFile) {
    std::cout << "\n";
    printHeader("주문 승인 / 거절");

    {
        std::lock_guard<std::mutex> lock(data.mtx);
        showReservedOrders(data);
        bool hasReserved = false;
        for (auto& o : data.orders)
            if (o.status == OrderStatus::RESERVED) { hasReserved = true; break; }
        if (!hasReserved) return;
    }

    std::string orderNum = inputLine("처리할 주문번호 (0: 뒤로): ");
    if (orderNum == "0" || orderNum.empty()) return;

    showApproveRejectMenu();
    int choice = inputInt("");

    std::string errMsg;
    bool ok = false;

    std::lock_guard<std::mutex> lock(data.mtx);
    if (choice == 1) {
        ok = data.approveOrder(orderNum, errMsg);
        if (ok) {
            // 승인 결과 확인
            for (auto& o : data.orders) {
                if (o.orderNumber == orderNum) {
                    if (o.status == OrderStatus::CONFIRMED)
                        printMsg("승인 완료: 재고 충분 → CONFIRMED");
                    else
                        printMsg("승인 완료: 재고 부족 → 생산 라인 등록 (PRODUCING)");
                    break;
                }
            }
            saveData(data, dataFile);
        }
    } else if (choice == 2) {
        ok = data.rejectOrder(orderNum, errMsg);
        if (ok) {
            printMsg("거절 완료: " + orderNum + " → REJECTED");
            saveData(data, dataFile);
        }
    } else {
        printErr("잘못된 선택입니다.");
        return;
    }

    if (!ok) printErr(errMsg);
}

void runOrderMenu(AppData& data, const std::string& dataFile) {
    while (true) {
        showOrderMenu();
        int choice = inputInt("");
        switch (choice) {
        case 1: reserveOrder(data, dataFile); break;
        case 2: approveRejectOrder(data, dataFile); break;
        case 0: return;
        default: printErr("잘못된 입력입니다.");
        }
    }
}

// ============================================================
//  모니터링
// ============================================================
void runMonitorMenu(const AppData& data) {
    while (true) {
        showMonitorMenu();
        int choice = inputInt("");
        switch (choice) {
        case 1: {
            std::lock_guard<std::mutex> lock(data.mtx);
            showOrderMonitor(data);
            inputLine("Enter 키를 눌러 계속...");
            break;
        }
        case 2: {
            std::lock_guard<std::mutex> lock(data.mtx);
            showInventoryMonitor(data);
            inputLine("Enter 키를 눌러 계속...");
            break;
        }
        case 0: return;
        default: printErr("잘못된 입력입니다.");
        }
    }
}

// ============================================================
//  생산 라인
// ============================================================
void runProductionMenu(const AppData& data) {
    std::lock_guard<std::mutex> lock(data.mtx);
    showProductionLine(data);
    inputLine("Enter 키를 눌러 계속...");
}

// ============================================================
//  출고 처리
// ============================================================
void runShipmentMenu(AppData& data, const std::string& dataFile) {
    std::cout << "\n";
    printHeader("출고 처리");

    {
        std::lock_guard<std::mutex> lock(data.mtx);
        showShipmentMenu(data);
        bool hasConfirmed = false;
        for (auto& o : data.orders)
            if (o.status == OrderStatus::CONFIRMED) { hasConfirmed = true; break; }
        if (!hasConfirmed) return;
    }

    std::string orderNum = inputLine("출고할 주문번호 (0: 뒤로): ");
    if (orderNum == "0" || orderNum.empty()) return;

    std::string errMsg;
    std::lock_guard<std::mutex> lock(data.mtx);
    if (data.shipOrder(orderNum, errMsg)) {
        printMsg("출고 완료: " + orderNum + " → RELEASE");
        saveData(data, dataFile);
    } else {
        printErr(errMsg);
    }
}

// ============================================================
//  메인 루프
// ============================================================
void runApp(AppData& data, const std::string& dataFile) {
    while (true) {
        {
            std::lock_guard<std::mutex> lock(data.mtx);
            showMainMenu(data);
        }
        int choice = inputInt("");
        switch (choice) {
        case 1: runSampleMenu(data, dataFile); break;
        case 2: runOrderMenu(data, dataFile);  break;
        case 3: runMonitorMenu(data);           break;
        case 4: runShipmentMenu(data, dataFile);break;
        case 5: runProductionMenu(data);        break;
        case 0:
            std::cout << "\n  시스템을 종료합니다.\n";
            return;
        default:
            printErr("잘못된 입력입니다.");
        }
    }
}
